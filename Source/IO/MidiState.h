#pragma once
#include "Controls.h"
#include <array>

namespace jade {

// One instrument merges channels. For each control keep the channel that sent
// its latest value. No heap allocations on the audio thread.
struct MidiState {
    struct Message {
        int status = 0, a = 0, b = 0;
    };
    std::array<Message, 128> cc{};
    Message pressure, bend, style;

    void remember(int status, int a, int b, int soundingNote = -1) {
        if (a < 0 || a > 127 || b < 0 || b > 127)
            return;
        const Message message{status, a, b};
        switch (status & 0xf0) {
        case 0x90:
            if (a >= 24 && a < 24 + ArtCount && b > 0)
                style = message;
            break;
        case 0xa0:
            if (a == soundingNote)
                pressure = {0xd0 | (status & 15), b, 0};
            break;
        case 0xb0:
            if (a == 120 || a == 121)
                *this = {};
            // CC28 ornaments a held note. CC80 starts an inhalation.
            // Restoring either would create a new gesture at a take or cue.
            else if (a < 120 && a != 28 && a != 80 && validCC(a, b))
                cc[a] = message;
            break;
        case 0xd0:
            pressure = message;
            break;
        case 0xe0:
            bend = message;
            break;
        }
    }

    void clearOverride(int index) {
        // A panel change takes priority over the corresponding MIDI override.
        if (index == Technique)
            style = {};
        if (int number = mappedCC(index); number >= 0)
            cc[number] = {};
    }
};

} // namespace jade
