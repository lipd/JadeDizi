#pragma once

#include "Audition.h"

namespace jade {

// One file per technique. Rotate through the factory presets, starting
// with the dry preset so the CLI test can check a room override.
inline int probePreset(int style) {
    return (3 + style) % kPresetCount;
}

inline std::string probeName(int style) {
    return std::string("tone-") + (style < 10 ? "0" : "") + std::to_string(style);
}

// Use the same dry sound across the whole set. CC26 and CC116 allow a
// host to reproduce the selected tuning without parsing our preset text.
inline constexpr int pipePreset = 3;
inline std::string pipeProbeName(int base) {
    return "pipe-" + std::to_string(base);
}
inline Sequence pipeProbe(int base, Settings& patch) {
    const auto pipe = pipeForBase(base);
    patch = tonePatch(pipePreset);
    patch[Body] = float(pipe.body);
    patch[PipeShift] = float(pipe.shift);
    auto events = audition(pipe.body, Normal, patch[Glide], pipe.shift);
    const int drive = ccByte(Air, presetValue(pipePreset, Air));
    events.insert(events.begin(), {{0., 0xb0, mappedCC(Body), pipe.body}, {0., 0xb0, kPipeCC, pipe.shift},
                                   {0., 0xb0, mappedCC(Air), 0}, {0., 0xb0, kExcitationCC, drive}});
    return events;
}

} // namespace jade
