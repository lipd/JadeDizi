// Deterministic end-to-end checks of the real engine. No external audio I/O.
#include "Dizi.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace jade;
using Buffer = std::vector<float>;
constexpr int rate = 48000;
constexpr double tau = 6.283185307179586;
int failures = 0;

void check(bool ok, const std::string& message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL  %s\n", message.c_str());
        ++failures;
    }
}

double hz(double key) {
    return 440 * std::exp2((key - 69) / 12);
}
double cents(double frequency, double target) {
    return 1200 * std::log2(frequency / target);
}

void inspect(const float* x, int n) {
    for (int i = 0; i < n; ++i)
        if (!std::isfinite(x[i]) || std::abs(x[i]) > 1.f)
            throw std::runtime_error("Non-finite or out-of-bounds sample");
}

struct Stereo {
    Buffer l, r;
    Stereo(Dizi& d, int frames, int block = 127) : l(frames, std::numeric_limits<float>::quiet_NaN()), r(l) {
        for (int i = 0; i < frames; i += block)
            d.render(l.data() + i, r.data() + i, std::min(block, frames - i));
        inspect(l.data(), frames);
        inspect(r.data(), frames);
    }
};

double rms(const Buffer& x, int start = 0, int end = -1) {
    if (end < 0)
        end = int(x.size());
    if (start < 0 || end > int(x.size()) || start >= end)
        throw std::runtime_error("Invalid RMS window");
    double energy = 0;
    for (int i = start; i < end; ++i)
        energy += double(x[i]) * x[i];
    return std::sqrt(energy / (end - start));
}
double difference(const Buffer& a, const Buffer& b) {
    if (a.size() != b.size())
        throw std::runtime_error("Mismatched buffers");
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const double d = double(a[i]) - b[i];
        sum += d * d;
    }
    return std::sqrt(sum / a.size());
}

void steady(Dizi& d, int body = 0, int sr = rate) {
    d.prepare(sr);
    d.setParameter(Body, float(body));
    d.setParameter(Room, 0);
    d.setParameter(Vibrato, 0);
    d.setParameter(Human, 0);
}

// Find the strongest spectral component within a semitone of the target.
// A Hann window suppresses leakage from the higher air-column modes.
// Require actual power in this band, so missing fundamentals fail as well.
double pitch(const Buffer& audio, int sr, int start, int end, double target, double tolerance,
             const std::string& name) {
    const double signal = rms(audio, start, end);
    const int n = end - start;
    std::vector<double> window(n);
    for (int i = 0; i < n; ++i)
        window[i] = audio[start + i] * (.5 - .5 * std::cos(tau * i / (n - 1)));
    auto amplitude = [&](double f) {
        const double a = std::cos(tau * f / sr), b = std::sin(tau * f / sr);
        double c = 1, s = 0, re = 0, im = 0;
        for (double x : window) {
            re += x * c;
            im += x * s;
            const double next = a * c - b * s;
            s = b * c + a * s;
            c = next;
        }
        return 4 * std::hypot(re, im) / (n - 1);
    };
    double best = target, peak = amplitude(best);
    for (double f = target * .94; f < target * 1.06; f += 1.) {
        double amp = amplitude(f);
        if (amp > peak) {
            best = f;
            peak = amp;
        }
    }
    // Sub-Hz refinement near the local maximum.
    for (double step = .5; step > .002; step *= .5) {
        double low = amplitude(best - step), high = amplitude(best + step);
        if (low > peak && low >= high) {
            best -= step;
            peak = low;
        } else if (high > peak) {
            best += step;
            peak = high;
        }
    }
    check(signal > .001 && peak > .15 * signal, name + " has no clear fundamental");
    const double error = cents(best, target);
    check(std::abs(error) <= tolerance, name + " pitch error " + std::to_string(error) + " cents");
    return best;
}

void bodyTests() {
    constexpr int notes[]{69, 74, 62, 67};
    for (int body = 0; body < kBodyCount; ++body) {
        Dizi d;
        steady(d, body);
        auto name = std::string(kBodyNames[body]);
        check(rms(Stereo(d, 2048).l) == 0, "idle silence");
        d.midi(0x90, notes[body], 88);
        Stereo wave(d, rate / 2);
        const double early = rms(wave.l, 0, rate / 200);
        const double onset = rms(wave.l, rate / 20, rate / 8);
        const double held = rms(wave.l, rate / 5);
        check(held > .01 && early < .25 * held && onset > .35 * held, name + " attack envelope");
        check(wave.l == wave.r, name + " dry mono");
        double fundamental = pitch(wave.l, rate, rate / 5, rate / 2, hz(notes[body]), 5, name);
        d.midi(0x80, notes[body], 0);
        Stereo release(d, rate / 2);
        check(rms(release.l, 0, rate / 125) > .1 * held, name + " note-off should decay");
        check(rms(release.l, rate / 5) < .003 * held, name + " dry tail did not decay");
        std::printf("  %-13s  %8.3f Hz  %+5.2f cents  %6.2f dBFS RMS\n", name.c_str(), fundamental,
                    cents(fundamental, hz(notes[body])), 20 * std::log10(held));
    }
}

void tuningTests() {
    // Compare actual spectra, not just the displayed fingering or MIDI number.
    double worst = 0;
    Buffer previous;
    for (int base = kLowestPipe; base <= kHighestPipe; ++base) {
        auto pipe = pipeForBase(base);
        check(pipe.base() == base && pipe.shift >= 0 && pipe.shift <= kMaxShift, "pipe menu round trip");
        for (int note : {base, base + kThirdHole, base + 12, base + kPipeSpan, 79}) {
            Dizi d;
            steady(d, pipe.body);
            d.setParameter(PipeShift, float(pipe.shift));
            d.midi(0x90, note, 90);
            Stereo w(d, rate / 2);
            const auto label = "pipe " + std::to_string(base) + ", MIDI " + std::to_string(note);
            double f = pitch(w.l, rate, rate / 5, rate / 2, hz(note), 6, label);
            worst = std::max(worst, std::abs(cents(f, hz(note))));
        }
        Dizi d;
        steady(d, pipe.body);
        d.midi(0xb0, kPipeCC, pipe.shift);
        d.midi(0xb0, kPipeCC, kMaxShift + 1);
        check(d.controller(PipeShift) == pipe.shift, "reject invalid CC116");
        d.midi(0x90, 79, 90);
        Stereo w(d, rate / 5, 43);
        if (!previous.empty())
            check(w.l != previous, "adjacent pipes must differ at concert G5");
        previous = w.l;
        Dizi reference;
        steady(reference, pipe.body);
        reference.setParameter(PipeShift, pipe.shift);
        reference.midi(0x90, 79, 90);
        check(Stereo(reference, rate / 5).l == w.l, "CC116 and host tuning must agree");
        d.midi(0xb0, 121, 0);
        check(d.controller(PipeShift) < 0, "CC121 restores the selected pipe");
    }
    std::printf("  %d pipe tunings, five checks each, largest absolute error %.3f cents\n", kPipeCount, worst);
}

void membrane() {
    // Isolate membrane brightness from breath noise. The RMS of the first
    // difference relative to RMS pressure weights upper harmonics more heavily.
    for (int body = 0; body < kBodyCount; ++body) {
        double brightness[2]{};
        for (int strength : {0, 1}) {
            Dizi d;
            steady(d, body);
            d.setParameter(Air, 0);
            d.setParameter(Dimo, float(strength));
            d.midi(0x90, 69, 88);
            Stereo w(d, rate / 2);
            double power = 0, slope = 0;
            for (int i = rate / 4; i < rate / 2; ++i) {
                double x = w.l[i], delta = x - w.l[i - 1];
                power += x * x;
                slope += delta * delta;
            }
            brightness[strength] = std::sqrt(slope / power);
            pitch(w.l, rate, rate / 4, rate / 2, 440, 6, "Dimo");
        }
        check(brightness[1] > 1.08 * brightness[0],
              std::string(kBodyNames[body]) + " weak membrane response");
    }
}

void filmIsolation() {
    // Adjusting membrane tension must have no effect with no membrane.
    for (int body = 0; body < kBodyCount; ++body) {
        for (float film : {0.f, .81f}) {
            Dizi a, b;
            steady(a, body);
            steady(b, body);
            for (auto p : {&a, &b}) {
                p->setParameter(Dimo, film);
                p->setParameter(Air, .385f);
                p->setParameter(Tension, p == &a ? 0.f : 1.f);
                p->midi(0x90, baseNote(body) + 7, 97);
            }
            Stereo u(a, rate / 3), v(b, rate / 3);
            check(film ? difference(u.l, v.l) > .002 : u.l == v.l, "tension must follow membrane coupling");
        }
    }
}

void bends() {
    Dizi d;
    steady(d);
    d.midi(0x90, 69, 88);
    Stereo start(d, rate / 5);
    constexpr int ranges[]{2, 5, 12};
    for (int i = 0; i < 3; ++i) {
        d.setParameter(BendRange, float(i));
        for (int v : {0, 16383, 8192}) {
            d.midi(0xe0, v & 127, v >> 7);
            Stereo w(d, rate / 4);
            const double key = 69 + ranges[i] * (v - 8192) / 8192.;
            pitch(w.l, rate, rate / 16, rate / 4, hz(key), 7, "Pitch wheel " + std::to_string(key));
        }
    }
    d.setParameter(Tune, 0);
    auto low = Stereo(d, rate / 4);
    pitch(low.l, rate, rate / 10, rate / 4, hz(68.5), 6, "Tune down");
    d.setParameter(Tune, 1);
    auto high = Stereo(d, rate / 4);
    pitch(high.l, rate, rate / 10, rate / 4, hz(69.5), 6, "Tune up");
}

void noteLogic() {
    for (int art : {Normal, Trill, Tap, Turn, LinkSlide, BreathWave}) {
        Dizi a, b;
        for (auto d : {&a, &b}) {
            steady(*d);
            d->midi(0x90, 72, 89);
            Stereo z(*d, rate / 4);
            d->midi(0x90, 24 + art, 100);
        }
        a.midi(0x90, 74, 91);
        a.midi(0x80, 72, 0);
        b.midi(0x80, 72, 0);
        b.midi(0x90, 74, 91);
        Stereo x(a, rate / 4), y(b, rate / 4);
        check(x.l == y.l, "adjacent notes changed the slur with reversed MIDI order");
    }
    Dizi d;
    steady(d);
    d.midi(0x90, 23, 120); // Below the expanded 24–47 keyswitch range.
    d.midi(0x90, kMaxNote + 1, 120);
    check(d.soundingNote() < 0, "range guard");
    d.midi(0x91, 69, 88);
    Stereo first(d, rate / 4);
    d.midi(0x91, 76, 88);
    check(d.soundingNote() == 76, "last-note priority");
    Stereo second(d, rate / 4);
    check(rms(second.l, 0, rate / 100) > .2 * rms(first.l, rate / 8), "airflow through a slur");
    pitch(second.l, rate, rate / 12, rate / 4, hz(76), 7, "Legato");
    d.midi(0x91, 76, 0);
    check(d.soundingNote() == 69, "zero-velocity note-off should return to previous note");
    Stereo returned(d, rate / 4);
    pitch(returned.l, rate, rate / 12, rate / 4, hz(69), 7, "Legato return");
    d.midi(0xb1, 64, 127);
    d.midi(0x81, 69, 0);
    check(d.soundingNote() == 69 && rms(Stereo(d, rate / 4).l, rate / 8) > .01, "sustain latch");
    d.midi(0x91, 74, 96);
    d.midi(0xb1, 64, 0);
    check(d.soundingNote() == 74, "release pedal while holding another note");
    d.midi(0x81, 74, 0);
    check(d.soundingNote() == -1, "stale note after pedal release");
    for (int repeat = 0; repeat < 4; ++repeat)
        for (int k = kMinNote; k <= kMaxNote; ++k)
            d.midi(0x90, k, 90);
    for (int k = kMaxNote; k >= kMinNote; --k) {
        check(d.soundingNote() == k, "stacked note recovery");
        d.midi(0x80, k, 0);
    }
    check(d.soundingNote() < 0, "repeated notes left stuck");
    d.setParameter(Technique, Tap);
    d.midi(0x90, 74, 97);
    Stereo oldUnison(d, rate / 4);
    d.midi(0x90, 74, 88);
    Stereo newUnison(d, rate / 70);
    d.midi(0x80, 74, 0);
    Stereo tap(d, rate / 5);
    check(d.soundingNote() == 74 && rms(tap.l, rate / 10) > .02,
          "first release cut off overlapping tapped unison");
    d.midi(0x80, 74, 0);
    check(d.soundingNote() < 0, "held state after second unison release");
    // A trill written as three overlapping piano-roll notes may
    // return to the first pitch before its previous MIDI note-off.
    d.setParameter(Technique, Normal);
    d.midi(0x90, 74, 90);
    Stereo ua(d, rate / 20);
    d.midi(0x90, 76, 91);
    Stereo ub(d, rate / 20);
    d.midi(0x90, 74, 92);
    Stereo uc(d, rate / 80);
    d.midi(0x80, 74, 0);
    check(d.soundingNote() == 74, "first release cut off a re-struck pitch during a slur");
    d.midi(0x80, 76, 0);
    check(d.soundingNote() == 74, "interleaved legato note lost its pitch");
    d.midi(0x80, 74, 0);
    check(d.soundingNote() < 0, "interleaved notes did not clear");
    d.midi(0x90, 72, 92);
    d.midi(0xb0, 123, 0);
    check(d.soundingNote() < 0, "all notes off");
}

int amplitudeCycles(const Buffer& x) {
    constexpr int step = rate / 250;
    double lo = 1, hi = 0;
    std::vector<double> envelope;
    for (int i = rate / 10; i + step <= int(x.size()); i += step) {
        double e = rms(x, i, i + step);
        lo = std::min(lo, e);
        hi = std::max(hi, e);
        envelope.push_back(e);
    }
    int count = 0;
    bool up = false;
    for (double x : envelope) {
        if (!up && x > lo + .65 * (hi - lo)) {
            ++count;
            up = true;
        }
        if (x < lo + .35 * (hi - lo))
            up = false;
    }
    return count;
}

void techniques() {
    Buffer normal;
    constexpr int frames = rate * 3 / 4;
    for (int a = 0; a < ArtCount; ++a) {
        const std::string name(kArtNames[a]);
        Dizi switched, selected;
        steady(switched);
        steady(selected);
        switched.midi(0x90, 24 + a, 100);
        switched.midi(0x80, 24 + a, 0);
        check(switched.soundingArt() == a && switched.soundingNote() < 0, name + " keyswitch latch");
        selected.setParameter(Technique, float(a));
        switched.midi(0x90, 69, 88);
        selected.midi(0x90, 69, 88);
        Stereo w(switched, frames, 257), other(selected, frames, 64);
        check(w.l == other.l && w.r == other.r, name + " keyswitch, parameter or block-size mismatch");
        check(rms(w.l) > .01, name + " produced no sound");
        if (a == Normal)
            normal = w.l;
        else if (a != TailNote)
            check(difference(w.l, normal) > .003, name + " indistinguishable from Natural");
        auto verify = [&](int beginMs, int endMs, double key, double tolerance = 12.) {
            return pitch(w.l, rate, beginMs * 48, endMs * 48, hz(key), tolerance, name);
        };
        switch (a) {
        case Normal:
            verify(300, 700, 69);
            break;
        case Detached:
            check(rms(w.l, 0, 1200) > rms(normal, 0, 1200) * 1.5, name + " weak tongue attack");
            break;
        case DoubleTongue: {
            check(amplitudeCycles(w.l) >= 4 && amplitudeCycles(w.l) <= 10, name + " repetition rate");
            // Every phase wrap should alternate weaker and stronger strokes.
            double period = rate / (5.7 + 8.0 * kParams[Gesture].initial);
            auto stroke = [&](int i) { return rms(w.l, int((i + .2) * period), int((i + .58) * period)); };
            for (int i = 1; i <= 5; i += 2)
                check(stroke(i + 1) > 1.045 * stroke(i),
                      name + " missed alternating stroke " + std::to_string(i + 1));
            break;
        }
        case Flutter:
            check(amplitudeCycles(w.l) >= 14 && amplitudeCycles(w.l) <= 29, name + " oscillation rate");
            break;
        case Trill:
            verify(213, 258, 71, 24);
            verify(294, 330, 69, 24);
            break;
        case Tap:
            verify(80, 109, 67, 30);
            verify(150, 225, 69);
            break;
        case Grace:
            verify(31, 63, 71, 35);
            verify(150, 225, 69);
            break;
        case Scoop:
            verify(39, 66, 67, 42);
            verify(310, 550, 69);
            break;
        case Fall:
            verify(60, 108, 69, 28);
            verify(510, 730, 66);
            break;
        case Overblow:
            verify(310, 610, 81);
            break;
        case TripleTongue:
            check(amplitudeCycles(w.l) >= 4, name + " repetition");
            break;
        case HalfTrill:
            verify(213, 258, 70, 24);
            verify(294, 330, 69, 24);
            break;
        case Turn:
            verify(53, 75, 73, 42);
            verify(183, 373, 69);
            break;
        case RunUp:
            verify(38, 78, 57, 25);
            verify(605, 740, 69);
            break;
        case RunDown:
            verify(38, 78, 81, 25);
            verify(605, 740, 69);
            break;
        case TailNote: {
            switched.midi(0x80, 69, 0);
            Stereo tail(switched, rate / 4);
            pitch(tail.l, rate, 17 * 48, 51 * 48, hz(71), 31, name);
            check(rms(tail.l, rate / 5) < .001, name + " release duration");
            break;
        }
        }
        if (a == Trill || a == HalfTrill || a == WideTrill || a == RunUp || a == RunDown) {
            switched.midi(0x80, 69, 0);
            Stereo stopped(switched, rate / 3);
            check(rms(stopped.l, rate / 5) < 2.e-5, name + " finger impacts after release");
        }
        switched.midi(0xb0, 121, 0);
        check(switched.soundingArt() == Normal, "reset controllers should release keyswitch");
    }
}

void levelsAndRoom() {
    Dizi d;
    d.setParameter(Level, 0);
    d.midi(0x90, 69, 100);
    Stereo muted(d, rate / 4);
    check(rms(muted.l) == 0 && rms(muted.r) == 0, "output mute");
    d.setParameter(Level, .7f);
    d.setParameter(Room, .8f);
    for (int control : {7, 11}) {
        d.midi(0xb0, control, 127);
        Stereo loud(d, rate / 3);
        check(rms(loud.l, rate / 6) > .01, "restore level");
        check(difference(loud.l, loud.r) > .001, "wet output should have stereo width");
        d.midi(0xb0, control, 0);
        Stereo quiet(d, rate / 3);
        check(rms(quiet.l, rate / 6) < 1e-6 && rms(quiet.r, rate / 6) < 1e-6,
              "CC mute " + std::to_string(control));
        d.midi(0xb0, control, 127);
    }
    Stereo wet(d, rate / 3);
    d.midi(0x80, 69, 0);
    Stereo tail(d, rate * 3);
    check(rms(tail.l, rate / 3, rate / 2) > 1e-6 && rms(tail.r, rate / 3, rate / 2) > 1e-6,
          "missing room decay");
    check(rms(tail.l, rate * 5 / 2) == 0 && rms(tail.r, rate * 5 / 2) == 0, "room did not return to silence");
    d.midi(0x90, 74, 120);
    Stereo active(d, rate / 4);
    d.midi(0xb0, 120, 0);
    Stereo panic(d, rate / 4);
    check(d.soundingNote() < 0 && rms(panic.l) == 0 && rms(panic.r) == 0, "All Sound Off");
}

void breathShutoff() {
    for (int k : {62, 74, 86, 95}) {
        Dizi d;
        d.setParameter(Room, 0);
        d.midi(0x90, k, 124);
        Stereo start(d, rate / 4);
        d.midi(0xb0, 2, 0);
        Stereo quiet(d, rate * 3 / 4);
        check(rms(quiet.l, rate / 2) < 1.e-7, "Residual sound with zero breath");
        d.midi(0xb0, 2, 90);
        Stereo resume(d, rate / 4);
        check(rms(resume.l, rate / 6) > .01, "Breath recovery with held key");
    }
}
void inbreath() {
    for (int k : {67, 74, 81, 89}) {
        Dizi a, b;
        steady(a);
        steady(b);
        a.setParameter(Inhale, .71f);
        b.setParameter(Inhale, 0);
        for (int i = 0; i < 18; i++) {
            a.midi(0x90, k, 98);
            b.midi(0x90, k, 98);
            Stereo on(a, rate / 14), refOn(b, rate / 14);
            check(on.l == refOn.l, "inhalation during a tongued note");
            a.midi(0x80, k, 0);
            b.midi(0x80, k, 0);
            Stereo gap(a, rate / 22), refGap(b, rate / 22);
            check(gap.l == refGap.l, "inhalation between close repetitions");
        }
        a.midi(0x90, k, 98);
        b.midi(0x90, k, 98);
        Stereo x(a, rate), y(b, rate);
        a.midi(0x80, k, 0);
        b.midi(0x80, k, 0);
        Stereo stop(a, rate / 2), refStop(b, rate / 2);
        check(rms(stop.l, rate / 4) > .0001 && rms(refStop.l, rate / 4) < 1e-6, "inhalation control or rest");
        a.midi(0x90, k, 98);
        b.midi(0x90, k, 98);
        Stereo resume(a, rate / 6), expected(b, rate / 6);
        check(std::equal(resume.l.begin() + rate / 9, resume.l.end(), expected.l.begin() + rate / 9),
              "intake did not stop on the next note");
    }
}
void stress() {
    std::mt19937 rnd(4991);
    Dizi d;
    constexpr int controls[]{1,  2,  5,  7,  11, 12, 20, 21,  22,  23, 24,
                             25, 64, 71, 73, 74, 76, 91, 107, 108, 109, 110, 111, 112, 113, 114, kExcitationCC, 120, 121, 123};
    for (int sr : {22050, 32000, 39999, 40000, 44100, 48000, 79999, 80000, 88200, 96000, 192000}) {
        steady(d, 0, sr);
        for (int i = 0; i < kParamCount; ++i) {
            d.setParameter(i, std::numeric_limits<float>::quiet_NaN());
            check(d.getParameter(i) == kParams[i].initial, "invalid control recovery");
            d.setParameter(i, -100);
            check(d.getParameter(i) == 0, "low control clamp");
            d.setParameter(i, 100);
            check(d.getParameter(i) == kParams[i].maximum, "high control clamp");
        }
        for (int bound : {0, 1}) {
            d.reset();
            for (int i = 0; i < kParamCount; ++i)
                d.setParameter(i, bound * kParams[i].maximum);
            d.midi(0xe0, bound * 127, bound * 127);
            d.midi(0x90, bound ? kMaxNote : kMinNote, 127);
            Stereo e(d, sr / 7);
            check(bound ? rms(e.l) > .001 : rms(e.l) == 0, "extreme controls at " + std::to_string(sr));
        }
        d.reset();
        for (int j = 0; j < 900; ++j) {
            int index = int(rnd() % kParamCount);
            const float value = j % 3 == 0 ? float(rnd() & 1) : float(rnd() % 1001) * .001f;
            d.setParameter(index, value * kParams[index].maximum);
            int key = kMinNote + int(rnd() % (kMaxNote - kMinNote + 1));
            int b = int(rnd() % 128);
            switch (rnd() % 11) {
            case 0:
                d.midi(0xb0, controls[rnd() % std::size(controls)], b);
                break;
            case 1:
                d.midi(0xe0, rnd() % 128, b);
                break;
            case 2:
                d.midi(0xa0, key, b);
                break;
            case 3:
                d.midi(0xd0, b, 0);
                break;
            case 4:
                d.midi(0x90, 24 + (rnd() % ArtCount), 127);
                break;
            case 5:
            case 6:
                d.midi(0x80, key, b);
                break;
            default:
                d.midi(0x90, key, b);
                break;
            }
            Stereo audio(d, int(1 + rnd() % 257));
            check(d.soundingArt() >= 0 && d.soundingArt() < ArtCount, "invalid articulation");
        }
        d.midi(0xb0, 120, 0);
        check(rms(Stereo(d, 4096).l) == 0, "panic after stress");
    }
}

// The membrane drive must not follow the direct wind fader. A low output
// level keeps this linearity check below the limiter, even during attacks.
void independentWind() {
    for (int body : {0, 1, 2, 3}) {
        for (int art : {Normal, Detached, Flutter, RearFlutter}) {
            auto render = [&](int wind, int drive, int dimo, bool reset = false) {
                Dizi d;
                d.prepare(rate);
                d.setParameter(Body, float(body));
                d.setParameter(Technique, float(art));
                d.setParameter(Room, 0.f);
                d.setParameter(Level, .39f);
                d.setParameter(Dimo, dimo / 127.f);
                if (drive >= 0)
                    d.midi(0xb0, kExcitationCC, drive);
                if (reset)
                    d.midi(0xb0, 121, 0);
                d.midi(0xb0, mappedCC(Air), wind);
                d.midi(0x90, 74, 96);
                auto data = Stereo(d, 10513).l;
                d.midi(0x80, 74, 40);
                const auto tail = Stereo(d, 7021).l;
                data.insert(data.end(), tail.begin(), tail.end());
                return data;
            };
            const auto quiet = render(0, 61, 90);
            const auto full = render(127, 61, 90);
            check(full == render(61, -1, 90), "full wind reproduces the coupled path");
            check(full == render(61, 23, 90, true), "CC121 restores coupled wind");
            check(difference(quiet, full) > 1.e-5, "wind fader is audible");
            check(difference(quiet, render(0, 0, 90)) > 1.e-5, "excitation survives muted wind");
            check(difference(quiet, render(0, 61, 0)) > 1.e-5, "dimo survives muted wind");
            auto expected = quiet;
            for (size_t i = 0; i < expected.size(); ++i)
                expected[i] += (full[i] - quiet[i]) * (64.f / 127.f);
            check(difference(expected, render(64, 61, 90)) < 1.e-7, "only direct wind scales");
        }
    }
}

void benchmark() {
    using Clock = std::chrono::steady_clock;
    constexpr int n = 128;
    float l[n], r[n];
    for (int sr : {22050, 44100, 48000, 96000, 192000}) {
        Dizi d;
        d.prepare(sr);
        d.midi(0x90, 62, 100);
        for (int i = 0; i < 80; ++i)
            d.render(l, r, n);
        const int count = sr * 4 / n;
        std::vector<double> timings(count);
        for (auto& block : timings) {
            auto t = Clock::now();
            d.render(l, r, n);
            block = std::chrono::duration<double>(Clock::now() - t).count();
            inspect(l, n);
            inspect(r, n);
        }
        double seconds = 0;
        for (double t : timings)
            seconds += t;
        std::sort(timings.begin(), timings.end());
        double audioSeconds = double(count * n) / sr;
        std::printf("  %6d Hz  %6.1fx real time  %5.2f%% mean load  p95 %5.1f us / %.1f us\n", sr,
                    audioSeconds / seconds, 100 * seconds / audioSeconds, timings[95 * count / 100] * 1e6,
                    1.e6 * n / sr);
    }
}
} // namespace

int main() {
    try {
        std::puts("Base notes (vibrato and humanization disabled)");
        bodyTests();
        tuningTests();
        membrane();
        filmIsolation();
        independentWind();
        bends();
        noteLogic();
        techniques();
        levelsAndRoom();
        breathShutoff();
        inbreath();
        stress();
        std::puts("One active instrument, 128-frame render calls");
        benchmark();
        std::printf("DSP regression failures: %d\n", failures);
        return failures ? 1 : 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR  %s\n", e.what());
        return 1;
    }
}
