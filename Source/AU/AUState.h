#pragma once
#include "Controls.h"
#include <AudioToolbox/AudioToolbox.h>
#include <array>
#include <cstring>

// The dictionary owns the preset name. Commit it and the validated controls together.
namespace jade::au {
inline void putNumber(CFMutableDictionaryRef dict, CFStringRef key, SInt32 n) {
    auto value = CFNumberCreate(nullptr, kCFNumberSInt32Type, &n);
    CFDictionarySetValue(dict, key, value);
    CFRelease(value);
}
inline SInt32 number(CFDictionaryRef dict, CFStringRef key) {
    auto n = static_cast<CFNumberRef>(CFDictionaryGetValue(dict, key));
    SInt32 v = -1;
    if (n && CFGetTypeID(n) == CFNumberGetTypeID())
        CFNumberGetValue(n, kCFNumberSInt32Type, &v);
    return v;
}

struct Preset {
    AUPreset entry{};
    std::array<float, kParamCount> values{};

    CFDictionaryRef create() const {
        auto d = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
        putNumber(d, CFSTR(kAUPresetVersionKey), 0);
        putNumber(d, CFSTR(kAUPresetTypeKey), 'aumu');
        putNumber(d, CFSTR(kAUPresetSubtypeKey), 'JdR2');
        putNumber(d, CFSTR(kAUPresetManufacturerKey), 'Jade');
        putNumber(d, CFSTR(kAUPresetNumberKey), entry.presetNumber);
        CFDictionarySetValue(d, CFSTR(kAUPresetNameKey), entry.presetName);
        // Big-endian IEEE-754. Append controls at the end to preserve earlier presets.
        UInt32 payload[kParamCount + 1] = {CFSwapInt32HostToBig('JD02')};
        for (int p = 0; p < kParamCount; ++p) {
            float v = values[p];
            UInt32 bits;
            std::memcpy(&bits, &v, sizeof(bits));
            payload[p + 1] = CFSwapInt32HostToBig(bits);
        }
        auto data = CFDataCreate(nullptr, reinterpret_cast<UInt8*>(payload), sizeof(payload));
        CFDictionarySetValue(d, CFSTR(kAUPresetDataKey), data);
        CFRelease(data);
        return d;
    }

    bool read(CFDictionaryRef d) {
        if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID() || number(d, CFSTR(kAUPresetTypeKey)) != 'aumu' ||
            number(d, CFSTR(kAUPresetSubtypeKey)) != 'JdR2' ||
            number(d, CFSTR(kAUPresetManufacturerKey)) != 'Jade')
            return false;
        auto bytes = static_cast<CFDataRef>(CFDictionaryGetValue(d, CFSTR(kAUPresetDataKey)));
        auto name = static_cast<CFStringRef>(CFDictionaryGetValue(d, CFSTR(kAUPresetNameKey)));
        if (!bytes || CFGetTypeID(bytes) != CFDataGetTypeID() ||
            (name && CFGetTypeID(name) != CFStringGetTypeID()))
            return false;
        // Do not accept a truncated JD02 as a complete JD01 preset.
        static_assert(Gesture == 15 && PipeShift == 18);
        const CFIndex len = CFDataGetLength(bytes);
        const UInt8* payload = CFDataGetBytePtr(bytes);
        const bool oldLayout = len == (Gesture + 1) * 4 || len == (PipeShift + 1) * 4;
        if ((!oldLayout && len != (kParamCount + 1) * 4) ||
            std::memcmp(payload, oldLayout ? "JD01" : "JD02", 4))
            return false;
        for (int i = 0; i < kParamCount; ++i) {
            values[i] = kParams[i].initial;
            if ((i + 1) * 4 >= len)
                continue;
            UInt32 bits;
            std::memcpy(&bits, payload + 4 * (i + 1), 4);
            bits = CFSwapInt32BigToHost(bits);
            std::memcpy(&values[i], &bits, 4);
            if (!isValidParameter(i, values[i]))
                return false;
        }
        int n = number(d, CFSTR(kAUPresetNumberKey));
        entry = {n >= kPresetCount ? -1 : n, name};
        return true;
    }
};
} // namespace jade::au
