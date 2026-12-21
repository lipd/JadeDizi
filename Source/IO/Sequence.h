#pragma once

#include "Controls.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace jade {

// MIDI channel messages. The status byte includes the zero-based channel.
// seconds is absolute time from the start of the performance.
struct Event {
    double seconds;
    int status, data1, data2;
};
using Sequence = std::vector<Event>;
// Both clocks round the absolute event time once, after adding the delay.
inline constexpr double kReleaseDelay = .35;
inline constexpr double kRenderTail = 2.5;
using Settings = std::array<float, kParamCount>;
using Sound = std::optional<Settings>;

// Optional musical time map. Titles, credits, tempo, signatures and marks
// stay with an imported performance even after its instrument is changed.
struct MidiMap {
    struct Meta {
        std::uint64_t tick;
        int type;
        double seconds;
        std::vector<std::uint8_t> data;
    };
    unsigned division = 0;
    std::uint64_t end = 0;
    std::vector<Meta> messages;
};

// Make a listen-only copy at a phrase boundary with the latest latched
// controller state. Attacks before the boundary do not sound again.
Sequence fromCue(const Sequence& seq, double seconds);

// Apply a manual edit to a copy of the performance. Only a single,
// redundant wind initialization in a split patch may follow the knob.
void applyWindEdit(Sequence& seq, const Sound& patch, float level);

// Read metrical SMF type 0 or 1 and apply the full tempo map.
// channel is 1..16, or 0 to merge all. On failure seq is unchanged.
bool loadMidi(const std::string& path, Sequence& seq, std::string& error, int channel = 0,
              Sound* sound = nullptr, MidiMap* map = nullptr);

// Write SMF type 0 using the supplied tempo map. New free-time takes
// without a map use 120 BPM with a resolution of 1/4800 second.
bool saveMidi(const std::string& path, const Sequence& seq, std::string& error, const float* params = nullptr,
              const MidiMap* map = nullptr);

// Internal keeps the real-time instrument output unchanged. Chamber and
// Hall replace CC91 with a listening pair and a physical room model.
enum class Venue { Internal = 0, Chamber = 1, Hall = 2 };

// Render stereo PCM24 with a 2.5 s tail. Pass kParamCount values or nullptr
// for the initial controls. Safe to call from a background worker.
bool renderWav(const std::string& path, const Sequence& seq, const float* params, double sampleRate,
               std::string& error, Venue venue = Venue::Internal);

} // namespace jade
