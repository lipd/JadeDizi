#pragma once
#include "Articulation.h"
#include "Dsp.h"
#include "Intake.h"

namespace jade::dsp {

// Air drawn through the player's lips between phrases. The mouth opens
// during inhalation, lowering the formants. A new note cancels the envelope.
struct Inbreath {
    Mode lips, teeth, oral, throat;
    Pole low;
    Random jet{0x5ad7c193u}, poses{0xb275af49u};
    double fullness = 0, colour = 0, intake = .27, tilt = 0, pace = 0, rest = 0.0, close = 0, shift = 1;
    double amount = 0, spent = 0, level = 0, lag = .1, duration = .4, opening = 0, age = 0;
    double gain = 0, dt = 0, sr = 0;
    bool planned = false, timed = false;
    // The explicit breath is independent of the time spent blowing.
    // Formant offset and the leak around the teeth are latched at intake.
    double mouth = 0., leak = 0.;
    air::Intake<Mode> tract;
    void prepare(double rate) {
        *this = Inbreath();
        sr = rate;
        dt = 1 / rate;
        low.low(12900, sr);
        teeth.configure(7280, sr, 2860);
    }
    void release(double h, double a, double b, double air) {
        timed = false;
        // Integrate expiratory effort over the entire phrase. A catch
        // breath through a narrow opening sounds different from a slower
        // intake after a long slur. Pose is held throughout each intake.
        fullness = smooth((spent - .46) / 2.73);
        double energy = h * poses.next(), speed = h * poses.next();
        colour = std::clamp(h * (1.17 * poses.next() + .37 * a), -1., 1.);
        tilt = std::clamp(h * (1.31 * poses.next() - .40 * b), -1., 1.);
        pace = std::clamp(.17 * fullness + .92 * speed + .31 * h * b, -1., 1.);
        rest = 0;
        planned = spent > .42;
        amount = air * smooth((spent - .383) / .91) * (.72 + .53 * fullness) *
                 std::exp(.93 * energy + .52 * h * b - .10 * pace);
        lag = std::clamp(.099 + .034 * fullness + .082 * pace + .052 * h * a, .075, .253);
        duration = std::clamp(.286 + .229 * fullness + .172 * pace + .073 * tilt, .197, .69);
        intake = std::clamp(.358 + .083 * tilt + .097 * pace, .163, .508);
        close = .542 + .16 * tilt;
        age = 0;
    }
    // A short breath can also be taken after a single accent, or late in
    // a silent bar. CC80 changes the timing without starting the bore.
    void draw(double h, double force, double air, double length, double place, double teethAir) {
        release(h, 0., 0., air);
        planned = true;
        lag = .004;
        duration = std::clamp(.319 + .363 * force + .078 * pace, .274, .743);
        intake = std::clamp(.381 + .078 * tilt + .068 * pace, .239, .524);
        amount = air * (.074 + 1.69 * force * force);
        if (length > 0. || place != 0. || teethAir != 0.) {
            timed = true;
            if (length > 0.)
                duration = std::max(.055, length);
            // The intake can start quickly even in a long rest. Hold
            // the opening briefly before resealing for the next note.
            intake = std::clamp((.060 + .029 * pace + .021 * tilt - .016 * place) / duration, .099, .366);
            mouth = place;
            leak = teethAir;
        }
    }
    void set(bool blowing, double volume, double step, double control, double variation) {
        if (blowing) {
            spent = std::min(5., spent + step * volume);
            planned = false;
        } else
            age += step;
        double x = (age - lag) / duration;
        if (!blowing && age > lag) {
            // Recover progressively. A very short rest does not leave the
            // next phrase with a completely full air supply.
            double recovered = smooth(x / .72);
            spent = std::max(0., spent - 5.2 * (recovered - rest));
            rest = recovered;
        }
        if (!planned || x < 0 || x >= 1. || control < .0001) {
            gain = 0;
            return;
        }
        opening = smooth((x + .065) / (.66 + .117 * tilt));
        if (!timed) {
            double move = std::clamp(1. + .036 * variation + .143 * colour - .057 * fullness, .70, 1.29);
            lips.configure((3080 - 1470 * opening) * move, sr, 506 + 306 * (1. - opening));
            oral.configure((4300 - 1640 * opening) * move, sr, 1350 - 779 * opening);
            throat.configure((1120 - 383 * opening) * move, sr, 217);
            teeth.configure((7690 - 494 * opening) * (1. + .086 * colour + .047 * tilt), sr,
                            2640 + 631 * tilt);
        } else {
            tract.configure(sr, mouth, leak, opening, tilt, variation, colour);
        }
        double rise = smooth(x / intake);
        double path = rise * (1. - smooth((x - .88 * intake) / (1. - .88 * intake)));
        if (timed) {
            const double drift = std::clamp(.312 + .104 * colour + .074 * pace, .19, .512);
            const double peak = std::max(.95 * intake, drift);
            path = rise * (1. - smooth((x - peak) / (1. - peak)));
        }
        double flutter = 1. - (.16 + .12 * tilt) * hand::bump((x - close + .13) / .26);
        double stress = std::clamp(1 + .188 * variation, .53, 1.68);
        gain = .126 * amount * control * std::sqrt(control) * path * stress * flutter;
        shift = 1. + .43 * colour + .31 * tilt;
    }
    double run() {
        if (level < 1e-8 && gain == 0) {
            level = 0;
            return 0;
        }
        level += dt / .0048 * (gain - level);
        double x = low(jet.next() * std::sqrt(sr / 48000.));
        if (timed)
            return level * tract.tick(x);
        lips.tick(x);
        oral.tick(x);
        teeth.tick(x);
        throat.tick(x);
        return level *
               ((.71 - .13 * colour) * lips.u + (.36 + .11 * tilt) * oral.p + (.36 * shift + .071) * teeth.u +
                (.143 + .327 * opening) * (1. - .35 * colour) * throat.p);
    }
};

} // namespace jade::dsp
