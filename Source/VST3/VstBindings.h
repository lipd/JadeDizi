#pragma once
// VST 3 interface types are defined in the MIT-licensed Steinberg headers.
// All class IDs and parameter IDs below are stable project identifiers.
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstnoteexpression.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstunits.h"
#include "Controls.h"
#include <cstdint>
#include <cstring>

namespace jade::vst {
using namespace Steinberg;
using namespace Steinberg::Vst;
DECLARE_UID(kProcessor, 0xEFAFFFA1, 0xBA2950AD, 0xA016043A, 0x0C4E2FFC)
inline constexpr char kName[] = "Jade Dizi", kVendor[] = "Jade", kVersion[] = "1.0.0";
inline constexpr ParamID program = 100, bypass = 101, midiBase = 1000;
inline constexpr ProgramListID patches = 0;
inline constexpr int controllers[] = {
    1,  2,  5,  7,  11, 12, 13, 20,  21,  22,  23,          24,         25,  26,  27,  28, 29, 30,
    31, 64, 71, 73, 74, 76, 91, 120, 121, 123, kAfterTouch, kPitchBend, 3,   9,   14,  15, 16, 17,
    18, 19, 80, 81, 82, 83, 85, 86,  87,  89,  90,          102,        103, 104, 105, 106,
    107, 108, 109, 110, 111, 112, 113, 114, kExcitationCC, kPipeCC};
inline constexpr int numMidi = sizeof(controllers) / sizeof(int);
inline constexpr int numSaved = kParamCount + 2, count = numSaved + numMidi;
inline constexpr int ixProgram = kParamCount, ixBypass = kParamCount + 1;
inline int indexOf(ParamID id) {
    if (id < kParamCount)
        return int(id);
    if (id == program)
        return ixProgram;
    if (id == bypass)
        return ixBypass;
    for (int i = 0; i < numMidi; i++)
        if (id == midiBase + controllers[i])
            return numSaved + i;
    return -1;
}
inline ParamID idOf(int i) {
    if (i >= 0 && i < kParamCount)
        return ParamID(i);
    if (i == ixProgram)
        return program;
    if (i == ixBypass)
        return bypass;
    return i >= numSaved && i < count ? midiBase + controllers[i - numSaved] : kNoParamId;
}
inline double clean(double v) {
    return std::isfinite(v) ? std::clamp(v, 0., 1.) : 0.;
}
inline bool same(const char* a, const char* b) {
    return a && b && !std::memcmp(a, b, 16);
}
inline bool validBus(int bus, int channel) {
    return bus == 0 && channel >= 0 && channel < 16;
}
inline bool validPreset(ProgramListID list, int i) {
    return list == patches && i >= 0 && i < kPresetCount;
}
inline constexpr int steps(int i) {
    return i == ixProgram                                        ? kPresetCount - 1
           : i == ixBypass                                       ? 1
           : i >= 0 && i < kParamCount && kParams[i].maximum > 1 ? int(kParams[i].maximum)
                                                                 : 0;
}
inline double compact(int i, double n) {
    const int k = steps(i);
    return k ? std::round(clean(n) * k) / k : clean(n);
}
inline double unit(int i, float plain) {
    return double(bounded(i, plain)) / kParams[i].maximum;
}
inline float dial(int i, double n) {
    return bounded(i, float(clean(n) * kParams[i].maximum));
}
// This value does not occur in normalized 7- or 14-bit MIDI. Hosts that
// resend every default at activation must not zero breath or turn off notes.
inline constexpr double inactiveMidi = .31415926;
inline double initial(int i) {
    return i >= numSaved ? inactiveMidi : i >= kParamCount ? 0. : unit(i, kParams[i].initial);
}
inline double plain(int i, double n) {
    if (i < 0 || i >= count)
        return 0;
    if (i >= numSaved)
        return std::round(clean(n) * (idOf(i) == midiBase + kPitchBend ? 16383 : 127));
    if (steps(i))
        return std::round(clean(n) * steps(i));
    return i == Tune ? 100 * clean(n) - 50 : 100 * clean(n);
}
inline double normalize(int i, double v) {
    if (i < 0 || i >= count || !std::isfinite(v))
        return 0.;
    if (i >= numSaved)
        return clean(v / (idOf(i) == midiBase + kPitchBend ? 16383 : 127));
    if (steps(i))
        return compact(i, v / steps(i));
    return clean((v + (i == Tune ? 50 : 0)) * .01);
}
} // namespace jade::vst
