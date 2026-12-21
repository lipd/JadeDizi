// Black-box audio tests. Intervals, timing, dynamics and articulation are
// measured from floating-point audio, independent of internal finger states.
#include "Dizi.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <string>
#include <vector>

namespace {
using namespace jade;
using Row = std::vector<double>;
constexpr double tau = 6.283185307179586;
int rate = 48000, errors = 0, checks = 0;
double hz(double midi) {
    return 440 * std::exp2((midi - 69) / 12);
}
double note(double freq) {
    return 69 + 12 * std::log2(freq / 440);
}
double clamp(double y) {
    return std::clamp(y, 0., 1.);
}
int sample(double seconds) {
    return int(std::lround(rate * seconds));
}
void expect(bool ok, const std::string& msg) {
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAIL (%d Hz) %s\n", rate, msg.c_str());
        ++errors;
    }
}
void near(double y, double ref, double tolerance, const std::string& msg) {
    expect(std::abs(y - ref) < tolerance, msg + " observed " + std::to_string(y) + ", expected " +
                                              std::to_string(ref) + " +/- " + std::to_string(tolerance));
}
double percentile(Row x, double q) {
    if (x.empty())
        return -1.e9;
    size_t i = std::min(x.size() - 1, size_t(clamp(q) * x.size()));
    std::nth_element(x.begin(), x.begin() + i, x.end());
    return x.at(i);
}
double span(const Row& x) {
    return percentile(x, .90) - percentile(x, .10);
}
double speed(const Row& x, double dt, double lower, double upper) {
    // Frequency of the strongest AC component of an observed trajectory.
    const double mean = std::accumulate(x.begin(), x.end(), 0.) / x.size();
    double top = -1, rateHz = 0;
    Row w = x;
    for (size_t i = 0; i < x.size(); i++)
        w[i] = (x[i] - mean) * (.5 - .5 * std::cos(tau * i / (x.size() - 1)));
    for (double r = lower; r < upper; r += .025) {
        double a = std::cos(tau * r * dt), b = std::sin(tau * r * dt), c = 1, s = 0, p = 0, u = 0;
        for (double v : w) {
            p += v * c;
            u += v * s;
            double z = a * c - b * s;
            s = b * c + a * s;
            c = z;
        }
        if (p * p + u * u > top) {
            top = p * p + u * u;
            rateHz = r;
        }
    }
    return rateHz;
}
struct Wave {
    std::vector<float> data;
    void append(Dizi& d, double seconds) {
        int n = sample(seconds), i = int(data.size());
        data.resize(i + n);
        for (int j = 0; j < n; j += 113)
            d.render(data.data() + i + j, nullptr, std::min(113, n - j));
        for (int j = i; j < i + n; j++)
            if (!std::isfinite(data[j]) || std::abs(data[j]) > .978f) {
                expect(false, "nonfinite or excessive output");
                break;
            }
    }
    double level(double t, double len = .008) const {
        int a = std::max(0, sample(t - len * .5));
        int b = std::min(int(data.size()), sample(t + len * .5));
        double e = 1.e-19;
        for (int k = a; k < b; k++)
            e += double(data[k]) * data[k];
        return 10 * std::log10(e / std::max(1, b - a));
    }
    double f0(double t, double key = 74, double len = .018, double radius = 5.3) const {
        int a = sample(t - len * .5), b = sample(t + len * .5);
        if (a < 0 || b > int(data.size()) || level(t, len) < -66)
            return -100;
        // A local Hann window and coherent projection around the expected
        // register. Coarse search in Hz, then refine the strongest peak.
        Row w(b - a);
        for (int j = a; j < b; ++j)
            w[j - a] = data[j] * (1. - std::cos(tau * (j - a) / (b - a - 1)));
        auto power = [&](double f) {
            double c = 2. * std::cos(tau * f / rate), s1 = 0, s2 = 0;
            for (double x : w) {
                double y = x + c * s1 - s2;
                s2 = s1;
                s1 = y;
            }
            return s1 * s1 + s2 * s2 - c * s1 * s2;
        };
        double lo = hz(key - radius), hi = hz(key + radius), best = 0, p = -1;
        for (double f = lo; f <= hi; f += 13.) {
            double e = power(f);
            if (e > p) {
                p = e;
                best = f;
            }
        }
        for (double step = 6.5; step > .025; step *= .5) {
            double l = power(best - step), r = power(best + step);
            if (l > p && l >= r) {
                p = l;
                best -= step;
            } else if (r > p) {
                p = r;
                best += step;
            }
        }
        return note(best);
    }
    Row contour(double t, double end, double step = .005, double key = 74) const {
        Row y;
        for (; t < end; t += step)
            y.push_back(f0(t, key, .014));
        return y;
    }
    Row pressure(double t, double end, double step = .0025) const {
        Row y;
        for (; t < end; t += step)
            y.push_back(level(t));
        return y;
    }
    double relativeHarmonic(double t, double key, int harmonic) const {
        double fund = hz(f0(t, key, .047, .71));
        auto power = [&](double f) {
            double a = 0, b = 0;
            int n = sample(.044), start = sample(t) - n / 2;
            for (int i = 0; i < n; i++) {
                double phase = tau * i * f / rate;
                double value = data.at(start + i) * (.5 - .5 * std::cos(tau * i / (n - 1)));
                a += value * std::cos(phase);
                b += value * std::sin(phase);
            }
            return a * a + b * b + 1.e-20;
        };
        return 10. * std::log10(power(harmonic * fund) / power(fund));
    }
    Row pulses(double duration) const {
        Row x = pressure(0, duration, .0015), out;
        double high = percentile(x, .93);
        bool open = false;
        for (int i = 0; i < int(x.size()); i++) {
            if (!open && x[i] > high - 8.) {
                open = true;
                out.push_back(i * .0015);
            }
            if (x[i] < high - 14.)
                open = false;
        }
        return out;
    }
};
void set(Dizi& d, int body = 3) {
    d.prepare(rate);
    d.setParameter(Body, body);
    d.setParameter(Human, 0);
    d.setParameter(Room, 0);
    d.setParameter(Breath, .735f);
    d.setParameter(Air, .31f);
    d.setParameter(Vibrato, 0);
    d.setParameter(Inhale, 0);
}
void trigger(Dizi& d, int style, int n = 74, int v = 97) {
    d.midi(0x90, 24 + style, 51);
    d.midi(0x80, 24 + style, 0);
    d.midi(0x90, n, v);
}
Wave render(int style, double duration = .55, int depth = 64, int pace = 64, int n = 74,
            double release = .15) {
    Dizi d;
    set(d);
    d.midi(0xb0, 20, pace);
    d.midi(0xb0, 21, depth);
    trigger(d, style, n);
    Wave w;
    w.append(d, duration);
    d.midi(0x80, n, 0);
    w.append(d, release);
    return w;
}
void trills() {
    for (auto q : std::array<std::array<int, 3>, 5>{{{Trill, 64, 2},
                                                     {HalfTrill, 64, 1},
                                                     {WideTrill, 15, 3},
                                                     {WideTrill, 65, 4},
                                                     {WideTrill, 118, 5}}}) {
        Wave w = render(q[0], 1.13, q[1]);
        Row x = w.contour(.13, 1.115, .005, 76);
        near(percentile(x, .16), 74, .14, "trill lower pitch");
        near(percentile(x, .83), 74 + q[2], .17, "trill auxiliary pitch");
        near(speed(x, .005, 3, 12), 7.02, .22, "trill rate");
        double duty = std::count_if(x.begin(), x.end(), [&](double y) { return y > 74 + q[2] / 2.; }) /
                      double(x.size());
        near(duty, .55, .125, "trill duty cycle");
    }
    for (int p : {0, 127}) {
        auto x = render(Trill, 1.34, 64, p).contour(.15, 1.33);
        near(speed(x, .005, 3, 12), p ? 10.1 : 3.9, .24, "CC20 trill range");
    }
}
void ornaments() {
    auto t = render(Turn);
    near(t.f0(.032, 76, .014), 76, .35, "turn first step");
    near(t.f0(.061, 78, .014), 78, .34, "turn second step");
    near(t.f0(.094, 76, .013), 76, .32, "turn return");
    near(t.f0(.15), 74, .17, "turn arrival");
    for (int depth : {0, 64, 127}) {
        auto a = render(Tap, .46, depth);
        int delta = depth == 0 ? 1 : depth == 64 ? 2 : 3;
        near(a.f0(.048), 74, .21, "lower mordent start");
        near(a.f0(.086), 74 - delta, .31, "lower mordent excursion");
        near(a.f0(.137), 74, .23, "lower mordent release");
        auto b = render(ShortTurn, .39, depth, 64, 71);
        near(b.f0(.032, 72, .014), depth == 127 ? 73 : 72, .31, "upper neighbor and fingering");
        near(b.f0(.107, 71), 71, .18, "upper neighbor return");
    }
    // At degree 1 of this fingering the lower neighbor is a semitone.
    near(render(Tap, .51, 64, 64, 72).f0(.087, 71), 71, .27, "diatonic lower neighbor");
    for (int a : {Tap, ShortTurn, Turn}) {
        Dizi d;
        set(d);
        Wave y;
        trigger(d, Normal);
        y.append(d, .25);
        d.midi(0x90, 24 + a, 90);
        y.append(d, .060);
        near(y.f0(.285), 74, .1, "keyswitch changed the previous note");
        d.midi(0x90, 74, 96);
        y.append(d, .015);
        d.midi(0x80, 74, 0);
        y.append(d, .25);
        near(y.f0(.331, 74, .012), a == Tap ? 72 : 76, .49, "overlapping unison ornament");
        near(y.f0(.49), 74, .13, "same-key return to held pitch");
        d.midi(0x80, 74, 0);
        y.append(d, .3);
        expect(y.level(.84, .04) < -85., "stuck repeated unison");
    }
}
void chop() {
    for (int pace : {0, 64, 127}) {
        auto w = render(Chop, .35, 63, pace);
        double time = pace == 0 ? .088 : pace == 64 ? .0497 : .033;
        double pre = w.f0(time - .014, 78, .014), post = w.f0(time + .033);
        near(pre, 78.21, .49, "chop initial fingering");
        near(post, 74, .43, "chop landing");
        double contrast = w.level(time - .014) - w.level(time + .035);
        expect(contrast > 4 && contrast < 19, "chop failed to withdraw pressure");
        double land = 0;
        for (double t = .02; t < .15; t += .002)
            if (w.f0(t, 76, .013) < 76.) {
                land = t;
                break;
            }
        near(land, time, .014, "chop motion timing");
        expect(w.level(.317, .06) < -91, "chop continued when held");
    }
    auto small = render(Chop, .012, 64, 64, 74, .35);
    near(small.f0(.093), 74, .39, "short key should complete the chop");
    for (auto z : std::array<std::array<int, 2>, 3>{{{15, 71}, {64, 72}, {113, 78}}}) {
        auto w = render(Chop, .234, z[0], 31, 67);
        near(w.f0(.039, z[1]), z[1] + .1, .44, "CC21 duoyin upper position");
        near(w.f0(.098, 67), 67, .48, "CC21 duoyin destination");
    }
}
void vibrato() {
    for (int style : {BreathWave, FingerWave}) {
        auto w = render(style, 1.32);
        auto level = w.pressure(.245, 1.29);
        auto pitch = w.contour(.245, 1.29);
        double am = span(level), fm = 100 * span(pitch);
        const double target = style == FingerWave ? 6.22 : 5.50;
        near(speed(level, .0025, 2, 10), target, .19, "vibrato AM rate");
        near(speed(pitch, .005, 2, 10), target, .19, "vibrato FM rate");
        expect(fm > 14 && fm < 44, "vibrato excursion");
        if (style == BreathWave)
            expect(am > 2.9 && am < 6.1, "breath wave changes volume");
        else
            expect(am > .53 && am < 3.1, "finger wave volume");
        double soft = span(render(style, .9, 9).contour(.25, .88));
        double strong = span(render(style, .9, 115).contour(.25, .88));
        expect(strong > 2.2 * soft, "CC21 no vibrato depth change");
        if (rate == 48000)
            std::printf("  %-18s AM %4.2f dB  FM %4.1f cents\n", kArtNames[style], am, fm);
    }
}
void tongues() {
    auto single = render(Detached, .14);
    expect(single.pulses(.27).size() == 1, "one note should have one tongue stroke");
    for (int pass : {-1, 0, 1, 2}) {
        double beat = 1. / (5.7 + 8 * 64. / 127.);
        auto t = render(pass < 0 ? DoubleTongue : TripleTongue, 1.55, pass == 0 ? 14 : pass == 2 ? 108 : 63);
        auto pulses = t.pulses(1.55);
        expect(pulses.size() >= 10, "not enough tongue strokes");
        for (size_t j = 0; j + 1 < pulses.size(); j++) {
            bool held = (pass == 1 && j % 3 == 0) || (pass == 2 && j % 3 == 2);
            near((pulses[j + 1] - pulses[j]) / beat, held ? 2 : 1, .26, "tongue syllable duration");
        }
        if (rate == 48000)
            std::printf("  %-18s pattern %s, %zu strokes in 1.55 s\n",
                        pass < 0 ? "Double tongue" : "Triple tongue",
                        pass < 0    ? "1+1"
                        : pass == 0 ? "1+1+1"
                        : pass == 1 ? "2+1+1"
                                    : "1+1+2",
                        pulses.size());
    }
    for (int art : {Flutter, RearFlutter}) {
        for (int pace : {0, 64, 127}) {
            auto w = render(art, 1.08, 67, pace);
            auto l = w.pressure(.17, 1.05, .0015);
            double r = art == Flutter ? 26. + 20. * pace / 127. : 22. + 14. * pace / 127.;
            near(speed(l, .0015, 18, 50), r, .55, "tongue roll rate");
            expect(span(l) > 1.1 && span(l) < 7.0, "tongue roll AM extent");
            if (rate == 48000 && pace == 64)
                std::printf("  %-18s %.2f Hz  AM %.2f dB\n", kArtNames[art], speed(l, .0015, 18, 50),
                            span(l));
        }
    }
}
void simultaneous() {
    for (int pace : {19, 95}) {
        Dizi d;
        set(d, 1);
        Wave w;
        d.midi(0xb0, 20, 41);
        d.midi(0xb0, 31, pace);
        d.midi(0xb0, 30, 124);
        trigger(d, HalfTrill, 83);
        w.append(d, 1.18);
        auto contour = w.contour(.15, 1.16, .005, 83.);
        auto amp = w.pressure(.15, 1.16, .0015);
        const double expected = 26. + 20. * pace / 127.;
        double finger = speed(contour, .005, 3., 11.);
        double tongue = speed(amp, .0015, expected - 2., expected + 2.);
        near(finger, 3.9 + 6.2 * 41. / 127., .30, "finger clock over a rolled tongue");
        near(tongue, expected, .64, "tongue clock over a semitone trill");
        expect(span(contour) > .79 && span(contour) < 1.42, "trill amplitude during simultaneous roll");
        d.midi(0xb0, 28, 0);
        w.append(d, .66);
        near(speed(w.pressure(1.29, 1.83, .0015), .0015, 20., 50.), expected, .55,
             "flutter stopped when the finger released");
        expect(span(w.contour(1.29, 1.83, .005, 83)) < .41, "fingering persisted after trill stopped");
        d.midi(0xb0, 30, 0);
        w.append(d, .34);
        expect(span(w.pressure(1.99, 2.17, .0015)) < 1.3, "roll did not stop");
        d.midi(0x80, 83, 64);
        w.append(d, .3);
        expect(w.level(2.45, .035) < -86, "roll never released");
        if (rate == 48000)
            std::printf("  Simultaneous: fingers %.2f Hz, tongue %.2f Hz\n", finger, tongue);
    }
    auto single = [&](int side, bool change) {
        Dizi d;
        set(d, 1);
        Wave w;
        d.midi(0xb0, 29, side);
        trigger(d, Detached, 84);
        w.append(d, .001);
        if (change)
            d.midi(0xb0, 29, 127 - side);
        w.append(d, .062);
        d.midi(0x80, 84, 64);
        w.append(d, .126);
        return w;
    };
    Wave tu = single(0, false), ku = single(127, false);
    expect(tu.data == single(0, true).data && ku.data == single(127, true).data,
           "CC29 changed the attack in progress");
    expect(tu.level(.014, .013) > ku.level(.014, .013) + .5,
           "dorsal tongue has the same attack as a tip stroke");
    for (auto* w : {&tu, &ku}) {
        near(w->f0(.045, 84.), 84, .19, "pitched tongue lost the target");
        expect(w->level(.177, .012) < -72, "tongue syllable did not release");
    }
    for (int ctl : {29, 30, 31}) {
        Dizi a, b;
        set(a, 1);
        set(b, 1);
        a.midi(0xb0, ctl, 124);
        a.midi(0xb0, 121, 0);
        if (ctl == 31)
            for (auto* t : {&a, &b})
                t->midi(0xb0, 30, 126);
        int art = ctl == 29 ? Detached : Normal;
        trigger(a, art, 83);
        trigger(b, art, 83);
        Wave one, two;
        one.append(a, .3);
        two.append(b, .3);
        expect(one.data == two.data, "controller reset left a tongue assignment armed");
    }
}

void slides() {
    auto a = render(Scoop, .69), b = render(Fall, .89), c = render(ReturnSlide, .82);
    near(a.f0(.044), 71.87, .43, "slide from below");
    near(a.f0(.573), 74, .14, "slide from below arrival");
    near(b.f0(.08), 74, .14, "fall starting tone");
    near(b.f0(.718), 71, .25, "fall arrival");
    near(c.f0(.25), 71.5, .27, "return bend bottom");
    near(c.f0(.61), 74, .15, "return bend final");
    auto landing = [&](int vel) {
        Dizi d;
        set(d);
        trigger(d, Normal, 74, 97);
        Wave w;
        w.append(d, .362);
        trigger(d, LinkSlide, 72, vel);
        w.append(d, .015);
        d.midi(0x80, 74, 0);
        w.append(d, .656);
        near(w.f0(.936, 72), 72, .185, "soft landing stayed in tune");
        return w.level(.931, .04) - w.level(.298, .04);
    };
    auto carried = landing(97), retreat = landing(74);
    expect(carried > -4. && retreat < carried - 7., "link slide pressure ignored destination accent");
    for (bool up : {false, true}) {
        double earlier = -1;
        for (float glide : {.16f, .55f, .89f}) {
            Dizi d;
            set(d);
            d.setParameter(Glide, glide);
            int first = up ? 74 : 78, last = up ? 78 : 74;
            Wave w;
            trigger(d, Normal, first);
            w.append(d, .24);
            trigger(d, LinkSlide, last);
            w.append(d, .019);
            d.midi(0x80, first, 0);
            w.append(d, 1.11);
            double start = 0, stop = 0, prev = 0;
            bool monotonous = true, continuous = true;
            for (double t = .25; t < 1.30; t += .0075) {
                double value = (w.f0(t, 76, .016) - first) / (last - first);
                if (value > .15 && start == 0)
                    start = t;
                if (value > .85 && stop == 0)
                    stop = t;
                monotonous &= value >= prev - .052;
                prev = value;
                continuous &= w.level(t) > -46;
            }
            expect(continuous && monotonous, "link slide pressure or pitch jump");
            near(w.f0(1.32, 76.), last, .14, "link slide final pitch");
            expect(start && stop && stop - start > earlier + .05, "portamento time should grow with CC5");
            earlier = stop - start;
            if (rate == 48000 && up)
                std::printf("  Link slide         knob %.2f  15-85 percent %.0f ms\n", glide, 1000 * earlier);
        }
    }
}
void heldGestures() {
    for (int style = 0; style < ArtCount; style++) {
        Dizi d;
        set(d);
        d.midi(0xb0, 28, 24 + Chop);
        expect(d.soundingArt() == Normal && d.soundingNote() == -1, "an idle ornament must not latch");
        trigger(d, Normal);
        Wave w;
        w.append(d, .300);
        d.midi(0xb0, 28, 24 + style);
        w.append(d, .52);
        expect(d.soundingNote() == 74 && d.soundingArt() == style, "live ornament on an existing key");
        if (style == Tap)
            near(w.f0(.324), 72, .38, "live tap");
        if (style == Turn)
            near(w.f0(.338, 77), 78, .44, "live turn");
        if (style == BreathWave)
            expect(span(w.pressure(.49, .80)) > 2.5, "live breath wave");
        if (style == Trill)
            expect(span(w.contour(.46, .80)) > 1.6, "live trill");
        if (style == Flutter)
            near(speed(w.pressure(.404, .80, .0015), .0015, 18, 53), 36., 1.2, "live flutter");
        if (style == Chop)
            expect(w.level(.685, .05) < -81., "live duoyin did not close");
        if (style != Detached && style != Chop && style != DoubleTongue && style != TripleTongue) {
            for (double at = .297; at < .32; at += .004)
                expect(w.level(at, .008) > -52., "unexpected new attack or gap switching within one breath");
        }
        d.midi(0xb0, 28, 0);
        w.append(d, .27);
        near(w.f0(.984), 74, .18, "end the temporary gesture on the same note");
        expect(d.soundingArt() == Normal && d.soundingNote() == 74, "stop an in-note ornament");
        d.midi(0xb0, 28, 24 + style);
        w.append(d, .04);
        d.midi(0x90, 76, 95);
        d.midi(0x80, 74, 0);
        w.append(d, .25);
        expect(d.soundingArt() == Normal && d.soundingNote() == 76,
               "temporary gesture leaked into next note");
        near(w.f0(1.322), 76, .20, "target after a live gesture");
        d.midi(0x80, 76, 0);
        w.append(d, .30);
        expect(w.level(1.644, .020) < -88., "live ornament release");
    }
}
void releaseSpeed() {
    {
        Dizi d;
        set(d);
        trigger(d, Normal, 74);
        Wave w;
        w.append(d, .31);
        d.midi(0xe0, 127, 127);
        w.append(d, .143);
        d.midi(0x80, 74, 0);
        d.midi(0xe0, 0, 64);
        w.append(d, .273);
        trigger(d, Normal, 74);
        w.append(d, .217);
        near(w.f0(.42, 76), 76, .15, "pitch wheel maximum");
        near(w.f0(.49, 76), 76, .22, "stored ringing pitch after wheel recentre");
        near(w.f0(.90, 74), 74, .13, "wheel recentered before next note");
    }
    for (int body = 0; body < kBodyCount; body++) {
        const int key = baseNote(body) + 5;
        auto tail = [=](int velocity, int status = 0x80) {
            Dizi d;
            set(d, body);
            trigger(d, Normal, key);
            Wave initial;
            initial.append(d, .61);
            d.midi(status, key, velocity);
            Wave released;
            released.append(d, .34);
            return released;
        };
        auto slow = tail(1), regular = tail(64), fast = tail(127);
        expect(regular.data == tail(0).data, "note-off zero falls back to neutral");
        expect(regular.data == tail(0, 0x90).data, "implicit zero-velocity note-off");
        expect(slow.level(.056, .014) > regular.level(.056, .014) + 1.6, "gentle release pressure");
        expect(fast.level(.056, .014) < regular.level(.056, .014) - 3., "quick release pressure");
        expect(slow.level(.263, .066) < -85., "long release should end in silence");
    }
}
void breathContinuity() {
    for (int body = 0; body < kBodyCount; body++) {
        const int key = baseNote(body) + 5;
        auto depth = [&](double gap, int interval = 2, int style = Normal) {
            Dizi d;
            set(d, body);
            trigger(d, Normal, key);
            Wave w;
            w.append(d, .448);
            d.midi(0x80, key, 0);
            if (gap > 0.)
                w.append(d, gap);
            trigger(d, style, key + interval);
            w.append(d, .14);
            double v = .5 * (w.level(.389, .035) + w.level(.533 + gap, .035));
            double dip = 0;
            for (double u = .447; u < .478 + gap; u += .002)
                dip = std::max(dip, v - w.level(u, .010));
            return dip;
        };
        double joined = depth(0.), clearance = depth(.005), normal = depth(.011), rest = depth(.075);
        expect(std::abs(joined - clearance) < 3., "5 ms clearance caused a fresh attack");
        expect(normal < 10.5, "11 ms clearance interrupted the stream");
        expect(rest - normal > 7., "intentional rest lost its separation");
        expect(depth(.005, 0) > clearance + 2.2, "repeated notes erroneously tied");
        if (rate == 48000)
            std::printf("  %-18s  0/5/11/75 ms dip  %.1f  %.1f  %.1f  %.1f dB\n", kBodyNames[body], joined,
                        clearance, normal, rest);
    }
}
void phraseDetails() {
    Dizi flute;
    set(flute);
    Wave pressure;
    flute.midi(0xb0, 13, 0);
    trigger(flute, Normal);
    pressure.append(flute, .37);
    flute.midi(0xb0, 13, 64);
    pressure.append(flute, .37);
    flute.midi(0xb0, 13, 127);
    pressure.append(flute, .37);
    flute.midi(0xb0, 121, 0);
    pressure.append(flute, .37);
    double a = pressure.relativeHarmonic(.31, 74, 2), b = pressure.relativeHarmonic(.66, 74, 2);
    double c = pressure.relativeHarmonic(1.01, 74, 2), d = pressure.relativeHarmonic(1.38, 74, 2);
    expect(a + 5 < b && b + 2 < c, "CC13 should alter the second partial of a sustained note");
    near(b, d, 1.25, "CC121 did not return the embouchure to neutral");
    for (double t : {.31, .66, 1.01, 1.38})
        near(pressure.f0(t), 74, .13, "CC13 changed tonic");

    auto drop = [](int spacing, bool after) {
        Dizi x;
        set(x, 1);
        Wave w;
        x.midi(0xb0, 20, 64);
        x.midi(0xb0, 21, 58);
        x.midi(0xb0, 5, spacing);
        trigger(x, Chop, 88, 104);
        w.append(x, .018);
        if (after)
            x.midi(0xb0, 5, 0);
        w.append(x, .271);
        return w;
    };
    auto together = drop(0, false), apart = drop(109, false), latched = drop(109, true);
    auto count = [](const Wave& x) {
        int n = 0;
        for (double t = .014; t < .108; t += .002) {
            const double p = x.f0(t, 92.5, .009, 6.2);
            if (p > 89.1 && p < 96.3)
                n++;
        }
        return n;
    };
    int x = count(together), y = count(apart);
    expect(y > x + 6, "spread chop has no intermediate finger positions");
    near(apart.f0(.095, 88), 88, .52, "spread chop missed destination");
    expect(apart.data == latched.data, "CC5 changed an already moving chop");
    expect(apart.level(.268, .021) < -82, "spread chop continued when held");

    Dizi roll;
    set(roll, 1);
    Wave slide;
    roll.midi(0xb0, 30, 111);
    roll.midi(0xb0, 31, 52);
    roll.midi(0xb0, 5, 105);
    trigger(roll, Normal, 84);
    slide.append(roll, .34);
    trigger(roll, LinkSlide, 81);
    roll.midi(0x80, 84, 74);
    slide.append(roll, 1.12);
    near(slide.f0(.276, 84), 84, .24, "roll slide origin");
    near(slide.f0(1.30, 81), 81, .25, "roll slide destination");
    auto levels = slide.pressure(.27, 1.39, .001);
    near(speed(levels, .001, 22., 49.), 26 + 20. * 52 / 127., .42, "roll lost during slide");
    expect(span(slide.pressure(.97, 1.42, .0015)) > 1.54, "roll depth after slide");
    if (rate == 48000)
        std::printf("  CC13 H2 %4.1f / %4.1f / %4.1f dB, chop transit %d / %d ms\n", a, b, c, 2 * x, 2 * y);
}
void controllers() {
    Dizi d;
    set(d);
    for (int cc : {1, 2, 5, 12, 20, 21, 22, 23, 24, 25, 71, 73, 74, 76, 91}) {
        int p = paramForCC(cc);
        expect(p >= 0 && p < kParamCount, "unmapped CC");
        for (int k = 0; k < 128; k++)
            if (ccByte(p, ccValue(p, k)) != k) {
                expect(false, "controller round trip");
                break;
            }
    }
    d.midi(0xb0, 2, 0);
    trigger(d, Normal);
    Wave w;
    w.append(d, .25);
    expect(w.level(.12, .23) < -100, "zero breath before first note");
    d.midi(0xb0, 2, 102);
    w.append(d, .26);
    expect(w.level(.42) > -31, "CC2 positive pressure");
    expect(d.fingerPitch() > 73.25 && d.fingerPitch() < 74.75 && d.airflow() > .35,
           "live fingering or breath state");
    d.midi(0xb0, 120, 0);
    expect(d.fingerPitch() < 0 && d.airflow() == 0 && d.soundingNote() < 0, "panic should clear live state");
    for (int input : {0, 90}) {
        Dizi a;
        set(a);
        a.midi(0xb0, 22, input);
        trigger(a, Normal);
        Wave q;
        q.append(a, 2.1);
        a.midi(0x80, 74, 0);
        q.append(a, .95);
        expect(input ? q.level(2.349, .115) > -73 : q.level(2.349, .115) < -82, "inhalation control");
        expect(q.level(2.94, .06) < -97, "inhalation did not end");
    }
}
} // namespace
int main() {
    for (int sr : {44100, 48000, 96000}) {
        rate = sr;
        int start = errors;
        std::printf("Audio articulation tests at %d Hz\n", sr);
        trills();
        ornaments();
        chop();
        vibrato();
        tongues();
        simultaneous();
        slides();
        heldGestures();
        releaseSpeed();
        breathContinuity();
        phraseDetails();
        controllers();
        std::printf("  %d failures\n", errors - start);
    }
    std::printf("Playback checks: %d, failures: %d\n", checks, errors);
    return errors == 0 ? 0 : 1;
}
