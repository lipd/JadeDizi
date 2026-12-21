#pragma once

#include "Sequence.h"

namespace jade {

// One isolated attack. Portamento needs a second, overlapping note to
// demonstrate the connection. Nothing here depends on a score or audio file.
inline Sequence audition(int body, int style, double glide, int shift = kNeutralShift) {
    const int key = baseNote(body, shift) + kThirdHole;
    if (style == LinkSlide) {
        const double release = .83 + .73 * std::clamp(glide, 0., 1.);
        return {{.002, 0x90, 24 + Normal, 96}, {.005, 0x80, 24 + Normal, 0},
                {.012, 0x90, key, 94},         {.300, 0x90, 24 + LinkSlide, 96},
                {.303, 0x80, 24 + LinkSlide, 0}, {.310, 0x90, key + 2, 96},
                {.328, 0x80, key, 0},          {release, 0x80, key + 2, 0}};
    }
    return {{.002, 0x90, 24 + style, 96}, {.005, 0x80, 24 + style, 0},
            {.012, 0x90, key, 96},        {1.512, 0x80, key, 0}};
}

inline Settings tonePatch(int preset) {
    Settings patch{};
    for (int j = 0; j < kParamCount; ++j)
        patch[j] = presetValue(preset, j);
    patch[Air] = 0.f;
    return patch;
}

// Keep the excitation at the selected preset's value, even in a host
// that reads the MIDI messages but ignores the embedded patch.
inline Sequence testTone(int preset, int style = Normal) {
    const int drive = ccByte(Air, presetValue(preset, Air));
    auto events = audition(int(presetValue(preset, Body)), style, presetValue(preset, Glide));
    events.insert(events.begin(), {{0., 0xb0, mappedCC(Air), 0}, {0., 0xb0, kExcitationCC, drive}});
    return events;
}

} // namespace jade
