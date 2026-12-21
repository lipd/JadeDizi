#pragma once
#include "ToneFixtures.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>

// Each host reads MIDI from the test tone renderer. The plug-ins receive
// ordinary MIDI and a factory preset. Vary the block length and compare
// every quantised sample against the offline stereo PCM24 output.
template <class Test> void forEachTone(const std::string& directory, Test test) {
    for (int i = 0; i < jade::ArtCount; ++i)
        test(directory + "/" + jade::probeName(i), jade::probePreset(i));
    for (int base = jade::kLowestPipe; base <= jade::kHighestPipe; ++base)
        test(directory + "/" + jade::pipeProbeName(base), jade::pipePreset);
}

template <class Render> void playTone(const std::string& base, Render render) {
    jade::Sequence events;
    std::string error;
    CHECK(jade::loadMidi(base + ".mid", events, error) && !events.empty());
    constexpr int rate = 48000;
    constexpr int sizes[] = {128, 127, 64, 512, 513, 256, 53, 192};
    constexpr int capacity = 513;
    std::ifstream wave(base + ".wav", std::ios::binary);
    CHECK(wave.good());
    unsigned char header[44]{};
    wave.read((char*)header, 44);
    CHECK(wave && std::memcmp(header, "RIFF", 4) == 0 && std::memcmp(header + 36, "data", 4) == 0);
    CHECK(header[22] == 2 && header[24] == 128 && header[25] == 187 && header[34] == 24);
    const int frames = int(std::llround(rate * (events.back().seconds + jade::kRenderTail)));
    auto at = events.begin();
    unsigned char buf[capacity * 6];
    float sound[2][capacity];
    int pos = 0, j = 0, high = 0, first = -1;
    long long bad = 0;
    while (pos < frames) {
        const int n = std::min(frames - pos, sizes[j++ % std::size(sizes)]);
        const auto begin = at;
        while (at != events.end() && std::llround(rate * at->seconds) < pos + n)
            ++at;
        render(pos, n, begin, at, sound[0], sound[1]);
        wave.read((char*)buf, 6 * n);
        CHECK(wave);
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < 2; ++ch) {
                float y = sound[ch][i];
                CHECK(std::isfinite(y));
                const int v = int(std::lrintf(std::clamp(y * 8388608.f, -8388608.f, 8388607.f)));
                const auto* p = buf + 6 * i + 3 * ch;
                int ref = p[0] + (p[1] << 8) + (p[2] << 16);
                if (ref & 0x800000)
                    ref -= 0x1000000;
                if (v != ref) {
                    ++bad;
                    high = std::max(high, std::abs(v - ref));
                    if (first < 0)
                        first = pos + i;
                }
            }
        pos += n;
    }
    CHECK(at == events.end() && wave.peek() == EOF);
    std::printf("%s  %d frames, %zu events. PCM24 differences %lld, maximum %d LSB, first frame %d.\n",
                base.c_str(), frames, events.size(), bad, high, first);
    CHECK(high == 0);
}
