// Standalone AU host test. Registration is scoped to this process.
#include "Controls.h"
#include <AudioToolbox/AudioToolbox.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <utility>
#include <fstream>
#include <string>

using namespace jade;
constexpr auto G = kAudioUnitScope_Global, O = kAudioUnitScope_Output;
#define CHECK(test)                                                                                          \
    do {                                                                                                     \
        if (!(test)) {                                                                                       \
            std::fprintf(stderr, "Failure at line %d: %s\n", __LINE__, #test);                               \
            std::exit(1);                                                                                    \
        }                                                                                                    \
    } while (0)
#define OK(call)                                                                                             \
    do {                                                                                                     \
        OSStatus err = (call);                                                                               \
        if (err) {                                                                                           \
            std::fprintf(stderr, "OSStatus %d at line %d: %s\n", int(err), __LINE__, #call);                 \
            std::exit(1);                                                                                    \
        }                                                                                                    \
    } while (0)

template <class T> T get(AudioUnit au, AudioUnitPropertyID id, UInt32 element = 0, UInt32 scope = G) {
    T v{};
    UInt32 n = sizeof(v);
    OK(AudioUnitGetProperty(au, id, scope, element, &v, &n));
    CHECK(n == sizeof(v));
    return v;
}
template <class T> void set(AudioUnit au, AudioUnitPropertyID id, const T& v, UInt32 scope = G) {
    OK(AudioUnitSetProperty(au, id, scope, 0, &v, sizeof(v)));
}
float value(AudioUnit au, int i) {
    float v;
    OK(AudioUnitGetParameter(au, i, G, 0, &v));
    return v;
}

void filePreset(AudioUnit au, int p, bool dry) {
    std::string name =
        std::string("Presets/AU/") + (p == 10 ? "11 温暖悠扬" : "12 穿透力强") + (dry ? " · 干声" : "") + ".aupreset";
    std::ifstream file(name, std::ios::binary);
    CHECK(file.good());
    std::string bytes((std::istreambuf_iterator<char>(file)), {});
    auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(bytes.data()), bytes.size());
    auto state = static_cast<CFDictionaryRef>(
        CFPropertyListCreateWithData(nullptr, data, kCFPropertyListImmutable, nullptr, nullptr));
    CHECK(state && CFGetTypeID(state) == CFDictionaryGetTypeID());
    set(au, kAudioUnitProperty_ClassInfo, state);
    CFRelease(state);
    CFRelease(data);
    for (int j = 0; j < kParamCount; j++)
        CHECK(value(au, j) == (dry && j == Room ? 0 : presetValue(p, j)));
}
void presets(AudioUnit au) {
    for (int p : {10, 11})
        for (bool dry : {false, true})
            filePreset(au, p, dry);
    std::puts("PASS  imported all four .aupreset files with all 18 legacy controls intact and neutral pipe tuning");
    auto bank = get<CFArrayRef>(au, kAudioUnitProperty_FactoryPresets);
    CHECK(CFArrayGetCount(bank) == kPresetCount);
    for (int i = 0; i < kPresetCount; ++i) {
        auto p = static_cast<const AUPreset*>(CFArrayGetValueAtIndex(bank, i));
        CHECK(p && p->presetName && p->presetNumber == i);
        set(au, kAudioUnitProperty_PresentPreset, *p);
        auto loaded = get<AUPreset>(au, kAudioUnitProperty_PresentPreset);
        CHECK(CFEqual(p->presetName, loaded.presetName));
        CFRelease(loaded.presetName);
        for (int j = 0; j < kParamCount; ++j)
            CHECK(value(au, j) == presetValue(i, j));
    }
    CFRelease(bank);
    set(au, kAudioUnitProperty_PresentPreset, AUPreset{3, nullptr});
    OK(AudioUnitSetParameter(au, Technique, G, 0, Tap, 0));
    OK(AudioUnitSetParameter(au, Gesture, G, 0, .875f, 0));
    OK(AudioUnitSetParameter(au, Depth, G, 0, .617f, 0));
    OK(AudioUnitSetParameter(au, Inhale, G, 0, .93f, 0));
    OK(AudioUnitSetParameter(au, Dimo, G, 0, .518f, 0));
    OK(AudioUnitSetParameter(au, PipeShift, G, 0, 12, 0));
    auto state = get<CFDictionaryRef>(au, kAudioUnitProperty_ClassInfo);
    CHECK(CFPropertyListIsValid(state, kCFPropertyListXMLFormat_v1_0));
    OK(AudioUnitSetParameter(au, Dimo, G, 0, .22f, 0));
    OK(AudioUnitSetParameter(au, PipeShift, G, 0, 0, 0));
    set(au, kAudioUnitProperty_ClassInfo, state);
    CHECK(value(au, PipeShift) == 12);
    CHECK(value(au, Dimo) == .518f && value(au, Gesture) == .875f);
    CHECK(value(au, Depth) == .617f && value(au, Inhale) == .93f);

    // The first release wrote a JD01 header followed by fifteen controls.
    constexpr int oldSize = 15;
    static_assert(Gesture == oldSize && BendRange == 14);
    auto legacy = CFDictionaryCreateMutableCopy(nullptr, 0, state);
    auto data = static_cast<CFDataRef>(CFDictionaryGetValue(state, CFSTR(kAUPresetDataKey)));
    CHECK(CFDataGetLength(data) == (kParamCount + 1) * 4);
    CHECK(!std::memcmp(CFDataGetBytePtr(data), "JD02", 4));
    auto oldPreset = [&](int controls) {
        auto small = CFDataCreateMutableCopy(nullptr, 0, data);
        CFDataSetLength(small, 4 * (controls + 1));
        CFDataGetMutableBytePtr(small)[3] = '1';
        CFDictionarySetValue(legacy, CFSTR(kAUPresetDataKey), small);
        CFRelease(small);
    };
    oldPreset(18);
    set(au, kAudioUnitProperty_ClassInfo, legacy);
    CHECK(value(au, PipeShift) == kNeutralShift && value(au, Inhale) == .93f);
    oldPreset(oldSize);
    set(au, kAudioUnitProperty_PresentPreset, AUPreset{7, nullptr});
    set(au, kAudioUnitProperty_ClassInfo, legacy);
    for (int i = 0; i < oldSize; ++i) {
        float want = i == Dimo ? .518f : i == Technique ? float(Tap) : presetValue(3, i);
        CHECK(value(au, i) == want);
    }
    for (int i = oldSize; i < kParamCount; ++i)
        CHECK(value(au, i) == kParams[i].initial);
    // A damaged state must not partially replace the current program.
    auto broken = CFDataCreateMutableCopy(nullptr, 0, data);
    auto b = CFDataGetMutableBytePtr(broken);
    std::memset(b + 4 * (1 + Inhale), 255, 4); // NaN
    CFDictionarySetValue(legacy, CFSTR(kAUPresetDataKey), broken);
    float previous[kParamCount];
    for (int i = 0; i < kParamCount; ++i)
        previous[i] = value(au, i);
    auto reject = [&] {
        CHECK(AudioUnitSetProperty(au, kAudioUnitProperty_ClassInfo, G, 0, &legacy, sizeof(legacy)) ==
              kAudioUnitErr_InvalidPropertyValue);
        for (int i = 0; i < kParamCount; ++i)
            CHECK(value(au, i) == previous[i]);
    };
    reject();
    // Malformed but finite values must not be silently rounded into a new patch.
    for (auto change :
         {std::pair<int, float>{Body, 1.75f}, {Technique, 2.5f}, {BendRange, -1.f}, {PipeShift, 13.f}, {Breath, 1.01f}}) {
        std::memcpy(b, CFDataGetBytePtr(data), CFDataGetLength(data));
        UInt32 bits;
        std::memcpy(&bits, &change.second, 4);
        bits = CFSwapInt32HostToBig(bits);
        std::memcpy(b + 4 * (1 + change.first), &bits, 4);
        reject();
    }
    std::memcpy(b, CFDataGetBytePtr(data), CFDataGetLength(data));
    b[0] = 0;
    reject();
    CFRelease(broken);
    // Reject every truncated JD02, even at a valid JD01 boundary.
    for (CFIndex length = 0; length < CFDataGetLength(data); ++length) {
        auto truncated = CFDataCreate(nullptr, CFDataGetBytePtr(data), length);
        CFDictionarySetValue(legacy, CFSTR(kAUPresetDataKey), truncated);
        CFRelease(truncated);
        reject();
    }
    auto oversized = CFDataCreateMutableCopy(nullptr, 0, data);
    CFDataAppendBytes(oversized, CFDataGetBytePtr(data), 4);
    CFDictionarySetValue(legacy, CFSTR(kAUPresetDataKey), oversized);
    CFRelease(oversized);
    reject();
    CFRelease(legacy);
    CFRelease(state);
    std::puts("PASS  15/18-control JD01, JD02 tuning, invalid preset rejected atomically");
    set(au, kAudioUnitProperty_PresentPreset, AUPreset{0, nullptr});
}

OSStatus notify(void* user, AudioUnitRenderActionFlags* flags, const AudioTimeStamp*, UInt32, UInt32,
                AudioBufferList*) {
    int* counters = static_cast<int*>(user);
    if (*flags & kAudioUnitRenderAction_PreRender)
        ++counters[0];
    if (*flags & kAudioUnitRenderAction_PostRender)
        ++counters[1];
    return noErr;
}

void render(AudioUnit au, double sr) {
    auto fmt = get<AudioStreamBasicDescription>(au, kAudioUnitProperty_StreamFormat, 0, O);
    fmt.mSampleRate = sr;
    set(au, kAudioUnitProperty_StreamFormat, fmt, O);
    CHECK(get<double>(au, kAudioUnitProperty_SampleRate, 0, O) == sr);
    constexpr UInt32 n = 256;
    set(au, kAudioUnitProperty_MaximumFramesPerSlice, n);
    int counters[2] = {};
    OK(AudioUnitAddRenderNotify(au, notify, counters));
    OK(AudioUnitInitialize(au));
    OK(AudioUnitReset(au, G, 0));
    AudioTimeStamp ts{};
    ts.mFlags = kAudioTimeStampSampleTimeValid;
    float out[2][n];
    struct {
        UInt32 count;
        AudioBuffer buffers[2];
    } list{};
    list.count = 2;
    auto abl = reinterpret_cast<AudioBufferList*>(&list);
    auto block = [&](bool hostBuffers = true) {
        for (int c = 0; c < 2; ++c)
            list.buffers[c] = {1, sizeof(out[c]), hostBuffers ? out[c] : nullptr};
        AudioUnitRenderActionFlags flags = 0;
        OK(AudioUnitRender(au, &flags, &ts, 0, n, abl));
        ts.mSampleTime += n;
        for (auto& b : list.buffers)
            CHECK(b.mData && b.mDataByteSize == n * sizeof(float));
    };
    // Deliver unsorted events, including one for a later render quantum.
    OK(MusicDeviceMIDIEvent(au, 0x80, 69, 0, 48 * n + 17));
    OK(MusicDeviceMIDIEvent(au, 0x90, 69, 108, 103));
    OK(AudioUnitSetParameter(au, Air, G, 0, .24f, n + 30));
    block(false);
    for (int i = 0; i < 103; ++i)
        CHECK(std::abs(static_cast<float*>(list.buffers[0].mData)[i]) < 1.e-6f);
    CHECK(value(au, Air) == kParams[Air].initial);
    AudioUnitParameterEvent event{};
    event.scope = G;
    event.parameter = Breath;
    event.eventType = kParameterEvent_Ramped;
    event.eventValues.ramp = {-32, 288, .54f, .93f};
    OK(AudioUnitScheduleParameters(au, &event, 1));
    block();
    CHECK(value(au, Air) == .24f);
    CHECK(value(au, Breath) == .93f);
    double peak = 0;
    for (int i = 0; i < 96; ++i) {
        block();
        for (auto& ch : out)
            for (float v : ch) {
                CHECK(std::isfinite(v));
                peak = std::max(peak, std::abs(double(v)));
            }
    }
    CHECK(peak > 1.e-4 && peak <= 1.001);
    CHECK(counters[0] == 98 && counters[1] == 98);
    OK(AudioUnitRemoveRenderNotify(au, notify, counters));
    CHECK(AudioUnitRender(au, nullptr, &ts, 0, n + 1, abl) == kAudioUnitErr_TooManyFramesToProcess);
    CHECK(get<OSStatus>(au, kAudioUnitProperty_LastRenderError) == kAudioUnitErr_TooManyFramesToProcess);
    CHECK(get<OSStatus>(au, kAudioUnitProperty_LastRenderError) == noErr);
    OK(AudioUnitUninitialize(au));
    set(au, kAudioUnitProperty_PresentPreset, AUPreset{0, nullptr});
    std::printf("PASS  %.0f Hz  stereo peak %.5f\n", sr, peak);
}

// A keyswitch and CCs must survive changes to the host's render block size.
// Compare the same performance as one render and as uneven 113-frame slices.
void checkBlockSize(AudioUnit au) {
    constexpr UInt32 frames = 16384;
    set(au, kAudioUnitProperty_SampleRate, 48000.0, O);
    set(au, kAudioUnitProperty_MaximumFramesPerSlice, frames);
    OK(AudioUnitInitialize(au));
    auto perform = [&](UInt32 block) {
        OK(AudioUnitReset(au, G, 0));
        OK(MusicDeviceMIDIEvent(au, 0x90, 24 + Flutter, 100, 0));
        OK(MusicDeviceMIDIEvent(au, 0x80, 24 + Flutter, 0, 9));
        OK(MusicDeviceMIDIEvent(au, 0xb0, 2, 99, 22));
        OK(MusicDeviceMIDIEvent(au, 0xb0, 74, 26, 22));
        OK(MusicDeviceMIDIEvent(au, 0x90, 69, 95, 22));
        OK(MusicDeviceMIDIEvent(au, 0xb0, 2, 66, 3259));
        OK(MusicDeviceMIDIEvent(au, 0xe0, 0, 75, 5057));
        OK(MusicDeviceMIDIEvent(au, 0xb0, 20, 43, 4147));
        OK(MusicDeviceMIDIEvent(au, 0xb0, 21, 89, 4148));
        OK(MusicDeviceMIDIEvent(au, 0xb0, 22, 109, 4149));
        OK(MusicDeviceMIDIEvent(au, 0x90, 24 + LinkSlide, 100, 6085));
        OK(MusicDeviceMIDIEvent(au, 0x90, 72, 102, 6331));
        OK(MusicDeviceMIDIEvent(au, 0x80, 69, 0, 6456));
        OK(MusicDeviceMIDIEvent(au, 0x80, 72, 0, 11007));
        std::vector<float> result(frames * 2);
        for (UInt32 pos = 0; pos < frames; pos += block) {
            UInt32 n = std::min(block, frames - pos);
            AudioTimeStamp ts{};
            ts.mFlags = kAudioTimeStampSampleTimeValid;
            ts.mSampleTime = pos;
            struct {
                UInt32 count;
                AudioBuffer buffers[2];
            } list{2, {{1, n * 4, result.data() + pos}, {1, n * 4, result.data() + frames + pos}}};
            OK(AudioUnitRender(au, nullptr, &ts, 0, n, reinterpret_cast<AudioBufferList*>(&list)));
        }
        return result;
    };
    auto longBlock = perform(frames);
    auto shortBlocks = perform(113);
    CHECK(longBlock == shortBlocks);
    CHECK(*std::max_element(longBlock.begin(), longBlock.end()) > .01f);
    OK(AudioUnitUninitialize(au));
    std::puts("PASS  identical CC/keyswitch, legato and pitch bend across block sizes");
}

#include "TonePlayback.h"

void checkTone(AudioUnit au, const std::string& base, int preset) {
    set(au, kAudioUnitProperty_PresentPreset, AUPreset{preset, nullptr});
    set(au, kAudioUnitProperty_SampleRate, 48000., O);
    set(au, kAudioUnitProperty_MaximumFramesPerSlice, UInt32(1024));
    OK(AudioUnitInitialize(au));
    OK(AudioUnitReset(au, G, 0));
    playTone(base, [&](int pos, int n, auto a, auto b, float* l, float* r) {
        while (a != b) {
            auto e = *a++;
            auto rel = std::llround(48000. * e.seconds) - pos;
            CHECK(rel >= 0 && rel < n);
            OK(MusicDeviceMIDIEvent(au, e.status, e.data1, e.data2, UInt32(rel)));
        }
        AudioTimeStamp ts{};
        ts.mSampleTime = pos;
        ts.mFlags = kAudioTimeStampSampleTimeValid;
        struct {
            UInt32 count;
            AudioBuffer buffers[2];
        } list{};
        list.count = 2;
        list.buffers[0] = {1, UInt32(n * sizeof(float)), l};
        list.buffers[1] = {1, UInt32(n * sizeof(float)), r};
        AudioUnitRenderActionFlags flags = 0;
        OK(AudioUnitRender(au, &flags, &ts, 0, n, reinterpret_cast<AudioBufferList*>(&list)));
    });
    OK(AudioUnitUninitialize(au));
}

int main(int argc, const char** argv) {
    CHECK(argc == 2 || argc == 3);
    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        std::fprintf(stderr, "%s\n", dlerror());
        return 1;
    }
    auto fn = reinterpret_cast<AudioComponentFactoryFunction>(dlsym(lib, "JadeDiziFactory"));
    CHECK(fn);
    AudioComponentDescription desc{'aumu', 'JdR2', 'Jade', kAudioComponentFlag_SandboxSafe, 0};
    auto component = AudioComponentRegister(&desc, CFSTR("Jade: Jade Dizi"), 65536, fn);
    CHECK(component);
    AudioUnit au = nullptr;
    OK(AudioComponentInstanceNew(component, &au));
    CHECK(get<UInt32>(au, kAudioUnitProperty_ElementCount, 0, kAudioUnitScope_Input) == 0);
    CHECK(get<UInt32>(au, kAudioUnitProperty_ElementCount, 0, O) == 1);
    for (int i = 0; i < kParamCount; ++i) {
        auto p = get<AudioUnitParameterInfo>(au, kAudioUnitProperty_ParameterInfo, i);
        CHECK(p.cfNameString && p.defaultValue == value(au, i));
        CFRelease(p.cfNameString);
        if (p.maxValue > 1) {
            auto labels = get<CFArrayRef>(au, kAudioUnitProperty_ParameterValueStrings, i);
            CHECK(CFArrayGetCount(labels) == p.maxValue + 1);
            CFRelease(labels);
        }
    }
    presets(au);
    std::printf("PASS  %d controls, %d factory presets, custom state restore\n", kParamCount, kPresetCount);
    for (double sr : {22050., 44100., 48000., 88200., 96000., 192000.})
        render(au, sr);
    checkBlockSize(au);
    if (argc == 3)
        forEachTone(argv[2], [&](const std::string& base, int preset) { checkTone(au, base, preset); });
    OK(AudioComponentInstanceDispose(au));
    std::puts("PASS  AUv2 in-process render and event tests");
}
