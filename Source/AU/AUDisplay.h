#pragma once
#include <AudioToolbox/AudioToolbox.h>
#include "Controls.h"

namespace jade {
// Private AU property shared by the view and the DSP. Remains plain data if
// the host opens the unit in a different process.
inline constexpr AudioUnitPropertyID kDisplayProperty = 'JdUi';
struct Display {
    SInt32 note = -1, art = 0;
    Float32 peak = 0;
    UInt32 serial = 0;
    Float32 finger = -1, flow = 0;
    UInt32 active = 0;
    Float32 cc[kParamCount]{};
    Playing player{};
    PlayingDetail detail{};
};
#ifdef JADE_COCOA
AudioUnitCocoaViewInfo cocoaViewInfo();
#endif
} // namespace jade
