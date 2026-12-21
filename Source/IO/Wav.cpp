#include "Sequence.h"
#include "FileIO.h"
#include "Dizi.h"
#include "Stage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>

namespace jade {
using io::attempt;
using io::Byte;
using io::Bytes;
using io::Error;
using io::Output;

namespace {
void little(Bytes& bytes, std::uint32_t value, int count) {
    while (count--) {
        bytes.push_back(static_cast<Byte>(value));
        value >>= 8;
    }
}

void writeHeader(Output& output, std::uint32_t rate, std::uint32_t size) {
    Bytes header{'R', 'I', 'F', 'F'};
    little(header, size + 36, 4);
    header.insert(header.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    little(header, 16, 4);
    little(header, 1, 2); // linear PCM
    little(header, 2, 2); // stereo
    little(header, rate, 4);
    little(header, rate * 6, 4);
    little(header, 6, 2);
    little(header, 24, 2);
    header.insert(header.end(), {'d', 'a', 't', 'a'});
    little(header, size, 4);
    output.write(header.data(), header.size());
}

void pack(Byte*& p, float value) {
    if (!std::isfinite(value))
        throw Error("渲染遇到无效的音频样本。");
    const auto sample =
        static_cast<std::uint32_t>(std::lrintf(std::clamp(value * 8388608.f, -8388608.f, 8388607.f)));
    *p++ = static_cast<Byte>(sample);
    *p++ = static_cast<Byte>(sample >> 8);
    *p++ = static_cast<Byte>(sample >> 16);
}

} // namespace

bool renderWav(const std::string& path, const Sequence& seq, const float* params, double sampleRate,
               std::string& error, Venue venue) {
    return attempt(error, [&] {
        io::validate(seq, params);
        if (!(sampleRate >= 22050 && sampleRate <= 192000 && std::floor(sampleRate) == sampleRate))
            throw Error("采样率必须是 22050 至 192000 之间的整数。");
        constexpr auto maxFrames = (std::numeric_limits<std::uint32_t>::max() - 36u) / 6u;
        if ((seq.back().seconds + kRenderTail) * sampleRate > maxFrames)
            throw Error("输出超过 WAV 文件的 4 GB 限制。请缩短乐曲。");
        auto frameAt = [sampleRate](double time) { return std::llround(time * sampleRate); };
        const auto frames = frameAt(seq.back().seconds + kRenderTail);
        const auto releaseAt = frameAt(seq.back().seconds + kReleaseDelay);
        auto instrument = std::make_unique<Dizi>();
        instrument->prepare(sampleRate);
        if (params) {
            for (int i = 0; i < kParamCount; ++i) {
                instrument->setParameter(i, params[i]);
            }
        }
        std::unique_ptr<stage::Pair> pair;
        if (venue != Venue::Internal) {
            if (venue != Venue::Chamber && venue != Venue::Hall)
                throw Error("厅堂设置无效。");
            instrument->setParameter(Room, 0);
            pair = std::make_unique<stage::Pair>();
            pair->prepare(sampleRate, params ? int(params[Body]) : 0, venue == Venue::Hall,
                          params ? int(params[PipeShift]) : kNeutralShift);
        }
        Output output(path);
        writeHeader(output, static_cast<std::uint32_t>(sampleRate), static_cast<std::uint32_t>(frames * 6));
        constexpr int block = 2048;
        std::array<float, block> left, right;
        std::array<Byte, block * 6> pcm;
        auto cursor = seq.begin();
        for (long long pos = 0; pos < frames;) {
            const int count = static_cast<int>(std::min<long long>(block, frames - pos));
            int offset = 0;
            auto micEvent = cursor;
            // Process events at the actual sample, including multiple events at one frame.
            while (cursor != seq.end()) {
                const auto at = frameAt(cursor->seconds) - pos;
                if (at >= count)
                    break;
                if (at > offset) {
                    instrument->render(left.data() + offset, right.data() + offset,
                                       static_cast<int>(at) - offset);
                    offset = static_cast<int>(at);
                }
                if (!pair || (cursor->status & 0xf0) != 0xb0 || cursor->data1 != 91)
                    instrument->midi(cursor->status, cursor->data1, cursor->data2);
                ++cursor;
            }
            // A missing note-off or sustain release must not cut off a held tone
            // on the last sample of the file. Leave complete phrases untouched.
            if (releaseAt >= pos && releaseAt < pos + count && instrument->soundingNote() >= 0) {
                const int at = static_cast<int>(releaseAt - pos);
                if (at > offset)
                    instrument->render(left.data() + offset, right.data() + offset, at - offset);
                offset = at;
                instrument->midi(0xb0, 123, 0);
            }
            instrument->render(left.data() + offset, right.data() + offset, count - offset);
            if (pair) {
                for (int k = 0; k < count; ++k) {
                    while (micEvent != cursor && frameAt(micEvent->seconds) <= pos + k) {
                        pair->midi(micEvent->status, micEvent->data1, micEvent->data2);
                        ++micEvent;
                    }
                    // Both channels contain the same dry pressure. Keep
                    // the bore and the MIDI clock identical to the dry take.
                    const double dry = left[k];
                    pair->process(dry, left[k], right[k]);
                }
            }
            auto* p = pcm.data();
            for (std::size_t i = 0; i < static_cast<std::size_t>(count); ++i) {
                pack(p, left[i]);
                pack(p, right[i]);
            }
            output.write(pcm.data(), static_cast<std::size_t>(count * 6));
            pos += count;
        }
        output.finish();
    });
}

} // namespace jade
