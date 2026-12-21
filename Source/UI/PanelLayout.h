#pragma once
#import "Drawing.h"
#import "Panel.h"
#include <cmath>

// Painting, tooltips and mouse input share these positions and hit targets.
namespace jade::ui {
constexpr CGFloat W = kJadeWidth, H = kJadeHeight;
constexpr double panelPi = 3.141592653589793;
constexpr int order[] = {Breath,  Dimo,  Tension, Air,   Inhale, Tongue, Vibrato, Speed,
                         Gesture, Depth, Glide,   Human, Room,   Tune,   Level};
constexpr int nKnobs = sizeof(order) / sizeof(order[0]);
constexpr int arts[] = {Normal,    Trill,     Turn,        BreathWave, Tap,          Chop,
                        Flutter,   Detached,  LinkSlide,   TailNote,   DoubleTongue, TripleTongue,
                        HalfTrill, WideTrill, ShortTurn,   FingerWave, Grace,        RearFlutter,
                        Scoop,     Fall,      ReturnSlide, RunUp,      RunDown,      Overblow};
static_assert(ArtCount == sizeof(arts) / sizeof(arts[0]));
constexpr int slotFor(int art) {
    for (int j = 0; j < ArtCount; j++)
        if (arts[j] == art)
            return j;
    return 0;
}
constexpr bool slotsValid() {
    for (int i = 0; i < ArtCount; ++i)
        if (arts[slotFor(i)] != i)
            return false;
    return true;
}
static_assert(slotsValid());
constexpr double keyboardY = 506;
constexpr int natural[7] = {0, 2, 4, 5, 7, 9, 11};
// The visible piano and the first typing key have independent offsets.
// Fitting a pipe to the piano must never transpose held notes.
inline int defaultStart(int oct) {
    return oct == 48 ? 0 : oct == 96 ? 14 : oct == 84 ? 9 : 7;
}
inline int whiteKey(int i, int start) {
    int j = i + start;
    return 48 + 12 * (j / 7) + natural[j % 7];
}
constexpr double kw = (W - 48) / 22.;
inline NSRect white(int i) {
    return rect(24 + i * kw, keyboardY, kw - 1.3, 86);
}
inline NSRect black(int i) {
    return rect(24 + (i + 1) * kw - 12.5, keyboardY - 1, 24, 53);
}
inline int piano(NSPoint pt, int start) {
    for (int i = 0; i < 21; i++)
        if (whiteKey(i + 1, start) - whiteKey(i, start) > 1 && NSPointInRect(pt, black(i)))
            return whiteKey(i, start) + 1;
    for (int i = 0; i < 22; i++)
        if (NSPointInRect(pt, white(i)))
            return whiteKey(i, start);
    return -1;
}
constexpr double kx(int i) {
    return 53 + 59 * i + (i / 5) * 8;
}
inline NSRect artBox(int i) {
    int j = slotFor(i);
    return rect(24 + (j % 12) * 75.5, 356 + (j / 12) * 54, 69.5, 48);
}
inline NSRect mouthBox(int slot) {
    return rect(426 + 143 * slot, 164, 137, 32);
}
inline NSRect rangeBox() {
    return rect(266, 164, 150, 32);
}
inline NSRect bendBox() {
    return rect(808, 471, 116, 26);
}
inline NSRect octaveStep(int direction) {
    return rect(direction < 0 ? 55 : 107, 471, 30, 26);
}
// Painting, feedback and mouse input use the exact same three hit targets.
struct Selector {
    NSRect frame;
    NSRect field() const { return NSInsetRect(frame, 36, 0); }
    NSRect step(int direction) const {
        return rect(direction < 0 ? NSMinX(frame) : NSMaxX(frame) - 34, NSMinY(frame), 34, NSHeight(frame));
    }
    int directionAt(NSPoint pt) const {
        return NSPointInRect(pt, step(-1)) ? -1 : NSPointInRect(pt, step(1)) ? 1 : 0;
    }
    NSRect target(NSPoint pt) const {
        int direction = directionAt(pt);
        return direction ? step(direction) : field();
    }
    void paint(NSRect hot, bool canPrev = true, bool canNext = true) const {
        for (int direction : {-1, 1}) {
            NSRect r = step(direction);
            bool enabled = direction < 0 ? canPrev : canNext;
            bool lit = enabled && NSEqualRects(r, hot);
            if (lit)
                fill(NSInsetRect(r, 2, 1), hover, 6);
            chevron(NSMidX(r), NSMidY(r), direction, !enabled ? edge : lit ? jadeGreen : muted, 4.5);
        }
        NSRect r = field();
        bool lit = NSEqualRects(r, hot);
        fill(r, lit ? hover : elevated, 7);
        border(r, lit ? jadeGreen : edge, 7, lit ? .76 : .68);
        listIcon(NSMinX(r) + 19, NSMidY(r), jadeGreen);
    }
};
const Selector sounds{rect(332, 14, 284, 36)};
const Selector pipes{rect(24, 164, 236, 32)};

inline NSString* const hardware = @"awsedftgyhujkolp;";
constexpr double boreY = 110;
constexpr int holeX[6] = {487, 537, 586, 649, 696, 743};
inline int holeHit(NSPoint p) {
    for (int i = 0; i < 6; i++)
        if (std::hypot(p.x - holeX[i], p.y - boreY) < 17)
            return i;
    return -1;
}
inline NSRect motionPage() {
    return rect(824, 164, 100, 32);
}
inline double extraX(int i) {
    return 55. + 64.4 * i + (i >= 8 ? 12. : 0.);
}
inline NSRect voicingBox(int i) {
    return rect(837, 232 + i * 35, 87, 26);
}
constexpr PlayingDetail poses[] = {{{47, 26, 31, 76, 74, 47, 49, 60, 43, 71, 61, 48}},
                                   {{70, 42, 80, 59, 111, 101, 83, 77, 34, 92, 87, 86}},
                                   {}};

inline NSRect languageBox() {
    return rect(232, 17, 94, 30);
}
} // namespace jade::ui
