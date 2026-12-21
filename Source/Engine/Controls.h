#pragma once
#include <algorithm>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <cstring>
namespace jade {
// MIDI performance controls. These are played live rather than stored
// in a preset. A recording captures them as ordinary controller events.
struct Playing {
    unsigned char jet = 64, roll = 0, speed = 65, dorsal = 0;
    bool operator!=(const Playing& p) const {
        return jet != p.jet || roll != p.roll || speed != p.speed || dorsal != p.dorsal;
    }
};
static_assert(sizeof(Playing) == 4);
// Independent performance gestures, carried by MIDI and recorded in the
// take. The screen follows the individual faders independently.
inline constexpr int detailCC[] = {9, 82, 14, 3, 85, 81, 19, 83, 15, 16, 17, 18};
inline constexpr int detailCount = sizeof(detailCC) / sizeof(int);
inline constexpr int detailIndex(int k) {
    for (int j = 0; j < detailCount; ++j)
        if (detailCC[j] == k)
            return j;
    return -1;
}
struct PlayingDetail {
    unsigned char value[detailCount] = {64, 64, 64, 64, 0, 0, 64, 64, 0, 64, 64, 64};
    bool operator!=(const PlayingDetail& q) const {
        for (int j = 0; j < detailCount; ++j)
            if (value[j] != q.value[j])
                return true;
        return false;
    }
};
static_assert(sizeof(PlayingDetail) == 12 && detailCount == 12);
// Both packets are for the display only. Never block the audio callback to
// publish a 12-byte UI snapshot, even on a host without lock-free 128-bit I/O.
struct DetailReadout {
    std::atomic<std::uint64_t> main{0};
    std::atomic<std::uint32_t> shunt{0};
    static constexpr bool is_always_lock_free =
        std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<std::uint32_t>::is_always_lock_free;
    explicit DetailReadout(PlayingDetail d = {}) { store(d); }
    void store(PlayingDetail d, std::memory_order order = std::memory_order_relaxed) {
        std::uint64_t a;
        std::uint32_t b = 0;
        std::memcpy(&a, d.value, 8);
        std::memcpy(&b, d.value + 8, 4);
        main.store(a, order);
        shunt.store(b, order);
    }
    PlayingDetail load(std::memory_order order = std::memory_order_relaxed) const {
        auto a = main.load(order);
        auto b = shunt.load(order);
        PlayingDetail d;
        std::memcpy(d.value, &a, 8);
        std::memcpy(d.value + 8, &b, 4);
        return d;
    }
};
static_assert(DetailReadout::is_always_lock_free);
inline constexpr int kMinNote = 48, kMaxNote = 108;
enum Control {
    Body,
    Technique,
    Breath,
    Dimo,
    Tension,
    Air,
    Tongue,
    Vibrato,
    Speed,
    Glide,
    Human,
    Room,
    Level,
    Tune,
    BendRange,
    Gesture,
    Depth,
    Inhale,
    PipeShift,
    kParamCount
};
// Body is the original four-way selector. An appended offset preserves
// existing automation, including the original normalized VST3 values.
// The offset changes pipe geometry, never the incoming MIDI note.
inline constexpr int kNeutralShift = 7, kMaxShift = 12, kPipeCC = 116;
static_assert(PipeShift == 18 && kParamCount == 19);
// CC7 / CC11 remain independent volume and expression multipliers.
inline constexpr int kControlCC[] = {-1, -1, 2, 74, 71, 12, 73, 1, 76, 5, 23, 91, 25, 24, -1, 20, 21, 22, -1};
static_assert(kParamCount == sizeof(kControlCC) / sizeof(*kControlCC));
inline constexpr int paramForCC(int cc) {
    if (cc == 26)
        return Body;
    if (cc == 27)
        return BendRange;
    if (cc == kPipeCC)
        return PipeShift;
    if (cc < 0)
        return -1;
    for (int i = 0; i < kParamCount; i++)
        if (kControlCC[i] == cc)
            return i;
    return -1;
}
inline constexpr int mappedCC(int i) {
    return i == Body ? 26 : i == BendRange ? 27 : i == PipeShift ? kPipeCC : kControlCC[i];
}
inline constexpr bool validCC(int cc, int b) {
    return b >= 0 && b <= 127 && !(cc == 26 && b > 3) && !(cc == 27 && b > 2) &&
           !(cc == kPipeCC && b > kMaxShift);
}
// A performance can specify physical excitation independently of audible wind.
inline constexpr int kExcitationCC = 115;
// Keep the recordable controls and the host's MIDI mapping in sync.
// CC28/80 and channel-mode messages are handled as actions by MidiState.
inline constexpr bool isInstrumentCC(int cc) {
    return paramForCC(cc) >= 0 || detailIndex(cc) >= 0 || cc == 7 || cc == 11 || cc == 13 ||
           (cc >= 28 && cc <= 31) || cc == 64 || cc == 80 || cc == 86 || cc == 87 || cc == 89 || cc == 90 ||
           (cc >= 102 && cc <= 114) || cc == kExcitationCC || cc == 120 || cc == 121 || cc == 123;
}
inline double ccValue(int i, int b) {
    if (i == Body || i == BendRange || i == PipeShift)
        return b;
    if (i == Tune)
        return b <= 64 ? b / 128. : .5 + (b - 64) / 126.;
    return b / 127.;
}
inline int ccByte(int i, double x) {
    if (i == Body || i == BendRange || i == PipeShift)
        return int(std::round(x));
    if (i == Tune)
        return int(std::round(x < .5 ? 128 * x : 64 + 126 * (x - .5)));
    return int(std::round(x * 127));
}
enum Art {
    Normal,
    Detached,
    DoubleTongue,
    Flutter,
    Trill,
    Tap,
    Grace,
    Scoop,
    Fall,
    Overblow,
    TripleTongue,
    HalfTrill,
    Turn,
    RunUp,
    RunDown,
    TailNote,
    Chop,
    BreathWave,
    FingerWave,
    ShortTurn,
    RearFlutter,
    LinkSlide,
    WideTrill,
    ReturnSlide,
    ArtCount
};
struct ParamInfo {
    const char* name;
    float initial, maximum;
};
inline constexpr ParamInfo kParams[kParamCount] = {{"Dizi", 0, 3},
                                                   {"Playing style", 0, ArtCount - 1},
                                                   {"Breath", .68f, 1},
                                                   {"Membrane", .69f, 1},
                                                   {"Membrane tension", .48f, 1},
                                                   {"Air noise", .37f, 1},
                                                   {"Tongue", .44f, 1},
                                                   {"Vibrato", .32f, 1},
                                                   {"Vibrato rate", .47f, 1},
                                                   {"Portamento", .21f, 1},
                                                   {"Humanize", .52f, 1},
                                                   {"Room", .23f, 1},
                                                   {"Output", .72f, 1},
                                                   {"Fine tune", .5f, 1},
                                                   {"Bend range", 0, 2},
                                                   {"Articulation rate", .50f, 1},
                                                   {"Articulation depth", .50f, 1},
                                                   {"Inhalation", .48f, 1},
                                                   {"Pipe tuning", kNeutralShift, kMaxShift}};
inline constexpr const char* kArtNames[] = {
    "Natural",        "Tongued",           "Double tongue",  "Flutter tongue",
    "Trill",          "Lower mordent",     "Upper grace",    "Slide in",
    "Fall",           "Overblow",          "Triple tongue",  "Semitone trill",
    "Turn",           "Rising run",        "Falling run",    "Release grace",
    "Duoyin",         "Breath vibrato",    "Finger vibrato", "Short upper grace",
    "Throat flutter", "Finger portamento", "Wide trill",     "Return slide"};
static_assert(ArtCount == sizeof(kArtNames) / sizeof(*kArtNames) && 24 + ArtCount <= kMinNote);
inline constexpr int kBaseNote[] = {69, 74, 62, 67};
inline constexpr int kBodyCount = sizeof(kBaseNote) / sizeof(*kBaseNote);
inline constexpr int baseNote(int body, int shift = kNeutralShift) {
    return kBaseNote[body >= 0 && body < kBodyCount ? body : 0] +
           std::clamp(shift, 0, kMaxShift) - kNeutralShift;
}
inline constexpr int kLowestPipe = baseNote(2, 0), kHighestPipe = baseNote(1, kMaxShift);
inline constexpr int kPipeCount = kHighestPipe - kLowestPipe + 1;
inline constexpr int kThirdHole = 5, kPipeSpan = 24 + kThirdHole;
static_assert(kPipeCount == 25 && kHighestPipe + kPipeSpan <= kMaxNote);
struct PipeSetting {
    int body, shift;
    constexpr int base() const { return baseNote(body, shift); }
};
// One canonical pair for each menu entry, ordered by closed-pipe pitch.
// Equivalent pairs played from a host use the same acoustic model.
inline constexpr PipeSetting pipeForBase(int note) {
    note = std::clamp(note, kLowestPipe, kHighestPipe);
    const int body = note < 65 ? 2 : note < 69 ? 3 : note < 72 ? 0 : 1;
    return {body, kNeutralShift + note - baseNote(body)};
}
inline constexpr const char* kPipeOffsets[] = {"-7 st", "-6 st", "-5 st", "-4 st", "-3 st", "-2 st", "-1 st",
                                               "0 st", "+1 st", "+2 st", "+3 st", "+4 st", "+5 st"};
static_assert(sizeof(kPipeOffsets) / sizeof(*kPipeOffsets) == kMaxShift + 1);
inline constexpr const char* kBodyNames[] = {"D Qudi", "G Bangdi", "Low G Dadi", "C Qudi"};
inline constexpr const char* kBendNames[] = {"+/- 2 st", "+/- 5 st", "+/- 12 st"};
inline const char* valueLabel(int param, int value) {
    if (param < 0 || param >= kParamCount || value < 0 || value > kParams[param].maximum)
        return "";
    return param == Body        ? kBodyNames[value]
           : param == Technique ? kArtNames[value]
           : param == BendRange ? kBendNames[value]
           : param == PipeShift ? kPipeOffsets[value]
                                : "";
}
inline constexpr int kPresetCount = 12;
inline constexpr const char* kPresetNames[kPresetCount] = {
    "01  Natural - D Qudi",      "02  Bright and Crisp - G Bangdi", "03  Deep and Rich - Low G",
    "04  Dry - D Qudi",          "05  Fast Double Tongue - G Bangdi", "06  Soft and Airy - D Qudi",
    "07  Round and Full - C Qudi", "08  Crisp Attack - G Bangdi",   "09  Soft and Clear - G Bangdi",
    "10  Strong Membrane - C Qudi", "11  Warm and Lyrical - C Qudi", "12  Projecting - G Bangdi"};
inline float presetValue(int preset, int param) {
    if (param < 0 || param >= kParamCount)
        return 0;
    constexpr float values[][12] = {
        {0, 0, .68f, .69f, .48f, .37f, .44f, .32f, .47f, .21f, .52f, .23f},
        {1, 0, .76f, .84f, .62f, .28f, .67f, .21f, .64f, .12f, .41f, .17f},
        {2, 0, .61f, .50f, .38f, .53f, .36f, .41f, .33f, .31f, .62f, .30f},
        {0, 0, .72f, .66f, .56f, .32f, .46f, .16f, .46f, .13f, .36f, .00f},
        {1, 2, .81f, .85f, .48f, .31f, .75f, .20f, .57f, .11f, .46f, .20f},
        {0, 0, .48f, .41f, .55f, .51f, .27f, .22f, .39f, .39f, .58f, .38f},
        {3, 0, .72f, .70f, .43f, .39f, .44f, .27f, .45f, .273f, .65f, .13f},
        {1, 0, .78f, .78f, .49f, .35f, .71f, .18f, .55f, .16f, .63f, .11f},
        {1, 0, .69f, .529f, .62f, .308f, .52f, .30f, .53f, .181f, .69f, .115f},
        {3, 0, .757f, .806f, .438f, .357f, .486f, .245f, .432f, .214f, .658f, .142f},
        {3, 0, .733f, .767f, .427f, .322f, .407f, .302f, .420f, .208f, .697f, .275f},
        {1, 0, .748f, .801f, .422f, .397f, .646f, .252f, .526f, .147f, .691f, .135f}};
    static_assert(kPresetCount == sizeof(values) / sizeof(*values));
    if (preset < 0 || preset >= kPresetCount)
        return kParams[param].initial;
    // The last two presets provide additional performance controls.
    if (preset >= 10 && param >= Level && param < PipeShift) {
        constexpr float extra[][PipeShift - Level] = {{.586f, .5f, 0, .49f, .53f, .60f},
                                                        {.602f, .5f, 0, .525f, .58f, .44f}};
        static_assert(kPresetCount == 10 + sizeof(extra) / sizeof(*extra));
        return extra[preset - 10][param - Level];
    }
    if (param == Gesture) {
        constexpr float rates[kPresetCount] = {.5f, .61f, .34f, .5f, .61f, .36f, .48f, .525f, .532f, .484f};
        return rates[preset];
    }
    if (param == Depth) {
        constexpr float depths[kPresetCount] = {.50f, .55f, .44f, .50f, .57f, .42f, .55f, .61f, .52f, .614f};
        return depths[preset];
    }
    return param < 12 ? values[preset][param] : kParams[param].initial;
}
// Files and CLI arguments must specify exact choices. Interactive dials can
// use bounded() to round continuous movement to the nearest choice.
inline bool isValidParameter(int index, double value) {
    if (index < 0 || index >= kParamCount || !std::isfinite(value))
        return false;
    const auto max = kParams[index].maximum;
    return value >= 0 && value <= max && (max <= 1 || value == std::floor(value));
}

inline float bounded(int i, float value) {
    const auto& p = kParams[i];
    value = std::isfinite(value) ? std::clamp(value, 0.f, p.maximum) : p.initial;
    return p.maximum > 1 ? std::round(value) : value;
}
} // namespace jade
