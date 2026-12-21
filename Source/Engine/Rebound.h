#pragma once
#include <algorithm>
#include <cmath>

namespace jade::radiation {
// A rolling tongue makes a pressure pulse. A slower reflection returns
// from the mouth cavity and changes how the first five modes radiate.
struct Rebound {
    bool active = false;
    double energy = 0., reflection = 0., phase = 0., gain[5]{1., 1., 1., 1., 1.};

    void release(double dt, double dose, double pos, double boundary, double throat, double jet,
                 double cavity) {
        active = true;
        const double flow = boundary - cavity;
        energy += dt / (.04 + dt) * (flow * flow - energy);
        const double scale = 1. / (.16 + std::sqrt(energy));
        const double pulse = std::tanh((boundary - throat + .5 * (throat - jet)) * scale);
        const double load = std::tanh((jet - cavity) * scale);
        const double upper = std::clamp(pos / 24., 0., 1.);
        const double delay = .003 - .001 * upper;
        reflection += dt / (delay + dt) * (pulse - reflection);
        const double reflected = 2. * reflection - pulse;
        phase = dose * .22 * (pulse - .5 * load);
        // The second and third modes see the largest changes near the
        // aperture. Alternate signs represent opposite pressure lobes.
        for (int i = 0; i < 5; ++i) {
            const double offset = i - 1.5 + .5 * upper;
            const double mobility = 1. / (1. + offset * offset);
            const double pressure = (i % 2 ? reflected : -reflected) + .7 * load;
            gain[i] = std::exp2(dose * mobility * std::tanh(pressure));
        }
    }

    double pressure(int i) const { return i >= 0 && i < 5 ? gain[i] : 1.; }
};
} // namespace jade::radiation
