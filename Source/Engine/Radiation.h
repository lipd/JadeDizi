#pragma once
#include "Voicing.h"
#include "Recital.h"
#include "Projection.h"
#include "Jet.h"
#include "Rebound.h"
#include "Port.h"
#include <algorithm>
#include <cmath>
namespace jade::radiation {
inline double clamp01(double x) {
    return std::clamp(x, 0., 1.);
}
inline double fade(double x) {
    x = clamp01(x);
    return x * x * (3 - 2 * x);
}
inline double lerp(double x, double y, double t) {
    return x + (y - x) * t;
}
inline double dbAmp(double db) {
    return std::exp2(.1660964047443681 * db);
}

// A moving band of the radiated pressure. Four cascaded complex resonators
// project the non-linear jet/film solution onto a small frequency interval.
// No harmonic can appear here without the physical source driving the bank.
struct Band {
    double p[4]{}, u[4]{};
    double c = 0, s = 0, amount = 0, inc = 0, energy = 0;
    double shift = 0, axis = 0, dr = 0, dq = 0, rotation = 0;
    // The jet and the film do not radiate in phase. Express the moving
    // projection in the quadrature basis of each driven resonance.
    void stepGain(double a, double step, double angle, double smooth, double transit = 0.,
                  double motionGain = 1.) {
        rotation += smooth * (angle - rotation);
        inc = (a - amount) * step;
        double g = (1. + a) * motionGain;
        dr = (g * std::cos(rotation + transit) - 1. - shift) * step;
        dq = (g * std::sin(rotation + transit) - axis) * step;
    }
    double storedP() const { return (1. + shift) * p[3] - axis * u[3]; }
    double storedU() const { return (1. + shift) * u[3] + axis * p[3]; }
    double tick(double x, double mix) {
        double r = 2 * x, t = 0;
        for (int k = 0; k < 4; ++k) {
            double a = c * p[k] - s * u[k] + mix * r;
            double b = c * u[k] + s * p[k] + mix * t;
            r = p[k] = a;
            t = u[k] = b;
        }
        amount += inc;
        shift += dr;
        axis += dq;
        return r * shift - t * axis;
    }
};
// Velocity admittance of a damped mode, normalized at resonance.
// This measures the change relative to the nominal membrane setting.
// Without membrane, moving its tension cannot colour the naked flute.
inline double admittance(double hz, double center, double q) {
    double deviation = q * (hz / center - center / hz);
    return 1. / (1. + deviation * deviation);
}
inline double responseDB(double hz, double tension, double bright, double dark) {
    auto radiation = [&](double t) {
        double a = 2960 + 1820 * t + 230 * bright - 310 * dark;
        double b = 4220 + 1950 * t + bright * (1550 + 1020 * t) - 620 * dark;
        double c = 5900 + 1810 * t - 55 * bright - 760 * dark;
        return 1. + (5.3 - 1.2 * bright) * admittance(hz, a, 4.8) +
               (10.1 + 3.1 * bright) * admittance(hz, b, 5.6) + 2.4 * admittance(hz, c, 4.4);
    };
    return 9.2 * std::log10(radiation(tension) / radiation(.5));
}
struct Radiator {
    Pose pose;
    Recital recital;
    Port port;
    Rebound rebound;
    Jet impulseJet;
    Band bank[partials], fund;
    int n = 0;
    double input = 0, amplitude = 0, power = 0, voicing = 1, voiceStep = 0, prominence = .47, agitation = 0,
           airWave = 0, roll = 0, swing = 0;
    double ventGain = 1, grainGain = 1, windGain = 1;
    double seal = 0.;
    // The inner and outer edges of a closing hole do not radiate as
    // one point. Mix a residual direct path with the pressure behind
    // the pad. For H(s)=(1+r*s*tau)/(1+s*tau), this is |H(f)|^2.
    static double shield(double omega, double direct) {
        return (1. + omega * omega * direct * direct) / (1. + omega * omega);
    }
    // Correlated controls at distinct time scales. Jet offset primarily
    // excites even modes. Aperture and membrane loading affect both families.
    double even = 0, odd = 0, focus = 0, flutter = 0, crease = 0, friction = 0, loading = 0;
    double sharedLoad = 0, jetBias = 0;
    double lipTurn = 0, stream = 0, displacement = 0, pad = 0, halfVent = 0, support = 0;
    double throat = 0, returnFlow = 0, cavity = 0, boundary = 0;
    // Short time constants for an upstream constriction. Local edge
    // deflection precedes the pulsation of the bore, which lags behind
    // the jet. Remove the static offset of a particular tongue position.
    void tongue(double opening, double dt) {
        // Once the entire impulse has decayed, prevent slow subnormal
        // state updates on long, unbroken slurs.
        if (opening == 0. &&
            std::abs(boundary) + std::abs(throat) + std::abs(returnFlow) + std::abs(cavity) < 1.e-15) {
            boundary = throat = returnFlow = cavity = 0.;
            return;
        }
        boundary += (dt / .000724) * (opening - boundary);
        throat += (dt / .00189) * (boundary - throat);
        returnFlow += (dt / .00538) * (throat - returnFlow);
        cavity += (dt / .0178) * (returnFlow - cavity);
    }
    double tick(double x) {
        double y = x + fund.tick(x, input);
        for (int i = 0; i < n; ++i)
            y += bank[i].tick(x, input);
        voicing += voiceStep;
        return y * voicing;
    }
    void set(double f, double sr, double dt, double base, double p, double u, double breath, double bright,
             double dark, double membrane, double tension, double flicker, double aperture, double change,
             double pressure) {
        const double step = 1 / (sr * dt);
        const double pos = 12 * std::log2(f / base);
        // Smooth the film excitation over several pressure cycles.
        const double second = fade((pos - 9.) / 7.);
        const double highRegister = fade((pos - 14.) / 6.);
        // The membrane works against a different acoustic load in the
        // upper register. Very soft notes in that register can lose nearly
        // all of the upper ridge even when the film is quite loose.
        const double baseLoad = .569 - .079 * bright - .131 * second - .052 * highRegister;
        const double supply =
            (.594 - .21 * bright - .10 * second) * (1. - .876 * airWave - .56 * pad - .41 * roll);
        double excitation = baseLoad + 1.53 * (membrane - .69) + supply * (breath - .573) +
                            .113 * (loading - .64) + .038 * crease - .079 * dark + .131 * agitation;
        // A hovering pad shields the vent. The free upper harmonics
        // couple especially strongly to an open hole during a trill.
        excitation -= halfVent * (.165 + .123 * bright) + bright * (.18 * pad + .25 * roll);
        excitation +=
            (1. - bright) * (.111 * roll + .066 * pad + .063 * airWave) + support * (.079 - .043 * bright);
        prominence += dt / .017 * (clamp01(excitation) - prominence);
        const Voicing envelope(prominence, bright, .5 * (second + highRegister));
        double r = std::exp(-6.283185307179586 * .284 * f / sr);
        double a = 6.283185307179586 * f / sr;
        input = 1 - r;
        const double c0 = std::cos(a), s0 = std::sin(a);
        double cs = c0, sn = s0;
        const double measured = p * p + u * u;
        power += (dt / .009) * (measured - power);
        amplitude += (dt / .018) * (breath - amplitude);
        double steady = fade((amplitude - .055) / .26);
        // Changes in jet resistance redistribute pressure between the
        // fundamental and the membrane modes. The wide short bore is
        // particularly sensitive to this cross-loading.
        const double loadCoeff = (.176 + .49 * bright) * fade((membrane - .12) / .53);
        double unload = std::clamp(-loadCoeff * (.977 * even + 1.054 * odd + .32 * crease) -
                                       1.26 * bright * lipTurn + .62 * bright * stream + .39 * displacement,
                                   -4.1, 4.1) *
                        (1. - (.311 + .073 * bright) * roll);
        fund.c = c0 * r;
        fund.s = s0 * r;
        const bool returning = pose.bounce > 0. && roll > 1.e-6;
        if (returning)
            rebound.release(dt, pose.bounce * steady, pos, boundary, throat, returnFlow, cavity);
        else if (rebound.active)
            rebound = {};
        fund.stepGain(lerp(fund.amount, dbAmp(unload * steady) - 1., dt / .014), step, 0, 0,
                      returning ? rebound.phase : 0., returning ? rebound.pressure(0) : 1.);
        double level = 0, driveSum = 0, weightSum = 0;
        // The corner parameter describes the effective vent loss. Its
        // scale follows bore size, anchored at the C qudi. Normalise
        // to the vent transmission of the current fundamental.
        const double ventPole = 1. / (3310. * std::clamp(base / 392., .78, 1.44));
        const double ventDirect = 1. - std::min(.90, 1.163 * seal);
        const double normal = seal > 0. ? shield(f * ventPole, ventDirect) : 1.;
        int count = std::clamp(int(14600 / f) - 1, 1, partials);
        for (int i = n; i < count; i++)
            bank[i] = {};
        n = count;
        const double response = std::clamp(.234 * (membrane - .687), -.18, .089);
        const double coupling = (.958 - .228 * dark) * (.811 + .189 * fade(membrane / .53)) *
                                (.48 + .52 * fade((pos + 7) / 7)) * (1 - .43 * fade((pos - 23) / 9));
        const double force = std::clamp((amplitude - .61), -.30, .30);
        // The branch under the membrane is loaded by the tone holes.
        // Opening the last few vents of the first register weakens the
        // high odd modes on a bangdi. Crossing into the second register
        // transfers pressure to the second partial. A tighter or lightly
        // excited membrane has a much smaller effect. These broad windows
        // interpolate in continuous sounding pitch, including slides.
        const double lower = 1. - fade((pos - 7.6) / 4.38);
        const double foot = 1. - fade((pos - 4.9) / 4.3);
        const double nearBreak = fade((pos - 6.95) / 2.3) * (1. - fade((pos - 10.31) / 1.94));
        const double upperLip = fade((pos - 9.86) / 2.18) * (1. - fade((pos - 14.43) / 3.21));
        const double film = fade((membrane - .623) / .204);
        const double developed = film * fade((amplitude - .055) / .313) * (1. - .38 * dark);
        const double damped = fade((membrane - .23) / .26) * (1. - .82 * film);
        const double barrel = 1. - bright;
        // Pressure moves the effective termination of a partly closed
        // vent. The first two octave families need different admittances.
        const double openLoad = fade((pos - 4.2) / 5.) * (1. - fade((pos - 14.8) / 4.6));
        const double edgeLoad = fade((membrane - .509) / .345) * (1. - .78 * dark);
        const bool movingTongue = boundary != 0. || throat != 0. || returnFlow != 0. || cavity != 0.;
        const double jetFront = throat - returnFlow;
        const double impulse = boundary - throat - .31 * jetFront;
        const double standing = returnFlow - cavity;
        const double front = .722 * jetFront + 1.18 * impulse - .109 * standing;
        const double behind = .73 * standing - 1.063 * impulse + .335 * jetFront;
        recital.prepare(f, bright);
        const auto inclination = pose.split(steady * (.93 + .07 * bright));
        const auto field = pose.at(f, pos, .41 * pad + .49 * agitation + .36 * halfVent);
        const double padLoad = halfVent * (1. - .50 * roll) * fade((membrane - .185) / .415);
        for (int i = 0; i < n; ++i) {
            double co = cs * c0 - sn * s0;
            sn = sn * c0 + cs * s0;
            cs = co;
            auto& m = bank[i];
            m.c = cs * r;
            m.s = sn * r;
            const double hz = (i + 2) * f;
            const double upper = fade((hz - 1700) / 2850.);
            const double mid = fade((hz - 830) / 2000.);
            const double ring = 1. / (1. + std::pow((hz - 5940) / 1820, 2));
            const double window = 1 - fade((hz - 12300) / 2250);
            double wave = std::sin(i * 2.14 + .0145 * pos * i);
            double uneven = wave * (1.15 * flicker + 5.45 * aperture) + (.34 + mid * .56) * pressure;
            double lobe = std::cos(1.44 * (i + 2) + pos * .118);
            double parity = i % 2 == 0 ? even : odd;
            double action =
                std::clamp((2.43 + 1.16 * mid) * parity + (1.65 + 1.05 * mid) * focus * wave +
                               (1.34 + .64 * mid) * flutter * lobe + (1.21 * crease + 1.10 * focus) * ring,
                           -8.5, 8.5);
            double onset = (loading - .79) * (2.9 + 3.45 * upper + 2.33 * wave);
            double ragged = mid * (response * 24 - 6.0 * dark + 2.80 * change);
            // The radiated pressure varies with jet pressure,
            // membrane tension and local standing-wave motion.
            double load = action * (.913 - .088 * bright) * std::max(.573, 1. - .402 * roll - .110 * pad) +
                          mid * uneven + aperture * (i == 0 ? 12. : 3.);
            // The even terms are especially sensitive to an asymmetric
            // mouth opening. A moving pressure node can strengthen one
            // region of the film and unload the neighbouring one.
            load += (i == 0   ? 1.98 * barrel
                     : i == 2 ? -2.2
                     : i == 4 ? 1.48
                              : 0.) *
                    (.91 * lipTurn - .63 * focus + .49 * friction);
            load += upper * (1.36 + .48 * barrel) * (.85 * friction * wave - .61 * stream * lobe);
            const double coupled = fade((hz - 1890) / 1860.) * (1. - fade((hz - 9300) / 3620.));
            double db = envelope.modeDB(i + 2, hz) +
                        force * ((3.1 + 4.3 * upper) * (1. - .58 * second) + .38) * (1. - .851 * airWave) +
                        ragged + load + onset + .61 * agitation * mid +
                        fade(membrane / .6) * responseDB(hz, tension, bright, dark) +
                        (.65 + 1.45 * upper) * change;
            // Under periodic excitation a slow film load cannot follow
            // each crest of the pressure envelope. The moving membrane
            // radiates more evenly than the jet itself.
            db -= airWave * swing * (1.75 + 4.0 * mid + 3.85 * upper) * (1. - .72 * fade((pos - 7.) / 8.));
            db += roll * ((i == 0 ? 4.15 : i <= 2 ? 2.65 : 1.6) - swing * 6.36 * mid - change * 3.7 * mid);
            db -= halfVent * (1.1 + mid * 2.2 + upper * 2.5);
            db -= pad * swing * 4.26 * mid;
            db -= bright * (.34 + mid * .63 + second * .88) + highRegister * mid * .97;
            // Narrowing the embouchure to select the upper register
            // moves the jet off centre. The even source strengthens,
            // especially on a short tube with a freely responding film.
            double offset = bright * fade((pos - 10.) / 6.5) * fade((membrane - .42) / .42);
            db += offset * (i == 0 ? 6.21 : i == 1 ? 2.65 : i == 3 ? 1.56 : .47);
            const bool oddMode = i % 2 != 0;
            // Mechanical losses increase with mode number, most of all
            // in the long air column below the register break.
            db -= damped * (lower * fade((i - 1.) / 6.) * (2.48 + 1.15 * bright) +
                            bright * (.29 + .68 * upper) + .56 * second * upper);
            const double driveQ = foot * (oddMode ? (i == 1 ? 6.04 : 6.61) : mid * 3.18) +
                                  lower * (oddMode && i == 1 ? 1.77 : 0.) +
                                  upperLip * (i < 2 ? 2.08 : .93 * mid) +
                                  barrel * ring * (1.24 * lower + .47);
            const double driveG = lower * (oddMode  ? (i == 1 ? 2.87 : .83)
                                           : i == 0 ? .8
                                                    : 3.47) -
                                  nearBreak * (oddMode ? (i == 1  ? 4.34
                                                          : i > 3 ? 4.71
                                                                  : 0.)
                                                       : .87) +
                                  upperLip * (i == 0   ? 6.28
                                              : i == 1 ? 2.39
                                              : i == 3 ? -.73
                                                       : 1.73) +
                                  second * (i == 0   ? 1.18
                                            : i == 3 ? -.79
                                                     : 1.05 * mid);
            db += developed * lerp(driveQ, driveG, bright);
            db -= coupled * sharedLoad * (.56 + .19 * bright);
            // Covering a hole with a pad damps high modes but can
            // strengthen the low even modes, particularly near a break.
            db += padLoad * ((i == 0   ? 1.17 + 1.65 * foot + .57 * upperLip
                              : i == 2 ? 1.76 + 1.33 * bright
                                       : 0.) +
                             openLoad * (.74 + edgeLoad * (oddMode ? 1.88 : 3.13)) * (1. - .72 * bright) +
                             bright * foot * (i <= 3 ? 1.83 : -.75) + bright * (i == 1 ? 1.94 : 0.) -
                             bright * (1. - edgeLoad) * fade((i - 2.) / 3.7) * 2.43);
            // A rapidly vented hole and a rolling tongue both excite
            // the upper membrane band. On a long, nearly closed bore the
            // extra loss at low pressure dominates that contribution.
            db += pad * ((1. - bright) * (-1.42 * foot + 1.83 * second + 1.46 * upperLip) +
                         bright * (.64 * lower + 1.04 * openLoad * upper) * (1. - .81 * edgeLoad));
            db += roll * ((i == 0 ? -2.46 : 0.) * (1. - .55 * second) +
                          (.89 + .76 * edgeLoad) * upper * openLoad * (1. - .26 * bright) +
                          barrel * (1.38 * second * upper - .78 * foot));
            // The edge radiates a dipole. Its even component is small
            // for a centred jet. It grows and then saturates as the jet
            // is directed to one side. The film retains its own pressure
            // response even when the lip radiation is nearly symmetric.
            const double asymmetry = jetBias * (jetBias < 0. ? 1. : .58);
            db += asymmetry * (oddMode ? (i == 1 ? 1.67 : 2.88) : i == 0 ? 13.67 : 10.65 - 1.76 * upper);
            double bare = 1. - fade(membrane / .462);
            db -= bare * (1.25 + upper * (3.38 + 4.08 * bright));
            db -= (1. - fade((membrane - .24) / .413)) * mid * bright * 1.85;
            double phaseProjection = 0.;
            if (field.active) {
                auto rad = field.mode(i + 2, hz);
                db += rad.db;
                phaseProjection = rad.phase;
            }
            if (recital.control[0] > 0.)
                db += recital.dB(i + 2, hz);
            if (db > -2.8)
                db = -2.8 + 4.15 * std::tanh((db + 2.8) / 4.15);
            double norm = dbAmp(std::max(-68., db));
            // Weight by radiated amplitude. A group of coupled modes
            // redistributes energy faster than the mean film tension can
            // follow. Only the fast fluctuation feeds back, never the note
            // level, target spectrum, wheel position or expression curve.
            weightSum += norm * coupled;
            driveSum += norm * coupled * load;
            double e = m.p[3] * m.p[3] + m.u[3] * m.u[3];
            m.energy += (dt / .009) * (e - m.energy);
            // A floor limits amplification at a physical anti-resonance.
            double floor = 1.e-9 + power * .0000032;
            double relative = (norm * norm * power + floor) / (m.energy + floor);
            double weight = coupling * (.54 + .46 * steady) * window;
            double g = std::clamp(std::pow(relative, .5 * weight), .054, 10.4);
            g = lerp(1., g, fade((amplitude - .008) / .081));
            double aGain = dt / (g < 1 + m.amount ? .0048 : .0145);
            // A common change of effective path length varies phase
            // in proportion to frequency. The dipole at the jet and the
            // vibrating folds contribute different phase lag at each
            // radiation point. Give weak, cancelling modes greater motion.
            double small = fade((-db - 8.) / 23.);
            double jet = .72 * lipTurn + .46 * displacement + .36 * stream;
            double pathLoad =
                .272 * parity + .42 * focus * wave + .495 * displacement * lobe + .308 * crease * lobe;
            double path = (.078 + .130 * bright) * hz * .001 * (1. + .39 * small);
            double near = (.494 + .55 * small + .035 * bright - .204 * small * bright) * (.834 + .171 * mid);
            double theta = (path * jet + near * (pathLoad + .734 * stream - .12 * lipTurn + .22 * change)) *
                           (.31 + .69 * steady) * window;
            theta = 3.05 * std::tanh(theta / 3.05) * (1. - (.179 + .242 * bright) * roll);
            // Rapid pressure waves move the relative phase of the
            // partials long before they modify the average membrane
            // load. Use two independent components, the local velocity
            // and the pressure reflected back into the mouth.
            if (field.active)
                theta += phaseProjection * window;
            double incidence = inclination.ratio(i);
            double ventLag = 0.;
            if (port.active)
                port.apply(hz, window, incidence, ventLag);
            if (seal > 0.) {
                const double omega = hz * ventPole;
                incidence *= std::sqrt(shield(omega, ventDirect) / normal);
                ventLag += std::atan2((ventDirect - 1.) * omega, 1. + ventDirect * omega * omega);
            }
            level += norm * norm * window * incidence * incidence;
            const double target = lerp(m.amount, g - 1., aGain);
            if (!movingTongue) {
                m.stepGain(target, step, theta, dt / .0210, ventLag, impulseJet.gain(i, window) * incidence);
                continue;
            }
            const double ridge = .925 + .109 * wave + .124 * lobe + .142 * small;
            const double span = (.471 + .402 * std::min(3.95, .001 * hz)) * ridge *
                                (.832 + .147 * openLoad + .121 * upperLip + .131 * second) *
                                (.48 + .872 * fade((-db - 6.) / 13.5)) * (1. + .088 * barrel);
            // Project the fast and delayed portions onto the local mode.
            // The sign changes across a standing pressure node. Close to
            // a node, displacement of the lip changes the relative lag.
            const double angle = -.594 + .432 * barrel + .971 * std::sin(.00267 * hz) + 1.08 * wave +
                                 .73 * stream + .725 * parity + .539 * crease;
            const double radial = std::cos(angle), lateral = std::sin(angle);
            const double phaseMotion = span * (lateral * front + radial * behind);
            const double transmit = window * steady;
            const double shift = 1.48 * std::tanh(phaseMotion / 1.48) * transmit;
            const double shape = (i == 0 ? 1.48 : i == 1 ? 1.24 : i == 2 ? .80 : i == 3 ? .89 : 1.0);
            const double lift =
                (jetFront * (4.21 * wave + 2.65 * lobe - .85 - 4.61 * lateral) +
                 standing * (3.77 * lobe - 4.18 * wave - 1.46 + 3.78 * friction + 4.63 * radial) +
                 impulse * (10.23 * lobe + 9.67 * wave + 3.14 * parity - 6.21 * lateral)) *
                transmit;
            const double crest =
                mid * (.92 * jetFront + standing * 1.58 + .132 * impulse) * (1. + .71 * foot - .30 * second);
            const double gainMotion = 1. + .661 * std::tanh(.172 * (lift * shape - 1.871 * crest * transmit));
            double angleLag = returning ? .297 * std::min(3, i + 2) * rebound.phase * window : 0.;
            double recovery = returning ? rebound.pressure(i + 1) : 1.;
            if (returning && hz > 4300.) {
                const double impedance = 1.51 + 2.73 * std::max(0., pose.contact);
                double drop =
                    impedance * pose.bounce * steady * (throat - cavity) * fade((hz - 4300.) / 1800.);
                recovery *= dbAmp(-4.5 * std::tanh(drop / 4.5));
            }
            m.stepGain(target, step, theta, dt / .0210, shift + angleLag + ventLag,
                       gainMotion * impulseJet.gain(i, window) * incidence * recovery);
        }
        sharedLoad += dt / .0061 * (std::clamp(driveSum / (.016 + weightSum), -6.1, 6.1) - sharedLoad);
        // Natural changes of radiated power across registers, with a
        // gentle compensation for unusually bright membrane peaks.
        // Register-dependent radiated pressure. Temper just the top of
        // the playing range so that hard high notes retain headroom.
        const double registerDB =
            .602 * std::clamp(pos + .45, 0., 18.) + .365 * std::clamp(pos - 17.55, 0., 6.5);
        const double drive = dbAmp(-7.27 + registerDB - .55 * bright - .23 * dark);
        double target = drive / std::sqrt(1 + .35 * level);
        voiceStep = (target - voicing) * (dt / .012) * step;
        ventGain = dbAmp(envelope.ventDB);
        grainGain = dbAmp(envelope.grainDB);
        windGain = dbAmp(envelope.windDB);
    }
};
} // namespace jade::radiation
