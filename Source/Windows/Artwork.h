#pragma once
#include "Surface.h"

namespace jade::surface {
// Static artwork. Cache at the current pixel density. The moving elements
// (jet, finger positions, labels and meter) remain independent of this layer.
inline void bamboo(Canvas& c) {
    c.rect({0, 64, W, 91}, 0x172b30, 0, 0x46635d);
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < W; ++i) {
            double u = i + 153 * j;
            double top = 112 + 14 * j + 14 * std::sin(.014 * u + .7) + 5 * std::cos(.041 * u) +
                         1.6 * std::cos(.117 * u) + .6 * std::sin(.6 * u) + 4 * std::cos(.032 * u);
            if (top < 155)
                c.line(i, top, i, 155, 0x0a2024, 1.5, .23 + j * .11);
        }
    c.rect({48, 99, 854, 34}, 0x102022, 7);
    c.rect({46, 93, 856, 34}, 0x60301c, 7, 0x422317);
    c.rect({47, 94, 854, 10}, 0x8e5227, 4, 0xebc58c);
    c.rect({47, 103, 854, 13}, 0xebc58c, 1, 0x9b562b);
    c.rect({47, 115, 854, 11}, 0x9b562b, 3, 0x482719);
    uint32_t seed = 20319;
    auto rnd = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 9) / 8388608.;
    };
    for (int j = 0; j < 530; j++) {
        double x = 52 + rnd() * 807, y = 94 + rnd() * 31;
        double end = std::min(895., x + 12 + 96 * rnd());
        c.line(x, y, end, y + .28, j % 2 ? 0x44200f : 0xffebab, .65, .09);
    }
    for (double x : {47., 878.}) {
        c.rect({x, 92, 24, 36}, 0x66756a, 5, 0x14201d);
        c.rect({x + 2, 94, 20, 18}, 0x30382f, 3, 0x727965);
        c.line(x + 2, 100, x + 22, 100, 0xf7efd4, 1, .54);
    }
    for (double x : {70., 93., 152., 242., 302., 426., 619., 780., 846., 871.}) {
        double w = x == 93 || x == 846 ? 13 : 8;
        c.rect({x, 92, w, 36}, 0x302727, 1, 0x181516);
        for (int i = 1; i < w; i += 2)
            c.line(x + i, 94, x + i, 125, 0x926747, .7, .72);
        for (double z : {x - 1, x + w})
            c.rect({z, 92, 1.4, 36}, 0xffdf98, 0, 0x79411b);
    }
    for (double x : {194., 276., 487., 537., 586., 649., 696., 743., 808., 827.}) {
        double r = x == 194 ? 11.2 : x > 800 ? 5.2 : 8.9;
        c.disc(x, 111, r + 1.35, 0xe2ae65);
        c.disc(x, 109.5, r + 1, 0x76451f);
        c.disc(x, 110, r, 0x21150e);
        c.disc(x, 108, r * .79, 0x0b0f0c);
    }
    c.rect({262, 97, 28, 26}, 0xc7ad78, 3, 0xe3c996);
    for (int a = -11; a <= 11; a += 3)
        c.line(276 + a, 98, 275 + a, 121, 0xfffadf, .75, .62);
}
inline void Surface::draw(Canvas& c) {
    c.rect({0, 0, W, app ? double(studioHeight) : H}, bg);
    c.rect({0, 0, W, 64}, ui::surface, 0, 0x142023);
    c.rect({24, 14, 37, 36}, 0xae5140, 6, 0x82352a);
    c.label({24, 14, 37, 36}, L"笛", 22, 0xffead5, true);
    c.label({67, 10, 58, 44}, L"竹影", 24, ink, true);
    c.label({126, 13, 92, 40}, L"JADE DIZI", 14, gold, true);
    auto button = [&](Box b, const Text& t, int color = ink, double size = 13, bool selected = false) {
        c.rect(b, selected ? jadeGreen : b.has(hoverAt) ? hover : elevated, 6);
        bool dropdown = !t.empty() && t.back() == L'˅';
        if (dropdown) {
            double x = b.x + b.w - 12;
            c.line(x - 3, b.cy() - 1.5, x, b.cy() + 1.5, color, 1.3);
            c.line(x, b.cy() + 1.5, x + 3, b.cy() - 1.5, color, 1.3);
            b.w -= 16;
        }
        c.label(b, dropdown ? t.substr(0, t.size() - 3) : t, size, selected ? bg : color, selected);
    };
    button(language, Text(languages[lang()]) + L"  ˅", jadeGreen, 12);
    auto selector = [&](Box b, const Text& t) {
        c.label({b.x, b.y, 34, b.h}, L"‹", 24, jadeGreen);
        c.label({b.x + b.w - 34, b.y, 34, b.h}, L"›", 24, jadeGreen);
        button({b.x + 35, b.y, b.w - 70, b.h}, t + L"   ˅", ink, 14);
    };
    int selected = exact(), n = base(), note = host.note();
    if (selected >= 0)
        patch = selected;
    Text name = selected < 0 ? tr("sound.custom") : sound(selected);
    if (selected < 0 && fileSound && app) {
        int i = 0;
        while (i < kParamCount && std::abs(host.get(i) - saved[i]) < .00001)
            ++i;
        if (i == kParamCount)
            name = patch >= 0 ? sound(patch) : tr("sound.file");
    }
    selector(preset, name);
    c.label({630, 16, 111, 32}, note < 0 ? tr("tryHoles") : pitch(note), note < 0 ? 12 : 18, gold, true);
    c.label({750, 16, 56, 32}, tr("output"), 12, muted);
    double meter = std::clamp(std::sqrt(std::max(0.f, host.meter())), 0.f, 1.f);
    for (int j = 0; j < 20; ++j)
        c.rect({812. + j * 5.6, 25, 3.6, 14}, j < meter * 20 ? (j > 16 ? coral : jadeGreen) : stroke, 1);
    c.scenery();
    c.label({104, 94, 48, 31}, L"竹  影", 15, 0x592812, true);
    double covered = coverage(host.finger(), n);
    for (int i = 0; i < 6; i++) {
        double a = std::clamp(covered - i, 0., 1.);
        if (std::hypot(hoverAt.x - holeX[i], hoverAt.y - boreY) < 17)
            c.disc(holeX[i], boreY, 14, 0xffedc8, .24);
        if (a > 0) {
            c.disc(holeX[i], boreY, 9.5, 0xdaaa68, a);
            c.disc(holeX[i], boreY, 6.8, 0x53321c, a);
            c.disc(holeX[i], boreY, 2 + 2 * a, 0xffe1a6, a);
        }
    }
    c.disc(194, boreY, 11 + 5 * host.flow(), 0xffd48a, .52 * host.flow());
    c.rect({0, 155, W, 50}, 0x152023);
    selector(pipeBox, flute(n));
    button(range, tr("range") + L"  " + pitch(n) + L" – " + pitch(n + kPipeSpan), muted, 12);
    auto perf = host.performance();
    for (int i = 0; i < 2; i++) {
        auto b = mouth(i);
        c.rect(b, b.has(hoverAt) ? hover : elevated, 6);
        c.label({b.x, b.y, 45, b.h}, tr(i ? (pad == 29 ? "back" : "roll") : "jet"), 12, muted);
        int v = i ? (pad == 29 ? perf.dorsal : perf.roll) : perf.jet;
        double tip = b.x + 45 + 80 * v / 127.;
        c.line(b.x + 45, 180, b.x + 125, 180, edge, 3);
        c.line(b.x + (i ? 45 : 85), 180, tip, 180, jadeGreen, 3);
        c.disc(tip, 180, 4, jadeGreen);
    }
    button(page, tr(details ? "basic" : "details") + L"  ›", gold);
    c.rect({0, 206, W, 139}, ui::surface);
    for (int j = 0; j < (details ? detailCount : nKnobs); ++j) {
        auto b = knobBounds(j, details);
        double x = b.cx(), y = 273;
        int id = order[j], col = j >= 5 && j < 10 ? gold : jadeGreen;
        double v = details ? host.detail().value[j] / 127. : value(id);
        bool hot = b.has(hoverAt) || j == drag;
        c.label({x - 29, 220, 58, 24}, details ? tr("detail.", detailCC[j]) : tr("knob.", j), 12,
                hot ? col : ink);
        double theta = 135 + 270 * v, angle = theta * panelPi / 180;
        c.arc(x, y, 135, 270, 0x354347, 2.6);
        double start = !details && id == Tune ? 270 : 135;
        if (std::abs(theta - start) > .1)
            c.arc(x, y, start, theta - start, col, hot ? 3.4 : 2.6);
        c.disc(x, y + 2, 19, 0x081113);
        c.disc(x, y, 19, hot ? col : edge);
        c.rect({x - 18, y - 18, 36, 36}, hot ? 0x557277 : 0x3e5054, 18, 0x101c20);
        c.line(x + std::cos(angle) * 7, y + std::sin(angle) * 7, x + std::cos(angle) * 15,
               y + std::sin(angle) * 15, col, 2.2);
        Text valueText = details      ? std::to_wstring(int(std::lround(v * 127)))
                         : id == Tune ? std::to_wstring(int(std::lround(v * 100 - 50))) + L" ct"
                                      : std::to_wstring(int(std::lround(v * 100))) + L"%";
        c.label({x - 29, 300, 58, 23}, valueText, 12, !details && host.controller(id) >= 0 ? gold : muted);
    }
    if (details)
        for (int j = 0; j < 3; ++j)
            button(pose(j), tr("profile.", j), j == 2 ? muted : gold, 12);
    int active = host.art();
    if (active < 0)
        active = int(host.get(Technique));
    for (int j = 0; j < ArtCount; ++j) {
        auto b = artBox(j);
        bool on = active == arts[j];
        button(b, L"", ink, 13, on);
        c.label({b.x, b.y + 3, b.w, 22}, tr("art.", 24 + arts[j]), 12.5, on ? bg : ink, true);
        c.label({b.x, b.y + 25, b.w, 19},
                (j < 12 ? Text(1, styles[j]) + L"  ·  " : L"") + pitch(24 + arts[j]), 11,
                on ? 0x235149 : muted);
    }
    c.label({19, 470, 37, 27}, tr("octave"), 11, muted);
    button(lower, L"-");
    button(higher, L"+");
    c.label({81, 470, 33, 27}, pitch(octave), 12, ink);
    c.label({148, 470, 637, 27}, tr(app ? "help.live" : "help.plugin"), 12, muted);
    button(bend, tr("bend") + L"  " + tr("bend.", int(value(BendRange))) + L"  ˅", ink, 12);
    for (bool sharp : {false, true})
        for (int j = 0; j < (sharp ? 21 : 22); ++j) {
            int k = whiteKey(j, first);
            if (sharp && whiteKey(j + 1, first) - k < 2)
                continue;
            if (sharp)
                ++k;
            auto b = sharp ? black(j) : white(j);
            bool on = k == note || k == held || std::find(typing.begin(), typing.end(), k) != typing.end();
            int color = sharp ? ink : ui::surface;
            c.rect(b,
                   on      ? jadeGreen
                   : sharp ? 0x29363a
                           : 0xf1ecdb,
                   4,
                   on      ? 0x519c89
                   : sharp ? 0x071113
                           : 0xc5c6b8);
            if (k == n)
                c.disc(b.cx(), b.y + 9, 3.1, 0xb98748);
            if (k >= octave && k < octave + 17)
                c.label({b.x, b.y + b.h - 22, b.w, 20}, Text(1, letters[k - octave]), 11, color, true);
            else if (!sharp && k % 12 == 0)
                c.label({b.x, b.y + b.h - 22, b.w, 20}, pitch(k), 11, color);
        }
    if (app) {
        c.rect({0, 604, W, studioHeight - 604}, ui::surface);
        for (int i = 0; i < ActionCount; i++) {
            Action a = Action(i);
            button(buttons[i], app->title(a),
                   !app->enabled(a)  ? edge
                   : a == RecordTake ? coral
                   : a == Play       ? jadeGreen
                                     : ink,
                   12.5);
        }
        c.label({740, 655, 185, 30}, app->clock(), 13, gold);
    }
}
} // namespace jade::surface
