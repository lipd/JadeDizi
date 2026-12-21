#pragma once
#include "Controls.h"
#include "Projection.h"
#include <algorithm>
#include <array>
#include <cstdint>

namespace jade::dsp {

struct Controller {
    radiation::Pose pose;
    PlayingDetail detail{};
    double bend = 0, level = 1, expression = 1, pressure = 0;
    double airTime = 0, airMouth = 0, airTeeth = 0;
    double recital[7]{};
    double slideWidth = 0.;
    double excitation = -1.;
    double portPressure = 0, portTilt = 0;
    double closeJet = 0, fingerDwell = 0, padWait = 0, padAbove = 0, turnLower = 0, turnHigher = 0;
    double dorsal = 0, rollDepth = 0, rollRate = .51, jetBias = 0;
    std::array<double, kParamCount> positions{};
    bool hold = false, inhaleKey = false;
    Controller() { positions.fill(-1); }

    // State that survives a note change. The voice handles pedals, resets,
    // one-shot ornaments and breaths separately, at their event offsets.
    void update(int k, int b) {
        const double unit = b / 127.;
        const double centered = (b - 64) / (b < 64 ? 64. : 63.);
        if (int i = paramForCC(k); i >= 0) {
            if (validCC(k, b))
                positions[i] = ccValue(i, b);
            return;
        }
        if (int j = detailIndex(k); j >= 0)
            detail.value[j] = static_cast<unsigned char>(b);
        switch (k) {
        case 7:
            level = unit;
            break;
        case 11:
            expression = unit;
            break;
        case 85:
        case 83:
        case 3:
        case 9:
        case 14:
        case 15:
        case 16:
        case 17:
        case 18:
        case 19:
            pose.control(k, b);
            break;
        case 13:
            jetBias = centered;
            break;
        case 82:
            fingerDwell = centered;
            break;
        case 81:
            closeJet = unit;
            break;
        case 86:
            padWait = .001 * b;
            break;
        case 87:
            padAbove = .001 * b;
            break;
        case 89:
            turnLower = .001 * b;
            break;
        case 90:
            turnHigher = .001 * b;
            break;
        case 102:
            portPressure = centered;
            break;
        case 103:
            portTilt = centered;
            break;
        case kExcitationCC:
            excitation = ccValue(Air, b);
            break;
        case 114:
            // A nonzero value sets the duration of a single slurred
            // finger stroke, in two-millisecond increments.
            slideWidth = .002 * b;
            break;
        case 107:
        case 108:
        case 109:
        case 110:
        case 111:
        case 112:
        case 113:
            recital[k - 107] = k == 107 ? unit : centered;
            break;
        case 104:
            airTime = .005 * b;
            break;
        case 105:
            airMouth = centered;
            break;
        case 106:
            airTeeth = centered;
            break;
        case 29:
            dorsal = unit;
            break;
        case 30:
            rollDepth = unit;
            break;
        case 31:
            rollRate = unit;
            break;
        }
    }
};

// The last held key owns this monophonic voice. A pedal can keep a
// released key in the stack even after its physical count reaches zero.
struct Notes {
    int order[128] = {}, velocity[128] = {}, n = 0;
    int down[128] = {};
    uint64_t frame = 0, pressedAt[128] = {};
    void erase(int k) {
        for (int i = 0; i < n; i++)
            if (order[i] == k) {
                for (int j = i + 1; j < n; j++)
                    order[j - 1] = order[j];
                n--;
                break;
            }
    }
    void push(int k, int v) {
        // Piano-roll overlaps may return to a key through another note.
        // Count real re-strikes, but collapse a duplicate polyphonic stack
        // arriving in the same frame. No second fingering is allocated.
        bool separate = last() == k || frame != pressedAt[k];
        int pressed = separate ? std::min(65535, down[k] + 1) : 1;
        pressedAt[k] = frame;
        erase(k);
        down[k] = pressed;
        order[n++] = k;
        velocity[k] = v;
    }
    int last() const { return n ? order[n - 1] : -1; }
};

} // namespace jade::dsp
