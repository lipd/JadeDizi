#pragma once
#include "Controls.h"
#include <algorithm>
#include <cmath>

// All time arguments are in seconds. These functions drive the pipe. They
// generate no audio, use no allocation and read no recorded gesture tracks.
namespace jade::hand {
constexpr double tau = 6.28318530717958647692;
inline double unit(double x) {
    return std::clamp(x, 0., 1.);
}
inline double shape(double x) {
    x = unit(x);
    return x * x * (3 - 2 * x);
}
inline double bell(double x) {
    return 4 * x * (1 - x);
}
inline double bump(double x) {
    return bell(shape(x));
}
inline double window(double x, double left, double right, double up, double down) {
    return shape((x - left) / up) - shape((x - right) / down);
}
inline double advance(double& phase, double delta) {
    phase += delta;
    if (phase >= 1)
        phase -= 1;
    return phase;
}
// Open area and effective acoustic length are not proportional. The first
// part of lifting a pad has the greatest effect on the vent impedance.
inline double hole(double x, double k) {
    double s = shape(x);
    return s * (1 + k) / (1 + k * s);
}
inline bool tongued(int a) {
    return a == Detached || a == DoubleTongue || a == TripleTongue || a == Chop;
}
inline bool rolling(int a) {
    return a == Flutter || a == RearFlutter;
}
inline int zone(double x) {
    return x < 1. / 3 ? 0 : x < 2. / 3 ? 1 : 2;
}
// Six-hole fingering, closed tube = scale degree five. The top hole
// normally leads to the raised fourth. Cross fingerings remain playable.
inline int stepAbove(int rel) {
    int i = (rel % 12 + 12) % 12;
    return i == 4 || i == 11 ? 1 : 2;
}
inline int stepBelow(int rel) {
    int i = (rel % 12 + 12) % 12;
    return i == 5 ? 1 : 2;
}
inline double repHz(double r) {
    return 5.70 + 8.0 * r;
}
inline double trillHz(double r) {
    return 3.9 + 6.2 * r;
}
inline double waveHz(int art, double r) {
    return (art == FingerWave ? 4.32 : 3.6) + 4.05 * r;
}
inline double dropSeconds(double r) {
    return .088 - .055 * r - .0106 * bell(r) * bell(r);
}
inline double flutterHz(double r, bool throat = false) {
    return throat ? 22. + 14. * r : 26. + 20. * r;
}
inline double normalMove(double distance, double glide) {
    return (.0065 + .423 * glide * glide * glide) * (.82 + .18 * unit(distance / 4));
}
// During a real slur the orifice starts leaking before the new
// resonance locks. An ascending lift is slower than pad closure.
// The embouchure follows a change of register over a few more cycles.
struct Crossing {
    double width = 0, breakAt = 0, end = 0, leak = 0, slope = 0, lag = 0;
    double onset = 0, wait = 0, crest = 0, slip = 0;
    bool falling = false;
    void set(double interval, double duration, double style, double finger, double air, double bright = 0.,
             double coordination = 0., double approach = 0.) {
        double span = std::abs(interval);
        double dist = unit((span - 1.) / 3.7);
        falling = interval < 0;
        double cover = unit((span - .22) / 1.03);
        double regular = 1. - shape((duration - .035) / .026);
        double q = regular * cover;
        double variation = std::clamp(1. + .56 * style + .19 * finger, .54, 1.68);
        width =
            (duration + .0043 * regular) * variation * (1. - (falling ? .33 + .17 * dist : .006) * regular);
        // The rim may open before the pad clears the hole. Lifting
        // a finger releases pressure, closing it briefly traps air.
        // Do not suspend the sound while waiting for the new resonance.
        const double roll = q * shape((style + .55 * approach + .32 * air) / .679);
        const double fast = q * shape((-.87 * style + .74 * approach - .45 * air) / .68);
        const double shift = std::clamp((falling ? .018 : .015) * coordination +
                                            (falling ? .012 - .005 * dist + .004 * bright
                                                     : -.003 + .008 * bright + .005 * dist) *
                                                std::abs(approach),
                                        -.011, .017) *
                             q;
        wait = std::max(0., shift);
        width = width * (1. - .475 * fast) +
                roll * (falling ? .004 + .004 * dist : .020 - .007 * dist) * (1. - .413 * bright);
        width *= 1. - q * (falling ? .243 + .142 * bright : .045) *
                          unit(3.4 * std::abs(air) + 2.1 * std::abs(style));
        width = lerpd(duration, width, regular);
        slip = unit(2. * std::abs(coordination) + 1.7 * std::abs(approach)) * q;
        breakAt = wait + width * (falling ? .567 : .384);
        crest = breakAt - shift;
        onset = std::max(0., crest - .0060 - .0015 * dist - .0034 * roll);
        end = crest + .0013 + .0015 * air;
        leak = q * std::clamp(.268 + .071 * dist + (falling ? .29 * dist - .055 : .0) + .355 * finger -
                                  .162 * style + .181 * air - .054 * slip +
                                  (falling ? .272 * dist * bright - .106 * (1. - dist)
                                           : .074 - .134 * dist + (.10 - .164 * dist) * bright) *
                                      slip,
                              .025, .813);
        lag = (.009 + .012 * dist) * (1 + .37 * finger);
        slope = q * std::copysign(.052 + .076 * dist + (falling ? .056 + .047 * dist : 0.) + .102 * finger +
                                      .052 * style,
                                  -interval);
        slope += q * (.183 * air + .128 * approach + .083 * coordination +
                      (falling ? .027 : .096 + .034 * dist) * slip);
    }
    static double lerpd(double a, double b, double t) { return a + (b - a) * t; }
    double loss(double t) const {
        return leak * unit(window(t, onset, end, std::max(.0013, crest - onset - .0012), .0046 + .157 * lag));
    }
    double settle(double t) const {
        double x = t - breakAt;
        return slope * shape(x / .0050) * (1 - shape((x - .0015) / (.017 + 1.09 * lag)));
    }
};
inline double longMove(double distance, double glide) {
    return (.165 + .528 * glide) * (.8 + .2 * unit(distance / 4));
}
inline double slide(double progress, double span, double bias) {
    double x = unit(progress);
    double f = shape(x + (.058 + bias) * bell(x));
    // During a multi-hole slide the impedance changes most at the boundary
    // between neighbouring fingerings. Velocity stays positive throughout.
    double count = std::clamp(std::round(.60 * std::abs(span)), 1., 9.);
    return f - .42 * std::sin(tau * count * f) / (tau * count);
}
inline double connectedSlide(double x, double interval, double variant, double base) {
    double longBore = shape((74. - base) / 7.);
    if (interval <= 0.)
        return slide(x, interval, -.098 + .081 * longBore + .051 * variant);
    // A small initial slit changes radiation impedance more than the
    // last few millimetres of travel. The fingertip continues to lift
    // while the upper note settles. Crossings of several rims remain audible.
    double f = hole(x, 1.29 + .46 * longBore + .41 * variant);
    double count = std::clamp(std::round(.60 * interval), 1., 9.);
    double scallop = .208 - .108 * longBore + .216 * shape((interval - 2.) / 3.);
    return f - scallop * std::sin(tau * count * f) / (tau * count);
}
inline double portamentoTime(double distance, double glide, double base, double style = 0.) {
    // A semitone or tone is made with the rim of a partially covered
    // hole. Allow extra travel time even for a small pitch change.
    double rim = .096 * (1. - .66 * glide) * shape((4. - distance) / 2.);
    return (longMove(distance, glide) * (1. + .332 * shape((74. - base) / 7)) + rim) * (1. + .204 * style);
}
inline double slideTime(int art, double glide, double base) {
    double low = shape((74. - base) / 7);
    if (art == Scoop)
        return (.179 + .384 * glide) * (1. + .412 * low);
    if (art == Fall)
        return (.238 + .39 * glide) * (1. + .281 * low);
    if (art == ReturnSlide)
        return .120 + .237 * glide;
    return .164 + .30 * glide;
}
struct Input {
    double t, tail, dt, rate, depth, glide, tongue, waveHz, velocity;
    double pitch, base, incoming;
    double irregular, fast, slow, perNote, rateBias, hum;
    bool slur, gate;
    double fingerDwell = 0.;
};
struct Action {
    double pitch = 0, flow = 1, vent = 0, air = 1, strain = 0, slap = 0;
    double syllable = 0, stop = 1, puff = 0, constriction = 0;
    bool reattack = false;
};
struct Motion {
    double waitKey = 0., approach = 0., lower = 0., higher = 0.;
    double openFraction = 0., dwell = 1., charge = 0., backing = 0., returnFlow = 0.;
    double trill = 0, flutter = 0, repeat = 0, wave = 0;
    double upper = 0, shapeBias = 0, dropTime = .063, spread = 0.;
    int strokes = 0, pattern = 1, firstStep = 2, secondStep = 4, tapStep = 2;
    double pulseStyle = 0, syllableWidth = 0, timing = 0, trillInterval = 2;
    double lift = 0, closure = 0, reachBias = 0, fingerSpeed = 0;
    void start(int art, double pitch, double base, double rate, double depth, double variant, double weight,
               double glide, double span = 0., double support = 0., double wait = 0., double above = 0.,
               double onFirst = 0., double onSecond = 0.) {
        // Hold time on the auxiliary fingering. Latch the value before
        // the contact. A change during the return must never re-open a hole.
        // Milliseconds of the main fingering before lifting a pad, and
        // of the next higher hole before rolling down to the auxiliary.
        // Set once per stroke. Changing the CC during a sustained sound
        // prepares the following gesture without moving this one.
        lower = onFirst;
        higher = onSecond;
        waitKey = art == ShortTurn || art == Turn || art == Tap ? wait : 0.;
        approach = art == ShortTurn || art == Turn ? above : 0.;
        charge = support;
        backing = returnFlow = 0.;
        dwell = 1. + span * (span < 0. ? .616 : .724);
        trill = flutter = repeat = wave = 0;
        strokes = 0;
        pulseStyle = variant;
        syllableWidth = variant;
        timing = 0;
        lift = closure = reachBias = fingerSpeed = 0;
        shapeBias = variant;
        pattern = zone(depth);
        int holeIndex = int(std::lround(pitch - base));
        firstStep = pattern == 0 ? 1 : pattern == 1 ? stepAbove(holeIndex) : 2;
        secondStep = pattern == 0 ? 3 : pattern == 1 ? firstStep + stepAbove(holeIndex + firstStep) : 4;
        tapStep = pattern == 0 ? 1 : pattern == 1 ? stepBelow(holeIndex) : 3;
        trillInterval = art == HalfTrill   ? 1.
                        : art == WideTrill ? (depth < .34   ? 3.
                                              : depth < .73 ? 4.
                                                            : 5.)
                                           : 2.;
        if (art == Chop) {
            // Right-hand release in the lowest positions, then all fingers
            // open in the active register. Preserve the struck destination.
            double rel = pitch - base;
            double open = rel < 3.0 && pattern != 2 ? 5.29
                          : rel < 9.61              ? 11.048
                          : rel < 21.6              ? 23.111
                                                    : 35.16;
            int next = stepAbove(holeIndex);
            int third = next + stepAbove(holeIndex + next);
            upper = (pattern == 0 ? double(std::clamp(third, 3, 4)) : std::clamp(open - rel, 2.08, 12.38)) +
                    variant * .285;
            dropTime = dropSeconds(rate) * std::clamp(1. + .426 * variant + .143 * (.75 - weight) +
                                                          .035 * shape((base - 67.) / 7.),
                                                      .68, 1.40);
            // At rest, several pads close together. Moving the slide control
            // apart from its default separates the contacts during a chop.
            // Latch the spacing here to keep subsequent MIDI changes from
            // moving fingers that have already landed.
            spread = shape((glide - .279) / .518);
        }
    }
    // A player can support a short finger stroke with the air column.
    // Pressure builds in advance of the pad. Its release is rounded by
    // the small volume between the tongue and the embouchure.
    void pulse(Action& m, double dt, double area, double supply, double coupling) {
        if (charge <= 0.)
            return;
        const double p = charge * coupling;
        const double source = p * unit(supply);
        backing += (source - backing) * (dt / (source > backing ? .0016 : .0031));
        returnFlow += (backing - returnFlow) * (dt / .0076);
        const double transient = backing - returnFlow;
        m.vent *= 1. - .593 * p;
        m.flow += .421 * backing + .213 * transient + .215 * p * area;
        m.strain += .174 * transient + .071 * p * area;
        m.air *= 1. - .209 * backing;
        m.slap *= 1. + .18 * p;
    }
    Action tick(int a, const Input& k) {
        Action m;
        const double h = k.hum, depth = k.depth, t = k.t;
        const double scale = (.63 + .74 * k.rate) * (1 + .11 * h * k.rateBias);
        const double u = (t - waitKey) * scale;
        const double emph = .45 + 1.10 * depth;
        if (a == DoubleTongue || a == TripleTongue) {
            double old = repeat;
            // Three syllables fit either three equal subdivisions or
            // four subdivisions in 2+1+1 and 1+1+2 groupings. Commit a
            // change of pattern at the next group to avoid a split stroke.
            auto length = [&]() {
                return a == TripleTongue &&
                               ((pattern == 1 && strokes % 3 == 0) || (pattern == 2 && strokes % 3 == 2))
                           ? 2.
                           : 1.;
            };
            double cadence = a == DoubleTongue ? ((strokes & 1) ? .981 : 1.020)
                                               : (strokes % 3 == 0   ? 1.013
                                                  : strokes % 3 == 1 ? .987
                                                                     : 1.001);
            // In a pair of quick syllables the tongue often returns early.
            // Give that time back to the long syllable in the same group.
            // At Human = 0 the written subdivisions remain metrical.
            const bool paired = a == TripleTongue && pattern != 0;
            const double bang = shape((k.base - 67.) / 7.);
            const double pull = paired ? h * (.21 + .159 * bang) * (.88 + .12 * shape(k.rate * 2.)) : 0.;
            const double duration = length() + (length() > 1. ? pull : -.5 * pull);
            double x = advance(repeat, k.dt * repHz(k.rate) * cadence / duration *
                                           (1 + timing + .012 * h * k.irregular));
            if (x < old) {
                strokes = (strokes + 1) % 6;
                if (strokes % 3 == 0)
                    pattern = zone(depth);
                m.reattack = true;
                // Sample the changing pressure at the valve closure. Keep
                // each new syllable coherent until the next tongue stroke.
                pulseStyle = h * std::clamp(.86 * k.irregular + .31 * k.slow, -1.75, 1.75);
                syllableWidth = h * std::clamp(.95 * k.fast + .37 * k.irregular, -1.47, 1.47);
                timing = h * std::clamp(.042 * k.fast - .022 * k.irregular, -.112, .112);
            }
            bool back = a == DoubleTongue ? (strokes & 1) : (strokes % 3 == (pattern == 1 ? 2 : 1));
            bool third = a == TripleTongue && strokes % 3 == 2;
            bool held = length() > 1.;
            double weight = .68 + .67 * depth;
            double accent = 1. + weight * (back                                    ? -.121
                                           : held                                  ? .095
                                           : third                                 ? -.074
                                           : a == TripleTongue && strokes % 3 == 0 ? .071
                                                                                   : .012);
            accent *= 1. + .160 * pulseStyle;
            // Tip attack (tu) and dorsal attack (ku) move the opening at
            // different speeds. Pressure trails off through a narrow slit.
            double rise = (back ? .311 : .241) + .041 * syllableWidth + .05 * (.53 - k.tongue);
            double fall =
                (back ? .397 : .433) + .088 * syllableWidth + .126 * (.5 - depth) - (third ? .036 : 0.);
            double tail = .886 + .057 * syllableWidth - .124 * (depth - .5);
            // A longer rhythmic value usually leaves more *silence*.
            // The tongue still shuts off the jet quite soon after release.
            // Fractions of a cycle shorten as the group picks up speed.
            const double clipped = (.43 + .57 * bang) * (.39 + .61 * shape(k.rate / .58));
            double fraction = held                ? .62 - .355 * clipped
                              : paired            ? (back ? .93 - .183 * clipped : .875 - .307 * clipped)
                              : a == TripleTongue ? .972 - .267 * clipped
                                                  : 1. - .234 * clipped;
            if (held) {
                rise *= .53;
                fall += .061;
                tail = std::min(tail + .026, .962);
            }
            rise *= fraction;
            fall *= fraction;
            tail *= fraction;
            fall = std::max(fall, rise + .018);
            tail = std::max(tail, fall + .029);
            double opening = hole(x / rise, .12);
            double closing = hole((x - fall) / (tail - fall), 1.27);
            double valve = opening * (1. - closing);
            double spike = bump((x - .007) / (rise + .083));
            double rest = std::clamp(.088 + .139 * (.5 - depth) + .055 * syllableWidth, .029, .195);
            rest *= 1. - .65 * clipped;
            double roll = 1. - .126 * shape((x - rise * .84) / .35);
            m.flow = (rest + (1.075 - rest) * valve) * accent * roll;
            m.strain = (back ? -.105 : .125) * spike + .031 * valve + .049 * pulseStyle;
            m.syllable = back ? -.81 : .74;
            m.pitch =
                (back ? .059 : .101) * spike + .066 * pulseStyle + .044 * closing - .047 * (1. - opening);
            m.air = 1. + (back ? .43 : .22) * spike + .55 * closing;
            m.puff = (back ? .46 : .32) * spike;
        } else if (rolling(a)) {
            bool rear = a == RearFlutter;
            double freq =
                flutterHz(k.rate, rear) * (1 + h * (.017 * k.irregular + .033 * k.slow + .059 * k.rateBias +
                                                    (rear ? .035 : .015) * k.fast));
            double x = advance(flutter, k.dt * freq);
            double q = (rear ? .34 : .171) + .046 * h * std::clamp(k.fast + .64 * k.irregular, -1.35, 1.35);
            double low = 1. - shape((k.pitch - k.base - .5) / 16);
            // Contact is short, reopening is slower. A pressure pulse
            // changes pitch before the radiated energy reaches its peak.
            auto cycle = [q](double z) {
                if (z < 0)
                    z += 1;
                else if (z >= 1)
                    z -= 1;
                return z < q ? 1 - shape(z / q) : hole((z - q) / (1 - q), .34);
            };
            double flap = cycle(x);
            double lead =
                std::clamp(.035 + h * (.069 * k.irregular + .023 * k.fast + .083 * k.perNote), -.098, .252);
            double shifted = cycle(x + lead);
            double st = shape((t - .006) / .042);
            double effort =
                st * emph *
                std::clamp(1 + h * (.17 * k.irregular + .112 * k.slow + .15 * k.perNote), .56, 1.57);
            double strike = std::exp(-22 * std::abs(x - q * .85));
            double pulse = 1. + .802 * low * shape((depth - .596) / .37);
            double compact = 1. - shape((74. - k.base) / 6.);
            // Shorter closures at high speed build more pressure
            // upstream. The air column still integrates each opening.
            const double recovery = 1. + (rear ? .054 : .365) * shape((k.rate - .436) / .548);
            const double opening = (rear ? .345 : .249 + .051 * compact + .044 * low) *
                                   (1. + .215 * compact * shape((k.pitch - k.base - 5.) / 4.) *
                                             (1. - shape((k.pitch - k.base - 13.) / 3.)));
            m.flow = .898 + (flap - .54) * opening * effort * pulse * recovery;
            m.pitch = (.201 + .138 * low) * (shifted - .54) * effort * pulse * pulse +
                      .037 * effort * std::sin(tau * x + .24);
            m.strain = effort * ((shifted - .5) * .34 + strike * .246 - .042);
            m.puff = strike * effort * (rear ? .44 : .35);
            // The changing aperture upstream of the jet. Keep the
            // occlusion separate from breath and finger pressure.
            m.constriction = effort *
                             ((flap - .55) * (.901 + .16 * low) + .17 * (shifted - .54) - .21 * strike) *
                             (rear ? .863 : 1.);
            m.air = 1 + effort * (.071 + .456 * strike + (rear ? .195 : 0.));
        } else if (a == Trill || a == HalfTrill || a == WideTrill) {
            double old = trill;
            double rate =
                trillHz(k.rate) * (1 + timing + h * (.056 * k.irregular + .017 * k.fast + .055 * k.rateBias));
            double f = advance(trill, k.dt * rate * (.899 + .105 * shape(t / .34)));
            if (old == 0 || old > f) {
                openFraction = k.fingerDwell;
                // One action per cycle. Once the pad is on its way up,
                // do not move the launch instant again in mid-flight.
                auto stroke = [&](double x) { return h * std::clamp(x, -1.58, 1.58); };
                lift = stroke(.61 * k.irregular + .69 * k.slow + .34 * k.perNote);
                closure = stroke(.79 * k.fast - .46 * k.slow + .42 * k.irregular);
                reachBias = stroke(.46 * k.fast - .55 * k.irregular + .81 * k.perNote);
                fingerSpeed = stroke(.76 * k.slow - .34 * k.fast - .53 * k.irregular);
                timing = .067 * stroke(.73 * k.fast + .42 * k.irregular - .53 * k.slow);
            }
            double compact = shape((k.base - 67) / 7);
            double rise = .275 + .055 * compact + .066 * lift + .039 * shapeBias;
            double upTime = (.0138 + .0013 * compact) * (1. + .42 * fingerSpeed + .18 * shapeBias);
            double downTime = .0101 * (1. - .32 * lift + .17 * closure);
            double riseWidth = std::clamp(upTime * rate, .022, .241);
            double fallWidth = std::clamp(downTime * rate, .016, .181);
            double fall = std::min(.864 + .038 * closure - .023 * shapeBias, .998 - fallWidth);
            // Decide how long to leave the pad clear, once per stroke.
            // Never postpone closure beyond the following attack. The
            // two motion ramps must fit even at maximum finger speed.
            if (openFraction != 0.) {
                rise = std::clamp(rise - (openFraction < 0. ? .174 : .124) * openFraction, .052, .548);
                const double end =
                    std::min(.997 - fallWidth, fall + (openFraction < 0. ? .202 : .073) * openFraction);
                riseWidth = std::max(.021, std::min(riseWidth, end - rise - .025));
                fall = std::max(rise + riseWidth + .014, end);
            }
            double opening = hole((f - rise) / riseWidth, .50);
            double closing = 1 - hole((fall + fallWidth - f) / fallWidth, .38);
            double pos = opening - closing;
            // At the end of the cycle the finger must be fully down.
            pos = unit(pos);
            if (a == WideTrill && f < .12)
                trillInterval = depth < .34 ? 3. : depth < .73 ? 4. : 5.;
            double fingers = trillInterval <= 2. ? 1. : .41;
            double reach = .951 + .045 * shape(t / .23) + .017 * h * k.fast +
                           fingers * (.078 * reachBias + .031 * shapeBias + h * (-.130 + .038 * k.irregular));
            m.pitch = trillInterval * pos * reach;
            m.pitch += (.069 + .023 * compact + .107 * closure) * bump((f - rise - riseWidth * .79) / .17) -
                       (.076 + .145 * lift) * bump(f / .14);
            // A partial opening starts venting energy before the change
            // of pitch. A short bore loses more air on pad closure.
            double lead = rate * std::clamp(.0024 + .0019 * closure, .0003, .0047);
            double ventUp = hole((f + lead - rise) / riseWidth, .50);
            double ventDown = hole((fall + fallWidth - f - lead * .61) / fallWidth, .38);
            double loss = bell(ventUp) * (.719 - .097 * compact) + bell(ventDown) * (.624 + .151 * compact);
            m.vent = loss * (1. + .158 * reachBias + .115 * lift);
            m.slap = bump((f - fall) / fallWidth) * (.46 + .16 * closure);
            double shade = .084 + .026 * compact + .252 * h * k.perNote + .116 * h * k.slow +
                           .141 * shapeBias + .073 * fingerSpeed;
            m.flow = 1. + shade * pos -
                     (.138 + .084 * shape((k.pitch - k.base - 5) / 9) + .052 * closure) * bell(pos);
            m.strain = .086 * pos + .13 * m.vent;
        } else if (a == Tap) {
            // In a repeated slur the tap itself separates the notes.
            double start = k.slur && std::abs(k.incoming) < .3 ? .007 : .064;
            double x = u - start;
            double l = (.023 + .017 * depth) * dwell;
            double contact = hole(x / .008, .32) - hole((x - l) / .012, .6);
            m.pitch = -(tapStep + .044 * h * k.perNote) * contact + .088 * bump((x - l - .008) / .018);
            m.vent = bell(contact) * .78;
            m.flow = 1 - (.165 + .165 * depth) * contact + .088 * bump((x - l) / .045);
            m.slap = bump((x - .001) / .009) * 1.32;
            m.strain = .186 * m.slap;
            if (charge > 0.)
                pulse(m, k.dt, contact, window(x, -.007, l - .005, .008, .010), 1.);
        } else if (a == Grace || a == ShortTurn) {
            double length = (a == Grace ? .071 : k.slur ? .034 : .045) * (1 + .135 * shapeBias) * dwell;
            // The first upper shoulder can also be specified in absolute
            // time. This permits a slow held upper note followed by a
            // quick closure without slowing the speed of the pad itself.
            if (lower > 0.)
                length = scale * lower;
            const double position = approach > 0. ? (t - waitKey - approach) * scale : u;
            double up = 1 - hole((position - length) / (a == Grace ? .016 : .010), .38);
            if ((k.slur || waitKey > 0.) && a == ShortTurn)
                up *= hole(u / .008, .43);
            m.pitch = (a == Grace ? 2. : firstStep) * up;
            m.flow = (a == Grace ? 1. - .13 * up : 1. + .056 * up) + .046 * bump((position - length) / .040);
            m.vent = bell(up);
            m.slap = .58 * bump((position - length) / .012);
            if (charge > 0.)
                pulse(m, k.dt, up, window(u, -.003, length + approach * scale - .006, .006, .013),
                      a == Grace ? .582 : .504);
        } else if (a == Turn) {
            double x = (approach > 0. ? (t - waitKey - approach) * scale : u) / (1 + .11 * shapeBias);
            double reach = secondStep;
            // The upper auxiliary is shorter on a downward slur. A repeated
            // note can be separated by the lifted finger, without tonguing.
            double a1 = (k.slur ? .022 : .041) * dwell, a2 = a1 + (k.incoming < -.5 ? .024 : .034) * dwell,
                   a3 = a2 + .030 * dwell;
            if (lower > 0. || higher > 0.) {
                // In the long turn the second pad may close quickly or
                // linger. An explicit time on one hole is independent of
                // the pace at which the last finger returns to the tube.
                const double pace = scale / (1 + .11 * shapeBias);
                if (lower > 0.)
                    a1 = pace * lower;
                a2 = a1 + (higher > 0. ? pace * higher : (k.incoming < -.5 ? .024 : .034) * dwell);
                a3 = a2 + .030 * dwell;
            }
            double f1 = hole((x - a1) / .009, .32), f2 = hole((x - a2) / .010, .25),
                   f3 = hole((x - a3) / .011, .18);
            const double entrance = approach > 0. ? u / (1 + .11 * shapeBias) : x;
            double main = k.slur || waitKey > 0. ? hole(entrance / .009, .38) : 1.;
            m.pitch = firstStep * (main - f3) + (reach - firstStep) * (f1 - f2);
            m.vent = bell(f1) + bell(f2) + bell(f3) + bell(main);
            m.slap = .26 * bell(f2) + .58 * bell(f3);
            m.flow = .955 + .046 * f3 + .062 * (f1 - f2) + .071 * bump((x - a3) / .070);
            m.strain = .11 * (1 - f3);
            if (charge > 0.)
                pulse(
                    m, k.dt, main - f3,
                    window(entrance, -.003, a3 + approach * scale / (1 + .11 * shapeBias) - .004, .007, .013),
                    .423);
        } else if (a == Scoop || a == Fall || a == ReturnSlide || a == LinkSlide) {
            double range = 1. + (a == Scoop ? 2.26 : 3.) * depth;
            if (a == Scoop) {
                double p = slide((u - .023) / slideTime(a, k.glide, k.base), range, .043 * shapeBias);
                m.pitch = -range * (1 - p);
                m.vent = .54 * bell(p);
                m.flow = .882 + .118 * p - .175 * bell(p);
                m.strain = -.10 * (1 - p);
            } else if (a == Fall) {
                double qudi = shape((74. - k.base) / 7);
                double x = (u - .091) / slideTime(a, k.glide, k.base);
                double p = slide(x, range, -.108 + .037 * shapeBias);
                m.pitch = -(range + .5) * p;
                // A lower flute often relaxes the jet through the entire
                // slide. A compact bangdi can recover on the bottom pitch.
                double retreat = .201 + .214 * depth + .297 * qudi + .092 * shapeBias;
                m.flow = 1. - retreat * shape(x + .016) - (.18 - .102 * qudi) * bell(p);
                m.vent = .49 * bell(p);
                m.strain = -.14 * p;
            } else if (a == ReturnSlide) {
                double d = slideTime(a, k.glide, k.base);
                double x = u - .073;
                double p =
                    slide(x / d, range, -.058 * shapeBias) - slide((x - d - .016) / (.85 * d), range, .058);
                m.pitch = -range * p;
                m.flow = 1. - .285 * p;
                m.vent = .531 * bell(p);
                m.strain = -.13 * p;
            } else if (!k.slur) {
                double p = slide((u - .030) / slideTime(a, k.glide, k.base), range, -.034);
                m.pitch = range * (1 - p);
                m.vent = .49 * bell(p);
                m.flow = 1 - .158 * bell(p) - .121 * p;
            }
        } else if (a == Overblow) {
            m.pitch = 12;
            m.strain = .15;
        } else if (a == RunUp || a == RunDown) {
            constexpr double up[] = {-12, -10, -8, -7, -5, -3, -1, 0};
            constexpr double down[] = {12, 11, 9, 7, 5, 4, 2, 0};
            const double* steps = a == RunUp ? up : down;
            // A small acceleration toward the destination, with the
            // starting position held beyond the jet transient.
            double x = std::max(0., (u - .035) / .423);
            double pos = std::min(7., (x * .81 + x * x * .19) * 7);
            int i = std::min(6, int(pos));
            double p = hole((pos - i - .765) / .235, .41);
            m.pitch = steps[i] + (steps[i + 1] - steps[i]) * p;
            m.flow = .857 + .143 * pos / 7;
            m.vent = .85 * bell(p);
            m.slap = (a == RunUp ? .19 : .39) * bell(p);
        } else if (a == TailNote && !k.gate) {
            double p = hole(k.tail * scale / .014, .22);
            m.pitch = 2 * p;
            m.vent = bell(p);
            m.flow = .78 * (1 - shape((k.tail * scale - .043) / .022));
        } else if (a == Chop) {
            double delta = t - dropTime;
            const double width = .007 - .002 * k.velocity;
            double cover = shape(delta / width);
            double slap = 1.52 * bump((delta + .0005) / .006);
            double vent = .79 * bell(cover);
            if (spread > 0.) {
                // Successive holes reach the rim at different times.
                // A small last slit vents downwards until it is sealed.
                double band = spread * (.024 + .016 * unit(upper / 12.) + .006 * shapeBias);
                const double t0 = delta + std::min(.742 * dropTime, .713 * band);
                double rim1 = hole(t0 / (width + .156 * band), .3);
                double rim2 = hole((t0 - band * .301) / (width + .101 * band), .46);
                double rim3 = hole((t0 - band * .684) / (width + .171 * band), .52);
                double rim4 = hole((t0 - band) / width, .28);
                double reach = .271 + .061 * shapeBias;
                cover = .203 * rim1 + reach * rim2 + (.619 - reach) * rim3 + .178 * rim4;
                vent = .35 * bell(cover) + .42 * (bell(rim1) + bell(rim2) + bell(rim3) + bell(rim4));
                slap = .37 * bell(rim1) + .36 * bell(rim2) + .44 * bell(rim3) + .67 * bell(rim4);
            }
            double qudi = shape((74. - k.base) / 5.);
            double rel = k.pitch - k.base;
            double stay = .039 + .017 * depth - .020 * qudi + .043 * shapeBias + .021 * h * k.perNote;
            stay = std::clamp(stay, .009, .091);
            double retreat = shape((delta + .005 + .004 * qudi + .005 * shapeBias) / .018);
            double damp = shape((delta - stay) / (.079 - .018 * qudi));
            // Pressure is already retreating before the fingers land.
            m.pitch = (upper + .29 * std::exp(-t / .018) - .21 * shape(t / dropTime)) * (1 - cover) +
                      cover * (.285 - .33 * shape((delta - .004) / .064));
            m.vent = vent;
            m.slap = slap;
            m.strain = .215 * (1 - cover) + .087 * m.slap;
            // A compact tube can sustain its low register as the upper
            // pitch collapses. Crossing the octave needs faster unloading.
            double low = 1. - shape((rel - 2.) / 2.);
            double high = shape((rel - 8.) / 3.);
            double knee = high * (1. - shape((rel - 13.) / 3.));
            double withdraw =
                std::clamp(.239 + .154 * qudi + .154 * depth + .227 * shapeBias + (.076 - .246 * qudi) * low +
                               .202 * knee - .084 * (1. - qudi) * high - .071 * shape((upper - 4.2) / 6.) +
                               .144 * h * k.perNote,
                           .074, .704);
            m.flow = (1.16 + .155 * depth) * (1. - withdraw * retreat) *
                     (1 - .136 * shape((delta - .009) / .052)) *
                     (1. - .14 * spread * shape((delta + .013) / .032));
            m.stop = 1. - damp;
            m.air = 1.23 + .55 * retreat;
            m.syllable = 1;
        } else if (a == BreathWave || a == FingerWave) {
            double rate = k.waveHz * (1 + h * (.034 * k.irregular + .035 * k.rateBias));
            double x = advance(wave, k.dt * rate);
            double delay = shape((t - .039) / .160);
            double effort = delay * (.25 + 1.5 * depth) * (1 + h * (.11 * k.slow + .052 * k.irregular));
            if (a == BreathWave) {
                double air = std::sin(tau * x) + .133 * std::sin(2 * tau * x - .38);
                m.flow = 1. + .225 * effort * air;
                m.pitch = .117 * effort * std::sin(tau * x + .285 + .213 * h * k.perNote);
                m.strain = .017 * effort * air;
            } else {
                // The pad approaches the rim without sealing it completely.
                double pad = .50 - .5 * std::cos(tau * x);
                m.pitch = effort * (.104 - (.291 + .062 * shape((k.pitch - k.base - 6) / 10)) * pad * pad);
                double turn = std::cos(tau * x - .532 + h * (2.54 * k.perNote + .38 * k.slow));
                m.vent = .192 * effort * pad;
                m.flow = 1 + effort * (.087 * turn - .012 * (1 - 2 * pad));
                m.strain = -.098 * effort * pad;
            }
        }
        if (approach > 0.) {
            // One more open hole on the way down. The upper finger
            // lands on the pad before the lower one closes the vent.
            const double open = k.slur || waitKey > 0. ? hole(u / .009, .43) : 1.;
            const double shut = hole((t - waitKey - approach) / .010, .29);
            m.pitch += (secondStep - firstStep) * open * (1. - shut);
            m.vent += .73 * bell(shut);
            m.slap += .47 * bell(shut);
            m.flow -= .071 * bell(shut);
            m.strain += .10 * bell(shut);
        }
        return m;
    }
};
} // namespace jade::hand
