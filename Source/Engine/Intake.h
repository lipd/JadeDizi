#pragma once
#include <algorithm>
#include <cmath>

namespace jade::air {
// Air drawn past the lips excites two coupled cavities and a short
// constriction near the teeth. Use effective acoustic lengths in metres.
template <class Unit> struct Intake {
    Unit modes[5]{};
    double pressure[5]{}, velocity[5]{}, gain = 0.;

    void configure(double rate, double mouth, double leak, double opening, double tilt, double variation,
                   double colour) {
        constexpr double quarterWave = 343. / 4.;
        const double pose = std::clamp(mouth + .10 * colour + .05 * variation, -1., 1.);
        const double gap = std::clamp(opening, 0., 1.) - .5;
        const double back = quarterWave / (.085 - .009 * gap + .004 * pose);
        const double front = quarterWave / (.047 - .006 * pose - .002 * colour);
        const double teeth = quarterWave / (.011 + .001 * gap - .0005 * tilt);
        const double jet = std::exp2(1.5 * leak - .5 * gap);
        const double loss = 1. + .2 * tilt + .15 * gap;
        double power = 0.;
        // Excitation is broadband. Wider modes pass more power, so
        // normalise by the estimated total noise bandwidth.
        auto add = [&](int i, double hz, double q, double weight, double phase) {
            const double width = hz * loss / q;
            modes[i].configure(hz, rate, width);
            pressure[i] = weight * std::cos(phase);
            velocity[i] = weight * std::sin(phase);
            power += width * weight * weight;
        };
        add(0, back, 5., .40 - .18 * pose + .1 * gap, .8 + pose);
        add(1, front, 7., .48 - .17 * pose, .3 - .5 * pose);
        add(2, 3. * back, 5., .27 + .12 * pose, -.25);
        add(3, front + 2. * back, 5., .14 + .06 * pose, .65);
        add(4, teeth, 4., .15 * jet, 1.1);
        gain = std::sqrt(1250. / power);
    }

    double tick(double x) {
        double y = 0.;
        for (int i = 0; i < 5; ++i) {
            modes[i].tick(x);
            y += modes[i].p * pressure[i] + modes[i].u * velocity[i];
        }
        return gain * y;
    }
};
} // namespace jade::air
