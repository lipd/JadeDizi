#include "Sequence.h"
#include "FileIO.h"
#include <filesystem>
#include "MidiState.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <string_view>
#include <utility>

namespace jade {
using io::attempt;
using io::Byte;
using io::Bytes;
using io::Error;
using io::kEventLimit;
using io::Output;

namespace {
using Tick = std::uint64_t;
constexpr int kPPQ = 2400;
constexpr std::uint32_t kDefaultTempo = 500000; // Microseconds per quarter note.
constexpr std::size_t kMaxFileBytes = 64 * 1024 * 1024;

struct Reader {
    const Byte* p;
    const Byte* end;
    std::size_t left() const { return static_cast<std::size_t>(end - p); }
    const Byte* take(std::size_t length) {
        if (length > left())
            throw Error("MIDI 文件不完整。");
        const auto* start = p;
        p += length;
        return start;
    }
    Byte byte() { return *take(1); }
    std::uint32_t big(int count) {
        std::uint32_t n = 0;
        while (count--)
            n = (n << 8) | byte();
        return n;
    }
    std::uint32_t variable() {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            Byte b = byte();
            value = (value << 7) | (b & 127);
            if (b < 128)
                return value;
        }
        throw Error("MIDI 变长数值超出范围。");
    }
};

struct Timed {
    Tick tick;
    int status, a, b; // status 0 stores microseconds per quarter note in a.
};
bool oneByte(int status) {
    return (status & 0xe0) == 0xc0;
}

// New files store a printable preset at tick zero in an SMF Text event.
// The development ID is accepted only when reading old project files.
constexpr int kOriginalParams = PipeShift;
constexpr std::string_view kOriginalText = "Jade Dizi preset v1 ";
constexpr std::string_view kPresetText = "Jade Dizi preset v2 ";
constexpr std::size_t kOriginalLength = kOriginalText.size() + 9 * kOriginalParams + 8;
constexpr std::size_t kPresetLength = kPresetText.size() + 9 * kParamCount + 8;
constexpr Byte kLegacyID[]{0x7d, 'J', 'd', 'Z', 'i', 1, Byte(kOriginalParams)};
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
std::uint32_t checksum(const Byte* p, std::size_t n) {
    std::uint32_t v = 2166136261U;
    for (std::size_t i = 0; i < n; ++i)
        v = (v ^ p[i]) * 16777619U;
    return v;
}
bool setWord(Settings& z, int i, std::uint32_t word) {
    std::memcpy(&z[i], &word, sizeof(word));
    return isValidParameter(i, z[i]);
}

Sound parseLegacySound(const Byte* p, std::size_t n) {
    if (n != sizeof(kLegacyID) + 4 * kOriginalParams + 4 || std::memcmp(p, kLegacyID, sizeof(kLegacyID)))
        return {};
    Reader r{p + sizeof(kLegacyID), p + n};
    Settings z{};
    z[PipeShift] = kNeutralShift;
    for (int i = 0; i < kOriginalParams; ++i)
        if (!setWord(z, i, r.big(4)))
            return {};
    if (checksum(p, n - 4) != r.big(4))
        return {};
    return z;
}

// Use the IEEE 754 bit pattern to avoid locale and decimal rounding differences.
void writeSoundText(Bytes& track, const float* params) {
    const auto offset = track.size();
    auto hex = [&](std::uint32_t word) {
        for (int shift = 28; shift >= 0; shift -= 4)
            track.push_back("0123456789abcdef"[(word >> shift) & 15u]);
    };
    const bool original = params[PipeShift] == kNeutralShift;
    const auto prefix = original ? kOriginalText : kPresetText;
    track.insert(track.end(), prefix.begin(), prefix.end());
    const int count = original ? kOriginalParams : int(kParamCount);
    for (int i = 0; i < count; ++i) {
        std::uint32_t word;
        std::memcpy(&word, params + i, sizeof(word));
        hex(word);
        track.push_back(' ');
    }
    hex(checksum(track.data() + offset, track.size() - offset));
}

Sound parseSoundText(const Byte* p, std::size_t n) {
    const bool original = n == kOriginalLength;
    const auto prefix = original ? kOriginalText : kPresetText;
    if ((!original && n != kPresetLength) || std::memcmp(p, prefix.data(), prefix.size()))
        return {};
    const auto* cursor = reinterpret_cast<const char*>(p) + prefix.size();
    std::uint32_t word{};
    auto hex = [&] {
        const auto result = std::from_chars(cursor, cursor + 8, word, 16);
        cursor += 8;
        return result.ec == std::errc{} && result.ptr == cursor;
    };
    Settings z{};
    z[PipeShift] = kNeutralShift;
    const int count = original ? kOriginalParams : int(kParamCount);
    for (int i = 0; i < count; ++i)
        if (!hex() || *cursor++ != ' ' || !setWord(z, i, word))
            return {};
    if (!hex() || checksum(p, n - 8) != word)
        return {};
    return z;
}

bool retainMeta(int type) {
    return (type >= 1 && type <= 7) || type == 0x51 || type == 0x58 || type == 0x59;
}
void readTrack(Reader track, std::vector<Timed>& events, int channel, Sound& sound, MidiMap* map) {
    Tick tick = 0;
    int running = 0;
    while (track.left()) {
        tick += track.variable();
        if (map)
            map->end = std::max(map->end, tick);
        int status = track.byte();
        if (status == 0xff) {
            running = 0;
            const auto type = track.byte();
            const auto length = track.variable();
            if (type == 0x2f) {
                if (length)
                    throw Error("MIDI 轨道结束标记无效。");
                return;
            }
            if (type == 0x51) {
                if (length != 3)
                    throw Error("MIDI 速度信息无效。");
                const int tempo = static_cast<int>(track.big(3));
                if (!tempo)
                    throw Error("MIDI 速度不能为零。");
                events.push_back({tick, 0, tempo, 0});
            } else {
                const Byte* start = track.take(length);
                if (type == 0x01 && tick == 0) {
                    if (auto preset = parseSoundText(start, length)) {
                        if (!sound)
                            sound = preset;
                        continue; // Keep valid presets out of the ordinary text map.
                    }
                }
                if (type == 0x7f && tick == 0 && !sound)
                    sound = parseLegacySound(start, length);
                if (map && retainMeta(type)) {
                    events.push_back({tick, -1, int(map->messages.size()), 0});
                    map->messages.push_back({tick, type, 0, Bytes(start, start + length)});
                }
            }
        } else if (status == 0xf0 || status == 0xf7) {
            running = 0;
            track.take(track.variable());
        } else {
            if (status < 128) {
                if (!running)
                    throw Error("MIDI 事件缺少状态字节。");
                --track.p;
                status = running;
            }
            if (status >= 0xf0)
                throw Error("不支持此 MIDI 系统消息。");
            running = status;
            int a = track.byte();
            int b = oneByte(status) ? 0 : track.byte();
            if (a >= 128 || b >= 128)
                throw Error("MIDI 数据字节超出范围。");
            if (!channel || (status & 15) == channel - 1)
                events.push_back({tick, status, a, b});
        }
        // Only retained entries count. In particular the track terminator
        // must still be readable after the last event at the limit.
        if (events.size() > kEventLimit)
            throw Error("MIDI 事件数过多。");
    }
}

void big(Bytes& bytes, std::uint32_t value, int count) {
    while (count--)
        bytes.push_back(static_cast<Byte>(value >> (count * 8)));
}
void variable(Bytes& bytes, Tick delta) {
    if (delta > 0x0fffffffu)
        throw Error("相邻 MIDI 事件的时间间隔过长。");
    for (int n = 21; n > 0; n -= 7)
        if (delta >> n)
            bytes.push_back(static_cast<Byte>(((delta >> n) & 127) | 128));
    bytes.push_back(static_cast<Byte>(delta & 127));
}

} // namespace

void applyWindEdit(Sequence& seq, const Sound& patch, float level) {
    if (!patch || !std::isfinite(level) || level < 0.f || level > 1.f || level == (*patch)[Air])
        return;
    Event* initial = nullptr;
    bool split = false;
    for (auto& e : seq) {
        if ((e.status & 0xf0) != 0xb0)
            continue;
        if (e.data1 == kExcitationCC)
            split = true;
        if (e.data1 != mappedCC(Air))
            continue;
        // Keep all intentional automation, including an explicit value
        // that differs from the patch at the start of the file.
        if (initial || e.seconds != 0. || e.data2 != ccByte(Air, (*patch)[Air]))
            return;
        initial = &e;
    }
    if (split && initial)
        initial->data2 = ccByte(Air, level);
}

Sequence fromCue(const Sequence& seq, double seconds) {
    if (!std::isfinite(seconds) || seconds <= 0)
        return seq;
    auto next = std::lower_bound(seq.begin(), seq.end(), seconds,
                                 [](const Event& e, double where) { return e.seconds < where; });
    if (next == seq.end())
        return {};
    MidiState state;
    for (auto it = seq.begin(); it != next; ++it)
        state.remember(it->status, it->data1, it->data2);

    Sequence copy;
    copy.reserve(std::size_t(seq.end() - next) + state.cc.size() + 4);
    auto restore = [&](MidiState::Message m) {
        if (m.status)
            copy.push_back({0, m.status, m.a, m.b});
    };
    for (auto message : state.cc)
        restore(message);
    if (state.style.status) {
        restore(state.style);
        restore({0x80 | (state.style.status & 15), state.style.a, 0});
    }
    restore(state.pressure);
    restore(state.bend);
    for (; next != seq.end(); ++next) {
        auto e = *next;
        e.seconds -= seconds;
        copy.push_back(e);
    }
    return copy;
}

bool loadMidi(const std::string& path, Sequence& seq, std::string& error, int channel, Sound* sound,
              MidiMap* map) {
    return attempt(error, [&] {
        if (channel < 0 || channel > 16)
            throw Error("MIDI 通道必须为 0 至 16。");
        std::ifstream input(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
        if (!input)
            throw Error("无法打开 MIDI 文件。");
        const std::streamoff size = input.tellg();
        if (size < 14 || size > static_cast<std::streamoff>(kMaxFileBytes))
            throw Error("MIDI 文件大小无效或超过 64 MB。");
        Bytes bytes(static_cast<std::size_t>(size));
        input.seekg(0);
        if (!input.read(reinterpret_cast<char*>(bytes.data()), size))
            throw Error("读取 MIDI 文件失败。");
        Reader file{bytes.data(), bytes.data() + bytes.size()};
        if (std::memcmp(file.take(4), "MThd", 4))
            throw Error("需要标准 MIDI 文件。");
        auto length = file.big(4);
        if (length < 6)
            throw Error("MIDI 文件头不完整。");
        const auto format = file.big(2), tracks = file.big(2), division = file.big(2);
        file.take(length - 6);
        if (format > 1 || !tracks || (!format && tracks != 1))
            throw Error("只支持标准 MIDI 文件格式 0 和 1。");
        if (!division || (division & 0x8000))
            throw Error("需要按节拍计时的 MIDI 文件。");
        std::vector<Timed> events;
        Sound patch;
        MidiMap timing, raw;
        timing.division = division;
        for (unsigned i = 0; i < tracks;) {
            const auto* tag = file.take(4);
            const auto count = file.big(4);
            const auto* start = file.take(count);
            if (std::memcmp(tag, "MTrk", 4) != 0)
                continue;
            readTrack({start, start + count}, events, channel, patch, map ? &raw : nullptr);
            ++i;
        }
        std::stable_sort(events.begin(), events.end(),
                         [](const Timed& a, const Timed& b) { return a.tick < b.tick; });
        Sequence result;
        result.reserve(events.size());
        double startTime = 0, usPerQuarter = kDefaultTempo;
        Tick startTick = 0;
        for (const auto& e : events) {
            const double time =
                startTime + static_cast<double>(e.tick - startTick) * usPerQuarter / (division * 1.e6);
            if (e.status == 0) {
                startTick = e.tick;
                startTime = time;
                usPerQuarter = e.a;
                if (map) {
                    Bytes data;
                    big(data, e.a, 3);
                    timing.messages.push_back({e.tick, 0x51, time, std::move(data)});
                }
            } else if (e.status < 0) {
                auto& m = raw.messages.at(e.a);
                m.seconds = time;
                timing.messages.push_back(std::move(m));
            } else {
                result.push_back({time, e.status, e.a, e.b});
            }
        }
        if (result.empty())
            throw Error("此 MIDI 文件或所选通道中没有演奏事件。");
        seq.swap(result);
        if (sound)
            *sound = patch;
        if (map) {
            timing.end = raw.end;
            *map = std::move(timing);
        }
    });
}

bool saveMidi(const std::string& path, const Sequence& seq, std::string& error, const float* params,
              const MidiMap* map) {
    return attempt(error, [&] {
        io::validate(seq, params);
        Bytes header{'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1};
        const bool musical = map && map->division;
        if (musical && map->division >= 0x8000)
            throw Error("MIDI 速度图无效。");
        // An unmapped take writes one tempo event. The reader also retains
        // tempo and text markers, so they share the timeline budget.
        const std::size_t metadataCount = musical ? map->messages.size() : 1;
        if (metadataCount > kEventLimit - seq.size())
            throw Error("MIDI 事件数过多。");
        const unsigned division = musical ? map->division : kPPQ;
        big(header, division, 2);
        header.insert(header.end(), {'M', 'T', 'r', 'k'});
        // Reserve the four-byte track length in addition to the header.
        const auto trackLimit = kMaxFileBytes - header.size() - 4;
        Bytes track;
        // Most messages need one delta byte and three MIDI bytes. Include
        // the end marker and patch. Longer deltas and text can grow the buffer.
        track.reserve(4 * (seq.size() + metadataCount + 1) + (params ? kPresetLength + 5 : 0));
        Tick previous = 0, startTick = 0;
        double startTime = 0, usPerQuarter = kDefaultTempo;
        auto move = [&](Tick tick) {
            if (tick < previous)
                throw Error("MIDI 速度图没有按时间排序。");
            variable(track, tick - previous);
            previous = tick;
        };
        auto metaHeader = [&](Tick tick, Byte type, std::size_t length) {
            move(tick);
            track.push_back(0xff);
            track.push_back(type);
            variable(track, length);
        };
        if (!musical) {
            metaHeader(0, 0x51, 3);
            big(track, kDefaultTempo, 3);
        }
        std::size_t i = 0;
        auto metadata = [&](double through) {
            if (!musical)
                return;
            while (i < map->messages.size()) {
                const auto& m = map->messages[i];
                if (!retainMeta(m.type) || m.tick < startTick || m.data.size() > 0x0fffffffu)
                    throw Error("MIDI 元数据无效。");
                const double at =
                    startTime + static_cast<double>(m.tick - startTick) * usPerQuarter / (division * 1.e6);
                if (at > through)
                    break;
                metaHeader(m.tick, static_cast<Byte>(m.type), m.data.size());
                if (track.size() > trackLimit || m.data.size() > trackLimit - track.size())
                    throw Error("输出的 MIDI 文件超过 64 MB。");
                track.insert(track.end(), m.data.begin(), m.data.end());
                if (m.type == 0x51) {
                    if (m.data.size() != 3)
                        throw Error("MIDI 速度信息无效。");
                    const int v = (m.data[0] << 16) | (m.data[1] << 8) | m.data[2];
                    if (!v)
                        throw Error("MIDI 速度不能为零。");
                    startTime = at;
                    startTick = m.tick;
                    usPerQuarter = v;
                }
                ++i;
            }
        };
        if (params) {
            // Keep the original copyright notice and other opening credits first.
            metadata(0.);
            metaHeader(0, 0x01, params[PipeShift] == kNeutralShift ? kOriginalLength : kPresetLength);
            writeSoundText(track, params);
        }
        for (const auto& e : seq) {
            metadata(e.seconds);
            const double delta = (e.seconds - startTime) * (division * 1.e6) / usPerQuarter;
            if (!std::isfinite(delta) || delta < 0 || delta > double(previous - startTick) + 0x10000000)
                throw Error("相邻 MIDI 事件的时间间隔过长。");
            move(startTick + static_cast<Tick>(std::llround(delta)));
            track.push_back(static_cast<Byte>(e.status));
            track.push_back(static_cast<Byte>(e.data1));
            if (!oneByte(e.status))
                track.push_back(static_cast<Byte>(e.data2));
        }
        metadata(std::numeric_limits<double>::infinity());
        metaHeader(musical ? std::max(previous, map->end) : previous, 0x2f, 0);
        if (track.size() > trackLimit)
            throw Error("输出的 MIDI 文件超过 64 MB。");
        big(header, static_cast<std::uint32_t>(track.size()), 4);
        Output output(path);
        output.write(header.data(), header.size());
        output.write(track.data(), track.size());
        output.finish();
    });
}

} // namespace jade
