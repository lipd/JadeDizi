// Native single-component VST 3 instrument. The adapter shares the exact
// jade::Dizi DSP and panel with the Audio Unit and the offline renderer.
#import "Panel.h"
#include "VstBindings.h"
#include "VstState.h"
#include "Dizi.h"
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <strings.h>

namespace jade::vst {
namespace {
using EventV = Steinberg::Vst::Event;
static_assert(std::atomic<double>::is_always_lock_free && std::atomic<Playing>::is_always_lock_free);
static_assert(numSaved < 32 && DetailReadout::is_always_lock_free);

void ascii(char16* dst, const char* src, int max = 128) {
    if (!dst)
        return;
    int i = 0;
    for (; i < max - 1 && src[i]; ++i)
        dst[i] = static_cast<unsigned char>(src[i]);
    dst[i] = 0;
}
const char* label(int i, int v) {
    if (i == ixProgram && v >= 0 && v < kPresetCount)
        return kPresetNames[v];
    if (i == ixBypass)
        return v ? "Bypassed" : "Active";
    return valueLabel(i, v);
}
void info(int i, ParameterInfo& p) {
    p = {};
    p.id = idOf(i);
    p.unitId = kRootUnitId;
    p.stepCount = steps(i);
    p.defaultNormalizedValue = initial(i);
    using P = ParameterInfo;
    p.flags = P::kCanAutomate;
    const char* title = nullptr;
    char buf[40];
    if (i < kParamCount) {
        title = kParams[i].name;
        if (p.stepCount)
            p.flags |= P::kIsList;
        else
            ascii(p.units, i == Tune ? "ct" : "%");
    } else if (i == ixProgram) {
        title = "Factory program";
        p.flags = P::kIsList | P::kIsProgramChange;
    } else if (i == ixBypass) {
        title = "Bypass";
        p.flags |= P::kIsBypass;
    } else {
        const int cc = controllers[i - numSaved];
        std::snprintf(buf, sizeof(buf), "MIDI CC %d", cc);
        title = cc == kAfterTouch ? "Channel pressure" : cc == kPitchBend ? "Pitch bend" : buf;
        p.flags = P::kIsHidden | P::kIsReadOnly;
    }
    ascii(p.title, title);
    ascii(p.shortTitle, title);
}
// The processor saves its musical state. There is no second independent
// preset in the editor to overwrite that state when a host restores a song.
struct Part : IComponent {
    virtual tresult load(IBStream*) = 0;
    virtual tresult save(IBStream*) = 0;
    tresult setState(IBStream* s) final { return load(s); }
    tresult getState(IBStream* s) final { return save(s); }
};
struct Editor : IEditController {
    tresult setState(IBStream*) final { return kNotImplemented; }
    tresult getState(IBStream*) final { return kNotImplemented; }
};

// The panel is the only producer. The audio callback never calls Cocoa,
// locks a mutex, allocates a buffer or waits for an editor.
struct Monitor {
    std::atomic<float> cc[kParamCount]{};
    std::atomic<int> key{-1}, art{-1};
    std::atomic<float> meter{0}, finger{-1}, flow{0};
    std::atomic<Playing> playing{Playing{}};
    DetailReadout detail{PlayingDetail{}};
    std::atomic<unsigned> serial{0};
    Monitor() {
        for (auto& v : cc)
            v.store(-1.f);
    }
    void publish(Dizi& instrument, float gain) {
        for (int i = 0; i < kParamCount; ++i)
            cc[i].store(instrument.controller(i), std::memory_order_relaxed);
        key.store(instrument.soundingNote(), std::memory_order_relaxed);
        art.store(instrument.soundingArt(), std::memory_order_relaxed);
        meter.store(gain, std::memory_order_relaxed);
        finger.store(instrument.fingerPitch(), std::memory_order_relaxed);
        flow.store(instrument.airflow(), std::memory_order_relaxed);
        playing.store(instrument.performance(), std::memory_order_relaxed);
        detail.store(instrument.detail(), std::memory_order_relaxed);
        serial.fetch_add(1, std::memory_order_release);
    }
};
struct Keyboard {
    struct Key {
        int a, b, c;
    };
    static constexpr unsigned capacity = 1024;
    Key ring[capacity]{};
    std::atomic<unsigned> read{0}, write{0};
    std::atomic<bool> panic{false};
    void push(int a, int b, int c) {
        unsigned k = write.load(std::memory_order_relaxed);
        if (k - read.load(std::memory_order_acquire) >= capacity) {
            panic = true;
            return;
        }
        ring[k % capacity] = {a, b, c};
        write.store(k + 1, std::memory_order_release);
    }
    void deliver(Dizi& d) {
        unsigned r = read.load(std::memory_order_relaxed), end = write.load(std::memory_order_acquire);
        if (panic.exchange(false))
            d.reset();
        else
            for (; r != end; ++r) {
                const auto key = ring[r % capacity];
                d.midi(key.a, key.b, key.c);
            }
        read.store(end, std::memory_order_release);
    }
};
struct Cursor {
    IParamValueQueue* queue;
    int index, total, at;
    int next;
    double n;
    void fetch(int limit) {
        next = limit;
        while (at < total) {
            int32 t = 0;
            double x = 0;
            if (queue->getPoint(at++, t, x) != kResultOk)
                break;
            if (!std::isfinite(x))
                continue;
            n = clean(x);
            next = std::clamp(t, 0, limit - 1);
            break;
        }
    }
    int order() const {
        if (index == ixProgram)
            return -2;
        if (index < numSaved)
            return -1;
        const int cc = controllers[index - numSaved];
        // CC80 samples the mouth position and duration. A host may send
        // these on the same frame, with the trigger queue arriving first.
        return cc == 120 || cc == 121 ? 0 : cc == 28 ? 2 : cc == 80 ? 3 : 1;
    }
};

class Instrument final : public Part,
                         public Editor,
                         public IAudioProcessor,
                         public IMidiMapping,
                         public IUnitInfo,
                         public IKeyswitchController,
                         public IProcessContextRequirements {
    std::atomic<uint32> refs{1};
    IComponentHandler* handler = nullptr;
    Dizi d;
    std::atomic<double> displayed[numSaved]{};
    std::atomic<uint32> pending{0};
    std::atomic<bool> processing{false};
    double rate = 48000;
    bool initialized = false, active = false, output = true, events = true, muted = false;
    int32 word = kSample32;
    float ramp = 1;
    void show(int i, double n) {
        if (i == ixProgram) {
            int p = int(plain(i, n));
            for (int j = 0; j < kParamCount; ++j)
                displayed[j] = unit(j, presetValue(p, j));
        }
        displayed[i] = compact(i, n);
    }
    void sync() {
        const uint32 changes = pending.exchange(0, std::memory_order_acquire);
        if (!changes)
            return;
        for (int i = 0; i < kParamCount; ++i)
            if (changes & (1u << i))
                d.setParameter(i, dial(i, displayed[i]));
        if (changes & (1u << ixBypass))
            muted = displayed[ixBypass] >= .5;
    }
    void reset() {
        sync();
        d.reset();
        ramp = muted ? 0 : 1;
        monitor.publish(d, 0);
    }
    void apply(int i, double n) {
        if (i < numSaved) {
            show(i, n);
            if (i == ixProgram) {
                int p = int(plain(i, n));
                for (int j = 0; j < kParamCount; ++j)
                    d.setParameter(j, presetValue(p, j));
            } else if (i == ixBypass)
                muted = n >= .5;
            else
                d.setParameter(i, dial(i, n));
            return;
        }
        if (std::abs(n - inactiveMidi) < 1.e-7)
            return;
        int cc = controllers[i - numSaved], v = int(plain(i, n));
        if (cc == kAfterTouch)
            d.midi(0xd0, v, 0);
        else if (cc == kPitchBend)
            d.midi(0xe0, v & 127, v >> 7);
        else
            d.midi(0xb0, cc, v);
    }
    void key(const EventV& e) {
        auto send = [&](int type, int k, float v, int channel) {
            if (validBus(e.busIndex, channel) && k >= 0 && k < 128 && std::isfinite(v)) {
                int data = int(std::round(clean(v) * 127));
                if (type == 0x90 && v > 0 && data == 0)
                    data = 1;
                d.midi(type | channel, k, data);
            }
        };
        switch (e.type) {
        case EventV::kNoteOnEvent:
            send(0x90, e.noteOn.pitch, e.noteOn.velocity, e.noteOn.channel);
            break;
        case EventV::kNoteOffEvent:
            send(0x80, e.noteOff.pitch, e.noteOff.velocity, e.noteOff.channel);
            break;
        case EventV::kPolyPressureEvent:
            send(0xa0, e.polyPressure.pitch, e.polyPressure.pressure, e.polyPressure.channel);
            break;
        default:
            break;
        }
    }
    void render(AudioBusBuffers* bus, int start, int size, float& peak) {
        constexpr int block = 512;
        float left[block], right[block];
        const float slope = float(1. / (.003 * rate));
        while (size > 0) {
            const int n = std::min(block, size);
            d.render(left, right, n);
            for (int i = 0; i < n; ++i) {
                ramp = muted ? std::max(0.f, ramp - slope) : std::min(1.f, ramp + slope);
                float l = output ? left[i] * ramp : 0, r = output ? right[i] * ramp : 0;
                peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
                if (bus) {
                    if (word == kSample32) {
                        bus->channelBuffers32[0][start + i] = l;
                        bus->channelBuffers32[1][start + i] = r;
                    } else {
                        bus->channelBuffers64[0][start + i] = l;
                        bus->channelBuffers64[1][start + i] = r;
                    }
                }
            }
            size -= n;
            start += n;
        }
    }

  public:
    Monitor monitor;
    Keyboard keyboard;
    Instrument() {
        for (int i = 0; i < numSaved; ++i)
            displayed[i] = initial(i);
    }
    ~Instrument() {
        if (handler)
            handler->release();
    }
    uint32 addRef() override { return ++refs; }
    uint32 release() override {
        uint32 n = --refs;
        if (!n)
            delete this;
        return n;
    }
    tresult queryInterface(const TUID uid, void** object) override {
        if (!object)
            return kInvalidArgument;
        *object = nullptr;
        if (same(uid, FUnknown_iid) || same(uid, IPluginBase_iid) || same(uid, IComponent_iid))
            *object = static_cast<IComponent*>(this);
        else if (same(uid, IAudioProcessor_iid))
            *object = static_cast<IAudioProcessor*>(this);
        else if (same(uid, IEditController_iid))
            *object = static_cast<IEditController*>(this);
        else if (same(uid, IMidiMapping_iid))
            *object = static_cast<IMidiMapping*>(this);
        else if (same(uid, IUnitInfo_iid))
            *object = static_cast<IUnitInfo*>(this);
        else if (same(uid, IKeyswitchController_iid))
            *object = static_cast<IKeyswitchController*>(this);
        else if (same(uid, IProcessContextRequirements_iid))
            *object = static_cast<IProcessContextRequirements*>(this);
        else
            return kNoInterface;
        addRef();
        return kResultOk;
    }
    tresult initialize(FUnknown*) override {
        if (initialized)
            return kResultFalse;
        initialized = true;
        return kResultOk;
    }
    tresult terminate() override {
        setComponentHandler(nullptr);
        initialized = false;
        active = false;
        processing = false;
        return kResultOk;
    }
    tresult getControllerClassId(TUID) override { return kResultFalse; }
    tresult setIoMode(IoMode) override { return kResultOk; }
    int32 getBusCount(MediaType type, BusDirection dir) override {
        return (type == kAudio && dir == kOutput) || (type == kEvent && dir == kInput);
    }
    tresult getBusInfo(MediaType type, BusDirection dir, int32 i, BusInfo& b) override {
        if (i != 0 || !getBusCount(type, dir))
            return kInvalidArgument;
        b = {};
        b.mediaType = type;
        b.direction = dir;
        b.channelCount = type == kAudio ? 2 : 16;
        ascii(b.name, type == kAudio ? "Dizi stereo" : "Performance");
        b.busType = kMain;
        b.flags = BusInfo::kDefaultActive;
        return kResultOk;
    }
    tresult getRoutingInfo(RoutingInfo&, RoutingInfo&) override { return kNotImplemented; }
    tresult activateBus(MediaType type, BusDirection dir, int32 i, TBool state) override {
        if (i != 0 || !getBusCount(type, dir))
            return kInvalidArgument;
        (type == kAudio ? output : events) = state;
        return kResultOk;
    }
    tresult setActive(TBool state) override {
        if (state && !active) {
            pending.fetch_or((1u << numSaved) - 1);
            sync();
            d.prepare(rate);
            reset();
        } else if (!state && active) {
            processing = false;
            reset();
        }
        active = state;
        return kResultOk;
    }
    tresult load(IBStream* s) override {
        Record rec;
        if (!rec.read(s))
            return kResultFalse;
        for (int i = 0; i < numSaved; ++i)
            displayed[i] = compact(i, rec.params[i]);
        pending.fetch_or((1u << numSaved) - 1, std::memory_order_release);
        return kResultOk;
    }
    tresult save(IBStream* s) override {
        Record rec;
        for (int i = 0; i < numSaved; ++i)
            rec.params[i] = displayed[i];
        return rec.write(s) ? kResultOk : kResultFalse;
    }
    tresult setComponentState(IBStream* s) override {
        tresult ok = load(s);
        if (ok == kResultOk && handler)
            handler->restartComponent(kParamValuesChanged);
        return ok;
    }

    // Audio and event buses. A zero-frame process call still flushes parameters.
    tresult setBusArrangements(SpeakerArrangement*, int32 ins, SpeakerArrangement* outs, int32 n) override {
        return !ins && n == 1 && outs && outs[0] == SpeakerArr::kStereo ? kResultTrue : kResultFalse;
    }
    tresult getBusArrangement(BusDirection dir, int32 i, SpeakerArrangement& a) override {
        if (dir != kOutput || i != 0)
            return kInvalidArgument;
        a = SpeakerArr::kStereo;
        return kResultOk;
    }
    tresult canProcessSampleSize(int32 bits) override {
        return bits == kSample32 || bits == kSample64 ? kResultTrue : kResultFalse;
    }
    uint32 getLatencySamples() override { return 0; }
    uint32 getTailSamples() override { return uint32(std::ceil(rate * 2.5)); }
    uint32 getProcessContextRequirements() override { return 0; }
    tresult setupProcessing(ProcessSetup& setup) override {
        if (!std::isfinite(setup.sampleRate) || setup.sampleRate < 22050 || setup.sampleRate > 192000 ||
            setup.maxSamplesPerBlock < 0 || canProcessSampleSize(setup.symbolicSampleSize) != kResultTrue)
            return kResultFalse;
        rate = setup.sampleRate;
        word = setup.symbolicSampleSize;
        d.prepare(rate);
        reset();
        return kResultOk;
    }
    tresult setProcessing(TBool state) override {
        if (!state && processing)
            reset();
        processing = state;
        return kResultOk;
    }
    tresult process(ProcessData& data) override {
        if (data.numSamples < 0 || data.numOutputs < 0)
            return kInvalidArgument;
        const int frames = data.numSamples, limit = std::max(frames, 1);
        AudioBusBuffers* bus = nullptr;
        if (data.numOutputs > 0 && data.outputs && frames) {
            if (data.symbolicSampleSize != word)
                return kInvalidArgument;
            auto& b = *data.outputs;
            if (b.numChannels == 2 &&
                (word == kSample32 ? b.channelBuffers32 && b.channelBuffers32[0] && b.channelBuffers32[1]
                                   : b.channelBuffers64 && b.channelBuffers64[0] && b.channelBuffers64[1]))
                bus = &b;
            else if (b.numChannels > 0 && output)
                return kInvalidArgument;
        }
        sync();
        keyboard.deliver(d);
        // Merge the already-sorted parameter queues at their exact sample
        // positions. Ordering on a shared frame is explicit and independent
        // of the order in which a host happened to construct its queues.
        Cursor q[count];
        int used = 0;
        if (auto* pc = data.inputParameterChanges) {
            const int total = pc->getParameterCount();
            for (int i = 0; i < total && used < count; ++i) {
                auto* queue = pc->getParameterData(i);
                if (!queue)
                    continue;
                const int idx = indexOf(queue->getParameterId());
                if (idx < 0)
                    continue;
                Cursor c{queue, idx, queue->getPointCount(), 0, limit, 0};
                c.fetch(limit);
                if (c.next == limit)
                    continue;
                int j = used++;
                while (j > 0 && q[j - 1].order() > c.order()) {
                    q[j] = q[j - 1];
                    --j;
                }
                q[j] = c;
            }
        }
        IEventList* list = events ? data.inputEvents : nullptr;
        const int n = list ? list->getEventCount() : 0;
        EventV e{};
        int eventAt = 0, when = limit;
        auto advance = [&]() {
            when = limit;
            if (eventAt < n && list->getEvent(eventAt++, e) == kResultOk)
                when = std::clamp(e.sampleOffset, 0, limit - 1);
        };
        advance();
        int pos = 0;
        float peak = 0;
        for (;;) {
            int next = when;
            for (int j = 0; j < used; ++j)
                next = std::min(next, q[j].next);
            if (next > pos && frames) {
                render(bus, pos, next - pos, peak);
                pos = next;
            }
            if (next == limit)
                break;
            // Preserve note ordering within a bus, including overlapped trills.
            while (when <= next && e.type == EventV::kNoteOffEvent) {
                key(e);
                advance();
            }
            for (int j = 0; j < used; ++j) {
                Cursor& c = q[j];
                while (c.next <= next) {
                    apply(c.index, c.n);
                    c.fetch(limit);
                }
            }
            while (when <= next) {
                key(e);
                advance();
            }
        }
        if (bus)
            bus->silenceFlags = peak > 0 ? 0 : 3;
        monitor.publish(d, peak);
        return kResultOk;
    }

    // Public knobs are host parameters. Hidden MIDI destinations are
    // performance messages, never mixed into the saved instrument state.
    int32 getParameterCount() override { return count; }
    tresult getParameterInfo(int32 i, ParameterInfo& p) override {
        if (i < 0 || i >= count)
            return kInvalidArgument;
        info(i, p);
        return kResultOk;
    }
    tresult getParamStringByValue(ParamID id, ParamValue n, String128 out) override {
        int i = indexOf(id);
        if (i < 0 || !out || !std::isfinite(n))
            return kInvalidArgument;
        double value = plain(i, n);
        if (steps(i))
            ascii(out, label(i, int(value)));
        else {
            char buf[64];
            if (i >= numSaved && std::abs(n - inactiveMidi) < 1.e-7)
                std::snprintf(buf, sizeof(buf), "Off");
            else
                std::snprintf(buf, sizeof(buf), i >= numSaved ? "%.0f" : "%.2f", value);
            ascii(out, buf);
        }
        return kResultOk;
    }
    tresult getParamValueByString(ParamID id, TChar* str, ParamValue& v) override {
        int i = indexOf(id);
        if (i < 0 || !str)
            return kInvalidArgument;
        char buf[128]{};
        for (int j = 0; j < 127 && str[j]; ++j) {
            if (str[j] > 127)
                return kResultFalse;
            buf[j] = char(str[j]);
        }
        if (i >= numSaved && !strcasecmp(buf, "Off")) {
            v = inactiveMidi;
            return kResultOk;
        }
        if (steps(i))
            for (int j = 0; j <= steps(i); ++j)
                if (!strcasecmp(buf, label(i, j))) {
                    v = normalize(i, j);
                    return kResultOk;
                }
        char* end = nullptr;
        double value = std::strtod(buf, &end);
        if (end == buf || !std::isfinite(value))
            return kResultFalse;
        while (*end == ' ')
            ++end;
        if (*end && std::strcmp(end, "%") && std::strcmp(end, "ct"))
            return kResultFalse;
        v = normalize(i, value);
        return kResultOk;
    }
    ParamValue normalizedParamToPlain(ParamID id, ParamValue v) override { return plain(indexOf(id), v); }
    ParamValue plainParamToNormalized(ParamID id, ParamValue v) override { return normalize(indexOf(id), v); }
    ParamValue getParamNormalized(ParamID id) override {
        int i = indexOf(id);
        return i < 0 ? 0. : i < numSaved ? displayed[i].load() : initial(i);
    }
    tresult setParamNormalized(ParamID id, ParamValue v) override {
        int i = indexOf(id);
        if (i < 0 || !std::isfinite(v))
            return kInvalidArgument;
        if (i < numSaved) {
            // Some hosts replay every saved parameter after load. Repeating
            // the current program number must not erase the user's edits.
            if (i == ixProgram && compact(i, v) == displayed[i])
                return kResultOk;
            show(i, v);
            if (i == ixProgram && handler)
                handler->restartComponent(kParamValuesChanged);
            // During playback, changes from the host travel in process()
            // with a sample offset. Never move them to the start of a block.
            if (!processing)
                pending.fetch_or(i == ixProgram ? (1u << kParamCount) - 1 : 1u << i,
                                 std::memory_order_release);
        }
        return kResultOk;
    }
    tresult setComponentHandler(IComponentHandler* h) override {
        if (h)
            h->addRef();
        auto* old = handler;
        handler = h;
        if (old)
            old->release();
        return kResultOk;
    }
    void userEdit(int i, float v) {
        if (i < 0 || i >= kParamCount)
            return;
        double n = unit(i, v);
        displayed[i] = n;
        pending.fetch_or(1u << i, std::memory_order_release);
        if (handler)
            handler->performEdit(i, n);
    }
    void userGesture(int i, bool start) {
        if (!handler || i < 0 || i >= kParamCount)
            return;
        if (start)
            handler->beginEdit(i);
        else
            handler->endEdit(i);
    }
    IPlugView* createView(FIDString name) override;
    tresult getMidiControllerAssignment(int32 bus, int16 ch, CtrlNumber cc, ParamID& dst) override {
        dst = kNoParamId;
        if (!validBus(bus, ch))
            return kResultFalse;
        for (int k : controllers)
            if (k == cc) {
                dst = midiBase + k;
                return kResultTrue;
            }
        return kResultFalse;
    }
    int32 getKeyswitchCount(int32 bus, int16 ch) override { return validBus(bus, ch) ? ArtCount : 0; }
    tresult getKeyswitchInfo(int32 bus, int16 ch, int32 k, KeyswitchInfo& sw) override {
        if (!validBus(bus, ch) || k < 0 || k >= ArtCount)
            return kInvalidArgument;
        sw = {};
        sw.typeId = kNoteOnKeyswitchTypeID;
        sw.unitId = kRootUnitId;
        sw.keyswitchMin = sw.keyswitchMax = k + 24;
        sw.keyRemapped = -1;
        ascii(sw.title, kArtNames[k]);
        ascii(sw.shortTitle, kArtNames[k]);
        return kResultOk;
    }
    int32 getUnitCount() override { return 1; }
    tresult getUnitInfo(int32 i, UnitInfo& u) override {
        if (i != 0)
            return kInvalidArgument;
        u = {};
        u.id = kRootUnitId;
        u.parentUnitId = kNoParentUnitId;
        u.programListId = patches;
        ascii(u.name, kName);
        return kResultOk;
    }
    int32 getProgramListCount() override { return 1; }
    tresult getProgramListInfo(int32 i, ProgramListInfo& l) override {
        if (i != 0)
            return kInvalidArgument;
        l = {};
        l.id = patches;
        l.programCount = kPresetCount;
        ascii(l.name, "Jade Dizi presets");
        return kResultOk;
    }
    tresult getProgramName(ProgramListID list, int32 i, String128 name) override {
        if (!validPreset(list, i) || !name)
            return kInvalidArgument;
        ascii(name, kPresetNames[i]);
        return kResultOk;
    }
    tresult getProgramInfo(ProgramListID, int32, Steinberg::Vst::CString, String128) override {
        return kResultFalse;
    }
    tresult hasProgramPitchNames(ProgramListID list, int32 i) override {
        return validPreset(list, i) ? kResultTrue : kResultFalse;
    }
    tresult getProgramPitchName(ProgramListID list, int32 i, int16 pitch, String128 name) override {
        if (!validPreset(list, i) || pitch < 24 || pitch >= 24 + ArtCount || !name)
            return kResultFalse;
        ascii(name, kArtNames[pitch - 24]);
        return kResultOk;
    }
    UnitID getSelectedUnit() override { return kRootUnitId; }
    tresult selectUnit(UnitID id) override { return id == kRootUnitId ? kResultTrue : kResultFalse; }
    tresult getUnitByBus(MediaType type, BusDirection dir, int32 bus, int32 ch, UnitID& id) override {
        if (!getBusCount(type, dir) || !validBus(bus, ch) || (type == kAudio && ch > 1))
            return kResultFalse;
        id = kRootUnitId;
        return kResultOk;
    }
    tresult setUnitProgramData(int32, int32, IBStream*) override { return kNotImplemented; }
};

class PanelHost final : public JadePanelHost {
    Instrument& p;
    unsigned serial = 0;
    CFAbsoluteTime last = 0;
    bool stale() {
        unsigned s = p.monitor.serial.load(std::memory_order_acquire);
        const double now = CFAbsoluteTimeGetCurrent();
        if (s != serial) {
            serial = s;
            last = now;
        }
        return now - last > .25;
    }

  public:
    explicit PanelHost(Instrument& plugin) : p(plugin) { p.addRef(); }
    ~PanelHost() override { p.release(); }
    float get(int i) override { return dial(i, p.getParamNormalized(i)); }
    float controller(int i) override { return p.monitor.cc[i]; }
    void set(int i, float v) override { p.userEdit(i, v); }
    void gesture(int i, bool start) override { p.userGesture(i, start); }
    void midi(int s, int a, int b) override { p.keyboard.push(s, a, b); }
    int note() override { return stale() ? -1 : p.monitor.key.load(); }
    int art() override { return stale() ? -1 : p.monitor.art.load(); }
    float meter() override { return stale() ? 0 : p.monitor.meter.load(); }
    float finger() override { return stale() ? -1 : p.monitor.finger.load(); }
    float flow() override { return stale() ? 0 : p.monitor.flow.load(); }
    PlayingDetail detail() override { return p.monitor.detail.load(); }
    Playing performance() override { return p.monitor.playing.load(); }
};
class View final : public IPlugView {
    std::atomic<uint32> refs{1};
    Instrument& p;
    JadeDiziPanel* panel = nil;
    IPlugFrame* frame = nullptr;

  public:
    explicit View(Instrument& inst) : p(inst) { p.addRef(); }
    ~View() {
        removed();
        setFrame(nullptr);
        p.release();
    }
    uint32 addRef() override { return ++refs; }
    uint32 release() override {
        auto n = --refs;
        if (!n)
            delete this;
        return n;
    }
    tresult queryInterface(const TUID id, void** out) override {
        if (!out)
            return kInvalidArgument;
        *out = nullptr;
        if (!same(id, FUnknown_iid) && !same(id, IPlugView_iid))
            return kNoInterface;
        *out = static_cast<IPlugView*>(this);
        addRef();
        return kResultOk;
    }
    tresult isPlatformTypeSupported(FIDString type) override {
        return type && !std::strcmp(type, kPlatformTypeNSView) ? kResultTrue : kResultFalse;
    }
    tresult attached(void* parent, FIDString type) override {
        if (!parent || !NSThread.isMainThread || panel || isPlatformTypeSupported(type) != kResultTrue)
            return kResultFalse;
        @autoreleasepool {
            panel = [[JadeDiziPanel alloc] initWithHost:new PanelHost(p)];
            panel.frame = NSMakeRect(0, 0, kJadeWidth, kJadeHeight);
            [(__bridge NSView*)parent addSubview:panel];
        }
        return panel ? kResultOk : kResultFalse;
    }
    tresult removed() override {
        @autoreleasepool {
            [panel releaseKeys];
            [panel removeFromSuperview];
            panel = nil;
        }
        return kResultOk;
    }
    tresult onWheel(float) override { return kResultFalse; }
    tresult onKeyDown(char16, int16, int16) override { return kResultFalse; }
    tresult onKeyUp(char16, int16, int16) override { return kResultFalse; }
    tresult getSize(ViewRect* r) override {
        if (!r)
            return kInvalidArgument;
        *r = ViewRect(0, 0, kJadeWidth, kJadeHeight);
        return kResultOk;
    }
    tresult onSize(ViewRect* r) override {
        return r && r->getWidth() == kJadeWidth && r->getHeight() == kJadeHeight ? kResultTrue : kResultFalse;
    }
    tresult onFocus(TBool state) override {
        if (!state)
            [panel releaseKeys];
        return kResultOk;
    }
    tresult setFrame(IPlugFrame* f) override {
        if (f)
            f->addRef();
        auto* old = frame;
        frame = f;
        if (old)
            old->release();
        return kResultOk;
    }
    tresult canResize() override { return kResultFalse; }
    tresult checkSizeConstraint(ViewRect* r) override { return getSize(r); }
};
IPlugView* Instrument::createView(FIDString name) {
    if (!name || std::strcmp(name, ViewType::kEditor))
        return nullptr;
    return new (std::nothrow) View(*this);
}
class Factory final : public IPluginFactory3 {
    std::atomic<uint32> refs{1};

  public:
    uint32 addRef() override { return ++refs; }
    uint32 release() override {
        auto n = --refs;
        if (!n)
            delete this;
        return n;
    }
    tresult queryInterface(const TUID id, void** out) override {
        if (!out)
            return kInvalidArgument;
        *out = nullptr;
        if (!same(id, FUnknown_iid) && !same(id, IPluginFactory_iid) && !same(id, IPluginFactory2_iid) &&
            !same(id, IPluginFactory3_iid))
            return kNoInterface;
        *out = static_cast<IPluginFactory3*>(this);
        addRef();
        return kResultOk;
    }
    tresult getFactoryInfo(PFactoryInfo* p) override {
        if (!p)
            return kInvalidArgument;
        *p = PFactoryInfo(kVendor, "", "", PFactoryInfo::kUnicode);
        return kResultOk;
    }
    int32 countClasses() override { return 1; }
    tresult getClassInfo(int32 i, PClassInfo* p) override {
        if (i || !p)
            return kInvalidArgument;
        *p = PClassInfo(kProcessor, PClassInfo::kManyInstances, kVstAudioEffectClass, kName);
        return kResultOk;
    }
    tresult getClassInfo2(int32 i, PClassInfo2* p) override {
        if (i || !p)
            return kInvalidArgument;
        *p = PClassInfo2(kProcessor, PClassInfo::kManyInstances, kVstAudioEffectClass, kName, 0,
                         "Instrument|Synth", kVendor, kVersion, kVstVersionString);
        return kResultOk;
    }
    tresult getClassInfoUnicode(int32 i, PClassInfoW* p) override {
        if (i || !p)
            return kInvalidArgument;
        PClassInfo2 info;
        const auto status = getClassInfo2(i, &info);
        if (status != kResultOk)
            return status;
        p->fromAscii(info);
        return kResultOk;
    }
    tresult setHostContext(FUnknown*) override { return kResultOk; }
    tresult createInstance(FIDString cid, FIDString iid, void** obj) override {
        if (!obj)
            return kInvalidArgument;
        *obj = nullptr;
        if (!same(cid, kProcessor))
            return kNoInterface;
        try {
            Instrument* p = new Instrument;
            auto ok = p->queryInterface(iid, obj);
            p->release();
            return ok;
        } catch (...) {
            return kOutOfMemory;
        }
    }
};
} // namespace
} // namespace jade::vst
extern "C" SMTG_EXPORT_SYMBOL bool bundleEntry(CFBundleRef) {
    return true;
}
extern "C" SMTG_EXPORT_SYMBOL bool bundleExit() {
    return true;
}
extern "C" SMTG_EXPORT_SYMBOL Steinberg::IPluginFactory* GetPluginFactory() {
    return new (std::nothrow) jade::vst::Factory;
}
