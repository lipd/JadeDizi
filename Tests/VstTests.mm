// Minimal local VST3 host. Read the SMF and use only plug-in interfaces.
#import <Cocoa/Cocoa.h>
#import "LanguageChecks.h"
#include <dlfcn.h>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "VstBindings.h"
#include "VstState.h"
#include <limits>
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "VST3 test line %d: %s\n", __LINE__, #x);                                   \
            std::exit(1);                                                                                    \
        }                                                                                                    \
    } while (0)
#define OK(x) CHECK((x) == kResultOk)
#include "TonePlayback.h"
using namespace jade;
using namespace jade::vst;
using VEvent = Steinberg::Vst::Event;
namespace {
template <class Interface> struct Stub : Interface {
    uint32 refs = 1;
    tresult queryInterface(const TUID id, void** p) override {
        *p = nullptr;
        if (!same(id, FUnknown_iid))
            return kNoInterface;
        *p = static_cast<Interface*>(this);
        addRef();
        return kResultOk;
    }
    uint32 addRef() override { return ++refs; }
    uint32 release() override { return --refs; }
};
struct Stream final : Stub<IBStream> {
    std::string bytes;
    size_t pos = 0;
    tresult read(void* buf, int32 size, int32* nr) override {
        size_t n = std::min(bytes.size() - pos, size_t(size));
        std::memcpy(buf, bytes.data() + pos, n);
        pos += n;
        if (nr)
            *nr = int32(n);
        return kResultOk;
    }
    tresult write(void* buf, int32 size, int32* nw) override {
        if (pos + size > bytes.size())
            bytes.resize(pos + size);
        std::memcpy(bytes.data() + pos, buf, size);
        pos += size;
        if (nw)
            *nw = size;
        return kResultOk;
    }
    tresult seek(int64 offset, int32 mode, int64* out) override {
        int64 next = offset + (mode == kIBSeekEnd   ? int64(bytes.size())
                               : mode == kIBSeekCur ? int64(pos)
                                                    : 0);
        if (next < 0 || size_t(next) > bytes.size())
            return kResultFalse;
        pos = size_t(next);
        if (out)
            *out = next;
        return kResultOk;
    }
    tresult tell(int64* out) override {
        *out = pos;
        return kResultOk;
    }
};
struct Listener final : Stub<IComponentHandler> {
    int edits = 0, changes = 0, ends = 0, refreshes = 0;
    tresult beginEdit(ParamID) override {
        ++edits;
        return kResultOk;
    }
    tresult performEdit(ParamID, double) override {
        ++changes;
        return kResultOk;
    }
    tresult endEdit(ParamID) override {
        ++ends;
        return kResultOk;
    }
    tresult restartComponent(int32 flags) override {
        if (flags & kParamValuesChanged)
            ++refreshes;
        return kResultOk;
    }
};
struct Queue final : Stub<IParamValueQueue> {
    ParamID id;
    std::vector<std::pair<int32, double>> v;
    ParamID getParameterId() override { return id; }
    int32 getPointCount() override { return int32(v.size()); }
    tresult getPoint(int32 i, int32& tick, double& n) override {
        if (i < 0 || i >= getPointCount())
            return kResultFalse;
        tick = v[i].first;
        n = v[i].second;
        return kResultOk;
    }
    tresult addPoint(int32 tick, double n, int32& i) override {
        i = int32(v.size());
        v.push_back({tick, n});
        return kResultOk;
    }
};
struct Changes final : Stub<IParameterChanges> {
    std::vector<Queue> queues;
    int32 getParameterCount() override { return int32(queues.size()); }
    IParamValueQueue* getParameterData(int32 i) override {
        return i >= 0 && i < getParameterCount() ? &queues[i] : nullptr;
    }
    IParamValueQueue* addParameterData(const ParamID& id, int32& i) override {
        for (int k = 0; k < getParameterCount(); ++k)
            if (queues[k].id == id) {
                i = k;
                return &queues[k];
            }
        i = getParameterCount();
        queues.emplace_back();
        queues.back().id = id;
        return &queues.back();
    }
    void add(ParamID id, int pos, double n) {
        int32 j = 0;
        auto* q = addParameterData(id, j);
        OK(q->addPoint(pos, n, j));
    }
};
struct Events final : Stub<IEventList> {
    std::vector<VEvent> v;
    int32 getEventCount() override { return int32(v.size()); }
    tresult getEvent(int32 i, VEvent& e) override {
        if (i < 0 || i >= getEventCount())
            return kResultFalse;
        e = v[i];
        return kResultOk;
    }
    tresult addEvent(VEvent& e) override {
        v.push_back(e);
        return kResultOk;
    }
};
struct Block {
    Changes pc;
    Events events;
    AudioBusBuffers output{};
    ProcessData data{};
    Block(int frames = 0, int bits = kSample32) {
        data.numSamples = frames;
        data.symbolicSampleSize = bits;
        data.processMode = kOffline;
        data.inputParameterChanges = &pc;
        data.inputEvents = &events;
        if (frames) {
            data.numOutputs = 1;
            output.numChannels = 2;
            data.outputs = &output;
        }
    }
    void push(IMidiMapping* map, int at, int status, int a, int b) {
        const int16 ch = status & 15;
        const int kind = status & 240;
        VEvent e{};
        e.sampleOffset = at;
        if (kind == 0x90 && b) {
            e.type = VEvent::kNoteOnEvent;
            e.noteOn = {ch, int16(a), 0, b / 127.f, 0, -1};
        } else if (kind == 0x80 || kind == 0x90) {
            e.type = VEvent::kNoteOffEvent;
            e.noteOff = {ch, int16(a), b / 127.f, -1, 0};
        } else if (kind == 0xa0) {
            e.type = VEvent::kPolyPressureEvent;
            e.polyPressure = {ch, int16(a), b / 127.f, -1};
        } else {
            ParamID id = 0;
            int cc = kind == 0xe0 ? kPitchBend : kind == 0xd0 ? kAfterTouch : a;
            CHECK(kind == 0xb0 || kind == 0xe0 || kind == 0xd0);
            OK(map->getMidiControllerAssignment(0, ch, cc, id));
            pc.add(id, at, kind == 0xe0 ? double(a + (b << 7)) / 16383. : kind == 0xd0 ? a / 127. : b / 127.);
            return;
        }
        OK(events.addEvent(e));
    }
};
struct Host {
    IComponent* component = nullptr;
    IAudioProcessor* processor = nullptr;
    IEditController* editor = nullptr;
    IMidiMapping* map = nullptr;
    IUnitInfo* units = nullptr;
    IKeyswitchController* sw = nullptr;
    bool running = false;
    explicit Host(IPluginFactory* f) {
        PClassInfo cl{};
        OK(f->getClassInfo(0, &cl));
        OK(f->createInstance(cl.cid, IComponent_iid, (void**)&component));
        OK(component->initialize(nullptr));
        OK(component->queryInterface(IAudioProcessor_iid, (void**)&processor));
        OK(component->queryInterface(IEditController_iid, (void**)&editor));
        OK(component->queryInterface(IMidiMapping_iid, (void**)&map));
        OK(component->queryInterface(IUnitInfo_iid, (void**)&units));
        OK(component->queryInterface(IKeyswitchController_iid, (void**)&sw));
        OK(component->activateBus(kEvent, kInput, 0, true));
        OK(component->activateBus(kAudio, kOutput, 0, true));
    }
    void stop() {
        if (running) {
            OK(processor->setProcessing(false));
            OK(component->setActive(false));
            running = false;
        }
    }
    ~Host() {
        stop();
        sw->release();
        units->release();
        map->release();
        editor->release();
        processor->release();
        OK(component->terminate());
        CHECK(!component->release());
    }
    void start(int rate = 48000, int bits = kSample32) {
        stop();
        ProcessSetup setup{kOffline, bits, 4096, double(rate)};
        OK(processor->setupProcessing(setup));
        OK(component->setActive(true));
        OK(processor->setProcessing(true));
        running = true;
    }
    void preset(int p) {
        Block b;
        const double n = double(p) / (kPresetCount - 1);
        OK(editor->setParamNormalized(program, n));
        b.pc.add(program, 0, n);
        OK(processor->process(b.data));
        for (int i = 0; i < kParamCount; ++i)
            CHECK(float(editor->getParamNormalized(i) * kParams[i].maximum) == presetValue(p, i));
    }
    void inspect() {
        CHECK(editor->getParameterCount() == count && numMidi == 62 && count == 83);
        for (int i = 0; i < editor->getParameterCount(); ++i) {
            ParameterInfo p{};
            OK(editor->getParameterInfo(i, p));
            CHECK(p.id == idOf(i) && p.title[0]);
            for (double d : {0., .5, 1., p.defaultNormalizedValue}) {
                String128 value{};
                OK(editor->getParamStringByValue(p.id, d, value));
                double n = 0;
                OK(editor->getParamValueByString(p.id, value, n));
                CHECK(std::abs(n - compact(i, d)) < (i >= numSaved ? .004 : .000051));
            }
        }
        for (int ch = 0; ch < 16; ++ch) {
            CHECK(sw->getKeyswitchCount(0, ch) == 24);
            for (int i = 0; i < 24; ++i) {
                KeyswitchInfo k{};
                OK(sw->getKeyswitchInfo(0, ch, i, k));
                CHECK(k.keyswitchMin == 24 + i && k.keyswitchMax == k.keyswitchMin && k.title[0]);
            }
            for (int cc : controllers) {
                ParamID id = 0;
                OK(map->getMidiControllerAssignment(0, ch, cc, id));
                CHECK(id == midiBase + cc);
            }
        }
        ParamID bad = 0;
        CHECK(map->getMidiControllerAssignment(1, 0, 2, bad) == kResultFalse);
        CHECK(map->getMidiControllerAssignment(0, 16, 28, bad) == kResultFalse);
        CHECK(map->getMidiControllerAssignment(0, 15, 33, bad) == kResultFalse);
        ProgramListInfo pl{};
        OK(units->getProgramListInfo(0, pl));
        CHECK(pl.programCount == kPresetCount);
        for (int i = 0; i < pl.programCount; ++i) {
            String128 out{};
            OK(units->getProgramName(pl.id, i, out));
            CHECK(out[0]);
            preset(i);
        }
        for (int cc = 0; cc < 128; ++cc)
            CHECK(std::count(std::begin(controllers), std::end(controllers), cc) == int(isInstrumentCC(cc)));
        std::printf("PASS  %d factory programs, %d controls, bypass, %d keyswitches and %d MIDI mappings "
                    "on each of 16 channels\n",
                    kPresetCount, kParamCount, ArtCount, numMidi);
    }
    void filePreset(int p, bool dry) {
        const std::string path = std::string("Presets/VST3/") + (p == 10 ? "11 温暖悠扬" : "12 穿透力强") +
                                 (dry ? " · 干声" : "") + ".vstpreset";
        std::ifstream file(path, std::ios::binary);
        CHECK(file.good());
        std::string raw((std::istreambuf_iterator<char>(file)), {});
        CHECK(raw.size() == 252 && raw.substr(0, 4) == "VST3");
        CHECK(raw.substr(8, 32) == "EFAFFFA1BA2950ADA016043A0C4E2FFC");
        CHECK(raw.substr(224, 4) == "List" && raw.substr(232, 4) == "Comp");
        Stream s;
        s.bytes = raw.substr(48, 176);
        OK(component->setState(&s));
        s.pos = 0;
        OK(editor->setComponentState(&s));
        // Repeated program values during state recovery must preserve dry edits.
        OK(editor->setParamNormalized(program, double(p) / 11));
        for (int i = 0; i < kParamCount; ++i)
            CHECK(float(editor->getParamNormalized(i) * kParams[i].maximum) ==
                  (dry && i == Room ? 0 : presetValue(p, i)));
    }
    void persistence() {
        Listener handler;
        OK(editor->setComponentHandler(&handler));
        preset(1);
        CHECK(handler.refreshes == 1);
        for (int i : {10, 11})
            for (bool dry : {false, true})
                filePreset(i, dry);
        CHECK(handler.refreshes == 5);
        OK(editor->setComponentHandler(nullptr));
        CHECK(handler.refs == 1);
        std::puts(
            "PASS  all four .vstpreset files, parameter refresh and repeated program selection after restore");
        preset(10);
        OK(editor->setParamNormalized(Breath, .54321));
        OK(editor->setParamNormalized(Technique, 17. / 23.));
        OK(editor->setParamNormalized(PipeShift, 1.));
        OK(editor->setParamNormalized(bypass, 1.));
        Stream s;
        OK(component->getState(&s));
        CHECK(!s.bytes.empty());
        s.pos = 0;
        preset(5);
        OK(editor->setParamNormalized(bypass, 0.));
        OK(component->setState(&s));
        CHECK(editor->getParamNormalized(bypass) == 1);
        CHECK(editor->getParamNormalized(PipeShift) == 1.);
        CHECK(editor->getParamNormalized(Breath) == .54321 &&
              editor->getParamNormalized(Technique) == 17. / 23.);
        preset(0);
        s.pos = 0;
        OK(editor->setComponentState(&s));
        CHECK(editor->getParamNormalized(Breath) == .54321);
        OK(editor->setParamNormalized(Breath, .8532));
        // Valid framing alone cannot authorize a non-finite or out-of-range host value.
        for (double bad : {-0.01, 1.01, std::numeric_limits<double>::quiet_NaN(),
                           std::numeric_limits<double>::infinity()}) {
            Stream invalid;
            Record rec;
            rec.params[Breath] = .15;
            rec.params[PipeShift] = bad;
            CHECK(rec.write(&invalid));
            invalid.pos = 0;
            CHECK(component->setState(&invalid) != kResultOk);
            CHECK(editor->getParamNormalized(Breath) == .8532);
        }
        for (size_t j = 0; j < s.bytes.size(); ++j) {
            s.bytes[j] ^= 8;
            s.pos = 0;
            CHECK(component->setState(&s) != kResultOk);
            s.bytes[j] ^= 8;
            CHECK(editor->getParamNormalized(Breath) == .8532);
        }
        while (!s.bytes.empty()) {
            s.bytes.pop_back();
            s.pos = 0;
            CHECK(component->setState(&s) != kResultOk);
            CHECK(editor->getParamNormalized(Breath) == .8532);
        }
        OK(editor->setParamNormalized(bypass, 0.));
        std::puts(
            "PASS  patch save, restore, editor sync and atomic rejection of every truncated or single-byte damaged record");
    }
    void checkTone(const std::string& base, int patch, int bits) {
        stop();
        preset(patch);
        start(48000, bits);
        playTone(base, [&](int pos, int n, auto it, auto end, float* l, float* r) {
            Block block(n, bits);
            while (it != end) {
                auto e = *it++;
                int rel = int(std::llround(48000. * e.seconds) - pos);
                CHECK(rel >= 0 && rel < n);
                block.push(map, rel, e.status, e.data1, e.data2);
            }
            if ((pos & 1) != 0)
                std::reverse(block.pc.queues.begin(), block.pc.queues.end());
            if (bits == kSample32) {
                float* buf[] = {l, r};
                block.output.channelBuffers32 = buf;
                OK(processor->process(block.data));
            } else {
                double a[513], b[513];
                double* buf[] = {a, b};
                block.output.channelBuffers64 = buf;
                OK(processor->process(block.data));
                std::copy_n(a, n, l);
                std::copy_n(b, n, r);
            }
        });
        stop();
    }

    void audio() {
        for (int rate : {22050, 44100, 48000, 88200, 96000, 192000})
            for (int word : {kSample32, kSample64}) {
                stop();
                preset(0);
                start(rate, word);
                constexpr int n = 4096;
                auto pass = [&](Block& b, auto evaluate) {
                    float a[2][n]{};
                    double x[2][n]{};
                    float* f[] = {a[0], a[1]};
                    double* g[] = {x[0], x[1]};
                    if (word == kSample32)
                        b.output.channelBuffers32 = f;
                    else
                        b.output.channelBuffers64 = g;
                    OK(processor->process(b.data));
                    double e = 0;
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < n; ++i) {
                            double y = word == kSample32 ? a[ch][i] : x[ch][i];
                            CHECK(std::isfinite(y));
                            evaluate(ch, i, y);
                            e += y * y;
                        }
                    CHECK(b.output.silenceFlags == (e == 0 ? 3u : 0u));
                    return e;
                };
                Block live(n, word);
                live.push(map, 96, 0x90, 73, 104);
                live.push(map, 780, 0xb0, 28, 40);
                live.push(map, 1111, 0xd0, 88, 0);
                live.push(map, 1255, 0xa0, 73, 44);
                live.push(map, 1908, 0xe0, 28, 60);
                live.pc.add(Dimo, 113, .3614);
                CHECK(pass(live, [&](int, int i, double y) {
                          if (i < 96)
                              CHECK(y == 0);
                      }) > 1.e-8);
                Block stopAll(n, word);
                stopAll.push(map, 0, 0xb0, 120, 0);
                auto empty = [](int, int, double) {};
                CHECK(pass(stopAll, empty) == 0);
                // A breath latches CC104..106. Reverse the host queue order
                // on a second pass through the very same frame.
                std::vector<double> sample(n * 2);
                for (int reverse = 0; reverse <= 1; ++reverse) {
                    Block draw(n, word);
                    draw.push(map, 20, 0xb0, 22, 93);
                    draw.push(map, 33, 0xb0, 104, 36);
                    draw.push(map, 33, 0xb0, 105, 92);
                    draw.push(map, 33, 0xb0, 106, 73);
                    draw.push(map, 33, 0xb0, 80, 95);
                    if (reverse)
                        std::reverse(draw.pc.queues.begin(), draw.pc.queues.end());
                    CHECK(pass(draw, [&](int ch, int i, double y) {
                              if (reverse) {
                                  CHECK(sample[ch * n + i] == y);
                              } else
                                  sample[ch * n + i] = y;
                          }) > 1e-9);
                    CHECK(pass(stopAll, empty) == 0);
                }
                Block notes(n, word);
                notes.push(map, 0, 0x90, 76, 110);
                notes.pc.add(bypass, 1700, 1);
                CHECK(pass(notes, [](int, int i, double y) {
                          if (i >= 2300)
                              CHECK(y == 0);
                      }) > 1.e-9);
                Block muted(n, word);
                CHECK(pass(muted, empty) == 0);
                Block unmute(n, word);
                unmute.pc.add(bypass, 0, 0);
                CHECK(pass(unmute, empty) > 0);
                OK(processor->setProcessing(false));
                OK(processor->setProcessing(true));
                Block restart(n, word);
                CHECK(pass(restart, empty) == 0);
            }
        stop();
        std::puts(
            "PASS  exact event offsets, MIDI reset, pressure, bypass, silence flags and transport restart at 6 rates x 2 word sizes");
    }
    void panel(NSString* path) {
        Listener listener;
        OK(editor->setComponentHandler(&listener));
        stop();
        preset(0);
        start();
        @autoreleasepool {
            auto* v = editor->createView(ViewType::kEditor);
            CHECK(v);
            ViewRect r;
            OK(v->getSize(&r));
            CHECK(r.getWidth() == 948 && r.getHeight() == 609);
            OK(v->isPlatformTypeSupported(kPlatformTypeNSView));
            CHECK(v->isPlatformTypeSupported("HWND") != kResultOk);
            NSRect bounds = NSMakeRect(0, 0, r.getWidth(), r.getHeight());
            NSWindow* w = [[NSWindow alloc] initWithContentRect:bounds
                                                      styleMask:NSWindowStyleMaskBorderless
                                                        backing:NSBackingStoreBuffered
                                                          defer:NO];
            w.releasedWhenClosed = NO;
            for (int loop = 0; loop < 4; ++loop) {
                @autoreleasepool {
                    OK(v->attached((__bridge void*)w.contentView, kPlatformTypeNSView));
                    CHECK(w.contentView.subviews.count == 1);
                    NSView* view = w.contentView.subviews.firstObject;
                    CHECK([NSStringFromClass(view.class) isEqualToString:@"JadeDiziR2VST3Panel"]);
                    const auto prior = editor->getParamNormalized(Breath);
                    const auto edits = listener.edits;
                    CHECK(checkLanguage(view, @"auto"));
                    CHECK(checkLanguage(view, jade::ui::languages()[loop]));
                    CHECK(editor->getParamNormalized(Breath) == prior && listener.edits == edits);
                    [view displayIfNeeded];
                    if (loop == 0 && path.length) {
                        NSBitmapImageRep* pic = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
                        [view cacheDisplayInRect:view.bounds toBitmapImageRep:pic];
                        NSData* png = [pic representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                        CHECK(png.length > 10000 && [png writeToFile:path atomically:YES]);
                        std::printf("VST3 view %ld x %ld px\n", (long)pic.pixelsWide, (long)pic.pixelsHigh);
                    }
                    auto mouse = [&](NSEventType t, double x, double y) {
                        return [NSEvent mouseEventWithType:t
                                                  location:[view convertPoint:NSMakePoint(x, y) toView:nil]
                                             modifierFlags:0
                                                 timestamp:0
                                              windowNumber:w.windowNumber
                                                   context:nil
                                               eventNumber:0
                                                clickCount:1
                                                  pressure:1];
                    };
                    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 57, 280)];
                    [view mouseDragged:mouse(NSEventTypeLeftMouseDragged, 57, 265)];
                    [view mouseUp:mouse(NSEventTypeLeftMouseUp, 57, 265)];
                    CHECK(editor->getParamNormalized(Breath) > .7);
                    CHECK(listener.edits && listener.changes && listener.edits == listener.ends);
                    auto click = [&](double x, double y) {
                        [view mouseDown:mouse(NSEventTypeLeftMouseDown, x, y)];
                        [view mouseUp:mouse(NSEventTypeLeftMouseUp, x, y)];
                    };
                    click(872, 179);
                    click(874, 244);
                    if (loop == 0 && path.length) {
                        NSString* file =
                            [[path stringByDeletingPathExtension] stringByAppendingString:@"-Detail.png"];
                        NSBitmapImageRep* pic = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
                        [view cacheDisplayInRect:view.bounds toBitmapImageRep:pic];
                        NSData* png = [pic representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                        CHECK(png.length > 10000 && [png writeToFile:file atomically:YES]);
                    }
                    click(874, 279);
                    for (int i = 0; i < detailCount; ++i) {
                        double x = 55 + i * 64.4 + (i >= 8 ? 12 : 0);
                        [view mouseDown:mouse(NSEventTypeLeftMouseDown, x, 280)];
                        [view mouseDragged:mouse(NSEventTypeLeftMouseDragged, x, 257)];
                        [view mouseUp:mouse(NSEventTypeLeftMouseUp, x, 257)];
                    }
                    click(874, 314);
                    click(872, 179);
                    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 330, 574)];
                    float a[2048], b[2048];
                    float* pts[] = {a, b};
                    Block out(2048);
                    out.output.channelBuffers32 = pts;
                    OK(processor->process(out.data));
                    CHECK(!out.output.silenceFlags);
                    OK(v->removed());
                    CHECK(w.contentView.subviews.count == 0);
                    Block reset(2048);
                    reset.push(map, 0, 0xb0, 120, 0);
                    reset.output.channelBuffers32 = pts;
                    OK(processor->process(reset.data));
                    CHECK(reset.output.silenceFlags == 3);
                }
            }
            CHECK(!v->release());
            [w close];
        }
        OK(editor->setComponentHandler(nullptr));
        CHECK(listener.refs == 1);
        stop();
        std::puts(
            "PASS  editor attach/detach x4, 12 performance controls, detail profiles, offscreen keyboard, host begin/perform/end gestures and reset");
    }
};
} // namespace
int main(int argc, const char* argv[]) {
    CHECK(argc >= 3);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    @autoreleasepool {
        const bool ui = !std::strcmp(argv[2], "view");
        if (ui)
            [NSApplication sharedApplication];
        void* lib = dlopen(argv[1], RTLD_LOCAL | RTLD_NOW);
        if (!lib)
            std::fprintf(stderr, "%s\n", dlerror());
        CHECK(lib);
        auto entry = (bool (*)(CFBundleRef))dlsym(lib, "bundleEntry");
        auto exitBundle = (bool (*)())dlsym(lib, "bundleExit");
        auto get = (IPluginFactory * (*)()) dlsym(lib, "GetPluginFactory");
        CHECK(entry && exitBundle && get);
        CHECK(entry(nullptr));
        auto f = get();
        CHECK(f && f->countClasses() == 1);
        IPluginFactory3* details = nullptr;
        OK(f->queryInterface(IPluginFactory3_iid, (void**)&details));
        PClassInfo2 a{};
        PClassInfoW w{};
        OK(details->getClassInfo2(0, &a));
        OK(details->getClassInfoUnicode(0, &w));
        CHECK(!std::strcmp(a.version, kVersion));
        CHECK(!std::memcmp(a.cid, w.cid, sizeof(a.cid)));
        for (size_t i = 0; i < sizeof(kVersion); ++i)
            CHECK(w.version[i] == kVersion[i]);
        details->release();
        {
            Host h(f);
            if (ui)
                h.panel(argc > 3 ? [NSString stringWithUTF8String:argv[3]] : nil);
            else {
                CHECK(!std::strcmp(argv[2], "test") && (argc == 3 || argc == 4));
                h.inspect();
                h.persistence();
                h.audio();
                if (argc == 4) {
                    for (int word : {kSample32, kSample64}) {
                        std::printf("Host sample buffers %d-bit\n", word == kSample32 ? 32 : 64);
                        forEachTone(argv[3], [&](const std::string& base, int patch) {
                            h.checkTone(base, patch, word);
                        });
                    }
                }
            }
        }
        CHECK(!f->release());
        CHECK(exitBundle());
        // Keep the Cocoa bundle resident until this test host exits.
        std::puts("PASS  VST3");
    }
}
