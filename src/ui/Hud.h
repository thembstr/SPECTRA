#pragma once
#include "Workspace.h"

namespace spectra {
// One type system for the app, plug-in and offline renderer. Numeric columns
// stay monospaced, while all other text uses the embedded, licensed HUD face.
juce::Font hudFont(float height, bool strong = false, bool mono = false);
juce::Path hudFrame(juce::Rectangle<float> bounds, float bevel);
juce::Colour hudAccent(const Palette&, int module);
} // namespace spectra
