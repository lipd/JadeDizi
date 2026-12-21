#pragma once
#include "Dsp.h"
#include "Radiation.h"
#include <array>

namespace jade::dsp {

// Normalised displacement x and velocity v = dx/d(w0*t). The implicit
// midpoint method stays well conditioned as the membrane hardens.
// x'' + d*x' + x + b*x^3 = pressure, primes in membrane radians.
struct Membrane {
    double x = 0, v = 0, w = 0, d = 0, b = 0;
    double tick(double pressure) {
        double h = w * .5, denom = 1 + h * d + h * h;
        double rhs = x * (1 + h * d) + h * v + h * h * pressure;
        double a = rhs / denom;
        for (int i = 0; i < 2; i++) {
            double stiff = h * h * b * a * a;
            a -= (a * (denom + stiff) - rhs) / (denom + 3 * stiff);
        }
        double vm = (a - x) / h;
        x = 2 * a - x;
        v = 2 * vm - v;
        return vm;
    }
};

// Opposite edges of the lip opening radiate a pressure difference.
// Turbulent fluctuations returned by one circuit of the air column
// partially cancel the direct jet near a bore resonance. This path
// works only on broadband wind, not on the self-oscillating pressure.
struct JetReturn {
    static constexpr int size = 2048, mask = size - 1;
    std::array<double, size> line{};
    double delay = 0, slope = 0, coupling = 0;
    int pos = 0;
    void set(double hz, double sr, double step, double mix) {
        double goal = std::clamp(sr / hz, 8., size - 4.);
        if (!delay)
            delay = goal;
        // A finger change leaves a short interval in which neither
        // return path is established. Limit sweeping of the delayed air.
        double diff = goal - delay;
        slope = diff * std::min(.82, step / .00085) / (step * sr);
        double strength = mix * (1. - smooth((std::abs(diff) / goal - .006) / .126));
        coupling += step / .0024 * (strength - coupling);
    }
    double process(double x) {
        delay += slope;
        int taps = int(delay);
        double frac = delay - taps;
        double back = mix(line[(pos - taps) & mask], line[(pos - taps - 1) & mask], frac);
        line[pos] = x;
        pos = (pos + 1) & mask;
        return x + coupling * (x - back);
    }
};

// One bore, including its nonlinear source and radiation filters. tune() and
// bridge() set control-rate targets. step() integrates at the oversampled
// rate and returns exactly one anti-aliased sample at the host rate.
struct Pipe {
    static constexpr int N = 15;
    Mode modes[N];
    Membrane film, crease, ridge;
    Pole wind, jetBand, body, edge, rumble, dc, windHi;
    Mode lipAir, pipeAir, vent, airColumn, ventLoss;
    Mode remnants[3], bamboo, touch, breathy, grain;
    double remembered = 440, remnantRise = 0;
    radiation::Radiator vents;
    Pole airLower, windLower, nearField, farField, jetTop, jetShield, lipEnd;
    Mode chest, cavity;
    JetReturn reflection;
    double lipDepth = 0, topEdge = 0;
    double windMix = 1.;
    double narrow = 0, lipWind = 0, shield = 0, seedLevel = 0;
    double motionJet = 0, lipShape = 0, controlStep = 1. / 6000, ridgeGain = 0, rasp = 0;
    double contact = 0, priorContact = 0, strain = 0, puff = 0;
    double priorFreq = 440, here = 440;
    bool inTransit = false;
    // Limit products of strongly nonlinear film contact before decimation.
    // A steeper stopband is only needed at the two lowest host rates.
    Lowpass antiAlias[8];
    int filterOrder = 0;
    double p = 0, u = 0, c = 0, s = 0, radial = 0;
    double gain = 0, colour = 0, filmDrive = 0, offset = 0, jetSlope = 0, filmGain = 0;
    double breath = 0, transient = 0, noise = 0, memPress = 0, shimmer = 0, breathEnd = 0, opening = 0;
    // Part of the jet noise flows back towards the bore. It has a
    // shorter time of flight than the radiation from the outer lip.
    // Keep it correlated with the pressure and with the weak lower mode.
    double returnGain = 0, supportGain = 0, supportEnergy = 0, ripple = 0;
    double evenGain = 0, amp = 0, lowP = 0, lowU = 0, lowC = 0, lowS = 0, registerNoise = 0;
    double dt = 0, sr = 0, high = 0;
    int count = 0, oversample = 0;
    void init(double rate) {
        oversample = std::clamp(int(std::ceil(176400. / rate)), 1, 8);
        filterOrder = rate < 36000 ? 8 : rate < 60000 ? 5 : 3;
        sr = rate * oversample;
        dt = 1 / sr;
        airLower.low(790, sr);
        windLower.low(640, sr);
        wind.low(8200, sr);
        jetBand.low(2900, sr);
        body.low(1050, sr);
        edge.low(5900, sr);
        windHi.low(10200, sr);
        rumble.low(420, sr);
        dc.low(62, sr);
        double corner = rate < 36000 ? .391 : .412;
        for (int i = 0; i < filterOrder; i++)
            antiAlias[i].init(corner / oversample, .5 / std::cos((2 * i + 1) * pi / (4 * filterOrder)));
    }
    // The oscillating air column is reduced to its active register. Higher
    // modes are driven by the split jet, turbulent flow and membrane velocity.
    void tune(double f, double base, double br, double buz, double tension, double bright, double dark,
              double airy, double transientLevel, double pressureJitter, double lipShift, double grow,
              double hNoise, double endNoise, double onPressure, double turbulenceDepth, bool overblown) {
        priorFreq = here;
        here = f;
        motionJet = pressureJitter;
        lipShape = lipShift;
        tension = mix(.5, tension, smooth(buz / .202));
        vents.set(f, sr, controlStep, base, p, u, br, bright, dark, buz, tension, hNoise, lipShift, strain,
                  pressureJitter);
        double w = tau * f * dt;
        c = std::cos(w);
        s = std::sin(w);
        // In the second register the lower resonance competes briefly
        // with the selected mode, then loses energy as the jet accelerates.
        lowC = std::cos(w * .498);
        lowS = std::sin(w * .498);
        registerNoise = overblown ? 1. : smooth((f / base - 1.8) / .3) * .24;
        const double share = vents.recital.control[0];
        const double registerLift = smooth((f / base - 1.60) / .497);
        // The lower mode can survive the attack of the second register.
        // On the short tube it is most exposed close to the first vent.
        supportGain = share * registerLift *
                      (.0112 + .0139 * smooth((f / base - 2.12) / .62) + .007 * bright) *
                      (1. - .32 * bright * smooth((f / base - 1.95) / .71)) *
                      std::clamp(1.05 + .62 * pressureJitter + .36 * lipShift + .64 * strain, .39, 1.92);
        const double aperture = std::clamp(airy * 2.30, 0., 1.25);
        returnGain = share * (1.245 + .65 * bright) * (.30 + .85 * aperture) *
                     (1. - .66 * (1. - bright) * smooth((f - 510.) / 550.)) *
                     std::clamp(.97 + .35 * pressureJitter + .51 * strain, .50, 1.76);
        ripple = share * (.0076 + .015 * bright) * std::clamp(1. + .4 * strain + .32 * lipShift, .42, 1.5);
        high = smooth((std::log2(f / base) - .58) / .48);
        double hole = .0744 * 523.25 / base;
        double angle = tau * f * hole / 343;
        lipAir.configure(3350 + 340 * bright - 740 * dark, sr, 1710);
        pipeAir.configure(f, sr, .084 * f + 39);
        vent.configure(std::min(9400., 2.045 * f), sr, .14 * f + 48);
        airColumn.configure(1410 + 430 * bright - 300 * dark, sr, 670);
        bamboo.configure(940 + 177 * bright - 159 * dark, sr, 96);
        breathy.configure(2120 + 410 * bright - 220 * dark, sr, 1040);
        grain.configure((5080 + 1550 * tension + 280 * bright - 245 * dark) * (1 + .031 * hNoise), sr, 1420);
        touch.configure(1.015 * f, sr, 31 + .019 * f);
        // Reduced admittance near the cutoff of the open-hole lattice.
        ventLoss.configure(2350, sr, 460);
        breathEnd = endNoise;
        opening = onPressure;
        shimmer = turbulenceDepth;
        memPress = .28 + .72 * std::abs(std::sin(angle));
        double top = std::clamp(std::log2(f / 880.), 0., 1.75);
        double low = sat(std::log2(560. / f));
        double energyFactor = .88 + .19 * br + .07 * dark - .05 * bright;
        amp = br * energyFactor;
        radial = dt * grow;
        breath = br;
        noise = airy;
        transient = transientLevel;
        double edgeBias = std::sin(1.14 * angle + .4);
        offset = .27 + .15 * dark - .15 * bright + .13 * edgeBias + lipShift;
        // More centred blowing weakens the asymmetry of the jet, and
        // thus its even component. Keep the random lip motion independent
        // of the deliberate horizontal adjustment at the mouth.
        offset += vents.jetBias * (.156 - .057 * bright + .061 * dark);
        if (vents.pose.incidence != 0.)
            offset += vents.pose.incidence * (.031 - .009 * bright);
        // A narrow, fast upper-register jet strikes further off-centre.
        // On the short tube this couples into the second mode, especially
        // with a responsive film at the first few overblown fingerings.
        // Increase the pressure at the mode itself, before the film feels it.
        const double split =
            bright * high * smooth((buz - .575) / .242) * (1. - .79 * smooth((f / base - 2.32) / .73));
        offset += .046 * split * (1. + .54 * lipShift);
        // A small mouth projects low-frequency turbulence inefficiently.
        // Raise the open-hole radiation corner on the smaller bangdi. The
        // mouth cavity and the first jet band carry most of the qudi wind.
        nearField.low(968 + 991 * bright + 196 * high - 152 * dark, sr);
        farField.low(507 + 738 * bright + 162 * high, sr);
        chest.configure((1720 + 936 * bright - 143 * dark) * (1. + .047 * pressureJitter), sr,
                        644 + 260 * bright);
        cavity.configure((2660 + 1030 * bright - 248 * dark) * (1. + .036 * lipShift), sr, 861);
        jetTop.low(9180 + 1950 * bright, sr);
        jetShield.low(1440 + 146 * high, sr);
        lipEnd.low(872 + 96 * high, sr);
        // A sustained jet is screened by the embouchure at long
        // wavelengths. The low pressure escape at the end of a breath
        // and the early, unconfined attack are much less directional.
        const double directed = (1. - bright) * (.947 - .473 * dark) *
                                (1. - .80 * vents.roll - .205 * vents.agitation) *
                                (1. - .69 * smooth(opening * 2. + transient * 6. + breathEnd * 1.96));
        shield += controlStep / .0074 * (directed - shield);
        seedLevel = (.00015 + .00220 * noise) * (1. - .476 * shield - .157 * bright * high);
        const double playerLift = (.61 + .39 * smooth((buz - .444) / .221));
        reflection.set(f, sr, controlStep, shield * (.298 - .081 * dark) * playerLift);
        lipDepth = (.097 + .105 * high) * shield;
        topEdge = (.005 + .231 * high) * shield * playerLift;
        double firstVent = 1. - smooth((f / base - 1.01) / .384);
        double forked = smooth((f / base - 1.73) / .264) * (1. - smooth((f / base - 2.05) / .44));
        narrow = 1.05 - .209 * bright + .041 * high + .107 * firstVent * bright + .144 * forked;
        lipWind = (1.139 - .674 * bright) * (1. - .30 * smooth((f / base - 2.62) / .96));
        jetSlope = (2.25 + br * .97 + .9 * bright - .36 * dark) * (1 + .055 * pressureJitter);
        filmDrive = (.56 + .64 * buz) * (1 + .122 * pressureJitter);
        filmGain = buz * (.78 + .70 * br - .44 * bright - .45 * dark) * (1 - .48 * high) /
                   (1 + .41 * bright * smooth((f - 615) / 275));
        // A secondary, symmetric wrinkle response accentuates upper even
        // harmonics during strong low-register playing, especially on bangdi.
        crease.w = tau * (5900 + 1810 * tension - 55 * bright - 760 * dark) * (1 + .015 * hNoise) * dt;
        crease.d = .215 - .056 * bright;
        crease.b = .12;
        // A fold in the film makes one sharper contact on the forward
        // excursion. This drives a higher, weakly stiffening local mode.
        ridge.w = tau * (4220 + 1950 * tension + bright * (1550 + 1020 * tension) - 620 * dark) *
                  (1 + .018 * hNoise + .007 * pressureJitter) * dt;
        ridge.d = .145 + .030 * dark + .038 * (1 - buz);
        ridge.b = .18 + .29 * (1 - tension);
        ridgeGain = br * buz * (.81 + .22 * bright - .27 * dark) * (.66 + .34 * memPress) *
                    (1. - .51 * high) * (1. + .18 * vents.agitation);
        evenGain = buz * br * br * (.37 + 1.15 * bright - .18 * dark) * (1 - .90 * high) /
                   (1 + .60 * bright * smooth((f - 610) / 170)) * (.66 + .34 * memPress);
        double mHz = (2960 + 1820 * tension + 230 * bright - 310 * dark) * (1 + .015 * hNoise);
        film.w = tau * mHz * dt;
        film.d = .181 + .06 * (1 - buz) + .04 * dark + .048 * high;
        film.b = .19 + (.98 - .71 * tension) * buz;
        if (vents.impulseJet.narrow != 0.) {
            const auto& j = vents.impulseJet;
            jetSlope *= 1. + .111 * j.flush;
            evenGain *= 1. - .29 * std::min(1., j.near + 1.08 * j.hold);
        }
        gain = (.98 - .13 * top + .08 * low) * (1 - .08 * bright);
        colour = bright;
        count = std::clamp(int(std::min(.39 * sr, 14500.) / f) - 1, 2, N);
        // The radiation of each partial depends on both local standing-wave
        // pressure and the frequency dependent losses of the open holes.
        for (int i = 0; i < N; i++) {
            auto& m = modes[i];
            if (i >= count) {
                m.p = m.u = 0;
                continue;
            }
            int n = i + 2;
            double hz = f * n;
            double stretch = .00065 * std::min(16., n * n * .32) + .0028 * std::sin(angle * n);
            m.configure(hz * (1 + stretch), sr, 22 + hz * (.015 + .002 * n) + .00000135 * hz * hz);
            m.atHole = std::sin(angle * n);
            double strength = .79 + .21 * std::cos(angle * n + .37 * n);
            double cutoff = 1. / (1 + sq(sq(hz / (4800 + br * 1800 + 900 * bright - 400 * dark))));
            double rad = (.45 + .62 * strength) * cutoff;
            if (n == 2)
                rad = (.62 + .45 * dark + .22 * low - .44 * bright) * (.19 + 1.08 * br) *
                      (.79 + .32 * edgeBias) * (1 - .66 * high + .389 * split) *
                      std::clamp(1. + .7 * lipShift, .47, 1.53);
            if (n == 3)
                rad = (.89 + 1.35 * dark - .16 * bright + .21 * strength) * (1 - .29 * high);
            if (n == 4)
                rad *= (.74 + .29 * dark - .30 * bright) * (1 - .43 * high);
            if (n == 5)
                rad *= 1.48 + .49 * buz + 1.84 * bright + 2.65 * dark;
            if (n == 5)
                rad *= 1. - .53 * high;
            if (n > 5)
                rad *= .62 + .49 * buz;
            if (vents.impulseJet.narrow != 0.) {
                // High odd modes are fed by the central sheet before it
                // spreads across the edge. Even pressure falls when the
                // jet narrows and strikes a smaller patch of the membrane.
                const auto& j = vents.impulseJet;
                if (n == 3 || n == 5)
                    rad *= 1. + j.flush * .42;
                if (n >= 4 && n % 2 == 0)
                    rad *= 1. - .22 * std::min(1., j.near + 1.3 * j.hold);
            }
            m.rad = rad * (1 - smooth((hz / sr - .32) / .075)) * (1 - smooth((hz - 12200) / 2300));
        }
    }
    // When the opening changes rapidly, energy stored at the old resonance
    // radiates for a few more cycles. The impact also excites the air column.
    void bridge(double dip, double slap, double lipStrain, double rollingNoise, double blowing, bool chop,
                bool rapid) {
        // Save the previous resonance before the new hole starts venting.
        // The two pitches then decay/build independently. A rapid chop
        // leaves a particularly audible upper pitch after finger contact.
        if (dip < .026) {
            remembered = priorFreq;
            inTransit = false;
        }
        if (!inTransit && dip > .164) {
            double residual = chop ? .278 : rapid ? .237 : .132;
            double bandwidth = chop ? 10.34 : rapid ? 15.2 : 31.0;
            for (int j = 0; j < 3; ++j) {
                auto& m = remnants[j];
                m.configure(remembered * (j + 1), sr,
                            bandwidth + (chop ? 1.3 : 5.8) * j + .0011 * remembered);
                if (!j) {
                    m.p = residual * p;
                    m.u = residual * u;
                } else {
                    // Preserve the radiated partials of the preceding
                    // fingering, including their actual phase and loading.
                    auto& b = vents.bank[j - 1];
                    double scale = vents.n >= j ? residual * (chop ? 1.58 : 1.) : 0.;
                    m.p = scale * b.storedP();
                    m.u = scale * b.storedU();
                }
            }
            remnantRise = 0;
            inTransit = true;
        }
        strain = lipStrain;
        puff = rollingNoise;
        contact = slap * blowing;
        if (contact > priorContact) {
            double impulse = contact - priorContact;
            bamboo.p += .072 * impulse;
            touch.p += .144 * impulse;
        }
        priorContact = contact;
    }
    double step(Random& rng) {
        double result = 0;
        for (int j = 0; j < oversample; j++) {
            double white = rng.next() * std::sqrt(sr / 96000.);
            double w = wind(white), soft = jetBand(w), slow = body(soft), low = rumble(slow);
            double turbulence = soft - low, hiss = edge(w - soft);
            // Stochastic pressure at the mouth is filtered by the cavity,
            // the first two pipe resonances and the band of the air jet.
            double sibilant = windHi(white) - soft;
            pipeAir.tick(white);
            vent.tick(white);
            lipAir.tick(white);
            airColumn.tick(white);
            // Negative resistance at the lip sustains the active mode.
            // The radial gain saturates at the pressure set by the player.
            double e = p * p + u * u;
            double g = 1. + radial * (amp * amp - e) / (.025 + amp * amp + e * .25);
            if (amp < .05)
                g -= dt * 170 * (1 - amp * 20);
            double bottomAmp = (.64 * opening + .012) * breath * registerNoise;
            double hGain = 1 + dt * 308 * (bottomAmp * bottomAmp - lowP * lowP - lowU * lowU) /
                                   (.003 + bottomAmp * bottomAmp + lowP * lowP + lowU * lowU);
            if (bottomAmp < .003)
                hGain -= dt * 129 * (1 - bottomAmp / .003);
            if (supportGain > 0.) {
                // Pull energy from the higher mode only while the lower
                // air column is still under pressure. The amplitude is
                // bounded by the jet, and the original release is retained.
                const double target = supportGain * breath;
                supportEnergy += dt * 128. * (target * target - supportEnergy);
                const double projected = bottomAmp * bottomAmp + supportEnergy;
                const double norm = lowP * lowP + lowU * lowU;
                const double rate = 345. * (projected - norm) / (.000014 + projected + norm);
                hGain = 1. + dt * (rate - 143. * (1. - smooth(breath * 12.)));
            } else {
                supportEnergy = 0.;
            }
            double lowX = (lowP * lowC - lowU * lowS) * hGain +
                          registerNoise * (transient * .009 + .00008 * breath) * turbulence;
            lowU = (lowU * lowC + lowP * lowS) * hGain;
            lowP = lowX;
            double start = (seedLevel * breath + .006 * transient) * turbulence;
            double x = (c * p - s * u) * g + start * std::sqrt(96000 * dt);
            u = (s * p + c * u) * g;
            p = x;
            // Finite jet transit time, projected onto the active mode.
            double flow =
                .78 * u + .626 * p + .22 * lowP + shimmer * breath * (.049 * vent.u + .051 * airColumn.u);
            double jet = std::tanh(offset + jetSlope * flow + (.044 + .105 * noise) * breath * turbulence -
                                   .021 * filmGain * film.v);
            double rest = std::tanh(offset);
            double drive = jet - rest;
            double bern = jet * jet - rest * rest;
            double pressure = p * memPress, tone = 0;
            for (int i = 0; i < count; i++) {
                auto& m = modes[i];
                double source = (i & 1) ? drive : (drive - (.42 - .17 * colour) * bern);
                m.tick(source + (.17 * noise * breath + .45 * transient) * turbulence +
                       .037 * filmGain * film.v);
                double y = m.rad * m.p;
                pressure += m.atHole * y * .68;
                tone += y;
            }
            // Wrinkles straighten twice per cycle. A soft contact force
            // couples the pressure peaks into the upper membrane band.
            double load = pressure * filmDrive;
            double fold = std::tanh((6.2 + 1.6 * shimmer) * load);
            double stress = load + (.31 + .09 * shimmer - .16 * colour) * fold + .14 * fold * fold;
            double mv = film.tick(stress + .031 * breath * noise * hiss);
            double airSound = (noise * (.176 * breath + .08 * std::abs(u)) + .36 * transient) *
                              (1.24 * turbulence + .68 * hiss + .42 * (slow - low));
            double creased = std::tanh((6.5 + 1.7 * colour) * p);
            double cv = crease.tick(creased * creased);
            double kink = std::tanh((10.8 + 1.6 * shimmer) * (p + .083 * pressure + .016 * film.v));
            double slip = (1. - kink * kink) * std::max(0., -u + .15 * mv);
            double wrinkle = ridge.tick(1.53 * slip + .072 * noise * breath * grain.p);
            double mouth = (.35 * lipAir.u + .23 * airColumn.p + .23 * sibilant + .14 * hiss);
            double atPipe = 1.24 * pipeAir.p + .73 * vent.u;
            double velNoise = noise * (breath * .14 + breathEnd * .57);
            double aspiration =
                velNoise * (atPipe + mouth) + (.44 * transient + .15 * opening) * (.49 * atPipe + mouth);
            // A larger fraction of turbulent energy escapes at the end of the breath.
            double finger = 0;
            for (auto& m : remnants) {
                m.tick(0);
                finger += m.p;
            }
            remnantRise = std::min(1., remnantRise + dt / .0031);
            finger *= smooth(remnantRise);
            bamboo.tick(contact * .18 * white);
            touch.tick(contact * .38 * turbulence);
            finger += bamboo.p + touch.p + contact * .071 * hiss;
            breathy.tick(white);
            grain.tick(white);
            // Broadband jet noise, mouth-cavity turbulence and dimo friction
            // share the pressure field but have distinct spectral envelopes.
            airSound -= .965 * airLower(airSound);
            aspiration -= .92 * windLower(aspiration);
            // Attacks and releases also radiate wind at zero steady flow.
            // Scale only the airborne paths. The bore, film, wrinkle and
            // friction still receive the original excitation and random stream.
            airSound *= windMix;
            aspiration *= windMix;
            double airMotion =
                std::clamp(1. + .172 * motionJet + .38 * lipShape + .29 * vents.friction, .36, 1.96);
            // Turbulent shedding at an open vent is louder on bright,
            // narrow instruments and while fingers are moving quickly.
            double windPower = 1. + .195 * colour + .260 * vents.agitation + .44 * std::abs(strain);
            double airAtVent = (.35 + .52 * memPress) * vents.ventGain * breathy.p;
            double friction =
                vents.grainGain * grain.u * (.36 + .27 * std::abs(mv) + .30 * std::abs(jet) + .48 * puff);
            double breeze = (.236 * breath * noise * airMotion + .128 * transient) *
                            (1.05 * airAtVent * windMix + friction);
            double source = gain * (p + tone + filmGain * mv + evenGain * cv + ridgeGain * wrinkle);
            ventLoss.tick(source);
            source -= colour * (1. - high) * .24 * ventLoss.p;
            double core = vents.tick(source);
            // Rolling tongue turbulence is concentrated around the lip jet,
            // the two principal pipe bands, and the wrinkle resonance.
            double flutterAir =
                rasp * breath * (.139 + .69 * noise) *
                ((.294 * pipeAir.p + .267 * vent.u + .335 * lipAir.u + .336 * breathy.p) * windMix +
                 .206 * grain.u) *
                airMotion * (.96 + 1.71 * puff);
            double spatter = rasp * breath * (.044 + .169 * noise) * (.7 * puff + .106) *
                             (.83 * sibilant + .93 * breathy.u + .58 * hiss + .76 * airColumn.p) * windMix;
            chest.tick(white);
            cavity.tick(white);
            double lipsWind =
                lipWind * airMotion * noise * breath * (.781 * chest.u + .47 * cavity.u) * windMix;
            double jetRadiation =
                windPower * (airSound * vents.windGain * .79 + aspiration * 1.04 + breeze * 1.10 + lipsWind);
            jetRadiation -= .976 * nearField(jetRadiation);
            jetRadiation -= .925 * farField(jetRadiation);
            jetRadiation -= shield * jetShield(jetRadiation);
            jetRadiation -= shield * lipEnd(jetRadiation);
            double muffled = jetTop(jetRadiation);
            jetRadiation = narrow * mix(muffled, jetRadiation, .29 + .318 * colour + .061 * high);
            jetRadiation += topEdge * (airSound - muffled) * noise;
            jetRadiation = reflection.process(jetRadiation) +
                           lipDepth * noise * breath * low * (.781 + .219 * airMotion) * windMix;
            // The same turbulent stream excites a narrow pressure band,
            // the lip edge and the subdominant mode. No extra sound source.
            if (returnGain > 0.) {
                const double release = (.72 * breath + .29 * std::abs(p) + .43 * breathEnd);
                const double shear =
                    .77 * pipeAir.p - .31 * pipeAir.u + .213 * vent.u + .084 * (1. - colour) * (slow - low);
                jetRadiation += gain * returnGain * release * shear * windMix;
                core *= 1. + ripple * std::clamp(7.3 * (soft - slow), -2.50, 2.50);
            }
            double y = core + vents.voicing * (gain * (lowP + finger) + jetRadiation + flutterAir + spatter);
            y -= dc(y);
            for (int i = 0; i < filterOrder; i++)
                y = antiAlias[i].run(y);
            result = y;
        }
        return result;
    }
};

} // namespace jade::dsp
