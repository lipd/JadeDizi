// Exercise the standalone input path with real CoreMIDI packet structures,
// an artificial host clock and no system audio or MIDI endpoints.
#define JADE_LIVE_TEST
#include "Live.h"
#include "Audition.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <vector>

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "Failure: %s\n", #x);                                                       \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (0)
#include "TonePlayback.h"
namespace jade {
struct LiveTest {
    Live core;
    static constexpr uint64_t start = 10000000000ULL;
    explicit LiveTest(double sr) {
        core.rate = sr;
        core.d.prepare(sr);
    }
    uint64_t time(int frame) const {
        return start + std::llround(double(frame) / (core.tickSeconds * core.rate));
    }
    void input(int frame, std::initializer_list<UInt32> messages) {
        MIDIEventList list{};
        auto* first = MIDIEventListInit(&list, kMIDIProtocol_1_0);
        assert(MIDIEventListAdd(&list, sizeof(list), first, time(frame), messages.size(), messages.begin()));
        core.receive(&list, core.inputRevision.load());
    }
    void render(int frame, int n, float* l, float* r) {
        AudioTimeStamp stamp{};
        stamp.mFlags = kAudioTimeStampHostTimeValid;
        stamp.mHostTime = time(frame);
        struct {
            UInt32 count;
            AudioBuffer buffers[2];
        } list{2, {{1, UInt32(n * 4), l}, {1, UInt32(n * 4), r}}};
        assert(Live::audioCallback(&core, nullptr, &stamp, 0, n, reinterpret_cast<AudioBufferList*>(&list)) ==
               noErr);
    }
    void play(const std::string& name) {
        Sequence notes;
        std::string error;
        Sound patch;
        CHECK(loadMidi(name + ".mid", notes, error, 0, &patch) && patch);
        for (int i = 0; i < kParamCount; ++i)
            core.control(i, (*patch)[i]);
        core.start(&notes);
        playTone(name, [&](int pos, int n, auto, auto, float* l, float* r) { render(pos, n, l, r); });
        CHECK(!core.isPlaying && !core.error);
    }
    void checkPlaybackClock(double fractionalFrame) {
        // A missing note-off gets the same automatic release as a WAV export.
        // At 22050 Hz rounding the event time and the delay separately can shift the release.
        const double last = (100 + fractionalFrame) / core.rate;
        const Sequence held{{last, 0x90, 72, 99}};
        core.start(&held);
        float l[127], r[127];
        int frame = 0;
        const auto advance = [&](int target) {
            while (frame < target) {
                int step = std::min(target - frame, 127);
                core.audio(l, r, step);
                frame += step;
            }
        };
        const int release = int(std::llround((last + .35) * core.rate));
        advance(release - 1);
        if (core.note != 72) {
            std::fprintf(stderr, "Premature release at frame %d (%.0f Hz)\n", frame, core.rate);
            std::exit(1);
        }
        advance(release);
        if (core.note != -1) {
            std::fprintf(stderr, "Automatic release missed frame %d at %.0f Hz\n", release, core.rate);
            std::exit(1);
        }
        advance(int(std::llround((last + 2.5) * core.rate)));
        assert(!core.isPlaying);
    }
    void checkLatchedGestures() {
        // These values can arrive while the player is setting up a take.
        // Older builds lost them when Record reset the audio engine.
        constexpr int controls[] = {86, 87, 89, 90, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, kExcitationCC};
        float l[128], r[128];
        core.control(-1, 1);
        core.control(kParamCount, 1);
        core.midi(0xb3, 86, 4);
        for (int cc : controls)
            core.midi(0xb5, cc, cc - 20);
        core.midi(0xb5, 28, 28); // in-note ornament
        core.midi(0xb5, 80, 75); // inhale once
        core.midi(0xb5, 26, 88); // invalid body
        core.midi(0xb5, 50, 1);  // unrelated controller
        core.audio(l, r, 128);
        auto take = [&] {
            core.record(true);
            core.midi(0x95, 77, 100);
            core.audio(l, r, 128);
            core.midi(0x85, 77, 0);
            core.record(false);
            core.audio(l, r, 128);
            Sequence events;
            core.update(events);
            assert(core.recordDone && !core.error);
            return events;
        };
        for (int pass = 0; pass < 2; ++pass) {
            const auto events = take();
            // Keyswitch pair, latched controls, note pair and two closing messages.
            if (events.size() != 6 + std::size(controls)) {
                std::fprintf(stderr, "Wrong latched gesture count, got %zu events.\n",
                             events.size());
                std::exit(1);
            }
            for (size_t i = 0; i < std::size(controls); ++i) {
                const auto& e = events[i + 2];
                assert(e.seconds == 0 && e.status == 0xb5);
                assert(e.data1 == controls[i] && e.data2 == controls[i] - 20);
            }
        }
        for (int reset : {120, 121}) {
            core.midi(0xb5, 105, 80);
            core.midi(0xb5, reset, 0);
            assert(take().size() == 6);
        }
        std::printf("PASS  %.0f Hz  pre-take fingering, port and inhale controls, repeat take and reset\n",
                    core.rate);
    }
    void run() {
        float l[512]{}, r[512]{};
        // The performer selects a trill and moves several controls before Record.
        input(0, {0x20931c60, 0x20831c00, 0x20b3025a, 0x20b34a18, 0x20b30b51, 0x20b30d2d, 0x20b31d50,
                  0x20b31e42, 0x20b31f34, 0x20b31c29, 0x20d32e00, 0x20e32450});
        render(0, 256, l, r);
        assert(core.art == Trill);
        assert(core.externalValues[Breath] == float(ccValue(Breath, 90)));
        assert(core.externalValues[Dimo] == float(ccValue(Dimo, 24)));
        assert(core.externalValues[Human] == -1.f);
        assert(core.params[Breath] == kParams[Breath].initial);
        core.record(true);
        // Future note-off arrives first. The note and its delayed release must
        // still land at the requested frame, on opposite sides of a render call.
        input(256 + 393, {0x20834a00});
        input(256 + 37, {0x20934a60});
        input(256 + 178, {0x20b30240, 0x20b30258});
        input(256 + 256, {0x20e34041});
        render(256, 256, l, r);
        assert(core.note == 74 && core.art == Trill);
        render(512, 256, l + 256, r + 256);
        assert(core.note == -1);
        core.record(false);
        float tmpL[64]{}, tmpR[64]{};
        render(768, 64, tmpL, tmpR);
        Sequence seq;
        core.update(seq);
        assert(core.recordDone && !core.error);
        auto check = [&](size_t i, int f, int s, int a, int b) {
            const auto& e = seq.at(i);
            assert(std::llround(e.seconds * core.rate) == f);
            assert(e.status == s && e.data1 == a && e.data2 == b);
        };
        // Jet offset and independent tongue controls latch. CC28 never
        // appears in a fresh snapshot because it belongs to a held note.
        assert(seq.size() == 18);
        check(0, 0, 0x93, 28, 96);
        check(1, 0, 0x83, 28, 0);
        check(2, 0, 0xb3, 2, 90);
        check(3, 0, 0xb3, 11, 81);
        check(4, 0, 0xb3, 13, 45);
        check(5, 0, 0xb3, 29, 80);
        check(6, 0, 0xb3, 30, 66);
        check(7, 0, 0xb3, 31, 52);
        check(8, 0, 0xb3, 74, 24);
        check(9, 0, 0xd3, 46, 0);
        check(10, 0, 0xe3, 36, 80);
        check(11, 37, 0x93, 74, 96);
        check(12, 178, 0xb3, 2, 64);
        check(13, 178, 0xb3, 2, 88);
        check(14, 256, 0xe3, 64, 65);
        check(15, 393, 0x83, 74, 0);
        check(16, 512, 0xb0, 123, 0);
        check(17, 512, 0xb0, 121, 0);

        // The saved event stream should reproduce the monitored audio exactly.
        Dizi reference;
        reference.prepare(core.rate);
        float a[512]{}, b[512]{};
        int pos = 0;
        for (auto& e : seq) {
            int at = int(std::llround(e.seconds * core.rate));
            if (at > pos)
                reference.render(a + pos, b + pos, at - pos);
            reference.midi(e.status, e.data1, e.data2);
            pos = at;
        }
        assert(std::equal(l, l + 512, a) && std::equal(r, r + 512, b));

        // A manual dimension change cancels just that CC. An explicit reset
        // clears all overrides and preserves the ordinary six-event self-test.
        seq.clear();
        core.control(Breath, .5f);
        core.control(Technique, Flutter);
        core.record(true);
        core.midi(0x90, 72, 100);
        core.record(false);
        render(832, 64, tmpL, tmpR);
        core.update(seq);
        check(0, 0, 0x90, 24 + Flutter, 100);
        assert(core.externalValues[Breath] == -1.f && core.params[Breath] == .5f);
        assert(core.externalValues[Dimo] == float(ccValue(Dimo, 24)));
        for (auto& e : seq)
            assert((e.status & 240) != 0xb0 || e.data1 != 2);
        seq.clear();
        core.start(nullptr);
        core.record(true);
        core.midi(0x90, 72, 100);
        core.audio(l, r, 256);
        core.midi(0x80, 72, 0);
        core.record(false);
        core.audio(l, r, 256);
        core.update(seq);
        assert(seq.size() == 6 && core.recordDone);
        for (auto& x : core.externalValues)
            assert(x == -1.f);
        check(3, 256, 0x80, 72, 0);
        // An old source must not start a scheduled note after disconnect.
        input(1200, {0x20904660});
        render(960, 64, tmpL, tmpR);
        ++core.inputRevision;
        render(1024, 256, l, r);
        assert(core.note == -1);
        // All continuous controls must retain both their starting value and
        // motion in the recording. Drain the queue between gestures too.
        seq.clear();
        core.start(nullptr);
        Settings before = core.params;
        core.record(true);
        core.midi(0x90, 24 + Chop, 90);
        core.midi(0x90, 72, 99);
        core.audio(l, r, 256);
        core.update(seq);
        for (int i = 0; i < kParamCount; i++)
            if (kControlCC[i] >= 0) {
                int cc = kControlCC[i];
                assert(paramForCC(cc) == i);
                for (int k = 0; k < 128; ++k)
                    assert(ccByte(i, ccValue(i, k)) == k);
                core.control(i, .45f);
            }
        core.audio(l, r, 256);
        core.update(seq);
        core.control(Gesture, .7f);
        core.control(Depth, .75f);
        core.control(Inhale, .77f);
        core.midi(0x80, 72, 0);
        core.record(false);
        core.audio(l, r, 256);
        core.update(seq);
        double prev = -1;
        std::array<int, 128> events{};
        for (auto& e : seq) {
            assert(e.seconds >= prev && e.status >= 0x80);
            prev = e.seconds;
            if ((e.status & 240) != 0xb0 || e.data1 >= 120)
                continue;
            int i = paramForCC(e.data1);
            assert(i >= 0);
            int pos = events[e.data1]++;
            assert(std::llround(e.seconds * core.rate) == pos * 256);
            if (pos == 0)
                assert(e.data2 == ccByte(i, before[i]));
            if (pos == 1)
                assert(e.data2 == ccByte(i, .45f));
        }
        for (int i = 0; i < kParamCount; i++)
            if (kControlCC[i] >= 0)
                assert(events[kControlCC[i]] == (i >= Gesture ? 3 : 2));
        assert(std::any_of(seq.begin(), seq.end(),
                           [](const Event& e) { return e.status == 0x90 && e.data1 == 24 + Chop; }));
        // MIDI carries all ten gestures independently of the patch. The
        // positions chosen before Record and the motion must survive a take.
        seq.clear();
        core.start(nullptr);
        for (int j = 0; j < detailCount; j++)
            core.midi(0xb5, detailCC[j], 17 + j);
        core.audio(l, r, 128);
        for (int j = 0; j < detailCount; j++)
            assert(core.detail.load().value[j] == 17 + j);
        core.record(true);
        core.midi(0x90, 24 + Flutter, 90);
        core.midi(0x90, 74, 94);
        core.audio(l, r, 256);
        for (int j = 0; j < detailCount; j++)
            core.midi(0xb6, detailCC[j], 127 - j);
        core.audio(l + 256, r + 256, 256);
        core.midi(0x80, 74, 0);
        core.record(false);
        core.audio(tmpL, tmpR, 64);
        core.update(seq);
        reference.reset();
        for (int j = 0; j < kParamCount; j++)
            reference.setParameter(j, core.params[j]);
        std::array<int, detailCount> moves{};
        pos = 0;
        for (const auto& e : seq) {
            int at = int(std::llround(e.seconds * core.rate));
            assert(at >= pos && at <= 512);
            if (at > pos)
                reference.render(a + pos, b + pos, at - pos);
            reference.midi(e.status, e.data1, e.data2);
            pos = at;
            int j = detailIndex(e.data1);
            if ((e.status & 240) != 0xb0 || j < 0)
                continue;
            int k = moves[j]++;
            assert(e.status == 0xb5 + k && at == 256 * k && e.data2 == (k ? 127 - j : 17 + j));
        }
        assert(pos == 512 && std::equal(l, l + 512, a) && std::equal(r, r + 512, b));
        for (int j = 0; j < detailCount; j++)
            assert(moves[j] == 2 && core.detail.load().value[j] == 127 - j);
        core.midi(0xb0, 121, 0);
        core.audio(tmpL, tmpR, 64);
        assert(!(core.detail.load() != PlayingDetail{}));
        // A held breath trigger must not be chased when Record begins.
        seq.clear();
        core.start(nullptr);
        core.midi(0xb0, 80, 102);
        core.audio(tmpL, tmpR, 64);
        core.record(true);
        core.audio(l, r, 256);
        core.midi(0xb0, 80, 121);
        core.midi(0xb0, 80, 0);
        core.audio(l, r, 256);
        core.record(false);
        core.audio(tmpL, tmpR, 64);
        core.update(seq);
        int intake = 0;
        for (const auto& e : seq)
            if ((e.status & 240) == 0xb0 && e.data1 == 80) {
                assert(e.data2 == (intake == 0 ? 121 : 0));
                assert(std::llround(e.seconds * core.rate) == 256);
                intake++;
            }
        assert(intake == 2);
        // Discrete switches use the literal panel index. A remote change
        // cannot overwrite the underlying preset or access an invalid value.
        seq.clear();
        core.start(nullptr);
        core.control(Body, 3.f);
        core.control(PipeShift, 6.f);
        core.control(BendRange, 0.f);
        core.record(true);
        core.midi(0x90, 79, 91);
        core.audio(l, r, 256);
        core.control(Body, 1.f);
        core.control(PipeShift, 12.f);
        core.control(BendRange, 2.f);
        core.audio(l, r, 256);
        core.midi(0x80, 79, 0);
        core.record(false);
        core.audio(l, r, 256);
        core.update(seq);
        int events26 = 0, events27 = 0, tunings = 0;
        for (auto e : seq)
            if ((e.status & 240) == 0xb0) {
                if (e.data1 == 26)
                    assert(e.data2 == (events26++ == 0 ? 3 : 1));
                if (e.data1 == 27)
                    assert(e.data2 == (events27++ == 0 ? 0 : 2));
                if (e.data1 == kPipeCC)
                    assert(e.data2 == (tunings++ == 0 ? 6 : 12));
            }
        assert(events26 == 2 && events27 == 2 && tunings == 2);
        core.midi(0xb0, 26, 2);
        core.midi(0xb0, 27, 1);
        core.midi(0xb0, kPipeCC, 4);
        core.midi(0xb0, kPipeCC, 13);
        core.midi(0xb0, 26, 99);
        core.midi(0xb0, 27, 90);
        core.audio(l, r, 128);
        assert(core.externalValues[Body] == 2.f && core.externalValues[BendRange] == 1.f);
        assert(core.params[PipeShift] == 12.f && core.externalValues[PipeShift] == 4.f);
        assert(core.params[Body] == 1.f && core.params[BendRange] == 2.f);
        core.midi(0xb0, 121, 0);
        core.audio(l, r, 128);
        assert(core.externalValues[PipeShift] < 0);
        assert(core.externalValues[Body] < 0 && core.externalValues[BendRange] < 0);
        // Preview is local to the player. It preserves the live CCs and
        // keyswitch and cannot send a snippet into a recorded take.
        core.preset(6);
        core.midi(0x90, 24 + Trill, 90);
        core.midi(0xb0, 74, 59);
        for (int j = 0; j < detailCount; j++)
            core.midi(0xb0, detailCC[j], 87 + j);
        core.audio(l, r, 128);
        for (int a = 0; a < ArtCount; a++) {
            if (core.rate != 48000. && a != Tap && a != LinkSlide)
                continue;
            auto cue = audition(3, a, .273);
            assert(!cue.empty() && cue.back().seconds < 3.);
            core.start(&cue, true);
            bool heard = false, seen = false;
            for (int k = 0; k < 1 + int(core.rate * (cue.back().seconds + .06) / 256); k++) {
                core.audio(l, r, 256);
                if (core.isPreview && core.note >= 0 && core.art == a)
                    seen = true;
                if (*std::max_element(l, l + 256) > .02f)
                    heard = true;
            }
            core.update(seq);
            assert(!core.isPreview && !core.isPlaying && core.note == -1 && heard && seen);
            for (int j = 0; j < detailCount; j++)
                assert(core.detail.load().value[j] == 87 + j);
            assert(core.art == Trill && std::abs(core.externalValues[Dimo] - 59 / 127.) < 1e-6);
        }
        auto cue = audition(3, LinkSlide, .31);
        core.start(&cue, true);
        core.audio(l, r, 256);
        core.midi(0x90, 76, 94);
        core.audio(l, r, 256);
        assert(!core.isPreview && core.note == 76 && core.art == Trill);
        core.start(&cue, true);
        core.audio(l, r, 256);
        assert(core.note == 76 && !core.isPreview);
        core.midi(0x80, 76, 0);
        core.audio(l, r, 256);
        seq.clear();
        core.start(&cue, true);
        core.record(true);
        core.start(&cue, true);
        core.audio(l, r, 256);
        assert(!core.isPreview && !core.isPlaying);
        core.record(false);
        core.audio(l, r, 256);
        core.update(seq);
        assert(std::none_of(seq.begin(), seq.end(),
                            [](const Event& e) { return (e.status & 240) == 0x90 && e.data1 >= kMinNote; }));
        std::printf("PASS  %.0f Hz  technique audition, live takeover, recording isolation\n", core.rate);
        std::printf(
            "PASS  %.0f Hz  CoreMIDI offsets, jet, layered tongue, transient CC28/80 isolation, exact replay, reset, source switch, 15 continuous parameters, 12 detail CCs before and during capture, body and bend range\n",
            core.rate);
    }
};
} // namespace jade

int main(int argc, const char* argv[]) {
    CHECK(argc == 1 || argc == 2);
    if (argc == 2) {
        forEachTone(argv[1], [](const std::string& base, int) {
            auto instrument = std::make_unique<jade::LiveTest>(48000.);
            instrument->play(base);
        });
    }
    for (double sr : {22050., 44100., 48000., 96000., 192000.}) {
        std::make_unique<jade::LiveTest>(sr)->run();
        std::make_unique<jade::LiveTest>(sr)->checkLatchedGestures();
        for (double fraction : {.25, .75})
            std::make_unique<jade::LiveTest>(sr)->checkPlaybackClock(fraction);
    }
}
