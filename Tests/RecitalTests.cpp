// These intervals, controllers and note lengths are generated in memory.
#include "Dizi.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
using namespace jade;
using Audio = std::vector<float>;

// One held note followed by an overlapping, connected upward slide.
Audio take(int rate, int block, int body, int voicing, int change, int value,
           int length, bool neutralize = false, bool slide = true) {
    Dizi flute;
    flute.prepare(rate);
    flute.setParameter(Body, body);
    flute.setParameter(Room, 0.f);
    if (voicing >= 0)
        flute.midi(0xb0, 107, voicing);
    if (change >= 0)
        flute.midi(0xb0, change, value);
    if (length >= 0)
        flute.midi(0xb0, 114, length);
    if (neutralize)
        flute.midi(0xb0, 121, 0);

    const int n = rate / 2 + 13;
    int at = 0;
    Audio samples(2 * n);
    auto to = [&](int end) {
        while (at < end) {
            const int step = std::min(block, end - at);
            flute.render(samples.data() + at, samples.data() + n + at, step);
            at += step;
        }
    };
    const int note = body == 1 ? 83 : 74;
    flute.midi(0x90, note, 92);
    to(rate / 5 + 7);
    if (slide) {
        flute.midi(0x90, 24 + LinkSlide, 90);
        flute.midi(0x80, 24 + LinkSlide, 0);
    }
    flute.midi(0x90, note + 4, 95);
    to(rate / 5 + 73);
    flute.midi(0x80, note, 0);
    to(rate * 9 / 20);
    flute.midi(0x80, note + 4, 0);
    to(n);
    for (auto v : samples)
        assert(std::isfinite(v) && std::abs(v) < 1.f);
    return samples;
}
double difference(const Audio& a, const Audio& b) {
    double residual = 0., energy = 0.;
    for (size_t j = 0; j < a.size(); ++j) {
        residual += (a[j] - b[j]) * (a[j] - b[j]);
        energy += a[j] * a[j];
    }
    assert(energy > 1.e-7);
    return std::sqrt(residual / energy);
}
} // namespace

int main() {
    for (int k = 107; k <= 114; ++k)
        assert(jade::isInstrumentCC(k));
    for (int rate : {22050, 44100, 48000, 96000, 192000}) {
        for (int body : {0, 1}) {
            const auto neutral = take(rate, 257, body, -1, -1, 0, -1);
            assert(neutral == take(rate, 113, body, 0, 109, 127, 0));
            assert(neutral == take(rate, 64, body, 127, 108, 0, 127, true));
            const auto active = take(rate, 103, body, 127, -1, 0, 0);
            assert(difference(neutral, active) > .001);
            assert(active == take(rate, 501, body, 127, 108, 64, 0));
            auto slow = take(rate, 111, body, 127, -1, 0, 101);
            assert(slow == take(rate, 53, body, 127, -1, 0, 101));
            assert(difference(slow, take(rate, 163, body, 127, -1, 0, 15)) > .01);
            assert(take(rate, 64, body, 127, -1, 0, 1) == take(rate, 123, body, 127, -1, 0, 3));
            assert(take(rate, 64, body, 127, -1, 0, 0, false, false) ==
                   take(rate, 192, body, 127, -1, 0, 94, false, false));
            if (rate == 48000) {
                for (int k = 108; k <= 113; ++k) {
                    assert(active == take(rate, 193, body, 127, k, 64, 0));
                    assert(difference(take(rate, 65, body, 127, k, 0, 53),
                                      take(rate, 129, body, 127, k, 127, 53)) > .00001);
                }
            }
        }
        std::printf("PASS  %d Hz, voicing, reset, connected slide width, block boundaries\n", rate);
    }
}
