#pragma once
#include <algorithm>
#include <cmath>
#include <array>

namespace jade::radiation {
// Independently playable changes of the jet, mouth and outside field.
// Setting the pose offsets to zero restores the original transfer function.
struct Pose {
    double deflect = 0., travel = 0., incidence = 0., bounce = 0.;
    double contact = 0., ends = 0., angle = 0., cavity = 0., colour = 0., edge = 0.;
    void control(int cc, int b) {
        const double x = (b - 64) / (b < 64 ? 64. : 63.);
        switch (cc) {
        case 3:
            deflect = x;
            break;
        case 83:
            incidence = x;
            break;
        case 85:
            bounce = b / 127.;
            break;
        case 9:
            travel = x;
            break;
        case 14:
            contact = x;
            break;
        case 15:
            ends = b / 127.;
            break;
        case 16:
            angle = x;
            break;
        case 17:
            cavity = x;
            break;
        case 18:
            colour = x;
            break;
        case 19:
            edge = x;
            break;
        }
    }
    void approach(const Pose& p, double dt) {
        auto update = [dt](double& a, double b, double tau) {
            a += (b - a) * (dt / tau);
            if (b == 0. && std::abs(a) < 1.e-8)
                a = 0.;
        };
        update(deflect, p.deflect, .012);
        update(incidence, p.incidence, .022);
        update(bounce, p.bounce, .014);
        update(travel, p.travel, .0046);
        update(contact, p.contact, .012);
        update(ends, p.ends, .026);
        update(angle, p.angle, .041);
        update(cavity, p.cavity, .034);
        update(colour, p.colour, .026);
        update(edge, p.edge, .0091);
    }
    template <class Action> void flutter(Action& m) const {
        if (deflect != 0.)
            m.pitch *= 1. + deflect * (deflect > 0. ? 1.11 : .941);
        if (contact == 0.)
            return;
        // A narrower patch of contact admits a lateral stream around
        // the tongue. The pressure varies less, even when the transverse
        // motion of the jet and the pitch oscillation persist.
        double a = 1. + contact * (contact < 0. ? .868 : .585);
        m.flow = std::clamp(.898 + (m.flow - .898) * a, .13, 1.57);
        m.constriction *= a;
        m.strain *= .35 + .65 * a;
        m.pitch *= 1. - .122 * contact;
        m.air = 1. + (m.air - 1.) * (.56 + .44 * a);
        m.puff *= .56 + .44 * a;
    }
    // A brush can partly cover a vent even though the intended auxiliary
    // pitch has not changed. Match the pressure loss and the contact sound
    // to the fraction travelled. Widening affects excursion more weakly.
    template <class Action> void reach(Action& m) const {
        if (travel == 0.)
            return;
        const double fraction = 1. + travel * (travel < 0. ? .91 : .183);
        const double energy = std::sqrt(fraction);
        const double displaced = std::min(1., std::abs(m.pitch));
        m.pitch *= fraction;
        m.slap *= energy * fraction;
        m.strain *= energy;
        m.vent = std::max(0., m.vent * energy + .61 * displaced * (1. - fraction) * fraction);
        m.flow = 1. + (m.flow - 1.) * fraction;
    }
    // Jet inclination changes the effective splitting point at the labium.
    // For a tanh velocity profile, the quadratic and cubic Taylor terms
    // are proportional to y(1-y^2) and (1-y^2)(1-3y^2), y=tanh(b).
    // A small incoherent component of the membrane remains at symmetry.
    // These are relative factors on already excited pressure modes.
    struct Split {
        double second = 1., third = 1., tail = 1.;
        double ratio(int i) const { return i == 0 ? second : i == 1 ? third : i % 2 == 0 ? tail : 1.; }
    };
    Split split(double strength) const {
        if (incidence == 0.)
            return {};
        auto q = [](double y) { return y * (1. - y * y); };
        auto c = [](double y) { return (1. - y * y) * (1. - 3. * y * y); };
        constexpr double zero = .108;
        const double z = std::tanh(zero);
        const double y = std::tanh(zero + incidence * (incidence < 0. ? .083 : .437));
        const double n = .00167;
        double even = std::sqrt((n + q(y) * q(y)) / (n + q(z) * q(z))) - 1.;
        double odd = c(y) / c(z) - 1.;
        return {1. + strength * even, 1. + .287 * strength * odd, 1. + .074 * strength * even};
    }
    struct Response {
        double db = 0., phase = 0.;
    };
    struct Field {
        double path, r, center, mu, scale;
        double bridge, hole;
        bool active;
        // Coherent straight and delayed pressures from the embouchure
        // and effective termination. For an ideal open pipe the volume
        // flows at the ends radiate with opposite signs on even modes.
        // The membrane and the other open holes leave an incoherent
        // residual, particularly at the shortest wavelengths.
        Response mode(int h, double hz) const {
            const double attenuation = 1. / (1. + (hz / 9120.) * (hz / 9120.));
            double ratio = 1., phase = 0.;
            if (r > 0.) {
                const double a = r * (h % 2 ? 1. : -1.) * attenuation;
                double x = 1. + a * std::cos(h * path);
                double y = -a * std::sin(h * path);
                ratio *= std::sqrt(x * x + y * y) / scale;
                phase += std::atan2(y, x);
            }
            // A shunt near the jet shapes the incident pressure. The
            // associated phase change follows from the same admittance
            // as the magnitude. At centre the pressure ratio is mu.
            if (mu != 1.) {
                double dx = bridge * (hz / center - center / hz);
                ratio *= std::sqrt((mu * mu + dx * dx) / (1. + dx * dx));
                phase += std::atan2(dx * (1. - mu), mu + dx * dx);
            }
            return {std::clamp(20. * std::log10(ratio), -19., 10.), phase * hole};
        }
    };
    Field at(double f, double pos, double scatter) const {
        if (ends == 0. && colour == 0.)
            return {};
        constexpr double pi = 3.14159265358979323846;
        const double path = pi * .902 * angle;
        const double aperture = .991 - .33 * std::clamp(scatter, 0., 1.);
        const double r = .86 * ends * aperture;
        const double a = r / (1. + (f / 9120.) * (f / 9120.));
        const double scale = std::max(.75, std::sqrt(1. + 2. * a * std::cos(path) + a * a));
        const double center = 3130. * std::exp2(cavity * 1.14);
        const double mu = std::exp2(colour * (colour > 0 ? 1.69 : 2.58));
        const double q = 2.61 + .33 * std::clamp((pos - 8.) / 13., 0., 1.);
        return {path, r, center, mu, scale, q, aperture, true};
    }
};
} // namespace jade::radiation
