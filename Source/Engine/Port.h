#pragma once
#include <algorithm>
#include <cmath>

namespace jade::radiation {
// Effective radiating load of an auxiliary fingering. Two damped pole
// pairs describe the transition from the bore to a partly open side port,
// then the change at the fingertip. This is a reduced-order approximation
// of the pressure at a listening position, not a hole-geometry solver.
struct Port {
    struct Pair {
        // B(s) = 1 + sqrt(2)s + s^2. B(us)/B(s/u) has DC gain
        // one and tends to u^4. Return squared magnitude and phase of
        // the same transfer function to avoid independent phase jumps.
        double u = 1., frequency = 1.;
        struct Response {
            double energy, phase;
        };
        Response at(double hz) const {
            double r = hz / frequency, a = r * u, b = r / u;
            double x = 1. - a * a, y = 1. - b * b;
            constexpr double k = 1.4142135623730950488;
            return {(1. + a * a * a * a) / (1. + b * b * b * b),
                    std::atan2(k * (a * y - b * x), x * y + 2. * a * b)};
        }
    };
    bool active = false;
    double amount = 0., shade = 0., excursion = 0., oblique = 0.;
    Pair lower, higher;
    double scale = 1., initial = 0.;
    void move(double stroke, double size, double f, double dt) {
        // The steady fingering is already in the stationary bore
        // response. Excite only the newly uncovered part of the vent.
        if (!active && (stroke == 0. || (amount == 0. && shade == 0.)))
            return;
        const double area = std::clamp(stroke, 0., 1.);
        auto settle = [dt, area](double& a, double b) {
            b *= area;
            const double tau = std::abs(b) > std::abs(a) ? .0022 : .0048;
            a += (dt / tau) * (b - a);
            if (b == 0. && std::abs(a) < 1.e-6)
                a = 0.;
        };
        settle(excursion, amount);
        settle(oblique, shade);
        active = excursion != 0. || oblique != 0.;
        if (!active)
            return;
        // Poles follow bore scale more slowly than the fundamental.
        const double ratio = std::sqrt(std::clamp(size / 392., .78, 1.44));
        const double change = 13.7 * excursion;
        const double tilt = 15.1 * oblique - .67 * change;
        lower = {std::exp2(.041524101186092 * change), 2940. * ratio};
        higher = {std::exp2(.041524101186092 * tilt), 5650. * ratio};
        auto a = lower.at(f), b = higher.at(f);
        scale = 1. / (a.energy * b.energy);
        initial = a.phase + b.phase;
    }
    void apply(double hz, double envelope, double& gain, double& phase) const {
        const auto a = lower.at(hz), b = higher.at(hz);
        // Use the fundamental as the pressure and phase reference.
        double ratio = std::sqrt(a.energy * b.energy * scale);
        if (ratio > 3.)
            ratio = 3. + 2.8 * std::tanh((ratio - 3.) / 2.8);
        gain *= 1. + envelope * (ratio - 1.);
        phase += envelope * (a.phase + b.phase - initial);
    }
};
} // namespace jade::radiation
