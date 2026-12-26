#pragma once
#include "Workspace.h"

namespace spectra {
// Stable material maps. Measurements are painted above these images.
class Surface {
  public:
    void draw(juce::Graphics&, juce::Rectangle<int>, const Workspace&, const Palette&, int module);
    static void glass(juce::Graphics&, juce::Rectangle<float>, const Palette&, float finish);

  private:
    juce::Image image;
    int oldTheme = -1, oldAccent = -1, oldRamp = -1, oldModule = -2;
    bool oldContrast = false;
    float oldFinish = -1, oldScale = 0;
};
} // namespace spectra
