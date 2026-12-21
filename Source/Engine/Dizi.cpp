#include "Dizi.h"
#include "Inbreath.h"
#include "PerformanceState.h"
#include "Pipe.h"
#include "Studio.h"

namespace jade {
using namespace dsp;

struct Dizi::Model {
    float controls[kParamCount];
    double v[kParamCount];
    Controller cc;
    Notes notes;
    Random rng, jetNoise{0x728b8151u}, phrasing{0x4b2ef201u};
    Pipe pipe;
    hand::Motion motionState, rollingTongue;
    double backTongue = 0, rollMix = 0, rollTime = 0, rollSpeed = .51;
    hand::Crossing crossing;
    Inbreath inhalation;
    Studio room;
    double sr = 48000, dt = 0, age = 0, offAge = 0, runAge = 0;
    double breath = 0, loud = 0, vel = 0, pitch = 69, from = 69, to = 69, pTime = 0, pDuration = 0;
    double drift = 0, wand = 0, flicker = 0, lip = 0, rateBias = 0;
    double vibPhase = 0, edge = 0, click = 0, bend = 0;
    double lastPitch = 69, oldKey = 69, impact = 0, fingerNoise = 0, spark = 0, anticipate = 0;
    double noteBreath = 0, phraseCurve = 0, styleVariation = 0, currentBase = 69;
    double swivel = 0, aperture = 0, neck = 0, roll = 0, tract = 0, distance = 0, friction = 0, loading = 0;
    double noteShift = 0, tongueBurst = 0, baseFreq = 440, releasePressure = 0, instability = 0;
    double releaseTau = .017, endBend = 0, carry = 0, relax = 0;
    double outGain = 0, send = 0, colour = 0, dark = 0;
    int pipeBase() const { return baseNote(int(value(Body)), int(value(PipeShift))); }
    // Interpolate the radiation, embouchure and membrane profiles between
    // the original anchors. Bound their gains outside the calibrated region.
    static double brightness(double base) { return smooth((base - 69.) / 5.); }
    static double darkness(double base) { return smooth((67. - base) / 5.); }
    int group = 0, ticks = 0, keySwitch = -1, playing = Normal;
    bool gate = false, slur = false, awake = false, inside = false;

    Model() {
        for (int i = 0; i < kParamCount; i++)
            controls[i] = kParams[i].initial;
    }
    int art() const { return keySwitch >= 0 ? keySwitch : int(controls[Technique]); }
    void prepare(double rate) {
        sr = std::isfinite(rate) ? std::clamp(rate, 22050., 192000.) : 48000.;
        group = int(std::round(sr / 6000));
        dt = group / sr;
        room.init(sr);
        reset();
    }
    void reset() {
        cc = {};
        notes = {};
        rng = {};
        jetNoise = {0x728b8151u};
        phrasing = {0x4b2ef201u};
        pipe = {};
        pipe.init(sr);
        room.clear();
        age = offAge = runAge = breath = loud = vel = pTime = pDuration = 0;
        pitch = from = to = 69;
        drift = wand = flicker = lip = rateBias = 0;
        vibPhase = edge = click = bend = 0;
        rollingTongue = {};
        backTongue = rollMix = rollTime = 0;
        rollSpeed = .51;
        motionState = {};
        crossing = {};
        inhalation.prepare(sr);
        lastPitch = oldKey = 69;
        swivel = aperture = neck = roll = tract = distance = friction = loading = 0;
        impact = fingerNoise = spark = anticipate = noteBreath = phraseCurve = styleVariation = 0;
        noteShift = tongueBurst = outGain = send = releasePressure = instability = endBend = carry = relax =
            0;
        releaseTau = .017;
        gate = slur = awake = inside = false;
        ticks = 0;
        keySwitch = -1;
        playing = Normal;
        sync();
    }
    // Without CC115 keep the original response of factory sounds and
    // existing MIDI. In split mode the Air knob is the direct wind level.
    double synthesisValue(int i) const { return i == Air && cc.excitation >= 0. ? cc.excitation : value(i); }
    double windTarget() const { return cc.excitation >= 0. ? value(Air) : 1.; }
    void sync() {
        for (int i = 0; i < kParamCount; i++)
            v[i] = synthesisValue(i);
        pipe.windMix = windTarget();
        currentBase = pipeBase();
        colour = brightness(currentBase);
        dark = darkness(currentBase);
        baseFreq = freq(currentBase);
        pipe.vents.jetBias = cc.jetBias;
        pipe.vents.pose = cc.pose;
        outGain = v[Level] * v[Level] * .615;
        send = v[Room];
    }
    void select(int note, int velocity, int momentary = -1) {
        if (!awake)
            sync();
        inside = momentary >= 0;
        const int a = inside ? momentary : art();
        const bool separates = a == Tap || a == Turn || a == ShortTurn || a == LinkSlide;
        // Many SMF writers emit note-off immediately before note-on on
        // the same tick. Either event order should preserve a joined line.
        const bool touching = awake && offAge < .0035 && !hand::tongued(playing);
        const bool carries = gate || ((touching || (separates && offAge < .063)) && awake && breath > .05);
        bool connected =
            carries && (note != int(to) || separates) && !hand::tongued(a) && (playing != Chop || age < .09);
        // A few milliseconds of keyboard clearance should not require
        // a fresh puff. Gradually trade the residual stream for a new
        // attack. Preserve explicit tonguing, repeated pitches and rests.
        double support = 1.;
        const bool blends = a == Normal || a == FingerWave || a == BreathWave || a == TailNote ||
                            a == Trill || a == HalfTrill || a == WideTrill || hand::rolling(a) || a == Fall ||
                            a == ReturnSlide;
        if (!connected && !inside && blends && !gate && awake && note != int(to) && breath > .025 &&
            !hand::tongued(playing) && playing != TailNote && offAge >= .0035) {
            double span = std::clamp(1.49 * releaseTau, .023, .046);
            support = 1. - smooth((offAge - .0035) / span);
            connected = support > .0001;
        }
        // CC28 acts on just this breath. A single tongue and a struck
        // duoyin deliberately restart the jet. Other motions preserve it.
        if (inside)
            connected = a != Chop && a != Detached;
        carry = connected ? support : 0.;
        // A keyswitch may precede the note in a sequencer. The previous
        // fingering and its release keep their original gesture until here.
        playing = a;
        // Latch a syllable when the note starts. Preparation of the next
        // tongue attack must leave this one intact.
        backTongue = a == Detached ? cc.dorsal : 0.;
        double time = value(Glide);
        relax = connected && a == LinkSlide && !inside ? smooth((vel - velocity / 127. - .026) / .169) : 0.;
        vel = velocity / 127.;
        double h = v[Human];
        if (!inside || !connected) {
            noteShift = phrasing.next();
            rateBias = phrasing.next();
            styleVariation = phrasing.next();
            noteBreath = phrasing.next();
            phraseCurve = phrasing.next();
        } else
            styleVariation = phrasing.next();
        double variation = h * styleVariation;
        double rate = value(Gesture);
        pipe.vents.port.amount = cc.portPressure;
        pipe.vents.port.shade = cc.portTilt;
        motionState.start(a, note, pipeBase(), rate, value(Depth), variation, vel, value(Glide),
                          cc.fingerDwell, cc.closeJet, cc.padWait, cc.padAbove, cc.turnLower, cc.turnHigher);
        slur = connected;
        oldKey = connected ? to : note;
        from = connected ? lastPitch : note;
        to = note;
        double interval = std::abs(to - from);
        pTime = 0;
        pDuration = connected ? hand::normalMove(interval, time) * (1 + .185 * variation) : 0;
        if (connected && a == LinkSlide)
            pDuration = cc.slideWidth > 0. ? std::max(.006, cc.slideWidth)
                                           : hand::portamentoTime(interval, time, currentBase, variation);
        if (connected && a == Turn)
            pDuration = std::min(.008, pDuration);
        crossing = {};
        anticipate = 0;
        if (connected && a != LinkSlide && a != Turn && a != Tap && a != ShortTurn && a != Grace &&
            a != RunUp && a != RunDown && a != Overblow) {
            // When a very short movement is requested the pads are
            // already poised at the rims. Do not add a long finger lift
            // before the next extremely quick grace note.
            const double lift = inside ? 0. : h * (.065 + .935 * smooth((time - .023) / .110));
            crossing.set(to - from, pDuration, variation, h * noteShift, h * noteBreath, colour,
                         lift * rateBias, lift * phraseCurve);
            anticipate = crossing.wait * carry;
            pDuration = crossing.width;
        }
        if (inside && connected)
            pDuration = std::min(.016, pDuration);
        if (connected && carry < 1.) {
            edge = 1. - carry;
            runAge *= carry;
            pDuration *= .27 + .73 * carry;
            crossing.leak *= carry;
            crossing.slope *= carry;
        }
        if (!connected) {
            if (!gate && (!awake || offAge > .039 || breath < .037))
                bend = wheelTarget();
            pitch = lastPitch = note;
            runAge = 0;
            edge = 1;
            vibPhase = .19 + .30 * phrasing.next();
            if (breath < .016) {
                pipe.p = .0005 + .00027 * phrasing.next();
                pipe.u = 0;
            } else if (hand::tongued(a)) {
                breath *= a == Chop ? .32 : .48;
            }
        }
        if (!slur || std::abs(to - from) > .8)
            click = 1.;
        age = offAge = 0;
        ticks = 0;
        gate = awake = true;
    }
    void release(int speed = 0) {
        if (notes.last() == int(to) && gate)
            return;
        if (notes.n)
            select(notes.last(), notes.velocity[notes.last()]);
        else if (gate) {
            releasePressure = breath;
            // A sustained qudi note usually ends by relaxing the air
            // supply. A quick rearticulation or a tongued note closes more
            // abruptly. Keep these time constants stable after key-up.
            double active = smooth((runAge - .105) / .295) * smooth((releasePressure - .104) / .34);
            double h = v[Human];
            // Zero is also the implicit velocity of a Note On used as
            // Note Off. Treat both zero and the MIDI midpoint as neutral.
            double close = speed > 0 ? (speed - 64) / 63. : 0.;
            double spread = h * ((1.14 + 1.86 * colour) * phraseCurve + .45 * lip + .33 * rateBias);
            releaseTau =
                (.0145 + active * (.0328 - .0246 * colour + .003 * dark)) * std::exp2(spread - .93 * close);
            releaseTau = std::clamp(releaseTau, .0098, .069);
            endBend =
                -8.9 + 5.2 * colour + h * ((49. + 37. * colour) * noteBreath + 25. * rateBias + 9. * lip);
            if (playing == TailNote) {
                releaseTau = .0131;
                endBend = 6.;
            }
            if (hand::tongued(playing)) {
                releaseTau = .0078;
                endBend = 8.;
            }
            if (playing == Detached) {
                // A seal made with the back of the tongue is rarely
                // instantaneous. The cavity is still under pressure.
                releaseTau = std::clamp(.0104 + .0012 * backTongue + .0033 * h * phraseCurve - .002 * close,
                                        .0068, .0152);
            }
            inhalation.release(v[Human], noteBreath, styleVariation, sat(1.58 * v[Breath]));
            gate = false;
            inside = false;
            offAge = 0;
            ticks = 0;
        }
    }
    void unlatch() {
        for (int i = notes.n - 1; i >= 0; i--) {
            int k = notes.order[i];
            if (!notes.down[k])
                notes.erase(k);
        }
        release();
    }
    void midi(int status, int k, int b) {
        k &= 127;
        b &= 127;
        double unit = b / 127.;
        switch (status & 240) {
        case 0x90:
        case 0x80:
            if (k >= 24 && k < 24 + ArtCount) {
                if ((status & 240) == 0x90 && b)
                    keySwitch = k - 24;
                return;
            }
            if (k < kMinNote || k > kMaxNote)
                return;
            if ((status & 240) == 0x90 && b) {
                notes.push(k, b);
                select(k, b);
            } else {
                if (notes.down[k] > 1) {
                    --notes.down[k];
                    break;
                }
                notes.down[k] = 0;
                if (!cc.hold) {
                    notes.erase(k);
                    release(b);
                }
            }
            break;
        case 0xe0:
            cc.bend = ((b << 7) + k - 8192) / 8192.;
            break;
        case 0xd0:
            cc.pressure = k / 127.;
            break;
        case 0xa0:
            if (k == int(to))
                cc.pressure = unit;
            break;
        case 0xb0:
            switch (k) {
            default:
                cc.update(k, b);
                break;
            case 28:
                // Uses the same values as the silent MIDI key switches.
                // Never carry a momentary ornament into the next note.
                if (gate && notes.n && (b == 0 || (b >= 24 && b < 24 + ArtCount)))
                    select(int(to), notes.velocity[int(to)], b == 0 ? int(Normal) : b - 24);
                break;
            case 64:
                cc.hold = b >= 64;
                if (!cc.hold)
                    unlatch();
                break;
            case 80:
                // Act on a rising edge only. Breath cannot interrupt a
                // sustained note or the fingers closing after a chop.
                if (b && !cc.inhaleKey && !gate && !(awake && playing == Chop && age < .22) &&
                    value(Inhale) > 0. && value(Breath) > 0.) {
                    if (!awake) {
                        sync();
                        awake = true;
                        ticks = 0;
                        age = offAge = .65;
                        playing = Normal;
                    } else if (offAge > 1.0)
                        offAge = 1.0;
                    inhalation.draw(value(Human), unit, sat(1.58 * value(Breath)), cc.airTime, cc.airMouth,
                                    cc.airTeeth);
                }
                cc.inhaleKey = (b > 0);
                break;
            case 120:
                reset();
                break;
            case 121:
                cc = {};
                keySwitch = -1;
                unlatch();
                if (inside && gate)
                    select(int(to), notes.velocity[int(to)], Normal);
                break;
            case 123:
                notes = {};
                release();
                break;
            }
            break;
        }
    }
    double value(int i) const { return cc.positions[i] < 0 ? controls[i] : cc.positions[i]; }
    double wheelTarget() const {
        int range = value(BendRange) == 0 ? 2 : value(BendRange) == 1 ? 5 : 12;
        return range * cc.bend;
    }
    double motion(double z, double seconds) {
        double a = dt / seconds;
        return z * (1 - a) + rng.next() * std::sqrt(6 * a);
    }

    // All phases in a control interval must see the same gesture and gate.
    struct Style {
        int articulation;
        bool detached, flutter, chopped, repeating, shaking, rapid, grace, voiced;
    };
    Style currentStyle() const {
        const int a = playing;
        const bool detached = hand::tongued(a), flutter = hand::rolling(a);
        const bool chopped = a == Chop;
        const bool repeating = a == DoubleTongue || a == TripleTongue;
        const bool shaking = a == Trill || a == WideTrill || a == HalfTrill;
        const bool rapid =
            a == Tap || a == ShortTurn || a == Turn || a == Grace || shaking || a == RunUp || a == RunDown;
        const bool grace = a == Turn || a == ShortTurn || a == Grace || a == Tap;
        const bool voiced = gate || (chopped && age < .22);
        return {a, detached, flutter, chopped, repeating, shaking, rapid, grace, voiced};
    }

    // The random streams advance in a fixed order regardless of host block size.
    void advanceControls() {
        const double sm = dt / .012;
        for (int i = 0; i < kParamCount; i++)
            v[i] += sm * (synthesisValue(i) - v[i]);
        pipe.windMix += sm * (windTarget() - pipe.windMix);
        const int base = pipeBase();
        colour += sm * (brightness(base) - colour);
        dark += sm * (darkness(base) - dark);
        currentBase += sm * (base - currentBase);
        baseFreq = freq(currentBase);
        drift = motion(drift, .251);
        wand = motion(wand, .059);
        flicker = motion(flicker, .0081);
        lip = motion(lip, .135);
        instability = motion(instability, .026);
        spark = motion(spark, .0024);
        swivel = motion(swivel, .102);
        aperture = motion(aperture, .037);
        neck = motion(neck, .16);
        tract = motion(tract, .078);
        distance = motion(distance, .021);
        roll = motion(roll, .43);
        friction = motion(friction, .016);
    }

    // Computed once per control tick. Pass the same finger and tongue motion
    // to pressure, pitch and radiation, including during a note release.
    struct Fingering {
        hand::Action action;
        double cycle, vibr, delayed, uncovered, extra, move, dip, unseal;
    };

    Fingering advanceFingering(const Style& style) {
        const int a = style.articulation;
        const double h = v[Human], tongue = v[Tongue], speed = v[Speed];
        const double t = age;
        const double hz = hand::waveHz(a, speed);
        double cycle =
            nextPhase(vibPhase, dt * hz * (1 + h * (.063 * drift + .042 * rateBias + .026 * wand)));
        double vibr = std::sin(tau * cycle) + .103 * std::sin(2 * tau * cycle + .83);
        double delayed = smooth((runAge - .109 - h * .039 * noteBreath) / .33) *
                         (.62 + .38 * smooth(age / .29)) *
                         std::clamp(1 + h * (.245 * lip + .088 * wand), .42, 1.56);
        if (a == BreathWave || a == FingerWave || style.chopped)
            delayed = 0;
        if (a == Trill || a == WideTrill || a == HalfTrill || style.flutter)
            delayed *= .21;
        if (style.detached)
            delayed *= .31;
        double move = 0;
        if (pDuration > 0) {
            pTime += dt;
            double x = sat((pTime - anticipate) / pDuration);
            const double amount =
                a == LinkSlide ? hand::connectedSlide(x, to - from, h * styleVariation, currentBase)
                : pDuration > .051
                    ? hand::slide(x, to - from, .044 * h * styleVariation + (to < from ? -.113 : .011))
                    : hand::hole(x, to > from ? .69 : -.28);
            pitch = mix(from, to, amount);
            move = hand::bell(amount) * sat(std::abs(to - from) / 1.4);
        } else
            pitch = to;
        hand::Input k{t,    offAge,    dt,       v[Gesture],  v[Depth],    v[Glide],    tongue,
                      hz,   vel,       to,       currentBase, to - oldKey, instability, flicker,
                      wand, noteShift, rateBias, h,           slur,        gate};
        if (inside && a == LinkSlide)
            k.slur = false;
        k.fingerDwell = cc.fingerDwell;
        auto act = motionState.tick(a, k);
        auto& pose = pipe.vents.pose;
        pose.approach(cc.pose, dt);
        if (style.flutter)
            pose.flutter(act);
        if (style.rapid)
            pose.reach(act);
        const double uncovered = (gate && (style.grace || style.shaking))
                                     ? smooth((std::abs(act.pitch) + .46 * act.vent - .065) / .81)
                                     : 0.;
        // Keep an independent tongue clock across finger changes. Respect
        // any articulation that already uses the tongue to gate the jet.
        const double requested = (!style.detached && !style.flutter && gate) ? cc.rollDepth : 0.;
        rollMix += dt / .009 * (requested - rollMix);
        rollSpeed += dt / .018 * (cc.rollRate - rollSpeed);
        if (rollMix < .00001 && requested == 0. && rollTime > 0.) {
            rollMix = 0;
            rollTime = 0;
            rollingTongue = {};
        }
        const double extra = (!style.detached && !style.flutter && gate) ? rollMix : 0.;
        if (extra > 0.) {
            hand::Input tongueMotion = k;
            tongueMotion.t = rollTime;
            tongueMotion.rate = rollSpeed;
            tongueMotion.depth = .689 + .057 * colour;
            auto r = rollingTongue.tick(Flutter, tongueMotion);
            pose.flutter(r);
            rollTime += dt;
            // A rolling tongue constricts the jet upstream. The mean
            // supply and the rapid pressure variation need different
            // gains, or the rapid part is lost during a slow slide.
            double pulse =
                std::clamp(1. + .087 * colour + h * (.126 * roll + .136 * lip - .074 * wand), .732, 1.43);
            act.flow *= std::clamp(mix(1., .90 + (r.flow - .90) * pulse, extra), .11, 1.45);
            act.air *= mix(1., r.air, extra);
            act.pitch += r.pitch * extra;
            act.constriction = r.constriction * extra * (.717 + .333 * pulse);
            act.strain += r.strain * extra;
            act.puff += r.puff * extra * pulse;
            delayed *= 1. - .75 * extra;
        }
        // A dorsal syllable in a pitched tu-ku group has a broader
        // pressure front. The slit in the vocal tract opens gradually.
        if (backTongue > 0.) {
            double burst = hand::bump((t - .001) / (.026 + .009 * (1. - tongue)));
            act.flow *= 1. - backTongue * (.058 + .236 * (1. - smooth((t - .001) / .022)));
            act.air += .48 * burst * backTongue;
            act.syllable -= .79 * backTongue;
            act.puff += .34 * burst * backTongue;
            act.strain -= .104 * burst * backTongue;
            act.pitch += .047 * burst * backTongue;
        }
        // An auxiliary above or below the current pitch needs a quick
        // opening when played after, rather than at, the initial attack.
        if (inside &&
            (a == Grace || a == LinkSlide || a == RunUp || a == RunDown || a == Scoop || a == Overblow)) {
            double x = hand::hole(t / (a == Overblow ? .011 : .015), .36);
            act.pitch *= x;
            act.vent += .69 * hand::bell(x);
        }
        // Freeze the hand when the breath ends. In particular, no more
        // finger impacts during a decaying trill. A release grace and the
        // finite chopping gesture carry their own closing motion.
        if (!style.voiced && a != TailNote) {
            act = {};
            act.pitch = lastPitch - pitch;
            move = 0;
        }
        if (act.reattack)
            edge = style.repeating ? .46 : 1.;
        double dip = sat(act.vent + carry * move * (pDuration < .041 ? .79 : .47));
        if (a == LinkSlide && slur && !inside && style.voiced && pDuration > 0) {
            double x = sat(pTime / pDuration);
            double depth = v[Depth];
            double support = .068 + .199 * depth + .079 * h * styleVariation - .094 * colour * (to < from);
            double back = 1 - smooth((t - pDuration) / (.13 + .201 * depth));
            act.flow *= 1. - move * support - .13 * depth * smooth(x) * back;
            // A gentler destination key asks the player to breathe out
            // through a slide. Equal velocities keep a mid-phrase slur.
            // A qudi can trail off much further than a short bangdi.
            double bottom = to < from ? .012 : .110;
            double retreat = relax * mix(bottom, .711, smooth((74. - currentBase) / 7.));
            double ease = retreat * smooth((x - .162) / .843);
            act.flow *= 1. - ease;
            act.strain -= .077 * move + .085 * ease;
        }
        double unseal = style.voiced ? crossing.loss(t) : 0.;
        if (style.voiced)
            act.pitch += crossing.settle(t);
        double finger = std::min(1.6, act.slap + (pDuration < .039 && to < from ? .51 : .105) * move);
        impact += dt / .0013 * (finger - impact);
        fingerNoise += dt / .0031 * (dip - fingerNoise);
        if (slur)
            act.strain += .079 * (1 - smooth(t / .043)) * (to >= from ? 1. : -1.);
        return {act, cycle, vibr, delayed, uncovered, extra, move, dip, unseal};
    }

    struct Airflow {
        double settled, grow, flick, breathTail;
    };

    Airflow advancePressure(const Style& style, const Fingering& handState) {
        const int a = style.articulation;
        const auto& act = handState.action;
        const auto& pose = pipe.vents.pose;
        const double h = v[Human], tongue = v[Tongue], vib = v[Vibrato], breathLevel = v[Breath], t = age;
        const double opening =
            (style.chopped    ? .0118 - .004 * colour
             : style.grace    ? .009 + .008 * (1 - tongue)
             : style.detached ? .006 + .006 * (1 - tongue)
                              : .0135 + .044 * (1 - tongue) + .018 * (1 - vel)) *
            (1 + .42 * h * noteBreath) *
            (style.detached || style.grace ? 1. : (1.055 - .353 * colour) * (1. + .316 * h * styleVariation));
        double onset = mix(smooth(t / opening), 1., carry);
        // After the initial attack the upper lip narrows and steadies
        // the free jet. Pressure still moves the air column, particularly
        // as the player corrects a drifting pitch in a long note.
        const double settled = (!style.detached && !style.flutter && !style.rapid && !style.grace &&
                                a != FingerWave && a != BreathWave)
                                   ? smooth((runAge - .048) / .127) * smooth((age - .030) / .081)
                                   : 0.;
        double airWave =
            1 +
            h * (.071 * drift + .033 * wand + .009 * flicker + .047 * noteShift + .023 * instability +
                 .005 * spark + .041 * roll + settled * (.008 * flicker + .009 * instability + .016 * wand)) +
            handState.delayed * vib * (.245 + .048 * settled) * handState.vibr;
        // A phrase has a pressure crest before the slow loss of air. A slur
        // changes fingering and vocal tract, not the accumulated air supply.
        double swell = 1 - h * (.143 - .109 * phraseCurve) * smooth((runAge - .56) / 1.57) +
                       h * .092 * hand::bump((runAge - .035) / (.56 + .26 * phraseCurve));
        // Sustaining a trill or a tongue roll requires pressure support.
        // Under a lightly hovering finger the player can instead let a
        // phrase expire. Shape the mean air supply, never the CC2 input.
        if (style.flutter || style.shaking) {
            double support = (style.flutter ? .84 : .745) * smooth(t / .142);
            swell = 1. + (swell - 1.) * (1. - support);
            airWave = 1. + (airWave - 1.) * (1. - support * (style.flutter ? .296 : .087));
            swell += h * (.057 - .046 * colour + .084 * styleVariation) * smooth((t - .31) / 1.14);
        } else if (a == FingerWave) {
            swell *= 1. - h * (.303 - .204 * colour + .117 * phraseCurve) * smooth((t - .47) / 1.28);
        }
        double driver = sat(breathLevel * (.240 + .865 * vel) + .13 * cc.pressure);
        double target = style.voiced ? std::clamp(driver * airWave * act.flow * act.stop, 0., 1.08) *
                                           (1. - .405 * handState.dip) * onset
                                     : 0.;
        if (crossing.leak > 0.)
            target *=
                std::clamp((1. - handState.unseal) / (1. - (.211 + .109 * crossing.slip) * handState.move),
                           .15, 1. + .425 * crossing.slip);
        if (a == TailNote && !gate)
            target = releasePressure * act.flow * (1 - .397 * handState.dip);
        if (carry < 1. && !style.detached) {
            double lift = (.166 + .273 * (1. - vel) + h * .142 * noteBreath) * (style.grace ? .28 : 1.0) *
                          (1. - .59 * colour) * (1. - carry);
            target *= 1. - lift + lift * smooth(t / (.118 + .161 * (1 - vel) + h * .068 * noteBreath));
        }
        if (!style.detached)
            target *= swell;
        if (a == Detached) {
            // Peak pressure on a tongue stroke precedes the aperture's
            // return to rest. A weak consonant leaks before it is fully open.
            const double reserve = std::clamp(.99 + 1.21 * (vel - .731) + .183 * h * noteBreath, .43, 1.24);
            const double punch =
                1.109 - .271 * smooth((age - .013) / (.051 - .012 * tongue + .014 * h * rateBias));
            // Stored pressure feeds the open slit for the first few cycles.
            // Let the jet spread before the entire bore is in oscillation.
            const double front = .022 - .004 * tongue + .002 * backTongue + .005 * h * styleVariation;
            const double seal = .306 + .694 * smooth((age - .0022) / front);
            target *= reserve * punch * seal;
        }
        double lag = style.voiced ? (style.repeating  ? .0024
                                     : style.detached ? .00165
                                                      : (style.flutter ? .00147
                                                                       : (handState.unseal > .06 ? .00145
                                                                          : handState.dip > .12  ? .00215
                                                                                                 : .0049)))
                                  : releaseTau * (1. - .87 * smooth((offAge - .108) / .074));
        if (handState.extra > 0.)
            lag = std::min(lag, mix(.0049, .00147, smooth(handState.extra * 1.43)));
        // Once the player reverses the flow, any jet still moving outward
        // disperses faster than during a free release. Keep the pipe live.
        if (!style.voiced && inhalation.timed)
            lag = std::min(lag, .0047 + .0045 * std::exp(-inhalation.age / .008));
        breath += dt / lag * (target - breath);
        double grow = style.voiced ? (style.repeating  ? 527
                                      : style.detached ? 681
                                      : style.grace    ? 847
                                      : style.flutter  ? 591
                                                       : 376 + 142 * tongue + 150 * colour)
                                   : 164;
        if (handState.extra > 0.)
            grow = mix(grow, 591., smooth(handState.extra));
        edge *= std::exp(-dt / (.0098 + .004 * (1 - tongue)));
        click *= std::exp(-dt / .0052);
        tongueBurst =
            (style.voiced ? act.stop : 0.) * (.32 + .68 * vel) *
            (edge * (.24 + .76 * tongue) * (style.detached ? 1.17 : .80 - .34 * colour) *
                 (1 + .15 * act.syllable) +
             (.12 + .066 * style.rapid) * handState.dip + .187 * handState.unseal + .204 * act.puff);
        if (a == Detached)
            tongueBurst *= .216 + .58 * smooth((age - .007) / .015);
        if (pose.edge != 0.) {
            // An oblique release puts more turbulent energy into the
            // short unvoiced lead and the sides of the lip opening.
            tongueBurst *= std::exp2(1.91 * pose.edge);
        }
        double flick = style.voiced ? 0 : smooth(offAge / (.028 + 1.12 * releaseTau));
        double breathTail = style.voiced
                                ? (style.repeating ? .243 * driver * (1. - sat(act.flow)) : 0.)
                                : releasePressure * (style.detached ? .22 : 1.32) * smooth(offAge / .016) *
                                      std::exp(-offAge / (.031 + .86 * releaseTau));
        // Once the residual jet is free of the labium it can no longer
        // drive the resonant aspiration. Leave the pipe ringing, allow the
        // separate inhalation envelope to start without a second hiss.
        if (!style.voiced)
            breathTail *= 1. - smooth((offAge - .097) / .077);
        if (!style.voiced && inhalation.timed)
            breathTail *= 1. - smooth(inhalation.age / .027);
        if (pose.edge != 0.)
            breathTail *= std::exp2(1.42 * pose.edge);
        return {settled, grow, flick, breathTail};
    }

    // Resolve pitch after pressure so that pitch droop uses this tick's breath.
    double updatePitch(const Style& style, const Fingering& handState, const Airflow& flow, double attack) {
        const int a = style.articulation;
        const auto& act = handState.action;
        const double h = v[Human], tongue = v[Tongue], vib = v[Vibrato], t = age;
        double pitchVib =
            std::sin(tau * handState.cycle - .35) + .131 * std::sin(2 * tau * handState.cycle + .42);
        double edgeAngle = smooth((.64 * vel + .36 * tongue - .34) / .31);
        const double attackCents =
            style.detached ? (8 + 11 * tongue) : (-31 + 64 * edgeAngle + h * 36 * noteBreath - 13 * colour);
        double cents =
            attack * (attackCents + 17. * h * instability) - flow.flick * endBend +
            h * (4.41 * drift + 2.28 * wand + .695 * flicker + 6.24 * noteShift + 1.08 * instability +
                 .39 * spark + 2.7 * swivel) -
            flow.settled * h * (.27 * spark + .29 * flicker + .28 * instability + .26 * wand) +
            handState.delayed * vib * (18.5 + 4.12 * colour * flow.settled) * pitchVib + 14 * (breath - .6) +
            flow.settled * h * colour * (2.93 * lip + 1.86 * wand + .75 * instability + 1.43 * drift);
        if (a == Detached) {
            const double life = .036 + .014 * h * rateBias;
            const double crest = 1. - smooth((age - .009) / (life - .009));
            cents += (.74 + .26 * colour) * (1. - .76 * backTongue) *
                     (23. + h * (23. * styleVariation + 13. * lip)) * crest;
            if (!gate) {
                // The release of the tongue briefly narrows the jet.
                double rebound = smooth((offAge - .0059) / (.015 + .007 * h * phraseCurve));
                cents += rebound * (26. + h * (57. * noteBreath + 41. * rateBias + 18. * wand));
            }
        }
        // The edge locks to the bore before the embouchure finds its
        // final angle. Vary the initial overshoot independently of pitch.
        if (carry < 1. && !style.detached && !style.rapid && gate) {
            double correction = hand::bump((t - .004) / (.111 - .033 * colour));
            cents += (1. - carry) * h *
                     (8.4 - 12.8 * colour + (16. + 13. * colour) * styleVariation + 7.4 * lip) * correction;
        }
        // A spring-loaded wheel is often centred exactly at key release.
        // Let the already stored pressure die away at its last pitch.
        if (gate)
            bend += (dt / .0035) * (wheelTarget() - bend);
        lastPitch = pitch + act.pitch;
        // Minute fluctuations of lip velocity move all resonances
        // together. Rapid changes of aperture have a larger influence
        // on the compressed jet of a short bore than on the qudi.
        cents += pipe.vents.recital.control[0] * std::min(.56, h) *
                 ((4.9 + 5.02 * colour) * spark - (2.06 + 1.93 * colour) * flicker) *
                 (.78 + .65 * fingerNoise + .59 * attack + .33 * std::abs(act.strain));
        double midiNote = lastPitch + bend + (v[Tune] - .5) + .01 * cents;
        return std::clamp(freq(midiNote), 85., 4700.);
    }

    void drivePipe(const Style& style, const Fingering& handState, const Airflow& flow) {
        const int a = style.articulation;
        const auto& act = handState.action;
        const auto& pose = pipe.vents.pose;
        const double h = v[Human], breathLevel = v[Breath];
        double attack = (1. - carry) * breathLevel * std::exp(-age / (.036 + h * .012 * rateBias)) * act.stop;
        const double f = updatePitch(style, handState, flow, attack);
        double air =
            v[Air] * act.air *
            (1 + .51 * handState.unseal +
             h * std::clamp(.100 * wand + .099 * friction + .082 * aperture, -.46, .54) + .51 * fingerNoise);
        if (pose.edge != 0.)
            air *= std::exp2(pose.edge * (.66 + 1.15 * std::exp(-age / .034)));
        air *= 1. - flow.settled * (.217 - .114 * colour);
        double slit = h * (.094 * lip + .049 * instability + .024 * flicker + .052 * noteBreath);
        double turbulence = h * (.61 * wand + .56 * instability + .31 * flicker + .15 * spark);
        double tensionMotion =
            h * (.51 * drift + .39 * wand + .31 * instability + .19 * flicker + .27 * rateBias);
        double ventTransient = (.14 * click + .19 * impact + .11 * fingerNoise) * breathLevel;
        double forcePoint = style.repeating ? .027 : style.detached ? .018 : .092 + .071 * (1. - vel);
        double coupling = smooth((breath - .172) / .48);
        loading += dt / (coupling > loading ? forcePoint : .048) * (coupling - loading);
        auto& rad = pipe.vents;
        rad.jetBias += dt / .023 * (cc.jetBias - rad.jetBias);
        rad.even = h * (.86 * swivel + .47 * aperture + .32 * roll + .11 * spark);
        rad.odd = h * (.61 * neck + .74 * tract + .29 * distance - .23 * swivel);
        rad.focus = h * (.73 * aperture + .49 * distance + .51 * neck + .24 * styleVariation);
        rad.flutter = h * (.64 * instability + .47 * tract - .51 * distance + .35 * flicker);
        rad.crease = h * (.58 * roll - .45 * tract + .67 * swivel + .26 * friction);
        rad.friction = h * (.83 * friction + .64 * spark + .24 * wand);
        rad.lipTurn = h * (.92 * lip + .45 * swivel + .51 * wand);
        rad.stream = h * (.82 * wand + .45 * neck + .38 * aperture + .14 * instability);
        rad.displacement = h * (.75 * roll + .74 * drift + .44 * tract);
        rad.loading = loading;
        if (a == Detached) {
            // The sharp pressure front impinges on the membrane before
            // the sustained jet. Some stored motion remains at closure.
            rad.loading += .293 * hand::bump(age / .034) +
                           .213 * smooth((age - .007) / .014) * std::exp(-std::max(0., age - .038) / .051);
            if (!style.voiced)
                rad.loading += .32 * smooth(offAge / .019);
        }
        rad.airWave += dt / .021 * ((a == BreathWave ? 1. : a == FingerWave ? .814 : 0.) - rad.airWave);
        rad.halfVent += dt / .026 * ((a == FingerWave ? 1. : 0.) - rad.halfVent);
        rad.roll += dt / .011 * ((style.flutter ? 1. : handState.extra) - rad.roll);
        rad.port.move(handState.uncovered, baseFreq, f, dt);
        const double cover = a == Tap ? motionState.backing : 0.;
        if (cover > 0. || rad.seal > 0.) {
            rad.seal += dt / .0017 * (cover - rad.seal);
            if (rad.seal < 1.e-7 && cover < 1.e-7)
                rad.seal = 0.;
        }
        rad.swing += dt / .0058 * ((style.voiced ? act.flow - 1. : 0.) - rad.swing);
        rad.recital.set(cc.recital, dt);
        rad.tongue(style.voiced ? act.constriction : 0., dt);
        double disturbed = style.flutter   ? .36
                           : style.shaking ? .98
                           : style.chopped ? .54
                                           : .36 * handState.extra;
        rad.pad += dt / .014 * ((style.shaking ? 1. : 0.) - rad.pad);
        rad.support = h * std::clamp(rad.pad + rad.roll, 0., 1.) * (smooth((age - .043) / .773) - .61);
        air *= 1. - .20 * rad.airWave - .178 * rad.halfVent - .152 * rad.roll + .18 * rad.pad * (1. - colour);
        air *= 1. - rad.halfVent * (.047 + .193 * (1. - colour) * smooth((to - currentBase - 6.) / 9.));
        rad.agitation += dt / .013 * (disturbed - rad.agitation);
        // At the bottom of the tube the slow jet exposes turbulence
        // between tongue strikes. At higher pressure the carrier remains
        // clear, with a short burst of wind as the tongue opens.
        double grain = 1. - smooth((to - currentBase - 1.) / 10.);
        double hissLevel = (.153 + .405 * grain) * (1. - .302 * colour) * (.49 + .94 * v[Depth]);
        hissLevel *= 1. + .235 * (1. - colour) * (.66 + .34 * grain);
        if (a == RearFlutter)
            hissLevel += .25;
        pipe.rasp += dt / .008 * ((style.flutter ? hissLevel : hissLevel * handState.extra) - pipe.rasp);
        auto& projection = rad.impulseJet;
        projection.set(cc.closeJet, (a == Detached || style.repeating) ? 1. : 0., style.voiced ? breath : 0.,
                       style.voiced ? std::min(1., act.flow) : 0., dt);
        air *= projection.wind();
        tongueBurst *= projection.lead();
        attack *= projection.lead();
        pipe.controlStep = dt;
        pipe.tune(f, baseFreq, breath, v[Dimo], v[Tension], colour, dark, air,
                  tongueBurst * breathLevel + ventTransient,
                  turbulence + (.85 - .461 * rad.roll) * act.strain,
                  slit + (.18 - .126 * rad.roll) * act.strain, flow.grow, tensionMotion, flow.breathTail,
                  attack * (a == Detached ? .29 : 1.), h, a == Overblow);
        pipe.bridge(handState.dip, impact, act.strain, act.puff, breathLevel, style.chopped, style.rapid);
        inhalation.set(style.voiced, breath, dt, v[Inhale] * sat(v[Breath] * 8),
                       h * (.66 * wand + .49 * flicker));
    }

    void control() {
        advanceControls();
        const Style style = currentStyle();
        const Fingering handState = advanceFingering(style);
        const Airflow flow = advancePressure(style, handState);
        drivePipe(style, handState, flow);
        send = v[Room];
        loud += (dt / .008) * (cc.expression * cc.level - loud);
        outGain = .615 * v[Level] * v[Level] * loud;
        age += dt;
        runAge += dt;
        if (!gate)
            offAge += dt;
    }

    void render(float* left, float* right, int frames) {
        if (frames > 0)
            notes.frame += uint64_t(frames);
        for (int i = 0; i < frames; i++) {
            double l = 0, r = 0;
            if (awake) {
                if (ticks <= 0) {
                    control();
                    ticks = group;
                }
                --ticks;
                double dry = (gate || offAge < .32) ? pipe.step(jetNoise) : 0;
                if (gate && breath < .001 && v[Breath] < .001 && cc.pressure == 0)
                    dry *= smooth(1000 * std::max(breath, v[Breath]));
                dry += inhalation.run();
                room.run(dry, send * 1.17, l, r);
                l *= outGain;
                r *= outGain;
                // Smooth knee above -3 dBFS. Leave normal playing linear.
                auto safe = [](double x) {
                    if (!std::isfinite(x))
                        return 0.;
                    if (std::abs(x) < .70)
                        return x;
                    return std::copysign(.70 + .277 * std::tanh((std::abs(x) - .70) / .277), x);
                };
                l = safe(l);
                r = safe(r);
                if (offAge > 2.45 && !gate) {
                    awake = false;
                    pipe = {};
                    pipe.init(sr);
                    room.clear();
                    breath = loud = 0;
                    inhalation.prepare(sr);
                }
            }
            if (left)
                left[i] = float(l);
            if (right)
                right[i] = float(r);
        }
    }
};

Dizi::Dizi() : p(new Model) {
    prepare(48000);
}
Dizi::~Dizi() = default;
void Dizi::prepare(double rate) {
    p->prepare(rate);
}
void Dizi::reset() {
    p->reset();
}
void Dizi::midi(int a, int b, int c) {
    p->midi(a, b, c);
}
void Dizi::render(float* l, float* r, int n) {
    p->render(l, r, n);
}
void Dizi::setParameter(int i, float value) {
    if (i < 0 || i >= kParamCount)
        return;
    p->controls[i] = bounded(i, value);
    if (i == Technique)
        p->keySwitch = -1;
    p->cc.positions[i] = -1;
}
float Dizi::getParameter(int i) const {
    return i >= 0 && i < kParamCount ? p->controls[i] : 0;
}
float Dizi::controller(int i) const {
    return i >= 0 && i < kParamCount ? float(p->cc.positions[i]) : -1.f;
}
int Dizi::soundingNote() const {
    return p->notes.last();
}
int Dizi::soundingArt() const {
    return p->inside ? p->playing : p->art();
}
float Dizi::fingerPitch() const {
    if (!p->awake || (!p->gate && p->offAge > .07) || (p->playing == Chop && p->age > .19))
        return -1;
    return float(p->lastPitch);
}
PlayingDetail Dizi::detail() const {
    return p->cc.detail;
}
Playing Dizi::performance() const {
    auto byte = [](double x) { return static_cast<unsigned char>(std::lround(x)); };
    const auto& cc = p->cc;
    return {byte(64. + cc.jetBias * (cc.jetBias < 0 ? 64. : 63.)), byte(cc.rollDepth * 127.),
            byte(cc.rollRate * 127.), byte(cc.dorsal * 127.)};
}
float Dizi::airflow() const {
    return float(sat(p->breath));
}
} // namespace jade
