#pragma once
#include "PanelHost.h"

namespace jade::ui {
constexpr int bg = 0x101719, surface = 0x192426, elevated = 0x223335, hover = 0x293f40;
constexpr int ink = 0xeff3ed, muted = 0xa2b5b3, stroke = 0x304043, edge = 0x415657;
constexpr int jadeGreen = 0x88dfbf, gold = 0xedc38b, coral = 0xf19b82;
constexpr double W = kJadeWidth, H = kJadeHeight;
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
constexpr double kx(int i) {
    return 53 + 59 * i + (i / 5) * 8;
}
constexpr double boreY = 110;
constexpr int holeX[6] = {487, 537, 586, 649, 696, 743};
inline double extraX(int i) {
    return 55. + 64.4 * i + (i >= 8 ? 12. : 0.);
}
constexpr PlayingDetail poses[] = {{{47, 26, 31, 76, 74, 47, 49, 60, 43, 71, 61, 48}},
                                   {{70, 42, 80, 59, 111, 101, 83, 77, 34, 92, 87, 86}},
                                   {}};

inline double coverage(double k, int base) {
    if (k < 0)
        return -1;
    double sem = std::fmod(k - base + 120., 12.);
    constexpr double keys[] = {0., 2., 4., 5., 7., 9., 11.};
    for (int i = 0; i < 6; ++i)
        if (sem < keys[i + 1])
            return 6. - i - (sem - keys[i]) / (keys[i + 1] - keys[i]);
    return 0.;
}
} // namespace jade::ui
