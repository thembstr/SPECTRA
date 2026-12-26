#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace spectra::portrait {
struct Slot {
    int x, y, w, h;
};

inline constexpr int unitsWide = 9, unitsHigh = 16;

// Preferred window widths 360, 540, 720 or 1080 in JUCE logical pixels. Zero fits the display.
inline constexpr std::array<int, 4> sizes{40, 60, 80, 120};

// Always use whole 9x16 units, so a capture never needs a corrective crop.
inline constexpr int fit(int width, int height) {
    return std::max(0, std::min(width / unitsWide, height / unitsHigh));
}

inline constexpr int canvasUnits(int width, int height, int preferred) {
    const auto available = fit(width, height);
    return preferred > 0 ? std::min(available, preferred) : available;
}

// At e.g. 125%, an odd number of 9x16 units yields a fractional physical width.
// Prefer the largest whole-pixel canvas. Preserve logical fit for uncommon scales
// where no nearby size has an integral mapping.
inline int scaledUnits(int width, int height, int preferred, double scale) {
    const int fitUnits = canvasUnits(width, height, preferred);
    for (int units = fitUnits; units > 0 && units > fitUnits - 8; --units) {
        const auto physical = units * scale;
        if (std::abs(physical - std::round(physical)) < .0001)
            return units;
    }
    return fitUnits;
}

// Intentional short-form layout instead of squeezing the 8-tile workstation
// view into a tall window. Keep key content clear of typical web overlays.
inline std::array<Slot, 5> instruments(int width, int height) {
    const int inset = std::max(6, width / 22), gap = std::max(4, width / 48);
    const int top = height / 13, bottom = height / 7;
    const int w = std::max(0, width - 2 * inset);
    const int use = std::max(0, height - top - bottom - gap * 3);
    const int hero = use * 29 / 100, spectrum = use * 21 / 100, pair = use * 24 / 100;
    const int left = std::max(0, (w - gap) / 2), right = std::max(0, w - left - gap);
    const int pairY = top + hero + spectrum + 2 * gap;
    return {{{inset, top, w, hero},
             {inset, top + hero + gap, w, spectrum},
             {inset, pairY, left, pair},
             {inset + left + gap, pairY, right, pair},
             {inset, pairY + pair + gap, w, use - hero - spectrum - pair}}};
}
} // namespace spectra::portrait
