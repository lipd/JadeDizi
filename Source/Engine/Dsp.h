#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace jade::dsp {

constexpr double pi = 3.14159265358979323846;
constexpr double tau = 2 * pi;
inline double sq(double x) {
    return x * x;
}
inline double sat(double x) {
    return std::clamp(x, 0., 1.);
}
inline double smooth(double x) {
    x = sat(x);
    return x * x * (3. - 2. * x);
}
inline double mix(double a, double b, double frac) {
    return a + (b - a) * frac;
}
inline double freq(double m) {
    return 440 * std::exp2((m - 69) / 12);
}
inline double nextPhase(double& phase, double inc) {
    phase += inc;
    if (phase >= 1)
        phase -= 1;
    return phase;
}
struct Random {
    uint32_t s = 0x589f1b3a;
    double next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (int32_t)s * (1. / 2147483648.);
    }
};
struct Pole {
    double z = 0, a = 0;
    void low(double hz, double sr) { a = 1. - std::exp(-tau * hz / sr); }
    double operator()(double x) { return z += a * (x - z); }
};
struct Lowpass {
    double b = 1, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void init(double fc, double q) {
        double k = std::tan(pi * fc), d = 1 + k / q + k * k;
        b = k * k / d;
        a1 = 2 * (k * k - 1) / d;
        a2 = (1 - k / q + k * k) / d;
    }
    double run(double x) {
        double y = x * b + z1;
        z1 = x * (2 * b) - a1 * y + z2;
        z2 = x * b - a2 * y;
        return y;
    }
};

// A rotating complex pole pair. Integrating in these coordinates keeps
// stored energy continuous when fingers change the resonant frequencies.
struct Mode {
    double p = 0, u = 0, c = 0, s = 0, in = 0, rad = 0, atHole = 0;
    void configure(double freq, double sr, double width) {
        double a = tau * freq / sr, radius = std::exp(-pi * width / sr);
        s = std::sin(a) * radius;
        c = std::cos(a) * radius;
        in = 2 * (1 - radius);
    }
    void tick(double x) {
        double y = c * p - s * u + in * x;
        u = s * p + c * u;
        p = y;
    }
};

} // namespace jade::dsp
