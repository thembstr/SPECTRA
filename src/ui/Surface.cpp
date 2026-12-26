#include "Surface.h"
#include "Hud.h"

namespace spectra {
using namespace juce;
void Surface::draw(Graphics& g, Rectangle<int> bounds, const Workspace& ws, const Palette& p, int module) {
    if (bounds.isEmpty())
        return;
    const float scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.f, 2.f);
    const int w = std::max(1, roundToInt(bounds.getWidth() * scale));
    const int h = std::max(1, roundToInt(bounds.getHeight() * scale));
    if (image.getWidth() != w || image.getHeight() != h || oldTheme != ws.theme || oldAccent != ws.accent ||
        oldRamp != ws.ring.colour || oldModule != module || oldFinish != ws.finish || oldScale != scale ||
        oldContrast != ws.highContrast) {
        oldTheme = ws.theme;
        oldAccent = ws.accent;
        oldRamp = ws.ring.colour;
        oldModule = module;
        oldFinish = ws.finish;
        oldScale = scale;
        oldContrast = ws.highContrast;
        const bool deck = module < 0;
        image = Image(deck ? Image::RGB : Image::ARGB, w, h, true, SoftwareImageType{});
        Graphics m(image);
        m.addTransform(AffineTransform::scale(scale));
        auto b = bounds.withPosition(0, 0).toFloat();
        const auto base = deck ? p.back : p.panel;
        const auto accent = deck ? p.ice : hudAccent(p, module);
        // One quiet light source per surface. Rasterise at the actual display
        // scale only when size or appearance changes.
        const float amount = ws.highContrast ? 0.f : ws.finish * (deck ? .045f : .065f);
        ColourGradient wash(base.interpolatedWith(accent, amount), b.getTopLeft(), base,
                            b.getTopLeft().translated(std::max(b.getWidth() * .85f, b.getHeight()), 0), true);
        wash.addColour(.5, base.interpolatedWith(accent, amount * .32f));
        m.setGradientFill(wash);
        if (deck) {
            m.fillRect(b);
        } else {
            auto shell = hudFrame(b.reduced(.75f), 7.f);
            m.fillPath(shell);
            m.setColour(p.border.withAlpha(ws.highContrast ? 1.f : .62f));
            m.strokePath(shell, PathStrokeType(.85f));
            m.setGradientFill(ColourGradient(accent.withAlpha(amount * 2.3f), 0, 0,
                                             accent.withAlpha(0.f), 0, 9.f, false));
            m.fillRect(5.f, 1.25f, std::max(0.f, b.getWidth() - 16.f), 7.f);
        }
    }
    g.setColour(Colours::white.withAlpha(ws.opacity));
    g.drawImage(image, bounds.toFloat());
}
void Surface::glass(Graphics& g, Rectangle<float> b, const Palette& p, float finish) {
    if (b.isEmpty() || finish <= 0)
        return;
    g.setGradientFill(ColourGradient(p.ice.withAlpha(.045f * finish), b.getTopLeft(),
                                     p.ice.withAlpha(0.f), b.getBottomRight(), false));
    g.fillRect(b);
}
} // namespace spectra
