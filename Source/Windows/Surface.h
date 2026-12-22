#pragma once
// Portable panel logic. Only the canvas, popup menus and window lifetime use Win32.
#include "PanelModel.h"
#include "JadeCatalog.h"
#include <array>
#include <string>
#include <vector>

namespace jade::surface {
using namespace jade::ui;
using Text = std::wstring;
using List = std::vector<Text>;
inline constexpr int studioHeight = 700;
inline constexpr wchar_t letters[] = L"AWSEDFTGYHUJKOLP;";
inline constexpr wchar_t styles[] = L"1234567890-=";
inline constexpr const wchar_t* languages[] = {L"简体中文", L"English", L"日本語", L"한국어"};

struct Point {
    double x, y;
};
struct Box {
    double x, y, w, h;
    bool has(Point p) const { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
    double cx() const { return x + w / 2; }
    double cy() const { return y + h / 2; }
};
inline Box white(int i) {
    return {24 + kw * i, keyboardY, kw - 1, 86};
}
inline Box black(int i) {
    return {24 + (i + 1) * kw - 12.5, keyboardY - 1, 24, 53};
}
inline Box artBox(int j) {
    return {24 + (j % 12) * 75.5, 356. + (j / 12) * 54, 69.5, 48};
}
inline Box mouth(int j) {
    return {426. + 143 * j, 164, 137, 32};
}
inline Box pose(int j) {
    return {837, 232. + 35 * j, 87, 26};
}
inline Box knobBounds(int j, bool detail) {
    return {(detail ? extraX(j) : kx(j)) - 29, 222, 58, 114};
}
inline constexpr Box preset{332, 14, 284, 36}, pipeBox{24, 164, 236, 32}, range{266, 164, 150, 32};
inline constexpr Box language{223, 16, 100, 32}, page{797, 164, 127, 32}, bend{793, 470, 131, 27};
inline constexpr Box lower{55, 470, 30, 27}, higher{110, 470, 30, 27};
enum Action {
    Track,
    Hear,
    Play,
    RecordTake,
    Import,
    SaveMidi,
    SaveWav,
    AudioDevice,
    InputDevice,
    ActionCount
};
inline constexpr Box buttons[] = {{24, 615, 180, 31},  {212, 615, 95, 31},  {315, 615, 95, 31},
                                  {418, 615, 95, 31},  {521, 615, 129, 31}, {658, 615, 129, 31},
                                  {795, 615, 129, 31}, {24, 655, 349, 30},  {381, 655, 350, 30}};
static_assert(std::size(buttons) == ActionCount);

inline Text pitch(int note) {
    constexpr const wchar_t* names[] = {L"C",  L"C#", L"D",  L"Eb", L"E",  L"F",
                                        L"F#", L"G",  L"Ab", L"A",  L"Bb", L"B"};
    return note < 0 ? L"—" : names[note % 12] + std::to_wstring(note / 12 - 1);
}
struct Canvas {
    virtual void rect(Box, int color, double radius = 0, int bottom = -1) = 0;
    virtual void disc(double x, double y, double radius, int color, double alpha = 1) = 0;
    virtual void line(double x, double y, double x2, double y2, int color, double width = 1,
                      double alpha = 1) = 0;
    virtual void arc(double x, double y, double start, double sweep, int color, double thickness) = 0;
    virtual void label(Box, const Text&, double size, int color, bool bold = false) = 0;
    virtual void scenery() = 0;
};
struct Studio {
    virtual void action(Action a) = 0;
    virtual void stop() = 0;
    virtual Text title(Action a) = 0;
    virtual Text clock() = 0;
    virtual bool enabled(Action a) = 0;
    virtual void remember(int choice) = 0;
    virtual bool closing() = 0;
    virtual void tick() = 0;
};

struct Surface {
    JadePanelHost& host;
    Studio* app;
    explicit Surface(JadePanelHost& h, Studio* a) : host(h), app(a) {}
    virtual ~Surface() = default;
    virtual int menu(const List&, int selected, Box at) = 0;
    int system = 1, choice = -1;
    int octave = 72, first = defaultStart(72), patch = 0;
    bool details = false, fileSound = false;
    std::array<float, kParamCount> saved{};
    int drag = -1, held = -1, pad = 0;
    bool holes = false, bending = false;
    double initial = 0;
    Point down{}, hoverAt{-1, -1};
    Playing previous{};
    std::array<int, 17> typing{};

    int lang() const { return choice < 0 ? system : choice; }
    Text tr(const std::string& key) const {
        auto entry =
            std::lower_bound(std::begin(catalog), std::end(catalog), key,
                             [](const Translation& item, const std::string& k) { return item.key < k; });
        return entry != std::end(catalog) && entry->key == key ? entry->text[lang()] : L"—";
    }
    Text tr(const char* family, int n) const { return tr(family + std::to_string(n)); }
    float value(int i) const {
        float v = host.controller(i);
        return v >= 0 ? bounded(i, v) : host.get(i);
    }
    int base() const { return baseNote(int(value(Body)), int(value(PipeShift))); }
    Text flute(int n) const {
        auto name = tr(n < 65 ? "pipe.low" : n < 72 ? "pipe.qudi" : n < 77 ? "pipe.bangdi" : "pipe.high");
        auto pos = name.find(L"%@");
        if (pos != Text::npos)
            name.replace(pos, 2, pitch(n + kThirdHole));
        return name;
    }
    Text sound(int n) const {
        return (n < 9 ? L"0" : L"") + std::to_wstring(n + 1) + L"   " + tr("preset.", n + 1);
    }
    int exact() const {
        for (int j = 0; j < kPresetCount; ++j) {
            int i = 0;
            while (i < kParamCount && std::abs(host.get(i) - presetValue(j, i)) < .00001)
                ++i;
            if (i == kParamCount)
                return j;
        }
        return -1;
    }
    void change(int i, float v) {
        host.gesture(i, true);
        host.set(i, v);
        host.gesture(i, false);
    }
    void fit(int key) {
        octave = 12 * ((key + kThirdHole) / 12);
        first = key < 60 ? 4 : key <= 67 ? 7 : key <= 71 ? 9 : 14;
    }
    void shift(int step) {
        octave = std::clamp(octave + step * 12, 48, 96);
        first = defaultStart(octave);
    }
    void choosePipe(int step) {
        int n = base() + step;
        if (!step) {
            List choices;
            for (int k = kLowestPipe; k <= kHighestPipe; ++k)
                choices.push_back(flute(k) + L"     " + pitch(k) + L" – " + pitch(k + kPipeSpan));
            int selected = menu(choices, n - kLowestPipe, pipeBox);
            if (selected < 0)
                return;
            n = kLowestPipe + selected;
        }
        auto v = pipeForBase(n);
        change(Body, v.body);
        change(PipeShift, v.shift);
        fit(v.base());
    }
    void program(int n, bool keep) {
        fileSound = false;
        patch = n;
        for (int i = 0; i < kParamCount; ++i)
            if (!keep || (i != Body && i != PipeShift))
                change(i, presetValue(n, i));
        if (!keep)
            fit(baseNote(int(presetValue(n, Body))));
    }
    void style(int j, bool alt) {
        if (alt)
            host.midi(0xb0, 28, 24 + arts[j]);
        else
            change(Technique, arts[j]);
    }
    void key(wchar_t c, bool pressed, bool alt, bool fine) {
        auto pos = Text(letters).find(c);
        if (pos != Text::npos) {
            int& note = typing[pos];
            if (pressed && !note && octave + int(pos) <= kMaxNote) {
                note = octave + int(pos);
                host.midi(0x90, note, alt ? 58 : fine ? 118 : 95);
            } else if (!pressed && note) {
                host.midi(0x80, note, 0);
                note = 0;
            }
        } else if (pressed) {
            pos = Text(styles).find(c);
            if (pos != Text::npos)
                style(int(pos), alt);
            else if (c == 'Z' || c == 'X')
                shift(c == 'Z' ? -1 : 1);
            else if (c == '/' || c == '.' || c == ',')
                choosePipe(c == '/' ? 0 : c == '.' ? 1 : -1);
            else if (c == ' ' && alt)
                host.midi(0xb0, 80, 96);
            else if (c == ' ' && app)
                app->action(Hear);
        }
    }
    int hit(Point p, bool onFlute) const {
        if (onFlute) {
            for (int i = 0; i < 6; ++i)
                if (std::hypot(holeX[i] - p.x, boreY - p.y) < 17)
                    return base() + natural[5 - i];
        } else {
            for (int i = 0; i < 21; ++i)
                if (whiteKey(i + 1, first) - whiteKey(i, first) > 1 && black(i).has(p))
                    return whiteKey(i, first) + 1;
            for (int i = 0; i < 22; ++i)
                if (white(i).has(p))
                    return whiteKey(i, first);
        }
        return -1;
    }
    void play(Point p) {
        int n = hit(p, holes);
        if (n < kMinNote || n > kMaxNote || n == held)
            return;
        host.midi(0x90, n, holes ? 95 : std::clamp(int(66 + (p.y - keyboardY) * .74), 50, 127));
        if (held >= 0)
            host.midi(0x80, held, 0);
        held = n;
    }
    void move(Point p, bool fine) {
        hoverAt = p;
        if (drag >= 0) {
            double x = std::clamp(initial + (down.y - p.y) / (fine ? 800. : 145.), 0., 1.);
            if (details)
                host.midi(0xb0, detailCC[drag], int(std::lround(x * 127)));
            else
                host.set(order[drag], float(x));
        } else if (pad) {
            host.midi(0xb0, pad, std::clamp(int((p.x - mouth(pad != 13).x - 45) * 127 / 80.), 0, 127));
            if (pad == 30)
                host.midi(0xb0, 31, std::clamp(int(previous.speed + (down.y - p.y) * .82), 0, 127));
        } else if (held >= 0) {
            if (bending) {
                int v = std::clamp(8192 + int((p.x - down.x) * 8192 / 118), 0, 16383);
                host.midi(0xe0, v & 127, v >> 7);
            } else
                play(p);
        }
    }
    void up() {
        if (held >= 0)
            host.midi(0x80, held, 0);
        if (bending)
            host.midi(0xe0, 0, 64);
        if (drag >= 0 && !details)
            host.gesture(order[drag], false);
        if (pad)
            host.midi(0xb0, pad, pad == 13 ? previous.jet : pad == 30 ? previous.roll : previous.dorsal);
        if (pad == 30)
            host.midi(0xb0, 31, previous.speed);
        pad = 0;
        drag = held = -1;
        bending = false;
    }
    void release() {
        up();
        for (int& n : typing) {
            if (n)
                host.midi(0x80, n, 0);
            n = 0;
        }
    }
    bool press(Point p, bool alt, bool twice) {
        up();
        down = p;
        auto direction = [&](Box b) { return p.x < b.x + 34 ? -1 : p.x >= b.x + b.w - 34 ? 1 : 0; };
        if (language.has(p)) {
            List choices{tr("language.auto")};
            for (auto name : languages)
                choices.emplace_back(name);
            int selected = menu(choices, choice + 1, language);
            if (selected >= 0) {
                choice = selected - 1;
                if (app)
                    app->remember(choice);
            }
        } else if (preset.has(p)) {
            int current = exact();
            int step = direction(preset), n;
            if (step)
                n = ((current >= 0 ? current : patch) + step + kPresetCount) % kPresetCount;
            else {
                List choices;
                for (int i = 0; i < kPresetCount; ++i)
                    choices.push_back(sound(i) + L"      " + flute(baseNote(int(presetValue(i, Body)))));
                n = menu(choices, current, preset);
            }
            if (n >= 0)
                program(n, alt);
        } else if (pipeBox.has(p))
            choosePipe(direction(pipeBox));
        else if (range.has(p))
            fit(base());
        else if (page.has(p))
            details = !details;
        else if (bend.has(p)) {
            int n = menu({tr("bend.0"), tr("bend.1"), tr("bend.2")}, int(value(BendRange)), bend);
            if (n >= 0)
                change(BendRange, n);
        } else if (lower.has(p) || higher.has(p))
            shift(lower.has(p) ? -1 : 1);
        else {
            if (app)
                for (int i = 0; i < ActionCount; i++)
                    if (buttons[i].has(p)) {
                        if (app->enabled(Action(i)))
                            app->action(Action(i));
                        return false;
                    }
            for (int i = 0; i < ArtCount; i++)
                if (artBox(i).has(p)) {
                    style(i, alt);
                    if (twice && app && !alt)
                        app->action(Hear);
                    return false;
                }
            for (int i = 0; i < 2; i++)
                if (mouth(i).has(p)) {
                    previous = host.performance();
                    pad = i ? alt ? 29 : 30 : 13;
                    move(p, false);
                    return true;
                }
            if (details)
                for (int i = 0; i < 3; i++)
                    if (pose(i).has(p)) {
                        for (int j = 0; j < detailCount; j++)
                            host.midi(0xb0, detailCC[j], poses[i].value[j]);
                        return false;
                    }
            for (int i = 0; i < (details ? detailCount : nKnobs); i++)
                if (knobBounds(i, details).has(p)) {
                    if (twice) {
                        if (details)
                            host.midi(0xb0, detailCC[i], PlayingDetail{}.value[i]);
                        else
                            change(order[i], fileSound ? saved[order[i]] : presetValue(patch, order[i]));
                        return false;
                    }
                    drag = i;
                    initial = details ? host.detail().value[i] / 127. : value(order[i]);
                    if (!details)
                        host.gesture(order[i], true);
                    return true;
                }
            holes = p.y < 156;
            play(p);
            bending = alt && held >= 0;
            return held >= 0;
        }
        return false;
    }
    void draw(Canvas& c);
};
} // namespace jade::surface
