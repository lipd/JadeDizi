#pragma once
#import "Drawing.h"
#import "Panel.h"
#include "PanelModel.h"

// Painting, tooltips and mouse input share these positions and hit targets.
namespace jade::ui {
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
inline int holeHit(NSPoint p) {
    for (int i = 0; i < 6; i++)
        if (std::hypot(p.x - holeX[i], p.y - boreY) < 17)
            return i;
    return -1;
}
inline NSRect motionPage() {
    return rect(824, 164, 100, 32);
}
inline NSRect voicingBox(int i) {
    return rect(837, 232 + i * 35, 87, 26);
}
inline NSRect languageBox() {
    return rect(232, 17, 94, 30);
}
} // namespace jade::ui
