#pragma once
#include "TraceGeometry.h"
#include "OrbitMotion.h"
#include <juce_gui_basics/juce_gui_basics.h>
namespace spectra {
enum Module { SpectrumView, Scope, Field, Loudness, Waterfall, VU, Sub, Transient, ModuleCount };
inline const char* const moduleNames[] = {"Spectrum",    "Oscilloscope", "Stereo field", "Loudness",
                                          "Spectrogram", "Analog VU",    "Sub-bass",     "Transients"};
inline const char* const themeNames[] = {"Orbit", "Laboratory", "Analog", "Void", "Reactive"};
inline const char* const layoutNames[] = {"Studio", "Strip", "Column"};
struct Palette {
    juce::Colour back, panel, border, grid, ink, dim, cyan, violet, ice, amber, flare;
};
Palette palette(int theme);
Palette activePalette(const struct Workspace&);
struct Workspace {
    Options dsp;
    bool orbitView = true, spotlight = true, highContrast = false;
    orbit::Settings ring;
    int theme = 0, layout = 0, fps = 120, gap = 6, waterSeconds = 8, waterBins = 120;
    int accent = 0, waterFloor = -84;
    float gain = trace::defaultScopeGain, fieldGain = trace::defaultFieldGain;
    float spread = 2.f;
    int curve = 2, fieldMs = 12, scopeView = trace::Overlay;
    float cal = -18, vuRange = 20, bassWarning = .72f, opacity = 1;
    float filament = 1.f, finish = 1.f;
    float bassLight = .20f, pulse = .18f, detail = .4f, spatial = .35f, glow = .28f;
    bool labels = true, peakHold = true, vuPeak = true, warnSub = true, gpu = true, adaptive = true;
    bool auroraSpectrum = true, autoScope = true, autoField = true, directionRing = true;
    int loudnessTarget = -14;
    bool top = true, framed = false, restore = true;
    std::array<int, ModuleCount> order{0, 1, 2, 3, 4, 5, 6, 7};
    std::array<float, ModuleCount> weight{1.75f, 1.35f, 1.02f, 1.22f, 1.75f, 1.35f, 1.02f, 1.22f};
    std::array<bool, ModuleCount> visible{true, true, true, true, true, true, true, true};
    juce::String bounds;
    void chooseTheme(int value);
    std::unique_ptr<juce::XmlElement> xml() const;
    bool load(const juce::XmlElement&);
    bool save(const juce::File&) const;
    static juce::File folder();
};
} // namespace spectra
