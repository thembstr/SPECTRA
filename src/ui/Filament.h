#pragma once
#include "Workspace.h"

namespace spectra::trace {
struct FieldCurve {
    std::array<FieldPoint, traceSize> samples;
    int first = 0;
    float peak = 0;
    void prepare(const Frame&, const Workspace&);
    juce::Path path(juce::Point<float> centre, float radius, float gain) const;
};

float scopePeak(const Frame&, int mode);
juce::Path scopePath(const Trace&, juce::Rectangle<float>, float gain, bool split, int channel);

// Both JUCE renderers receive the same continuous vector path. No stored light or displaced copies.
void draw(juce::Graphics&, const juce::Path&, juce::Rectangle<float>, juce::Colour ink, const Palette&,
          const Workspace&, float signal, float width, bool field, bool reduced);
} // namespace spectra::trace
