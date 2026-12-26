#pragma once
#include "Filament.h"
#include "Orbit.h"
#include "Inspection.h"
#include "Surface.h"
#include "core/Engine.h"
#include <juce_opengl/juce_opengl.h>
namespace spectra {
using Box = juce::Rectangle<float>;
struct VisualHistory {
    static constexpr int length = 1440;
    std::array<HistoryLine, length> lines{};
    bool highContrast = false;
    int head = 0, count = 0, colourTheme = -1, colourAccent = -1, colourRamp = -1, levels = 0, floor = 0;
    uint64_t position = 0;
    juce::Image waterfall;
    void clear();
    void update(const std::vector<HistoryLine>& rows, const Workspace&, const Palette&, double,
                bool render = true);
    bool needsColour(const Workspace& w) const {
        return dirty || highContrast != w.highContrast || colourTheme != w.theme || colourAccent != w.accent || colourRamp != w.ring.colour ||
               levels != w.waterBins || floor != w.waterFloor || !waterfall.isValid();
    }
    std::string csv(double rate) const;
    static int bin(int y, int height) {
        return std::clamp(int((1.f - float(y) / (height - 1)) * (bands - 1)), 0, bands - 1);
    }
    const HistoryLine& ago(int n) const { return lines[(head + length - 1 - n) % length]; }

  private:
    bool dirty = true;
};
void textLine(juce::Graphics&, juce::String, Box, float, juce::Colour, bool bold = false,
              int align = juce::Justification::centredLeft, bool mono = false);
void caption(juce::Graphics&, juce::String, Box, juce::Colour, float size = 10);
juce::String dbText(float v, int places = 1);
class Instrument : public juce::Component {
  public:
    Instrument(int, const Workspace&, const Frame&, const VisualHistory&);
    std::function<void(int, const juce::MouseEvent&, int)> drag; // 0 begin, 1 move, 2 end
    std::function<void(int)> options, zoom;
    std::function<void(int, int)> scaleStep;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseExit(const juce::MouseEvent&) override;
    SpectrumReference reference;
    bool recording = false, stage = false, verticalResize = false, anchored = false;
    float displayedGain() const { return drawGain; }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    bool coarse = false, showGrip = false;
    void resetBeam() {
        range.reset();
        if (orbitScene)
            orbitScene->motion.clear();
    }
    const int id;

  private:
    std::unique_ptr<orbit::Renderer> orbitScene;
    Surface plate;
    DisplayRange range;
    float drawGain = 1, wheel = 0;
    juce::Point<float> pointer{-1, -1};
    void drawHistory(juce::Graphics&, Box, const Palette&, bool expanded);
    trace::FieldCurve trajectory;
    const Workspace& ws;
    const Frame& f;
    const VisualHistory& hist;
    void spectrum(juce::Graphics&, Box, const Palette&);
    void scope(juce::Graphics&, Box, const Palette&);
    void field(juce::Graphics&, Box, const Palette&);
    void loudnessView(juce::Graphics&, Box, const Palette&);
    void water(juce::Graphics&, Box, const Palette&);
    void vu(juce::Graphics&, Box, const Palette&);
    void bass(juce::Graphics&, Box, const Palette&);
    void transients(juce::Graphics&, Box, const Palette&);
};
} // namespace spectra
