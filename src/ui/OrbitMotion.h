#pragma once
#include "core/Types.h"

namespace spectra::orbit {
constexpr int sectors = 512;
constexpr float turn = float(2 * pi);
inline float unit(float x) {
    return std::clamp(x, 0.f, 1.f);
}
inline float follow(float value, float target, float seconds, float rise, float fall) {
    return value + (target - value) * (1.f - std::exp(-seconds / (target > value ? rise : fall)));
}

// sRGB stops from the cool edge to the hot edge of the ring.
inline const std::array<uint32_t, 4>& ramp(int colour) {
    static constexpr std::array<uint32_t, 4> ramps[] = {{0x01f2f0, 0x0a61ff, 0x7a1cff, 0xff21a6},
                                                        {0x05ff70, 0x05fcdb, 0x039cff, 0x383dff},
                                                        {0xff2e54, 0xff690f, 0xffad0a, 0xffeb61},
                                                        {0xc9d1ed, 0xfcffff, 0xa6c9f5, 0xcceaff},
                                                        {0xf0fc12, 0x69ff0d, 0x1ff052, 0x04faca}};
    return ramps[std::clamp(colour, 0, 4)];
}
struct Settings {
    float depth = 1, bass = 1, detail = 1, sensitivity = 0, sparks = .7f, silk = 1;
    int colour = 0;
    bool signature = true, black = false;
    bool stereoRibbons = true, reducedMotion = false;
    bool operator==(const Settings&) const = default;
};

// All displacements are in fractions of half the shorter edge. Each angle
// maps to exactly one radius. No accumulated vertices or previous-frame paths.
struct Ray {
    float radius = 0, fold = 0, fringe = 0, heat = 0;
};
struct Motion {
    static constexpr int bins = 32;
    std::array<float, bins> band{};
    std::array<float, bins> edge{};
    float drive = 0, low = 0, hit = 0, top = 0, stereo = 0, pan = 0;
    double travel = 0;
    uint64_t position = 0, stream = 0;
    double rate = 0;
    float trim = 0;
    void clear() { *this = {}; }

    void push(const Frame& f, float sensitivity) {
        if (f.position == 0 || f.rate < 1) {
            clear();
            return;
        }
        if (rate != f.rate || f.stream != stream || f.position < position ||
            (position && (f.position - position) / f.rate > .45))
            clear();
        if (position == f.position)
            return;
        const float dt = position ? float((f.position - position) / f.rate) : 1.f / 60;
        const float smooth = position ? dt : .35f;
        position = f.position;
        rate = f.rate;
        stream = f.stream;
        trim = sensitivity;
        float energy = 0, l = 0, r = 0, side = 0;
        for (int i = 0; i < traceSize; ++i) {
            const float a = f.fieldL[i], b = f.fieldR[i];
            l += a * a;
            r += b * b;
            side += (a - b) * (a - b);
        }
        energy = std::sqrt((l + r) * (.5f / traceSize));
        const float db = amplitudeDb(energy) + trim;
        const float gate = unit((db + 77) / 16);
        const float signal = gate * unit((db + 65) / 52);
        const float gain = std::exp2(trim / 6.0206f);
        const float bass = gate * unit(1.f - std::exp(-std::max(0.f, f.bassFast) * gain * 5.f));
        const float punch = gate * unit(.84f * f.onset + std::max(0.f, f.bassFast - f.bassBed) * gain * 1.6f);
        drive = follow(drive, signal, smooth, .025f, .135f);
        low = follow(low, bass, smooth, .032f, .14f);
        hit = follow(hit, punch, smooth, .009f, .11f);
        top = follow(top, gate * unit(std::sqrt(std::max(0.f, f.hf)) * 4), smooth, .023f, .12f);
        stereo = follow(stereo, gate * std::sqrt(unit(side / (2 * (l + r) + 1.e-16f))), smooth, .07f, .13f);
        pan = follow(pan, gate * (r - l) / (r + l + 1.e-16f), smooth, .07f, .07f);
        for (int i = 0; i < bins; ++i) {
            float peak = floorDb;
            for (int k = i * bands / bins; k < (i + 1) * bands / bins; ++k)
                peak = std::max(peak, f.rawSpectrum[k]);
            const float value = gate * unit((peak + trim + 77.f) / 58.f);
            const float delta = std::max(0.f, value - band[i]);
            edge[i] = follow(edge[i], delta, smooth, .018f, .1f);
            band[i] = follow(band[i], value, smooth, .036f, .155f);
        }
        // Transport the surface using acoustic energy, never wall-clock time.
        travel += dt * (signal * 1.16f + bass * 1.55f + punch * 1.65f);
        if (drive < .001f && gate == 0) {
            drive = low = hit = top = stereo = pan = 0;
            band.fill(0);
            edge.fill(0);
        }
    }
    float envelope(float t) const {
        float x = unit(t) * (bins - 1);
        const int i = std::min(int(x), bins - 2);
        auto at = [&](int k) {
            k = std::clamp(k, 0, bins - 1);
            return band[k] + edge[k] * .52f;
        };
        x -= i;
        const float a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        return b + .5f * x * ((c - a) + x * ((2 * a - 5 * b + 4 * c - d) + x * (3 * (b - c) + d - a)));
    }
    void render(std::array<Ray, sectors>& rays, const Settings& s) const {
        const float phase = s.reducedMotion ? 0.f : float(std::fmod(travel, double(turn) * 100.));
        const float body = drive, bass = low * s.bass, strike = s.reducedMotion ? 0.f : hit;
        const float shock = strike * s.bass;
        const float depth = s.depth * (s.reducedMotion ? .24f : 1.f);
        const float centre = s.reducedMotion ? .59f + .028f * body + .017f * bass
                                            : .558f + .055f * body + .068f * bass + .069f * shock;
        const float ripple = s.detail * (.35f * body + .38f * top + .27f * strike);
        for (int i = 0; i < sectors; ++i) {
            const float a = turn * i / sectors, axis = a + .22f * pan;
            // Fold the log spectrum smoothly round the seam, then add its
            // energy to low order elastic modes. Integer angular orders close.
            const float spectrum = envelope(.5f - .5f * std::sin(a - .20f * phase));
            const float diffuse = envelope(.5f + .5f * std::cos(a + .34f * phase));
            const float m2 = std::cos(2 * axis - .84f * phase + .74f * band[2]);
            const float m3 = std::sin(3 * axis + 1.05f * phase + 1.2f * band[9]);
            const float m5 = std::cos(5 * a - .68f * phase - 1.55f * band[14]);
            const float fine = std::sin(8 * a + phase + 2.7f * diffuse) +
                               .53f * std::sin(13 * a - 1.3f * phase + 3 * spectrum);
            const float broad = (.030f * body + .046f * bass + .056f * shock) * m2 +
                                (.045f * bass + .028f * body) * m3 + (.017f * body + .027f * stereo) * m5;
            const float detail = .081f * s.detail * (spectrum - .63f * body) + .019f * ripple * fine;
            const float spatial = .062f * stereo * std::cos(2 * a) + .062f * pan * std::cos(a);
            const float deformation = std::tanh((.79f * broad + detail + spatial) * depth * 3.9f);
            // Compress only the outer crest, leaving room for the luminous edge at max sensitivity.
            const float raw = centre + deformation * .213f;
            const float radius = raw < .81f ? raw : .81f + .085f * std::tanh((raw - .81f) / .085f);
            const float twist =
                std::sin(3 * a + 1.17f * phase + .72f * m2) + .50f * std::sin(5 * a - .92f * phase + diffuse);
            // Stereo ribbons. Side energy opens a pair of counter-folding
            // strands. Channel balance shifts their reach towards that side.
            // Only the translucent material changes, never the measured field.
            float fold = (.092f * body + .085f * bass + .042f * strike) * twist;
            float fringe = (.071f * body + .048f * ripple) * std::cos(4 * a - phase + 1.35f * m3);
            if (s.stereoRibbons) {
                const float width = unit(stereo * 1.7f);
                const float bias = pan * std::cos(a);
                const float opening = (.065f * body + .13f * width + .045f * strike) * (1.f + .44f * bias);
                fold = opening * (.78f * twist + .34f * m2);
                fringe = opening * (-.6f * twist + .44f * m3 + .15f * ripple * fine);
            }
            const float heat = unit(.3f * body + .47f * spectrum + .29f * diffuse + .37f * strike + .12f * top);
            const float room = .982f - radius;
            auto fit = [room](float x) {
                return x <= 0 ? .249f * std::tanh(x / .249f) : room * std::tanh(x / room);
            };
            rays[i] = {radius, fit(depth * fold), fit(depth * fringe), heat};
        }
    }
};
} // namespace spectra::orbit
