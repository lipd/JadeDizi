#pragma once
#include <cmath>

namespace jade::radiation {
// The feedback loop drives one fundamental and up to 21 upper modes.
// This envelope distributes the available pressure between radiating modes.
// It runs at the control rate, outside the sample-by-sample feedback loop.
inline constexpr int partials = 21;

struct Voicing {
    const double film, brightness, registerMix;
    const double rolloff, knee, ridge, edge, ventDB, windDB, grainDB;

    // All three inputs vary continuously in [0, 1], including during slides.
    Voicing(double activity, double bright, double upper)
        : film(activity), brightness(bright), registerMix(upper), rolloff(26. - 8. * film + 3. * upper),
          knee(6500. + 2500. * film + 1000. * bright), ridge(3650. + 700. * bright + 350. * film),
          edge(4900. + 1650. * bright + 750. * film), ventDB(2. * (film - .5) - upper),
          windDB(.5 - 3. * film + upper), grainDB(5. * (film - .5) + bright - upper - 1.) {}

    double modeDB(int order, double hz) const {
        // The jet supplies a power law in mode number. Wall absorption
        // steepens the fall above the band stressed by the membrane.
        const double ratio = hz / knee;
        const double loss = ratio * ratio;
        const double source =
            -9. - rolloff * std::log10(double(order)) - 10. * std::log10(1. + loss * (1. + loss * loss));
        // An off-axis jet breaks symmetry, especially in the lower pairs.
        const double split = (order % 2 ? -1. : 1.) * (2. + brightness + registerMix) / order;
        // Two broad, overlapping radiation lobes move with the film load.
        // The tension control shifts this envelope further in Radiator.
        const auto peak = [hz](double center, double q) {
            const double x = q * (hz / center - center / hz);
            return 1. / (1. + x * x);
        };
        // The open vents radiate the middle band more strongly as the
        // jet focuses in the high register. That path is present even
        // at low film excitation and is strongest on the short body.
        const double vent = (1. + 1.5 * brightness + 1.5 * registerMix) * peak(2550., 1.1);
        const double ring = 7. * peak(ridge, 1.8) + 14. * peak(edge, 2.5);
        // The first pressure modes move the air column more than the film.
        // Limit their coupling even when a high note crosses a film peak.
        const double participation = 1. - 1.5 / (order * order);
        return source + split + vent + 4. * (film - .5) + (.17 + .85 * film) * participation * ring;
    }
};
} // namespace jade::radiation
