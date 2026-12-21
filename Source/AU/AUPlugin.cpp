// AUv2 adapter. Only the render thread accesses the prepared synthesis engine.
// Host-visible controls are atomic. Timestamped MIDI and automation share one queue.
#include "Controls.h"
#include "Dizi.h"
#include "AUDisplay.h"
#include "AUQueue.h"
#include "AUState.h"

#include <AudioToolbox/AudioToolbox.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>

namespace {
using namespace jade;
using namespace jade::au;
using Scope = AudioUnitScope;
using Element = AudioUnitElement;
using Property = AudioUnitPropertyID;
using Param = AudioUnitParameterID;
constexpr auto global = kAudioUnitScope_Global;
constexpr auto output = kAudioUnitScope_Output;
constexpr UInt32 maxBlock = 1u << 18;
constexpr UInt32 formatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;

CFStringRef stringOf(const char* text) {
    return CFStringCreateWithCString(nullptr, text, kCFStringEncodingUTF8);
}
bool isIndex(Param p) {
    return kParams[p].maximum > 1.f;
}
OSStatus validParam(Param p, Scope s, Element e) {
    if (s != global)
        return kAudioUnitErr_InvalidScope;
    if (e != 0)
        return kAudioUnitErr_InvalidElement;
    return p < kParamCount ? noErr : kAudioUnitErr_InvalidParameter;
}
const AUPreset* factory(int i) {
    // CFArray returns stable pointers to AUPreset structs, not CF objects.
    static const auto presets = [] {
        std::array<AUPreset, kPresetCount> list{};
        for (int n = 0; n < kPresetCount; ++n)
            list[n] = {n, stringOf(kPresetNames[n])};
        return list;
    }();
    return &presets[i];
}

struct Unit : AudioComponentPlugInInterface {
    AudioUnit instance = nullptr;
    Dizi engine;
    bool started = false;
    UInt32 frames = 4096, alloc = 1, offline = 0;
    double rate = 44100;
    std::unique_ptr<float[]> buffer;
    std::atomic<OSStatus> lastError{noErr};
    // Store a value and its pending flag together so that an in-flight
    // automation ramp cannot overwrite a concurrent edit from the UI.
    struct Value {
        float number;
        UInt32 pending;
    };
    static_assert(std::atomic<Value>::is_always_lock_free);
    std::atomic<Value> values[kParamCount];
    std::atomic<bool> panic{false};
    std::atomic<SInt32> note{-1}, art{0};
    std::atomic<float> peak{0}, finger{-1}, flow{0};
    std::atomic<Playing> player{Playing{}};
    static_assert(DetailReadout::is_always_lock_free);
    DetailReadout detail{PlayingDetail{}};
    std::atomic<float> overrides[kParamCount];
    std::atomic<UInt32> serial{0};
    Queue queue;
    Event pending[maxEvents];
    UInt32 count = 0;
    struct Ramp {
        UInt32 pos, length;
        float start, end;
    };
    Ramp ramps[kParamCount]{};
    struct Observer {
        std::atomic<AudioUnitPropertyListenerProc> callback{nullptr};
        std::atomic<void*> user{nullptr};
        std::atomic<Property> id{0};
    } listeners[128];
    struct Notify {
        std::atomic<AURenderCallback> callback{nullptr};
        std::atomic<void*> user{nullptr};
    } notifications[32];
    std::mutex registry, stateLock;
    AUPreset current{0, nullptr};

    static Unit& from(void* self) {
        return *static_cast<Unit*>(static_cast<AudioComponentPlugInInterface*>(self));
    }
    Unit() : AudioComponentPlugInInterface{open, close, lookup, nullptr} {
        current.presetName = stringOf(kPresetNames[0]);
        for (int i = 0; i < kParamCount; ++i) {
            set(i, kParams[i].initial);
            overrides[i] = -1.f;
        }
    }
    ~Unit() { CFRelease(current.presetName); }
    static OSStatus open(void* self, AudioComponentInstance i) {
        from(self).instance = i;
        return noErr;
    }
    static OSStatus close(void* self) {
        delete &from(self);
        return noErr;
    }

    void set(Param p, float v) {
        v = bounded(p, v);
        values[p].store({v, 1}, std::memory_order_release);
        if (p == Technique)
            art.store(int(v), std::memory_order_relaxed);
    }
    void sync(bool all) {
        for (int i = 0; i < kParamCount; ++i) {
            Value v = values[i].load(std::memory_order_acquire);
            if (!all && !v.pending)
                continue;
            if (v.pending)
                values[i].compare_exchange_strong(v, {v.number, 0});
            engine.setParameter(i, v.number);
        }
    }
    void send(Property id, Scope s = global, Element e = 0) {
        for (auto& l : listeners) {
            auto fn = l.callback.load();
            if (fn && l.id.load() == id)
                fn(l.user.load(), instance, id, s, e);
        }
    }
    static OSStatus listen(void* self, Property p, AudioUnitPropertyListenerProc fn, void* u) {
        Unit& a = from(self);
        if (!fn)
            return kAudio_ParamError;
        std::lock_guard<std::mutex> guard(a.registry);
        for (auto& l : a.listeners)
            if (!l.callback.load()) {
                l.id = p;
                l.user = u;
                l.callback = fn;
                return noErr;
            }
        return kAudioUnitErr_CannotDoInCurrentContext;
    }
    static OSStatus remove(void* self, Property p, AudioUnitPropertyListenerProc fn, void* u, bool any) {
        Unit& a = from(self);
        std::lock_guard<std::mutex> guard(a.registry);
        for (auto& l : a.listeners)
            if (l.callback.load() == fn && l.id.load() == p && (any || l.user.load() == u))
                l.callback = nullptr;
        return noErr;
    }
    static OSStatus unlisten(void* self, Property p, AudioUnitPropertyListenerProc fn) {
        return remove(self, p, fn, nullptr, true);
    }
    static OSStatus unlistenUser(void* self, Property p, AudioUnitPropertyListenerProc fn, void* u) {
        return remove(self, p, fn, u, false);
    }
    static OSStatus addNotify(void* self, AURenderCallback fn, void* u) {
        Unit& a = from(self);
        if (!fn)
            return kAudio_ParamError;
        std::lock_guard<std::mutex> guard(a.registry);
        for (auto& n : a.notifications)
            if (!n.callback.load()) {
                n.user = u;
                n.callback = fn;
                return noErr;
            }
        return kAudioUnitErr_CannotDoInCurrentContext;
    }
    static OSStatus removeNotify(void* self, AURenderCallback fn, void* u) {
        Unit& a = from(self);
        std::lock_guard<std::mutex> guard(a.registry);
        for (auto& n : a.notifications)
            if (n.callback.load() == fn && n.user.load() == u)
                n.callback = nullptr;
        return noErr;
    }

    CFDictionaryRef save() {
        std::lock_guard<std::mutex> guard(stateLock);
        Preset saved;
        saved.entry = current;
        for (int i = 0; i < kParamCount; ++i)
            saved.values[i] = values[i].load().number;
        return saved.create();
    }
    void rename(int n, CFStringRef name) {
        auto copy = CFStringCreateCopy(nullptr, name ? name : CFSTR("Jade Dizi"));
        CFRelease(current.presetName);
        current = {n, copy};
    }
    OSStatus restore(CFDictionaryRef d) {
        Preset saved;
        if (!saved.read(d))
            return kAudioUnitErr_InvalidPropertyValue;
        std::lock_guard<std::mutex> guard(stateLock);
        rename(saved.entry.presetNumber, saved.entry.presetName);
        for (int i = 0; i < kParamCount; ++i)
            set(i, saved.values[i]);
        return noErr;
    }
    OSStatus select(const AUPreset& p) {
        int n = p.presetNumber;
        if (n >= kPresetCount)
            return kAudioUnitErr_InvalidPropertyValue;
        std::lock_guard<std::mutex> guard(stateLock);
        if (n >= 0) {
            for (int i = 0; i < kParamCount; ++i)
                set(i, presetValue(n, i));
            rename(n, factory(n)->presetName);
        } else
            rename(n, p.presetName);
        return noErr;
    }

    static OSStatus info(void*, Property id, Scope s, Element e, UInt32* size, Boolean* writable) {
        if (size)
            *size = 0;
        if (writable)
            *writable = false;
        bool write = false;
        UInt32 n = 0;
        switch (id) {
        case kAudioUnitProperty_ElementCount:
            if (s > kAudioUnitScope_Part)
                return kAudioUnitErr_InvalidScope;
            n = sizeof(UInt32);
            break;
        case kAudioUnitProperty_ParameterList:
            n = s == global ? kParamCount * sizeof(Param) : 0;
            break;
        case kAudioUnitProperty_ParameterInfo:
        case kAudioUnitProperty_ParameterValueStrings:
            if (auto err = validParam(e, s, 0))
                return err;
            if (id == kAudioUnitProperty_ParameterInfo)
                n = sizeof(AudioUnitParameterInfo);
            else if (isIndex(e))
                n = sizeof(CFArrayRef);
            else
                return kAudioUnitErr_InvalidProperty;
            break;
        case kAudioUnitProperty_SampleRate:
        case kAudioUnitProperty_StreamFormat:
        case kAudioUnitProperty_ShouldAllocateBuffer:
            if (s != output)
                return kAudioUnitErr_InvalidScope;
            if (e != 0)
                return kAudioUnitErr_InvalidElement;
            write = true;
            n = id == kAudioUnitProperty_SampleRate     ? sizeof(Float64)
                : id == kAudioUnitProperty_StreamFormat ? sizeof(AudioStreamBasicDescription)
                                                        : sizeof(UInt32);
            break;
        default:
            if (s != global)
                return kAudioUnitErr_InvalidScope;
            if (e != 0)
                return kAudioUnitErr_InvalidElement;
            switch (id) {
            case kAudioUnitProperty_MaximumFramesPerSlice:
            case kAudioUnitProperty_OfflineRender:
                write = true;
                n = sizeof(UInt32);
                break;
            case kAudioUnitProperty_SupportedNumChannels:
                n = sizeof(AUChannelInfo);
                break;
            case kAudioUnitProperty_Latency:
            case kAudioUnitProperty_TailTime:
                n = sizeof(Float64);
                break;
            case kAudioUnitProperty_LastRenderError:
                n = sizeof(OSStatus);
                break;
            case kMusicDeviceProperty_InstrumentCount:
                n = sizeof(UInt32);
                break;
            case kAudioUnitProperty_FactoryPresets:
                n = sizeof(CFArrayRef);
                break;
            case kDisplayProperty:
                n = sizeof(Display);
                break;
#ifdef JADE_COCOA
            case kAudioUnitProperty_CocoaUI:
                n = sizeof(AudioUnitCocoaViewInfo);
                break;
#endif
            case kAudioUnitProperty_PresentPreset:
                write = true;
                n = sizeof(AUPreset);
                break;
            case kAudioUnitProperty_ClassInfo:
                write = true;
                n = sizeof(CFDictionaryRef);
                break;
            default:
                return kAudioUnitErr_InvalidProperty;
            }
        }
        if (size)
            *size = n;
        if (writable)
            *writable = write;
        return noErr;
    }
    static OSStatus get(void* self, Property id, Scope s, Element e, void* data, UInt32* size) {
        Unit& a = from(self);
        if (!size)
            return kAudio_ParamError;
        UInt32 n;
        if (auto err = info(self, id, s, e, &n, nullptr)) {
            *size = 0;
            return err;
        }
        if (!data || n == 0) {
            *size = n;
            return noErr;
        }
        if (*size < n) {
            *size = 0;
            return kAudio_ParamError;
        }
        *size = n;
        auto put = [data](auto value) { std::memcpy(data, &value, sizeof(value)); };
        switch (id) {
        case kAudioUnitProperty_ElementCount:
            put(UInt32(s == global || s == output));
            break;
        case kAudioUnitProperty_ParameterList: {
            auto list = static_cast<Param*>(data);
            for (int i = 0; i < kParamCount; ++i)
                list[i] = i;
            break;
        }
        case kAudioUnitProperty_ParameterInfo: {
            AudioUnitParameterInfo p{};
            const auto& ctrl = kParams[e];
            std::strncpy(p.name, ctrl.name, sizeof(p.name) - 1);
            p.cfNameString = stringOf(ctrl.name);
            p.unit = isIndex(e) ? kAudioUnitParameterUnit_Indexed : kAudioUnitParameterUnit_Generic;
            p.minValue = 0;
            p.maxValue = ctrl.maximum;
            p.defaultValue = ctrl.initial;
            p.flags = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable |
                      kAudioUnitParameterFlag_HasCFNameString | kAudioUnitParameterFlag_CFNameRelease;
            if (!isIndex(e))
                p.flags |= kAudioUnitParameterFlag_CanRamp;
            put(p);
            break;
        }
        case kAudioUnitProperty_ParameterValueStrings: {
            auto labels = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
            for (int i = 0; i <= kParams[e].maximum; ++i) {
                auto label = stringOf(valueLabel(e, i));
                CFArrayAppendValue(labels, label);
                CFRelease(label);
            }
            put(labels);
            break;
        }
        case kAudioUnitProperty_SampleRate:
            put(a.rate);
            break;
        case kAudioUnitProperty_StreamFormat:
            put(AudioStreamBasicDescription{a.rate, kAudioFormatLinearPCM, formatFlags, 4, 1, 4, 2, 32, 0});
            break;
        case kAudioUnitProperty_ShouldAllocateBuffer:
            put(a.alloc);
            break;
        case kAudioUnitProperty_MaximumFramesPerSlice:
            put(a.frames);
            break;
        case kAudioUnitProperty_OfflineRender:
            put(a.offline);
            break;
        case kAudioUnitProperty_SupportedNumChannels:
            put(AUChannelInfo{0, 2});
            break;
        case kAudioUnitProperty_Latency:
            put(0.0);
            break;
        case kAudioUnitProperty_TailTime:
            put(3.0);
            break;
        case kAudioUnitProperty_LastRenderError:
            put(a.lastError.exchange(noErr));
            break;
        case kMusicDeviceProperty_InstrumentCount:
            put(UInt32(0));
            break;
        case kDisplayProperty: {
            Display display{a.note.load(),   a.art.load(),    a.peak.load(),
                            a.serial.load(), a.finger.load(), a.flow.load()};
            for (int i = 0; i < kParamCount; ++i) {
                const float v = a.overrides[i].load(std::memory_order_relaxed);
                if (v < 0.f || a.values[i].load().pending)
                    continue;
                display.active |= (1u << i);
                display.cc[i] = v;
            }
            display.player = a.player.load(std::memory_order_relaxed);
            display.detail = a.detail.load(std::memory_order_relaxed);
            put(display);
            break;
        }
#ifdef JADE_COCOA
        case kAudioUnitProperty_CocoaUI:
            put(cocoaViewInfo());
            break;
#endif
        case kAudioUnitProperty_FactoryPresets: {
            const void* list[kPresetCount];
            for (int i = 0; i < kPresetCount; ++i)
                list[i] = factory(i);
            put(CFArrayCreate(nullptr, list, kPresetCount, nullptr));
            break;
        }
        case kAudioUnitProperty_PresentPreset: {
            std::lock_guard<std::mutex> guard(a.stateLock);
            CFRetain(a.current.presetName);
            put(a.current);
            break;
        }
        case kAudioUnitProperty_ClassInfo:
            put(a.save());
            break;
        default:
            return kAudioUnitErr_InvalidProperty;
        }
        return noErr;
    }
    static OSStatus write(void* self, Property id, Scope s, Element e, const void* data, UInt32 size) {
        Unit& a = from(self);
        UInt32 n;
        Boolean writable;
        if (auto err = info(self, id, s, e, &n, &writable))
            return err;
        if (!writable)
            return kAudioUnitErr_PropertyNotWritable;
        if (!data || size != n)
            return kAudioUnitErr_InvalidPropertyValue;
        auto read = [data](auto& v) { std::memcpy(&v, data, sizeof(v)); };
        switch (id) {
        case kAudioUnitProperty_SampleRate:
        case kAudioUnitProperty_StreamFormat: {
            Float64 sr;
            if (id == kAudioUnitProperty_StreamFormat) {
                AudioStreamBasicDescription fmt;
                read(fmt);
                if (fmt.mFormatID != kAudioFormatLinearPCM ||
                    (fmt.mFormatFlags & ~kAudioFormatFlagIsNonMixable) != formatFlags ||
                    fmt.mChannelsPerFrame != 2 || fmt.mBitsPerChannel != 32 || fmt.mFramesPerPacket != 1 ||
                    fmt.mBytesPerPacket != 4 || fmt.mBytesPerFrame != 4)
                    return kAudioUnitErr_FormatNotSupported;
                sr = fmt.mSampleRate;
            } else
                read(sr);
            if (!(sr >= 22050 && sr <= 192000))
                return kAudioUnitErr_FormatNotSupported;
            if (a.rate == sr)
                return noErr;
            if (a.started)
                return kAudioUnitErr_Initialized;
            a.rate = sr;
            a.send(kAudioUnitProperty_StreamFormat, output);
            a.send(kAudioUnitProperty_SampleRate, output);
            return noErr;
        }
        case kAudioUnitProperty_MaximumFramesPerSlice:
        case kAudioUnitProperty_ShouldAllocateBuffer: {
            UInt32 v;
            read(v);
            if (id == kAudioUnitProperty_MaximumFramesPerSlice && (v == 0 || v > maxBlock))
                return kAudioUnitErr_InvalidPropertyValue;
            auto& dst = id == kAudioUnitProperty_MaximumFramesPerSlice ? a.frames : a.alloc;
            if (v == dst)
                return noErr;
            if (a.started)
                return kAudioUnitErr_Initialized;
            dst = v;
            break;
        }
        case kAudioUnitProperty_OfflineRender:
            read(a.offline);
            break;
        case kAudioUnitProperty_PresentPreset: {
            AUPreset p;
            read(p);
            if (auto err = a.select(p))
                return err;
            break;
        }
        case kAudioUnitProperty_ClassInfo: {
            CFDictionaryRef dict;
            read(dict);
            if (auto err = a.restore(dict))
                return err;
            a.send(kAudioUnitProperty_PresentPreset);
            break;
        }
        default:
            return kAudioUnitErr_InvalidProperty;
        }
        a.send(id, s, e);
        return noErr;
    }

    void clearEvents() {
        Event evt;
        for (UInt32 i = 0; i < maxEvents && queue.pop(evt); ++i) {
        }
        count = 0;
        panic.store(false);
        lastError.store(noErr);
        note.store(-1);
        finger.store(-1);
        flow.store(0);
        player.store(Playing{});
        detail.store(PlayingDetail{});
        for (auto& v : overrides)
            v.store(-1.f, std::memory_order_relaxed);
        art.store(int(values[Technique].load().number));
        peak.store(0);
        ++serial;
    }
    static OSStatus init(void* self) {
        Unit& a = from(self);
        if (a.started)
            return noErr;
        try {
            if (a.alloc)
                a.buffer = std::make_unique<float[]>(2 * a.frames);
            a.engine.prepare(a.rate);
            a.sync(true);
            a.engine.reset();
            a.started = true;
        } catch (...) {
            return kAudioUnitErr_FailedInitialization;
        }
        return noErr;
    }
    static OSStatus uninit(void* self) {
        Unit& a = from(self);
        a.started = false;
        a.clearEvents();
        a.buffer.reset();
        return noErr;
    }
    static OSStatus reset(void* self, Scope, Element) {
        Unit& a = from(self);
        a.clearEvents();
        if (a.started) {
            a.sync(true);
            a.engine.reset();
        }
        return noErr;
    }
    OSStatus post(Event evt) {
        if (evt.offset >= maxBlock)
            return kAudio_ParamError;
        if (queue.push(evt))
            return noErr;
        // Never leave an unpaired held note after a burst of more than 4096 events.
        panic.store(true);
        return kAudioUnitErr_CannotDoInCurrentContext;
    }
    static OSStatus getParam(void* self, Param p, Scope s, Element e, float* result) {
        if (!result)
            return kAudio_ParamError;
        if (auto err = validParam(p, s, e))
            return err;
        *result = from(self).values[p].load().number;
        return noErr;
    }
    static OSStatus setParam(void* self, Param p, Scope s, Element e, float v, UInt32 offset) {
        if (auto err = validParam(p, s, e))
            return err;
        if (!std::isfinite(v))
            return kAudioUnitErr_InvalidParameterValue;
        Unit& a = from(self);
        if (offset)
            return a.post({offset, 0, Event::change, p, 0, 0, bounded(p, v), 0});
        a.set(p, v);
        return noErr;
    }
    static OSStatus schedule(void* self, const AudioUnitParameterEvent* events, UInt32 n) {
        Unit& a = from(self);
        if (!events && n)
            return kAudio_ParamError;
        for (UInt32 i = 0; i < n; ++i) {
            const auto& e = events[i];
            const Param p = e.parameter;
            if (auto err = validParam(p, e.scope, e.element))
                return err;
            if (e.eventType == kParameterEvent_Immediate) {
                const auto& x = e.eventValues.immediate;
                if (!std::isfinite(x.value))
                    return kAudioUnitErr_InvalidParameterValue;
                if (auto err = a.post({x.bufferOffset, 0, Event::change, p, 0, 0, bounded(p, x.value), 0}))
                    return err;
            } else if (e.eventType == kParameterEvent_Ramped) {
                const auto& x = e.eventValues.ramp;
                if (isIndex(p) || !std::isfinite(x.startValue) || !std::isfinite(x.endValue))
                    return kAudioUnitErr_InvalidParameterValue;
                UInt32 progress = x.startBufferOffset < 0 ? UInt32(-int64_t(x.startBufferOffset)) : 0;
                UInt32 offset = x.startBufferOffset > 0 ? UInt32(x.startBufferOffset) : 0;
                if (auto err = a.post({offset, 0, Event::ramp, p, progress, x.durationInFrames,
                                       bounded(p, x.startValue), bounded(p, x.endValue)}))
                    return err;
            } else
                return kAudio_ParamError;
        }
        return noErr;
    }
    static OSStatus midi(void* self, UInt32 status, UInt32 d1, UInt32 d2, UInt32 offset) {
        return from(self).post({offset, 0, Event::midi, status & 255, d1 & 127, d2 & 127, 0, 0});
    }
    static OSStatus sysex(void*, const UInt8*, UInt32) { return noErr; }

    void apply(Param p, float v) {
        engine.setParameter(p, v);
        Value current = values[p].load(std::memory_order_relaxed);
        if (!current.pending)
            values[p].compare_exchange_strong(current, {v, 0}, std::memory_order_relaxed);
    }
    void process(float* left, float* right, UInt32 n) {
        if (panic.load()) {
            clearEvents();
            engine.reset();
        }
        sync(false);
        for (auto& r : ramps)
            r.length = 0;
        while (count < maxEvents && queue.pop(pending[count])) {
            pending[count].order = count;
            ++count;
        }
        std::sort(pending, pending + count, [](const Event& a, const Event& b) {
            return a.offset != b.offset ? a.offset < b.offset : a.order < b.order;
        });
        // A host resubmits each active ramp per render slice with an adjusted
        // startBufferOffset. MIDI can fall in a later slice and is carried over.
        UInt32 i = 0, at = 0;
        int active = 0;
        while (at < n) {
            while (i < count && pending[i].offset == at) {
                const auto& evt = pending[i++];
                if (evt.kind == Event::midi) {
                    engine.midi(evt.key, evt.a, evt.b);
                    continue;
                }
                auto& r = ramps[evt.key];
                if (r.length) {
                    r.length = 0;
                    --active;
                }
                if (evt.kind == Event::change)
                    apply(evt.key, evt.value);
                else if (evt.a >= evt.b)
                    apply(evt.key, evt.end);
                else {
                    r = {evt.a, evt.b, evt.value, evt.end};
                    ++active;
                }
            }
            const UInt32 stop = i < count ? std::min(n, pending[i].offset) : n;
            if (!active) {
                engine.render(left + at, right + at, int(stop - at));
                at = stop;
                continue;
            }
            for (int p = 0; p < kParamCount; ++p) {
                auto& r = ramps[p];
                if (r.length)
                    apply(p, r.start + (r.end - r.start) * (float(r.pos) / r.length));
            }
            engine.render(left + at, right + at, 1);
            ++at;
            for (int p = 0; p < kParamCount; ++p) {
                auto& r = ramps[p];
                if (r.length && ++r.pos == r.length) {
                    apply(p, r.end);
                    r.length = 0;
                    --active;
                }
            }
        }
        float high = 0;
        for (UInt32 f = 0; f < n; ++f)
            high = std::max(high, std::max(std::abs(left[f]), std::abs(right[f])));
        note.store(engine.soundingNote(), std::memory_order_relaxed);
        art.store(engine.soundingArt(), std::memory_order_relaxed);
        peak.store(high, std::memory_order_relaxed);
        finger.store(engine.fingerPitch(), std::memory_order_relaxed);
        flow.store(engine.airflow(), std::memory_order_relaxed);
        player.store(engine.performance(), std::memory_order_relaxed);
        detail.store(engine.detail(), std::memory_order_relaxed);
        for (int p = 0; p < kParamCount; ++p)
            overrides[p].store(engine.controller(p), std::memory_order_relaxed);
        serial.fetch_add(1, std::memory_order_release);
        count -= i;
        for (UInt32 j = 0; j < count; ++j) {
            pending[j] = pending[j + i];
            pending[j].offset -= n;
            pending[j].order = j;
        }
    }
    OSStatus fail(OSStatus error) {
        lastError.store(error);
        send(kAudioUnitProperty_LastRenderError);
        return error;
    }
    static OSStatus render(void* self, AudioUnitRenderActionFlags* flags, const AudioTimeStamp* time,
                           UInt32 bus, UInt32 n, AudioBufferList* list) {
        Unit& a = from(self);
        if (!a.started)
            return a.fail(kAudioUnitErr_Uninitialized);
        if (bus)
            return a.fail(kAudioUnitErr_InvalidElement);
        if (n > a.frames)
            return a.fail(kAudioUnitErr_TooManyFramesToProcess);
        if (!time || !list || list->mNumberBuffers != 2)
            return a.fail(kAudio_ParamError);
        for (int c = 0; c < 2; ++c) {
            AudioBuffer& b = list->mBuffers[c];
            if (!b.mData && a.buffer) {
                b.mNumberChannels = 1;
                b.mData = a.buffer.get() + c * a.frames;
                b.mDataByteSize = n * sizeof(float);
            }
            if (b.mNumberChannels != 1)
                return a.fail(kAudio_ParamError);
            if (n && (!b.mData || b.mDataByteSize < n * sizeof(float)))
                return a.fail(kAudio_ParamError);
            b.mDataByteSize = n * sizeof(float);
        }
        auto notify = [&](AudioUnitRenderActionFlags stage) {
            for (auto& item : a.notifications) {
                if (auto fn = item.callback.load()) {
                    auto action = stage;
                    if (flags)
                        action |= *flags;
                    fn(item.user.load(), &action, time, bus, n, list);
                }
            }
        };
        if (flags)
            *flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        notify(kAudioUnitRenderAction_PreRender);
        if (n)
            a.process(static_cast<float*>(list->mBuffers[0].mData),
                      static_cast<float*>(list->mBuffers[1].mData), n);
        notify(kAudioUnitRenderAction_PostRender);
        return noErr;
    }
    static AudioComponentMethod lookup(SInt16 selector) {
        // Match the SDK prototypes at compile time before type erasure for Lookup.
#define AU_METHOD(name, fn)                                                                                  \
    case k##name##Select:                                                                                    \
        return reinterpret_cast<AudioComponentMethod>(static_cast<name##Proc>(&fn))
        switch (selector) {
            AU_METHOD(AudioUnitInitialize, init);
            AU_METHOD(AudioUnitUninitialize, uninit);
            AU_METHOD(AudioUnitGetPropertyInfo, info);
            AU_METHOD(AudioUnitGetProperty, get);
            AU_METHOD(AudioUnitSetProperty, write);
            AU_METHOD(AudioUnitAddPropertyListener, listen);
            AU_METHOD(AudioUnitRemovePropertyListener, unlisten);
            AU_METHOD(AudioUnitRemovePropertyListenerWithUserData, unlistenUser);
            AU_METHOD(AudioUnitAddRenderNotify, addNotify);
            AU_METHOD(AudioUnitRemoveRenderNotify, removeNotify);
            AU_METHOD(AudioUnitGetParameter, getParam);
            AU_METHOD(AudioUnitSetParameter, setParam);
            AU_METHOD(AudioUnitScheduleParameters, schedule);
            AU_METHOD(AudioUnitReset, reset);
            AU_METHOD(AudioUnitRender, render);
            AU_METHOD(MusicDeviceMIDIEvent, midi);
            AU_METHOD(MusicDeviceSysEx, sysex);
        default:
            return nullptr;
        }
#undef AU_METHOD
    }
};
} // namespace

extern "C" __attribute__((visibility("default"))) AudioComponentPlugInInterface*
JadeDiziFactory(const AudioComponentDescription*) {
    try {
        return new Unit();
    } catch (...) {
        return nullptr;
    }
}
