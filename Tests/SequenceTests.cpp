// make test runs this with both a deterministic mock and the real instrument.
#include "Sequence.h"
#include "Dizi.h"
#include "Audition.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>

#ifdef SEQUENCE_MOCK
namespace jade {
struct Dizi::Model {
    float level = .5f;
    bool active = false;
};
Dizi::Dizi() : p(std::make_unique<Model>()) {
}
Dizi::~Dizi() = default;
void Dizi::prepare(double) {
}
void Dizi::setParameter(int i, float value) {
    if (i == Level)
        p->level = value;
}
void Dizi::midi(int status, int, int velocity) {
    p->active = (status & 0xf0) == 0x90 && velocity > 0;
}
int Dizi::soundingNote() const {
    return p->active ? 69 : -1;
}
void Dizi::render(float* l, float* r, int n) {
    while (n--) {
        *l++ = p->active ? p->level : 0;
        *r++ = p->active ? -p->level : 0;
    }
}
} // namespace jade
#endif

namespace {
using namespace jade;
using Bytes = std::vector<unsigned char>;
struct File {
    std::string path;
    ~File() { std::remove(path.c_str()); }
    void write(const Bytes& bytes) {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        assert(out.good());
    }
    Bytes read() {
        std::ifstream input(path, std::ios::binary);
        return Bytes(std::istreambuf_iterator<char>(input), {});
    }
};

void chunk(Bytes& target, Bytes track) {
    assert(track.size() <= 255);
    target.insert(target.end(), {'M', 'T', 'r', 'k', 0, 0, 0, static_cast<unsigned char>(track.size())});
    target.insert(target.end(), track.begin(), track.end());
}

std::uint32_t le(const Bytes& data, std::size_t offset, int count) {
    std::uint32_t result = 0;
    while (count--)
        result = (result << 8) | data.at(offset + count);
    return result;
}

void testMap(File& midi) {
    Bytes data{'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 2, 0x0f, 0x00};
    // Type 1. First quarter at 120, second at 60. End marker later
    // than the last release. Include UTF-8, signatures and a text event.
    chunk(data,
          {0,    0xff, 3, 2,    'g',  'u',  0,    0xff, 0x58, 4,    4, 2,    24,   8,    0,    0xff, 0x59, 2,
           0,    0,    0, 0xff, 0x51, 3,    7,    0xa1, 32,   0x9e, 0, 0xff, 0x51, 3,    15,   0x42, 64,   0,
           0xff, 6,    3, 0xe6, 0x85, 0xa2, 0x9e, 0,    0xff, 1,    1, 'x',  7,    0xff, 0x2f, 0});
    chunk(data, {0,  0x90, 67,   91, 0x9d, 127, 0x80, 67, 12,   1,    0x90,
                 74, 95,   0x9e, 0,  0x80, 74,  31,   0,  0xff, 0x2f, 0});
    midi.write(data);
    MidiMap map, copy;
    Sequence src, res;
    std::string err;
    assert(loadMidi(midi.path, src, err, 0, nullptr, &map));
    assert(map.division == 3840 && map.messages.size() == 7 && map.end == 7687);
    assert(map.messages[5].seconds == .5 && map.messages[5].type == 6);
    assert(src[2].seconds == .5 && src.back().seconds == 1.5);
    Settings patch{};
    Sound found;
    assert(saveMidi(midi.path, src, err, patch.data(), &map));
    assert(loadMidi(midi.path, res, err, 0, &found, &copy) && found && *found == patch);
    assert(res.size() == src.size() && copy.division == map.division && copy.end == map.end);
    for (size_t j = 0; j < res.size(); ++j)
        assert(src[j].seconds == res[j].seconds);
    assert(copy.messages.size() == map.messages.size());
    for (size_t j = 0; j < copy.messages.size(); ++j) {
        auto& a = map.messages[j];
        auto& b = copy.messages[j];
        assert(a.tick == b.tick && a.seconds == b.seconds && a.type == b.type && a.data == b.data);
    }
    auto keep = midi.read();
    copy.messages[4].data = {0, 0, 0};
    assert(!saveMidi(midi.path, res, err, nullptr, &copy) && midi.read() == keep);
    midi.write({});
    assert(!loadMidi(midi.path, res, err, 0, &found, &map) && map.division == 3840);
    Sequence e = {{0, 0xb0, 11, 67},  {.01, 0x90, 26, 45}, {.1, 0xb0, 121, 0}, {.2, 0xb1, 13, 29},
                  {.3, 0xb2, 13, 61}, {.31, 0x94, 41, 66}, {.32, 0x84, 41, 0}, {.4, 0xb1, 28, 31},
                  {.5, 0xb0, 80, 78}, {.6, 0xb0, 30, 104}, {.7, 0xd3, 44, 0},  {.8, 0xe0, 2, 66},
                  {1., 0x90, 71, 33}, {1.25, 0x80, 71, 35}};
    auto end = fromCue(e, 1.);
    assert(end.size() == 8 && end.front().data2 == 61 && end[1].data1 == 30);
    assert(end[2].status == 0x94 && end[2].data1 == 41 && end[3].status == 0x84);
    assert(end[4].status == 0xd3 && end[5].status == 0xe0 && end[6].seconds == 0);
    assert(end[7].seconds == .25 && fromCue(e, 2).empty() && fromCue(e, 0).size() == e.size());
    Sequence tuned{{0., 0xb0, 26, 2}, {.1, 0xb2, kPipeCC, 3}, {.2, 0xb1, kPipeCC, 14},
                   {.3, 0x90, 65, 92}, {1., 0x80, 65, 0}};
    auto part = fromCue(tuned, .3);
    assert(part.size() == 4 && part[0].data1 == 26 && part[0].data2 == 2);
    assert(part[1].status == 0xb2 && part[1].data1 == kPipeCC && part[1].data2 == 3);
    assert(part[2].seconds == 0 && part[2].data1 == 65);
}

void testImport(File& midi) {
    Bytes data{'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 2, 1, 0xe0};
    // The first quarter takes .5 s. The next takes 1 s. One control in track 0
    // must precede the notes in track 1 at their shared timestamp.
    chunk(data, {0, 0xb1, 1, 50, 0x83, 0x60, 0xff, 0x51, 3, 0x0f, 0x42, 0x40, 0, 0xff, 0x2f, 0});
    chunk(data, {0,    0xf0, 2,  0x01, 0xf7, 0,  0xc0, 1,    0,    0xd0, 42, 0, 0x90, 69,   100,
                 0x83, 0x60, 69, 0,    0,    74, 99,   0x83, 0x60, 74,   0,  0, 0xff, 0x2f, 0});
    midi.write(data);
    Sequence seq;
    std::string err;
    assert(loadMidi(midi.path, seq, err));
    assert(err.empty() && seq.size() == 7);
    assert(seq[0].status == 0xb1 && seq[1].status == 0xc0 && seq[2].status == 0xd0);
    assert(seq[3].seconds == 0 && seq[4].seconds == .5 && seq[5].seconds == .5);
    assert(seq[6].seconds == 1.5 && seq[6].status == 0x90 && seq[6].data2 == 0);
    assert(loadMidi(midi.path, seq, err, 1) && seq.size() == 6 && seq[5].seconds == 1.5);
    assert(loadMidi(midi.path, seq, err, 2) && seq.size() == 1);
    for (int badChannel : {-1, 3, 17}) {
        assert(!loadMidi(midi.path, seq, err, badChannel));
        assert(!err.empty() && seq.size() == 1);
    }
    for (std::size_t n = 0; n != data.size(); ++n) {
        midi.write(Bytes(data.begin(), data.begin() + n));
        assert(!loadMidi(midi.path, seq, err));
        assert(!err.empty() && seq.size() == 1 && seq[0].status == 0xb1);
    }
    data[12] = 0x80; // SMPTE
    midi.write(data);
    assert(!loadMidi(midi.path, seq, err));
    for (const auto& bad : std::vector<Bytes>{{0, 0x10, 0},
                                              {0, 0x80, 0, 0xff},
                                              {0, 0xff, 0x51, 3, 0, 0, 0},
                                              {0, 0xf0, 127},
                                              {0, 0xe0, 0},
                                              {0, 0xff, 0x51, 0},
                                              {0x80, 0x80, 0x80, 0x80, 0x01, 0x90, 60, 70},
                                              {0, 0x90, 60, 70, 0, 0xff, 1, 0, 0, 60, 0}}) {
        Bytes invalid{'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 1, 0xe0};
        chunk(invalid, bad);
        midi.write(invalid);
        assert(!loadMidi(midi.path, seq, err) && !err.empty());
    }
}

void testRoundTrip(File& midi) {
    Sequence seq{{0, 0xc2, 31, 0},         {0., 0xd2, 32, 0},    {.0111, 0x92, 69, 71}, {.6852, 0xe2, 43, 88},
                 {1.001123, 0x82, 69, 64}, {10.1, 0xb5, 7, 100}, {1200., 0xb5, 11, 53}};
    std::string err;
    assert(saveMidi(midi.path, seq, err) && err.empty());
    assert(saveMidi(midi.path, seq, err));
    const auto original = midi.read();
    Sequence copy;
    assert(loadMidi(midi.path, copy, err));
    assert(seq.size() == copy.size());
    for (std::size_t i = 0; i < seq.size(); ++i) {
        assert(std::abs(seq[i].seconds - copy[i].seconds) <= .5 / 4800 + 1e-9);
        assert(seq[i].status == copy[i].status);
        assert(seq[i].data1 == copy[i].data1 && seq[i].data2 == copy[i].data2);
    }
    assert(!saveMidi(midi.path, {}, err));
    assert(!saveMidi(midi.path, {{1, 0x90, 69, 80}, {0, 0x80, 69, 0}}, err));
    assert(!saveMidi(midi.path, {{0, 0x90, 128, 1}}, err));
    assert(!saveMidi(midi.path, {{0, 0xff, 0, 0}}, err));
    assert(!saveMidi(midi.path, {{1e6, 0x80, 69, 0}}, err));
    assert(!saveMidi(midi.path, {{std::numeric_limits<double>::quiet_NaN(), 0x80, 69, 0}}, err));
    assert(midi.read() == original);
}

void testToneWind(File& midi) {
    for (int i = 0; i < kPresetCount; ++i) {
        const auto patch = tonePatch(i);
        for (int j = 0; j < kParamCount; ++j)
            assert(patch[j] == (j == Air ? 0.f : presetValue(i, j)));
        std::string error;
        Sound saved;
        Sequence events;
        assert(saveMidi(midi.path, testTone(i), error, patch.data()));
        assert(loadMidi(midi.path, events, error, 0, &saved) && saved == patch);
        auto checkWind = [](const Sequence& seq) {
            int wind = 0, drive = 0;
            for (const auto& e : seq) {
                if (e.status == 0xb0 && e.data1 == mappedCC(Air)) {
                    assert(e.seconds == 0. && e.data2 == 0);
                    ++wind;
                }
                if (e.status == 0xb0 && e.data1 == kExcitationCC) {
                    assert(e.seconds == 0. && e.data2 > 0);
                    ++drive;
                }
            }
            assert(wind == 1 && drive == 1);
        };
        checkWind(events);
        for (int style = 0; style < ArtCount; ++style) {
            const auto tone = testTone(i, style);
            checkWind(tone);
            int attacks = 0, active = 0;
            for (const auto& e : tone) {
                if (e.data1 < kMinNote)
                    continue;
                if (e.status == 0x90 && e.data2 > 0) {
                    assert(active == attacks); // A slide starts before the first note ends.
                    ++attacks;
                    ++active;
                } else if (e.status == 0x80 || e.status == 0x90) {
                    --active;
                    assert(active >= 0);
                }
            }
            assert(active == 0 && attacks == (style == LinkSlide ? 2 : 1));
        }
        auto cue = fromCue(events, events.back().seconds / 2);
        checkWind(cue);
        applyWindEdit(cue, saved, .5f);
        auto isWind = [](const Event& e) { return e.status == 0xb0 && e.data1 == mappedCC(Air); };
        assert(std::find_if(cue.begin(), cue.end(), isWind)->data2 == 64);
        events.push_back({events.back().seconds, 0xb0, mappedCC(Air), 95});
        applyWindEdit(events, saved, 1.f);
        assert(std::find_if(events.begin(), events.end(), isWind)->data2 == 0);
        assert(events.back().data2 == 95);
    }
}

void testEventRounding(File& midi) {
    // 1/32 second is exactly representable. A division of 8 at 120 BPM
    // places this bend halfway between ticks 0 and 1.
    Sequence events{{.03125, 0xe0, 66, 64}, {.125, 0xb0, 2, 97}, {.125, 0xb0, 1, 49}};
    MidiMap map;
    map.division = 8;
    map.end = 2;
    std::string error;
    assert(saveMidi(midi.path, events, error, nullptr, &map));
    assert(loadMidi(midi.path, events, error));
    bool bend = false;
    std::vector<int> controls;
    for (const auto& event : events) {
        const auto tick = std::llround(event.seconds * 16.);
        if (tick == 1 && event.status == 0xe0 && event.data1 == 66 && event.data2 == 64)
            bend = true;
        if (tick == 2 && event.status == 0xb0)
            controls.push_back(event.data1);
    }
    assert(bend && controls == std::vector<int>({2, 1}));
}

void testSound(File& midi) {
    std::string err;
    Sequence a{{.025, 0x90, 72, 88}, {.5, 0x80, 72, 0}}, b;
    Settings setup;
    Sound sound;
    for (int i = 0; i < kParamCount; ++i)
        setup[i] = presetValue(6, i);
    setup[Technique] = Chop;
    setup[Air] = .3326745f;
    setup[BendRange] = 2;
    assert(saveMidi(midi.path, a, err, setup.data()));
    assert(loadMidi(midi.path, b, err, 1, &sound) && sound && *sound == setup && b.size() == 2);
    auto data = midi.read();
    // The first event is the default tempo. The second is printable SMF text.
    assert(data.at(30) == 0xff && data.at(31) == 0x01);
    const auto length = (data.at(32) & 127u) * 128 + data.at(33);
    assert(data.at(32) >= 128 && data.at(33) < 128 && length == 190);
    const std::string text(data.begin() + 34, data.begin() + 34 + length);
    assert(text.find("Jade Dizi preset v1 ") == 0);
    assert(std::all_of(text.begin(), text.end(), [](char c) { return c >= 32 && c <= 126; }));
    MidiMap map;
    assert(loadMidi(midi.path, b, err, 0, &sound, &map) && map.messages.size() == 1);
    assert(saveMidi(midi.path, b, err, setup.data(), &map) && midi.read() == data);
    // New pipe settings must round-trip, while the old four still use v1.
    setup[PipeShift] = 12;
    assert(saveMidi(midi.path, a, err, setup.data()));
    auto shifted = midi.read();
    assert(std::string(shifted.begin() + 34, shifted.begin() + 54) == "Jade Dizi preset v2 ");
    assert(loadMidi(midi.path, b, err, 1, &sound) && sound && *sound == setup);
    setup[PipeShift] = kNeutralShift;
    midi.write(data);
    setup[Body] = 4;
    assert(!saveMidi(midi.path, a, err, setup.data()) && midi.read() == data);

    // A bad hex digit or checksum must not break playback or hide user text.
    for (auto offset : {34u + 20u, 34u + length - 1}) {
        auto broken = data;
        broken.at(offset) = offset == 54 ? 'x' : (data.at(offset) == '0' ? '1' : '0');
        midi.write(broken);
        assert(loadMidi(midi.path, b, err, 0, &sound, &map) && !sound && b.size() == 2);
        assert(map.messages.size() == 2 && map.messages.back().type == 1);
    }

    // An older file with 18 zero parameters and a fixed FNV-1a checksum.
    Bytes legacy{'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 1, 0xe0};
    Bytes track{0, 0xff, 0x7f, 83, 0x7d, 'J', 'd', 'Z', 'i', 1, 18};
    track.insert(track.end(), 72, 0);
    track.insert(track.end(), {0xa6, 0x1d, 0x4b, 0xa0, 0, 0x90, 72, 88, 1, 0x80, 72, 0, 0, 0xff, 0x2f, 0});
    chunk(legacy, track);
    midi.write(legacy);
    Settings defaulted{};
    defaulted[PipeShift] = kNeutralShift;
    assert(loadMidi(midi.path, b, err, 0, &sound, &map) && sound && *sound == defaulted && b.size() == 2);
    assert(map.messages.empty());
    assert(saveMidi(midi.path, b, err, sound->data(), &map));
    auto migrated = midi.read();
    assert(migrated.at(23) == 0xff && migrated.at(24) == 0x01);
    assert(loadMidi(midi.path, b, err, 0, &sound, &map) && sound && *sound == defaulted && b.size() == 2);
    legacy.at(50) ^= 1;
    midi.write(legacy);
    assert(loadMidi(midi.path, b, err, 0, &sound) && !sound && b.size() == 2);
    assert(saveMidi(midi.path, a, err));
    sound = Settings{};
    assert(loadMidi(midi.path, b, err, 0, &sound) && !sound);
}
void testInvalidSettings(File& midi, File& wav) {
    const Sequence notes{{0, 0x90, 72, 88}, {.05, 0x80, 72, 0}};
    const Bytes original{1, 2, 3};
    midi.write(original);
    wav.write(original);
    std::string err;
    for (int index : {Body, Technique, BendRange, PipeShift}) {
        for (float value :
             {1.75f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
            Settings patch{};
            patch[index] = value;
            assert(!saveMidi(midi.path, notes, err, patch.data()) && !err.empty());
            for (Venue venue : {Venue::Internal, Venue::Chamber, Venue::Hall}) {
                if (renderWav(wav.path, notes, patch.data(), 48000, err, venue)) {
                    std::cerr << "Invalid discrete value accepted for " << kParams[index].name << '\n';
                    std::exit(1);
                }
                assert(!err.empty() && wav.read() == original && midi.read() == original);
            }
        }
    }
}

void testWav(File& wav) {
    std::string err;
    for (const int rate : {22050, 44100, 48000, 96000, 192000}) {
        Sequence seq{{2048. / rate, 0x90, 69, 120}, {2049. / rate, 0x80, 69, 0},
                     {4095. / rate, 0x90, 69, 30},  {4095. / rate, 0x80, 69, 0},
                     {4097. / rate, 0x90, 72, 100}, {.5, 0x80, 72, 0}};
        float params[kParamCount];
        for (int i = 0; i < kParamCount; ++i)
            params[i] = kParams[i].initial;
        params[Level] = .25f;
        assert(renderWav(wav.path, seq, params, rate, err) && err.empty());
        auto wavData = wav.read();
        const unsigned bytes = rate * 3 * 6;
        assert(wavData.size() == bytes + 44);
        assert(le(wavData, 4, 4) == bytes + 36 && le(wavData, 40, 4) == bytes);
        assert(le(wavData, 20, 2) == 1 && le(wavData, 22, 2) == 2);
        assert(le(wavData, 24, 4) == unsigned(rate) && le(wavData, 28, 4) == unsigned(rate) * 6);
        assert(le(wavData, 32, 2) == 6 && le(wavData, 34, 2) == 24);
#ifdef SEQUENCE_MOCK
        for (int i = 0; i < rate * 3; ++i) {
            const bool active = (i == 2048 || (i >= 4097 && i < rate / 2));
            assert(le(wavData, 44 + i * 6, 3) == (active ? 0x200000 : 0));
            assert(le(wavData, 47 + i * 6, 3) == (active ? 0xe00000 : 0));
        }
#else
        unsigned peak = 0;
        for (int i = 4097; i < rate / 2; ++i) {
            auto s = le(wavData, 44 + i * 6, 3);
            peak = std::max(peak, s < 0x800000 ? s : 0x1000000 - s);
        }
        assert(peak > 100 && peak < 0x7fffff);
#endif
        assert(!renderWav(wav.path, seq, nullptr, 8000, err));
        assert(!renderWav(wav.path, {{1e9, 0x80, 69, 0}}, nullptr, rate, err));
        params[Level] = 2;
        assert(!renderWav(wav.path, seq, params, rate, err));
        assert(wav.read() == wavData);
    }
    assert(renderWav(wav.path, {{0, 0x90, 69, 90}}, nullptr, 48000, err));
    const auto held = wav.read();
    const auto last = le(held, held.size() - 6, 3);
    assert(last < 128 || last > 0xffff80);
}
void testStages(File& wav) {
    Settings p;
    for (int i = 0; i < kParamCount; i++)
        p[i] = presetValue(10, i);
    Sequence a{{.025, 0x90, 72, 91}, {.302, 0xb0, 91, 127}, {.49, 0x80, 72, 0}}, b = a;
    b[1].data2 = 0;
    std::string err;
    // The same dry signal should reach the pair regardless of CC91
    // and of the room amount stored in a patch.
    for (const auto room : {Venue::Chamber, Venue::Hall}) {
        p[Room] = .8f;
        assert(renderWav(wav.path, a, p.data(), 48000, err, room));
        const auto saved = wav.read();
        p[Room] = 0;
        assert(renderWav(wav.path, b, p.data(), 48000, err, room));
        assert(saved == wav.read());
        assert(!renderWav(wav.path, b, p.data(), 48000, err, static_cast<Venue>(77)));
        assert(saved == wav.read());
        assert(renderWav(wav.path, b, p.data(), 48000, err));
        assert(saved != wav.read());
    }
}
} // namespace

int main() {
    const auto n = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::string root =
        (std::filesystem::temp_directory_path() / ("JadeDizi-" + std::to_string(n))).string();
    File midi{root + ".mid"}, wav{root + ".wav"};
    testImport(midi);
    testMap(midi);
    testRoundTrip(midi);
    testEventRounding(midi);
    testToneWind(midi);
    testSound(midi);
    testInvalidSettings(midi, wav);
    testWav(wav);
    testStages(wav);
    std::cout << "MIDI and WAV checks passed.\n";
    return 0;
}
