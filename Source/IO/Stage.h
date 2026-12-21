#pragma once
#include "Controls.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <utility>

// A stereo pair in front of a transverse flute. All delays are computed,
// including the first two orders of reflection. The virtual radiators are
// a projection of the one-channel near-field pressure, not extra voices.
namespace jade {
namespace stage {
constexpr double tau = 6.28318530717958647692528677, soundSpeed = 343.;
struct Point {
    double x = 0, y = 0, z = 0;
    Point operator-(Point a) const { return {x - a.x, y - a.y, z - a.z}; }
    Point operator+(Point a) const { return {x + a.x, y + a.y, z + a.z}; }
    Point operator*(double a) const { return {a * x, a * y, a * z}; }
    double dot(Point a) const { return x * a.x + y * a.y + z * a.z; }
    double norm() const { return std::sqrt(dot(*this)); }
    Point unit() const { return *this * (1. / std::max(.001, norm())); }
};
inline double smoothPole(double hz, double sr) {
    return 1. - std::exp(-tau * hz / sr);
}
struct Filter {
    double state = 0, alpha = 0;
    void set(double hz, double sr) {
        state = 0;
        alpha = smoothPole(hz, sr);
    }
    double operator()(double x) { return state += alpha * (x - state); }
};

// For direct sound the magnitude must also be stable when the motion
// carries a path across a sample boundary. A 12-point windowed sinc
// and linearly blended phases avoid moving treble notches.
struct PhaseTable {
    static constexpr int steps = 256, half = 6;
    double kernel[steps + 1][2 * half];
    PhaseTable() {
        auto sinc = [](double x) {
            return std::abs(x) < 1e-12 ? 1. : std::sin(.5 * tau * x) / (.5 * tau * x);
        };
        for (int i = 0; i <= steps; i++) {
            double sum = 0;
            for (int k = 0; k < 2 * half; k++) {
                double d = double(i) / steps + (half - 1) - k;
                kernel[i][k] = sinc(d) * sinc(d / half);
                sum += kernel[i][k];
            }
            for (auto& x : kernel[i])
                x /= sum;
        }
    }
};
inline const PhaseTable& phases() {
    static const PhaseTable t;
    return t;
}

// Third-order Lagrange interpolation suffices for the filtered reflections.
struct History {
    std::vector<float> samples;
    unsigned mask = 0;
    void prepare(size_t required) {
        unsigned n = 1;
        while (n < required + 8)
            n *= 2;
        samples.assign(n, 0.f);
        mask = n - 1;
    }
    inline void set(unsigned n, double x) { samples[n & mask] = float(x); }
    inline double direct(unsigned n, double delay) const {
        const auto& table = phases();
        const unsigned shift = unsigned(delay);
        const double f = (delay - shift) * table.steps;
        const unsigned p = std::min(unsigned(f), unsigned(table.steps - 1));
        const unsigned at = n - shift + table.half - 1;
        const double b = f - p;
        double sum = 0;
        for (int k = 0; k < 2 * table.half; k++) {
            const double a = table.kernel[p][k];
            sum += samples[(at - unsigned(k)) & mask] * (a + b * (table.kernel[p + 1][k] - a));
        }
        return sum;
    }
    inline double read(unsigned n, double delay) const {
        const unsigned shift = unsigned(delay);
        const unsigned k = n - shift;
        const double f = delay - shift;
        const double a = samples[(k + 1) & mask], b = samples[k & mask], c = samples[(k - 1) & mask],
                     d = samples[(k - 2) & mask];
        return b +
               f * ((c - b) + (f - 1.) * ((a - 2. * b + c) * .5 + (f + 1.) * (d - 3. * c + 3. * b - a) / 6.));
    }
};

struct Line {
    std::vector<double> v;
    size_t at = 0;
    void prepare(double s, double sr) {
        int n = std::max(2, int(std::lround(s * sr)));
        v.assign(n, 0.);
        at = 0;
    }
    double head() const { return v[at]; }
    void store(double x) {
        v[at] = x;
        if (++at >= v.size())
            at = 0;
    }
    double spread(double x, double a) {
        double y = head() - x * a;
        store(x + y * a);
        return y;
    }
};
struct Branch {
    Line d;
    Filter warm, shelf;
    double hi = 0, mid = 0, lo = 0;
    void prepare(double ms, double sr, bool hall) {
        d.prepare(ms * .001, sr);
        warm.set(400., sr);
        shelf.set(4750., sr);
        auto decay = [&](double time) { return std::pow(.001, d.v.size() / (sr * time)); };
        lo = decay(hall ? 1.86 : 1.22);
        mid = decay(hall ? 1.59 : 1.05);
        hi = decay(hall ? .61 : .45);
    }
    double read() {
        const double x = d.head();
        return hi * x + (mid - hi) * shelf(x) + (lo - mid) * warm(x);
    }
};
// A lossy 16-line feedback delay network for reflections beyond the
// specular field. H/4 is orthonormal. All three decay gains are <1.
class Diffuse {
    Branch net[16];
    Line initial[4], spread[2][2];
    Filter top, body;

  public:
    void prepare(double sr, bool hall) {
        constexpr double ms[16] = {23.179, 25.903, 28.267, 31.483, 33.729, 36.977, 39.601, 42.227,
                                   44.717, 48.133, 51.367, 54.557, 57.827, 61.633, 64.081, 69.479};
        const double scale = hall ? 1.064 : .826;
        for (int i = 0; i < 16; i++)
            net[i].prepare(ms[i] * scale, sr, hall);
        initial[0].prepare(.01153 * scale, sr);
        initial[1].prepare(.00371 * scale, sr);
        initial[2].prepare(.00613 * scale, sr);
        initial[3].prepare(.01093 * scale, sr);
        spread[0][0].prepare(.00229 * scale, sr);
        spread[0][1].prepare(.00547 * scale, sr);
        spread[1][0].prepare(.00389 * scale, sr);
        spread[1][1].prepare(.00407 * scale, sr);
        top.set(hall ? 6840 : 8020, sr);
        body.set(112, sr);
    }
    void step(double x, double& l, double& r) {
        x = top(x - body(x));
        const double first = initial[0].head();
        initial[0].store(x);
        const double v = initial[3].spread(initial[2].spread(initial[1].spread(first, .59), -.61), .54);
        constexpr uint32_t left = 0xd361, right = 0x34e9, input = 0x52cb;
        double b[16], u[2] = {};
        for (int k = 0; k < 16; k++) {
            b[k] = net[k].read();
            u[0] += (left >> k) & 1 ? b[k] : -b[k];
            u[1] += (right >> k) & 1 ? b[k] : -b[k];
        }
        // Fast 16-point Walsh-Hadamard transform followed by a fixed
        // permutation, so neighbours of delay k change every pass.
        for (int h = 1; h < 16; h *= 2) {
            for (int k = 0; k < 16; k += 2 * h) {
                for (int j = k; j < k + h; j++) {
                    double a = b[j], d = b[j + h];
                    b[j] = a + d;
                    b[j + h] = a - d;
                }
            }
        }
        for (int i = 0; i < 16; i++) {
            const double feed = (input >> i) & 1 ? v : -v;
            net[i].d.store(.25 * (b[(5 * i + 3) & 15] + feed));
        }
        l = spread[0][1].spread(spread[0][0].spread(u[0] * .25, -.57), .43);
        r = spread[1][1].spread(spread[1][0].spread(u[1] * .25, .53), -.42);
    }
};
struct Ray {
    int x, y, z, source, channel, order;
    Filter wall;
    double reflect = 1., air = 0.;
    double g = 0, d = 0, dg = 0, dd = 0;
    Ray(int a, int b, int c, int i, int side)
        : x(a), y(b), z(c), source(i), channel(side), order(std::abs(a) + std::abs(b) + std::abs(c)) {}
    static double image(double x, int n, double wall) {
        // Reflection across 0, across D, then translations by +/-2D.
        return n == 0 ? x : n == -1 ? -x : n == 1 ? 2. * wall - x : n * wall + x;
    }
    Point mirror(Point p, Point size) const {
        return {image(p.x, x, size.x), image(p.y, y, size.y), image(p.z, z, size.z)};
    }
    void prepare(double sr, bool hall) {
        if (!order) {
            wall.set(12500, sr);
            air = hall ? .20 : .16;
            return;
        }
        auto factor = [](int i, double a, double b) {
            return !i ? 1. : std::abs(i) == 2 ? a * b : i < 0 ? a : b;
        };
        const double shim = hall ? 1. : .96;
        reflect = factor(x, .74, .71) * factor(y, .63, .48) * factor(z, .53, .63) * shim;
        if (order == 2)
            reflect *= .81;
        wall.set(order == 1 ? (z < 0 ? 2780 : y != 0 ? 4200 : 5650) : 3190, sr);
        air = (order == 2 ? .84 : z < 0 ? .88 : .65);
    }
    void update(double delay, double amplitude, int length, bool now) {
        if (now) {
            d = delay;
            g = amplitude;
            dd = dg = 0;
        } else {
            dd = (delay - d) / length;
            dg = (amplitude - g) / length;
        }
    }
    inline double render(const History& buffer, unsigned n) {
        const double a = order ? buffer.read(n, d) : buffer.direct(n, d);
        const double v = (a + air * (wall(a) - a)) * g;
        d += dd;
        g += dg;
        return v;
    }
};

class Pair {
    static constexpr int count = 5; // mouth, membrane, three vent groups
    double rate = 48000;
    Point size, origin, mic[2], axis[2];
    double reference = 0, bore = 1;
    PipeSetting flute{3, kNeutralShift}, initialFlute = flute;
    static constexpr double initialForce = .72;
    Filter core, lower, pressure, exposure, glow;
    History radiators[count + 1];
    std::vector<Ray> paths;
    Diffuse late;
    double aim = 1., force = initialForce, scale = 1.;
    int refresh = 1;
    std::uint32_t n = 0;
    std::uint64_t frame = 0;
    double wet = 1;
    static double radius(PipeSetting pipe) {
        // F bangdi as length reference. Equal interval transposition
        // scales all axial coordinates; not a measurement of other flutes.
        return std::exp2((72. - pipe.base()) / 12.);
    }
    void holes(int k) {
        int p = std::max(0, k - flute.base()) % 12;
        // Positions in mm, interpolated at half holes. The equivalent
        // low-register acoustic opening is reused in the second register.
        constexpr double mm[] = {287.6, 265.1, 242.5, 229.9, 217.3, 200.1,
                                 186.8, 173.5, 162.,  150.5, 141.3, 132.1};
        aim = std::clamp((mm[p] - 135.) / 75., 0., 2.);
    }
    void move(bool first) {
        // Smooth motion on a much slower scale than the vibrating air.
        // Never move a delay tap to follow the rapid pitch of a trill.
        const double t = (frame + (first ? 0 : refresh)) / rate;
        const double p = std::sin(1.508 * t + .35), q = std::sin(.849 * t + 2.17),
                     a = std::sin(2.033 * t + 1.85);
        const double drive = pressure.state - .65;
        const double yaw = .006 + .029 * q + .016 * a + .047 * drive;
        const double tilt = -.061 + .035 * p + .028 * std::sin(.47 * t) + .068 * drive;
        const Point rod = Point{1., yaw, tilt}.unit();
        const Point root =
            origin + Point{.049 * p + .034 * std::sin(.26 * t), .028 * q + .011 * p - .024 * drive,
                           .012 * a + .007 * q + .018 * drive};
        constexpr double u[] = {0., .0744, .135, .210, .285, .091};
        Point src[count + 1];
        for (int j = 0; j <= count; j++)
            src[j] = root + rod * (u[j] * bore);
        for (auto& v : paths) {
            const int j = v.channel;
            const Point delta = v.mirror(src[v.source], size) - mic[j];
            const double r = delta.norm();
            const double polar = .5 + .5 * delta.dot(axis[j]) / r;
            const double direct = std::max(.04, polar) / .814;
            const double los = std::abs(rod.dot(delta) / r);
            const double offAxis = 1. - (v.source == 0 ? .11 : v.source == 1 ? .33 : .23) * los * los;
            const double g = direct * offAxis * v.reflect * (reference / r);
            v.update(std::max(7., r * rate / soundSpeed), g, refresh, first);
        }
    }

  public:
    void prepare(double sr, int body, bool hall, int shift = kNeutralShift) {
        rate = sr;
        flute = initialFlute = {std::clamp(body, 0, kBodyCount - 1), std::clamp(shift, 0, kMaxShift)};
        bore = scale = radius(flute);
        refresh = std::max(1, int(std::lround(sr / 265.)));
        wet = hall ? 1.378 : 1.064;
        size = hall ? Point{13.65, 21.7, 8.75} : Point{8.65, 12.35, 4.79};
        origin = {size.x * .464 - .103 * scale, size.y * .246, 1.537};
        reference = hall ? 1.956 : 1.439;
        for (int j = 0; j < 2; j++) {
            const double sign = j ? 1. : -1.;
            mic[j] = {size.x * .464 + .079 * sign, origin.y + reference, 1.761};
            axis[j] = Point{sign * .766044, -.642788, -.052}.unit();
        }
        core.set(1395., sr);
        lower.set(4610., sr);
        pressure.set(1.25, sr);
        pressure.state = force = initialForce;
        exposure.set(22., sr);
        exposure.state = aim = 1.;
        glow.set(.96, sr);
        glow.state = bore;
        late.prepare(sr, hall);
        for (auto& buf : radiators)
            buf.prepare(size_t(.161 * sr));
        paths.clear();
        for (int x = -2; x <= 2; x++)
            for (int y = -2; y <= 2; y++)
                for (int z = -2; z <= 2; z++) {
                    int order = std::abs(x) + std::abs(y) + std::abs(z);
                    if (order > 2)
                        continue;
                    // The second-order paths receive the sum at the near centre,
                    // as the aperture is small relative to the path length.
                    for (int j = 0; j < 2; j++)
                        for (int u = order < 2 ? 0 : count; u < (order < 2 ? count : count + 1); u++) {
                            paths.emplace_back(x, y, z, u, j);
                            paths.back().prepare(sr, hall);
                        }
                }
        n = 0;
        frame = 0;
        move(true);
    }
    void midi(int status, int a, int b) {
        switch (status & 0xf0) {
        case 0x90:
            if (b > 0 && a >= kMinNote && a <= kMaxNote)
                holes(a);
            break;
        case 0xb0:
            // Match the engine's CC reset without erasing the room decay.
            if (a == 120 || a == 121) {
                flute = initialFlute;
                scale = radius(flute);
                force = initialForce;
            }
            if (a == 2)
                force = b / 127.;
            if (a == 26 && b >= 0 && b < kBodyCount) {
                flute.body = b;
                scale = radius(flute);
            }
            if (a == kPipeCC && validCC(a, b)) {
                flute.shift = b;
                scale = radius(flute);
            }
            break;
        }
    }
    void process(double input, float& l, float& r) {
        pressure(force);
        bore = glow(scale);
        if (frame % refresh == 0)
            move(false);
        const double low = core(input);
        const double interior = lower(input);
        const double mid = interior - low;
        const double high = input - interior;
        // Their sum is the original pressure. Vent transfer is a
        // partition of unity, so changing a fingering cannot double it.
        const double mouth = .408 * low + .297 * mid + .146 * high;
        const double dimo = .114 * low + .512 * mid + .805 * high;
        const double holes = input - mouth - dimo;
        double vent = exposure(aim);
        radiators[0].set(n, mouth);
        radiators[1].set(n, dimo);
        const double a = std::max(0., 1. - vent), b = std::max(0., vent - 1.);
        radiators[2].set(n, a * holes);
        radiators[3].set(n, (1. - a - b) * holes);
        radiators[4].set(n, b * holes);
        radiators[count].set(n, input);
        double y[2] = {};
        for (auto& v : paths)
            y[v.channel] += v.render(radiators[v.source], n);
        double tailL, tailR;
        late.step(input, tailL, tailR);
        // Leave the normal range entirely linear. Very hot third-party
        // controller curves can otherwise clip the sum of correlated paths.
        auto protect = [](double x) {
            x *= .878;
            return float(
                std::abs(x) <= .80 ? x : std::copysign(.18 * std::tanh((std::abs(x) - .80) / .18) + .80, x));
        };
        l = protect(y[0] + wet * tailL);
        r = protect(y[1] + wet * tailR);
        ++n;
        ++frame;
    }
};
} // namespace stage
} // namespace jade
