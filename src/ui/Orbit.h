#pragma once
#include "OrbitMotion.h"
#include <juce_opengl/juce_opengl.h>
namespace spectra::orbit {

class Renderer {
  public:
    Motion motion;
    void draw(juce::Graphics&, juce::Component&, juce::Rectangle<float>, const Frame&, const Settings&,
              float glow, bool coarse, bool stage, float opacity = 1);
    bool usedShader() const { return shader; }

  private:
    struct Colour3 {
        float r, g, b;
    };
    struct Coordinate {
        float rho, index;
    };
    using Box = juce::Rectangle<float>;
    std::array<Ray, sectors> rays{};
    std::array<Colour3, sectors> hues{};
    std::array<float, sectors> normals{};
    void prepare(const Settings&);
    void background(juce::Graphics&, Box, bool stage, float opacity);
    void dust(juce::Graphics&, Box, const Settings&, bool coarse);
    void signature(juce::Graphics&, Box);
    bool gpu(juce::Graphics&, juce::Component&, Box, float glow, float silk, bool coarse, float opacity);
    void cpu(juce::Graphics&, Box, float glow, float silk, bool coarse, float opacity);
    void shade(int resolution, float glow, float silk);
    juce::Image sky, colourImage;
    std::vector<Coordinate> polar;
    std::array<juce::Path, 20> batches;
    Motion projected;
    Settings settings;
    float imageGlow = -1, imageSilk = -1;
    bool shader = false, prepared = false;
};
} // namespace spectra::orbit
