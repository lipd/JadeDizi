// Stereo radiation, propagation time, numerical stability and decay.
#include "Stage.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <numeric>
#include <string>
using namespace jade;
struct Response {
    std::vector<float> data;
    int first = -1;
    double energy = 0, late = 0, tail = 0, left = 0, right = 0, cross = 0;
};
Response impulse(stage::Pair& pair, int body, int sr, bool hall, int seconds = 2) {
    pair.prepare(sr, body, hall);
    Response z;
    z.data.resize(size_t(seconds) * sr * 2);
    for (int n = 0; n < seconds * sr; n++) {
        float l = 0, r = 0;
        pair.process(n == 0 ? .5 : 0., l, r);
        assert(std::isfinite(l) && std::isfinite(r) && std::abs(l) < 1.f && std::abs(r) < 1.f);
        z.data[2 * n] = l;
        z.data[2 * n + 1] = r;
        const double e = double(l) * l + double(r) * r;
        if (z.first < 0 && e > 1.e-10)
            z.first = n;
        z.energy += e;
        z.left += l * l;
        z.right += r * r;
        z.cross += l * r;
        if (n >= z.first + sr * .080)
            z.late += e;
        if (n >= sr * (seconds - .1))
            z.tail += e;
    }
    return z;
}
// At 192 kHz a digital impulse has most of its energy above 20 kHz.
// Print the wideband result too. Test the interval below 18 kHz with
// a Hann-windowed sinc, independent of the actual export.
double audibleCorrelation(const Response& z, int sr) {
    const int m = sr / 2000;
    const double cut = std::min(.48, 18000. / sr), pi = stage::tau * .5;
    std::vector<double> h;
    for (int k = -m; k <= m; k++) {
        const double c = k ? std::sin(2 * pi * cut * k) / (pi * k) : 2 * cut;
        h.push_back(c * (.5 + .5 * std::cos(pi * k / m)));
    }
    double xx = 0, yy = 0, xy = 0;
    for (size_t i = 0; i + 2 * h.size() <= z.data.size(); i += 2) {
        double l = 0, r = 0;
        for (size_t j = 0; j < h.size(); j++) {
            l += h[j] * z.data[i + j * 2];
            r += h[j] * z.data[i + j * 2 + 1];
        }
        xx += l * l;
        yy += r * r;
        xy += l * r;
    }
    const double mono = .5 + xy / (xx + yy);
    assert(mono > .71 && mono <= 1.);
    return xy / std::sqrt(xx * yy);
}
void assertResponse(stage::Pair& pair, int body, int sr, bool hall) {
    auto z = impulse(pair, body, sr, hall);
    double ms = z.first * 1000. / sr, late = z.late / z.energy;
    assert(ms > (hall ? 5.0 : 3.6) && ms < (hall ? 6.2 : 4.7));
    assert(z.energy > .025 && z.energy < 1.);
    assert(late > .004 && late < .4 && z.tail / z.energy < 1.e-5);
    double corr = z.cross / std::sqrt(z.left * z.right);
    const double audible = audibleCorrelation(z, sr);
    assert(std::abs(corr) < .999 && audible > .44 && audible < .992);
    std::printf(
        "PASS  %6d Hz  body %d  %-7s  first %4.2f ms, C80 %5.2f dB, corr wide %6.3f, band %5.3f, last 100 ms %5.1f dB\n",
        sr, body, hall ? "hall" : "chamber", ms, 10 * std::log10(1. / late - 1.), corr, audible,
        10 * std::log10(z.tail / z.energy));
}
void moves(stage::Pair& pair, int sr) {
    pair.prepare(sr, 0, true);
    int gate = std::max(1, sr / 113);
    double energy = 0;
    for (int j = 0; j < sr; j++) {
        if (j % gate == 0) {
            int k = j / gate;
            pair.midi(0x93, kMinNote + k % (kMaxNote - kMinNote + 1), 114);
            pair.midi(0xb3, 2, (37 * k) & 127);
            pair.midi(0xb3, 26, (k / 7) % 4);
            pair.midi(0xb3, kPipeCC, k % (kMaxShift + 1));
            pair.midi(0x93, 27, 97);
        }
        float l = 0, r = 0;
        pair.process(.22 * std::sin(2 * 3.141592653589793 * 643. * j / sr), l, r);
        assert(std::isfinite(l) && std::isfinite(r) && std::abs(l) < 1 && std::abs(r) < 1);
        energy += double(l) * l + double(r) * r;
    }
    assert(energy / sr > .008);
}
// Reset must return both the instrument and the microphone model to the patch.
void checkControllerReset() {
    for (int reset : {120, 121}) {
        stage::Pair a, b;
        a.prepare(48000, 3, true, 4);
        b.prepare(48000, 3, true, 4);
        a.midi(0xb0, kPipeCC, 12);
        a.midi(0xb0, 26, 1);
        a.midi(0xb0, 2, 3);
        a.midi(0xb0, reset, 0);
        a.midi(0x90, 74, 92);
        b.midi(0x90, 74, 92);
        for (int i = 0; i < 4800; ++i) {
            const double input = .2 * std::sin(.12 * i);
            float al, ar, bl, br;
            a.process(input, al, ar);
            b.process(input, bl, br);
            if (al != bl || ar != br) {
                std::fprintf(stderr, "CC%d left the listening pair on a stale controller at frame %d\n",
                             reset, i);
                std::exit(1);
            }
        }
    }
}

int main(int argc, char** argv) {
    checkControllerReset();
    stage::Pair pair;
    if ((argc == 3 || argc == 5) && std::string(argv[1]) == "--ir") {
        const std::string room = argv[2];
        if (room != "hall" && room != "chamber")
            return 2;
        bool hall = room == "hall";
        const int body = argc == 5 ? std::atoi(argv[4]) : (hall ? 3 : 1);
        const int rate = argc == 5 ? std::atoi(argv[3]) : 48000;
        if (rate < 22050 || rate > 192000 || body < 0 || body >= kBodyCount)
            return 2;
        auto z = impulse(pair, body, rate, hall, 3);
        return std::fwrite(z.data.data(), sizeof(float), z.data.size(), stdout) == z.data.size() ? 0 : 3;
    }
    if (argc != 1)
        return 1;
    int k = 0;
    for (int sr : {22050, 32000, 44100, 48000, 88200, 96000, 192000}) {
        for (bool hall : {false, true})
            assertResponse(pair, k % 4, sr, hall);
        moves(pair, sr);
        ++k;
    }
    const auto initial = impulse(pair, 1, 48000, false);
    moves(pair, 96000);
    const auto restored = impulse(pair, 1, 48000, false);
    assert(initial.data == restored.data);
    std::puts("PASS  7 rates, rapid motion and body changes, both halls, bit-exact reinitialisation.");
}
