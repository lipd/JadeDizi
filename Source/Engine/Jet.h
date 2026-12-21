#pragma once
#include <algorithm>
#include <cmath>
namespace jade::radiation {
// Pressure reservoir upstream of a tight consonant. A rapid change of
// tongue position feeds the jet well before the back pressure catches up.
struct Jet {
    double flush{}, charge{}, narrow{}, fast{}, slow{}, pocket{}, wave{}, near{}, beyond{}, air{}, hold{};
    void set(double x, double gate, double aperture, double flow, double dt) {
        if (x == 0. && narrow == 0. && fast == 0.)
            return;
        narrow += (x * gate - narrow) * (dt / .0041);
        const double in = narrow * std::clamp(aperture * 1.34, 0., 1.1);
        fast += (in - fast) * (dt / .0036);
        slow += (fast - slow) * (dt / .016);
        pocket += (slow - pocket) * (dt / .035);
        if (x * gate == 0. && std::abs(narrow) + std::abs(pocket) < 1.e-6) {
            *this = {};
            return;
        }
        charge += ((narrow * flow) - charge) * (dt / .0024);
        wave = fast - slow;
        near = std::max(0., wave) * 2.;
        beyond = std::max(0., -wave) * 2.;
        hold = std::max(0., slow - .79 * pocket);
        air = narrow * std::clamp(1. - 2.01 * slow, .0, 1.);
        flush = std::max(0., charge - .965 * fast);
    }
    double wind() const { return narrow ? std::exp2(-2.12 * air + .85 * hold + .22 * beyond) : 1.; }
    double lead() const { return narrow ? std::exp2(-2.66 * air + .51 * hold) : 1.; }
    double gain(int band, double window) const {
        if (narrow == 0.)
            return 1.;
        // The opening pulse and the pressure reflected by the rim have
        // opposite signs on adjacent modes. The jet spreads over the
        // high modes, so their response to a change in direction falls.
        const double order = band + 2.;
        const double spread = 1. / (1. + order * order / 36.);
        const double pole = (order - 4.) / 2.;
        const double rim = 1. / (1. + pole * pole);
        const double side = band % 2 ? 1. : -1.;
        const double front = std::max(0., charge - fast);
        const double pulse = (6. + 3. * side) * front + 6. * side * beyond;
        const double damping = rim * (10. * hold + (5. - side) * near);
        const double db = spread * (pulse - damping);
        return std::exp2(std::clamp(db, -14., 8.) * .166096404744 * window);
    }
};
} // namespace jade::radiation
