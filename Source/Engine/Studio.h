#pragma once
#include "Dsp.h"
#include <vector>

namespace jade::dsp {

// Eight lossy reflection paths. The Householder junction preserves energy
// before absorption. Short input diffusers break up the first reflections.
// Keep pressure in double precision across each delay. Rounding at every
// echo can turn small floating-point differences into different PCM24 samples.
struct Delay {
    std::vector<double> v;
    int i = 0;
    double lp = 0, g = 0;
    void init(double ms, double rate) {
        v.assign(int(.001 * ms * rate + .5), 0);
        g = std::pow(.001, .001 * ms / 1.36);
    }
    double read() const { return v[i]; }
    void put(double x) {
        v[i] = x;
        if (++i == int(v.size()))
            i = 0;
    }
    double spread(double x) {
        double t = read() - .61 * x;
        put(x + .61 * t);
        return t;
    }
    void clear() {
        lp = 0;
        i = 0;
        std::fill(v.begin(), v.end(), 0);
    }
};
struct Studio {
    Delay d[8], diff[3];
    Pole top, bottom, earlyTop;
    Delay early;
    int offset[7]{};
    double damp = 0;
    void init(double rate) {
        early.init(25.01, rate);
        earlyTop.low(7460, rate);
        const double arrival[] = {2.93, 4.39, 6.78, 8.55, 12.73, 16.52, 22.19};
        for (int i = 0; i < 7; i++)
            offset[i] = int(arrival[i] * rate * .001 + .5);
        double ms[] = {26.31, 31.79, 37.13, 41.51, 46.37, 52.97, 60.83, 69.73, 4.39, 7.91, 12.43};
        for (int i = 0; i < 8; i++)
            d[i].init(ms[i], rate);
        for (int i = 0; i < 3; i++)
            diff[i].init(ms[i + 8], rate);
        top.low(6600, rate);
        bottom.low(180, rate);
        damp = 1 - std::exp(-tau * 4600 / rate);
    }
    void clear() {
        for (auto& l : d)
            l.clear();
        for (auto& l : diff)
            l.clear();
        early.clear();
        earlyTop.z = top.z = bottom.z = 0;
    }
    void run(double input, double send, double& l, double& r) {
        double x = top(input - bottom(input)) * send;
        double taps[7];
        for (int i = 0; i < 7; i++) {
            int j = early.i - offset[i];
            if (j < 0)
                j += int(early.v.size());
            taps[i] = early.v[j];
        }
        early.put(earlyTop(x));
        for (auto& ap : diff)
            x = ap.spread(x);
        double a[8], s = 0;
        for (int i = 0; i < 8; i++) {
            auto& line = d[i];
            a[i] = line.lp += damp * (line.read() - line.lp);
            s += a[i];
        }
        for (int i = 0; i < 8; i++)
            d[i].put(x * ((i == 2 || i == 3 || i == 5 || i == 7) ? -.48 : .48) + d[i].g * (a[i] - .25 * s));
        l = input + .234 * taps[0] + .182 * taps[2] - .109 * taps[3] + .084 * taps[4] + .075 * taps[6] +
            .42 * (a[0] + a[1] - a[2] + a[3] - a[4] - a[5] + a[6] - a[7]);
        r = input + .215 * taps[1] + .179 * taps[3] + .136 * taps[4] - .084 * taps[5] + .068 * taps[6] +
            .42 * (a[0] - a[1] + a[2] - a[3] - a[4] + a[5] + a[6] - a[7]);
    }
};

} // namespace jade::dsp
