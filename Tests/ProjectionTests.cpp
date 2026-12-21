// Check the neutral pose and the 2.1 performance controls across block sizes.
#include "Dizi.h"
#include "Jet.h"
#include "Projection.h"
#include "Rebound.h"
#include "Voicing.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
using namespace jade;
#define REQUIRE(x)                                                                                           \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "failed at line %d: %s\n", __LINE__, #x);                                   \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (false)
struct Buffer {
    std::vector<float> l, r;
    explicit Buffer(int n) : l(n), r(n) {}
    void same(const Buffer& other) const {
        REQUIRE(l.size() == other.l.size() && r.size() == other.r.size());
        REQUIRE(std::memcmp(l.data(), other.l.data(), sizeof(float) * l.size()) == 0);
        REQUIRE(std::memcmp(r.data(), other.r.data(), sizeof(float) * r.size()) == 0);
    }
    double rms() const {
        double sum = 0.;
        for (const auto* channel : {&l, &r})
            for (double v : *channel) {
                REQUIRE(std::isfinite(v) && std::abs(v) < .978);
                sum += v * v;
            }
        return std::sqrt(sum / (2 * l.size()));
    }
    double residual(const Buffer& b) const {
        double sum = 0.;
        for (size_t j = 0; j < l.size(); ++j) {
            const double delta = l[j] - b.l[j];
            sum += delta * delta;
        }
        return std::sqrt(sum / l.size()) / rms();
    }
};
template <class Instrument> Buffer passage(int sr, int block, int extremes = -1) {
    Instrument d;
    d.prepare(sr);
    int length = sr / 8 + 37;
    Buffer wave(length * ArtCount);
    int frame = 0;
    for (int art = 0; art < ArtCount; ++art) {
        d.midi(0xb0, 26, art % 4);
        d.midi(0x90, 24 + art, 88);
        auto pose = [&](int half) {
            if (extremes < 0)
                return;
            for (int j = 0; j < detailCount; ++j)
                d.midi(0xb0, detailCC[j],
                       extremes == 0 ? PlayingDetail{}.value[j]
                                     : 127 * (extremes == 1   ? 0
                                              : extremes == 2 ? 1
                                                              : (half + j + art) % 2));
        };
        pose(0);
        d.midi(0xb0, 74, art % 2 ? 127 : 35);
        d.midi(0xb0, 2, art % 3 ? 96 : 127);
        d.midi(0xb0, 25, art % 5 ? 90 : 127);
        const int key = baseNote(art % 4) + art % 20;
        d.midi(0x90, key, 95 + art);
        auto run = [&](int frames) {
            while (frames > 0) {
                const int n = std::min(block, frames);
                d.render(wave.l.data() + frame, wave.r.data() + frame, n);
                frame += n;
                frames -= n;
            }
        };
        int a = length / 3, b = length / 2;
        run(a);
        pose(1);
        run(b);
        d.midi(0x80, key, 0);
        run(length - a - b);
    }
    REQUIRE(frame == int(wave.l.size()) && wave.rms() > .002);
    return wave;
}
Buffer note(int cc, int b, Art art, int key = 79) {
    Dizi d;
    d.prepare(48000);
    d.setParameter(Room, 0);
    d.midi(0x90, 24 + art, 84);
    if (cc == 16)
        d.midi(0xb0, 15, 100);
    if (cc == 17)
        d.midi(0xb0, 18, 8);
    d.midi(0xb0, cc, b);
    if (detailIndex(cc) >= 0)
        REQUIRE(d.detail().value[detailIndex(cc)] == b);
    else
        REQUIRE(cc == 86 || cc == 87 || cc == 89 || cc == 90 || cc == 102 || cc == 103);
    d.midi(0x90, key, 99);
    Buffer wave(24539);
    d.render(wave.l.data(), wave.r.data(), 21001);
    d.midi(0x80, key, 0);
    d.render(wave.l.data() + 21001, wave.r.data() + 21001, 3538);
    REQUIRE(wave.rms() > .005);
    return wave;
}
void breathing(int sr) {
    Dizi d;
    d.prepare(sr);
    auto pass = [&](int cc, int ms) {
        Buffer w(sr * ms / 1000);
        d.midi(0xb0, 80, cc);
        d.render(w.l.data(), w.r.data(), int(w.l.size()));
        REQUIRE(d.fingerPitch() == -1 && d.soundingNote() == -1);
        return w.rms();
    };
    d.midi(0xb0, 91, 0);
    d.midi(0xb0, 22, 0);
    REQUIRE(pass(127, 810) == 0.0);
    d.midi(0xb0, 22, 127);
    REQUIRE(pass(103, 300) == 0.0); // no new attack while held
    pass(0, 20);
    double soft = pass(38, 970);
    REQUIRE(soft > 1e-6);
    REQUIRE(pass(112, 420) < 1e-8);
    pass(0, 20);
    REQUIRE(pass(116, 920) > soft * 2);
    d.midi(0xb0, 120, 0);
    d.midi(0xb0, 91, 0);
    REQUIRE(pass(127, 370) > 1e-5);
    d.midi(0xb0, 120, 0);
    REQUIRE(pass(0, 130) == 0);
    d.midi(0xb0, 2, 0);
    REQUIRE(pass(127, 930) == 0.0);
    auto underNote = [&](Art a, bool draw) {
        d.reset();
        d.setParameter(Technique, a);
        d.midi(0x90, 77, 105);
        d.render(nullptr, nullptr, sr / 16);
        if (a == Chop)
            d.midi(0x80, 77, 0);
        d.midi(0xb0, 104, 30);
        if (draw)
            d.midi(0xb0, 80, 95);
        Buffer w(sr);
        d.render(w.l.data(), w.r.data(), sr);
        return w;
    };
    for (auto a : {Normal, Chop})
        underNote(a, false).same(underNote(a, true));
}
// Explicit breaths are performed at rest. The shape is latched on the
// trigger and does not follow the knobs during the air intake.
Buffer intake(int sr, int length, int mouth, int teeth, bool restore, int block = 317) {
    Dizi d;
    d.prepare(sr);
    d.setParameter(Room, 0);
    d.midi(0xb0, 22, 109);
    d.midi(0xb0, 2, 93);
    d.midi(0xb0, 104, length);
    d.midi(0xb0, 105, mouth);
    d.midi(0xb0, 106, teeth);
    d.midi(0xb0, 80, 96);
    if (restore) {
        d.midi(0xb0, 104, 0);
        d.midi(0xb0, 105, 64);
        d.midi(0xb0, 106, 64);
        d.midi(0xb0, 80, 0);
    }
    Buffer w(sr * 9 / 10);
    for (int j = 0; j < int(w.l.size()); j += block) {
        int n = std::min(block, int(w.l.size()) - j);
        d.render(w.l.data() + j, w.r.data() + j, n);
    }
    REQUIRE(d.fingerPitch() == -1 && d.soundingNote() == -1 && w.rms() > .000001);
    return w;
}
double window(const Buffer& w, int sr, int a, int b) {
    double s = 0;
    for (int j = a * sr / 1000; j < b * sr / 1000; ++j)
        s += w.l[j] * w.l[j];
    return std::sqrt(1000. * s / ((b - a) * sr));
}
void drawn(int sr) {
    auto brief = intake(sr, 21, 0, 0, true);
    auto sustained = intake(sr, 114, 0, 0, true);
    brief.same(intake(sr, 21, 0, 0, false, 63));
    REQUIRE(window(brief, sr, 13, 84) > .00003);
    REQUIRE(window(brief, sr, 203, 366) < 1.e-8);
    REQUIRE(window(sustained, sr, 203, 366) > 1.e-5);
    REQUIRE(window(sustained, sr, 730, 880) < 1.e-8);
    REQUIRE(sustained.residual(intake(sr, 114, 127, 0, true)) > .18);
    REQUIRE(sustained.residual(intake(sr, 114, 0, 127, true)) > .18);
    for (int n : {0, 1, 127}) {
        auto a = intake(sr, n, 127, 127, true);
        a.same(intake(sr, n, 127, 127, false, 52));
    }
}
// Check the output envelope over a continuous slide and the full range
// of film activity. Work in dB so the same bounds apply to weak modes.
void envelope() {
    using namespace radiation;
    for (double bright : {0., .5, 1.}) {
        for (double upper : {0., .5, 1.}) {
            const Voicing soft(0., bright, upper), hard(1., bright, upper);
            for (int h = 2; h <= partials + 1; ++h) {
                double last = 0.;
                for (double hz = h * 260.; hz <= 14600.; hz *= std::exp2(1. / 1200.)) {
                    const double level = hard.modeDB(h, hz);
                    REQUIRE(std::isfinite(level) && level < 3.);
                    REQUIRE(level > soft.modeDB(h, hz));
                    if (last != 0.)
                        REQUIRE(std::abs(level - last) < .1);
                    last = level;
                }
            }
            REQUIRE(hard.modeDB(21, 14000.) < hard.modeDB(7, 14000. / 3.) - 15.);
        }
    }
    // A tongue pulse must decay back to unity without any energy input.
    Jet jet;
    Rebound rebound;
    constexpr double dt = 1. / 3000.;
    for (int frame = 0; frame < 3000; ++frame) {
        const double gate = frame < 40 ? 1. : 0.;
        jet.set(gate, gate, .8, .7, dt);
        rebound.release(dt, 1., 12., gate, .6 * gate, .3 * gate, 0.);
        for (int i = 0; i < partials; ++i) {
            const double gain = jet.gain(i, 1.) * rebound.pressure(i);
            REQUIRE(gain > 0. && gain < 6.);
            if (frame == 2999)
                REQUIRE(std::abs(gain - 1.) < 1.e-8);
        }
        REQUIRE(std::abs(rebound.phase) <= .33);
    }
    std::puts("PASS  continuous mode envelope, film response and tongue recovery");
}
void controls() {
    Dizi d;
    for (int reset : {120, 121}) {
        for (int i = 0; i < detailCount; ++i) {
            int k = detailCC[i];
            REQUIRE(detailIndex(k) == i && paramForCC(k) < 0);
            for (int b = 0; b <= 127; b++) {
                d.midi(0xb0, k, b);
                REQUIRE(d.detail().value[i] == b);
            }
        }
        d.midi(0xb0, reset, 0);
        REQUIRE(!(d.detail() != PlayingDetail{}));
    }
    for (int k : detailCC) {
        Art art = (k == 3 || k == 14 || k == 85) ? Flutter
                  : (k == 9 || k == 82)          ? Trill
                  : k == 81                      ? Detached
                                                 : Normal;
        double e = note(k, 0, art).residual(note(k, 127, art));
        REQUIRE(e > 0.002 && std::isfinite(e));
        std::printf("CC%-2d    %-18s RMS difference / initial %.5f\n", k, kArtNames[art], e);
    }
    for (auto art : {Tap, Grace, ShortTurn, Turn, HalfTrill, WideTrill})
        REQUIRE(note(9, 0, art).residual(note(9, 127, art)) > .025);
    for (auto art : {Tap, Grace, ShortTurn, Turn, HalfTrill, WideTrill})
        REQUIRE(note(82, 0, art).residual(note(82, 127, art)) > .025);
    note(82, 0, Normal).same(note(82, 127, Normal));
    for (auto art : {Tap, Grace, ShortTurn, Turn})
        REQUIRE(note(81, 0, art).residual(note(81, 127, art)) > .005);
    for (int k : {86, 87}) {
        for (Art a : {ShortTurn, Turn})
            REQUIRE(note(k, 0, a).residual(note(k, 63, a)) > .015);
        for (Art a : {Trill, Normal, Flutter, Detached, Grace})
            note(k, 0, a).same(note(k, 89, a));
    }
    for (int k : {89, 90}) {
        REQUIRE(note(k, 0, Turn).residual(note(k, 82, Turn)) > .015);
        for (Art a : {Trill, Normal, Tap})
            note(k, 0, a).same(note(k, 82, a));
        if (k == 89) {
            for (auto a : {ShortTurn, Grace})
                REQUIRE(note(k, 0, a).residual(note(k, 95, a)) > .01);
        } else
            note(k, 0, ShortTurn).same(note(k, 82, ShortTurn));
    }
    for (int k : {102, 103}) {
        for (auto art : {ShortTurn, Turn, Grace, Tap, Trill, WideTrill, HalfTrill})
            REQUIRE(note(k, 0, art).residual(note(k, 127, art)) > .001);
        for (auto art : {Normal, Detached, Flutter, Chop})
            note(k, 0, art).same(note(k, 127, art));
    }
    note(87, 0, Tap).same(note(87, 83, Tap));
    REQUIRE(note(86, 0, Tap).residual(note(86, 74, Tap)) > .01);
    note(81, 0, Normal).same(note(81, 127, Normal));
    // The jet split changes the second harmonic most. It is neutral at
    // the midpoint. The reflected tongue pressure requires a moving tongue.
    radiation::Pose incidence;
    double previous = 0.;
    for (int b = 0; b <= 127; ++b) {
        incidence.control(83, b);
        auto v = incidence.split(1.);
        REQUIRE(v.ratio(0) > previous && v.ratio(1) > .72 && v.ratio(2) > .94);
        REQUIRE(v.ratio(3) == 1. && incidence.split(0.).ratio(0) == 1.);
        if (b == 64)
            for (int k = 0; k < 15; ++k)
                REQUIRE(v.ratio(k) == 1.);
        previous = v.ratio(0);
    }
    for (Art a : {Normal, BreathWave, Tap, Detached, Trill})
        note(85, 0, a).same(note(85, 127, a));
    for (Art a : {Flutter, RearFlutter})
        for (int key : {72, 87})
            REQUIRE(note(85, 0, a, key).residual(note(85, 127, a, key)) > .02);
    // Axis and centre are inert unless the corresponding path is active.
    for (int k : {16, 17}) {
        Buffer a(7317), b(7317);
        auto play = [&](Buffer& wave, int cc) {
            d.reset();
            d.midi(0xb0, k, cc);
            d.midi(0x90, 78, 84);
            d.render(wave.l.data(), wave.r.data(), int(wave.l.size()));
        };
        play(a, 0);
        play(b, 127);
        a.same(b);
    }
    // Closed-form checks of the two coupled radiation paths.
    radiation::Pose p;
    REQUIRE(!p.at(500., 12., 0.).active);
    p.control(15, 127);
    auto f = p.at(500., 12., 0.);
    REQUIRE(f.active && std::abs(f.mode(1, 500.).db) < 1.e-9);
    REQUIRE(f.mode(2, 1000.).db < -12.);
    p.control(16, 64);
    p.control(15, 0);
    p.control(18, 0);
    f = p.at(500., 12., 0.);
    REQUIRE(f.mode(6, 3130.).db < -15.4 && std::abs(f.mode(6, 3130.).phase) < 1.e-9);
    p.control(18, 127);
    f = p.at(500., 12., 0.);
    REQUIRE(f.mode(6, 3130.).db > 9.9 && std::abs(f.mode(6, 3130.).phase) < 1.e-9);
}
} // namespace
int main() {
    envelope();
    controls();
    for (int sr : {22050, 32000, 44100, 48000, 88200, 96000, 176400, 192000}) {
        breathing(sr);
        drawn(sr);
        Buffer v21 = passage<Dizi>(sr, 379);
        v21.same(passage<Dizi>(sr, 127, 0));
        for (int mode = 1; mode <= 3; ++mode) {
            auto a = passage<Dizi>(sr, 251, mode);
            a.same(passage<Dizi>(sr, 64, mode));
        }
        std::printf(
            "PASS  %6d Hz  24 styles, controls off, neutral, min, max, alternating, block invariant, gate, breath length, mouth, teeth, latching\n",
            sr);
    }
}
