#include "Hud.h"
#include "SpectraHudFonts.h"

namespace spectra {
using namespace juce;

Font hudFont(float height, bool strong, bool mono) {
    if (mono)
        return Font(Font::getDefaultMonospacedFontName(), height, strong ? Font::bold : Font::plain);
    static const auto regular = Typeface::createSystemTypefaceFor(spectra_hud_fonts::ChakraPetchRegular_ttf,
                                                                   spectra_hud_fonts::ChakraPetchRegular_ttfSize);
    static const auto semibold = Typeface::createSystemTypefaceFor(spectra_hud_fonts::ChakraPetchSemiBold_ttf,
                                                                    spectra_hud_fonts::ChakraPetchSemiBold_ttfSize);
    const auto face = strong ? semibold : regular;
    if (face != nullptr)
        return Font(face).withHeight(height);
    // Keep the layout usable even if a platform cannot load an embedded face.
    return Font(Font::getDefaultSansSerifFontName(), height, strong ? Font::bold : Font::plain);
}

Path hudFrame(Rectangle<float> b, float bevel) {
    Path p;
    if (b.isEmpty())
        return p;
    const float c = std::max(0.f, std::min({bevel, b.getWidth() * .22f, b.getHeight() * .32f}));
    p.startNewSubPath(b.getX(), b.getY());
    p.lineTo(b.getRight() - c, b.getY());
    p.lineTo(b.getRight(), b.getY() + c);
    p.lineTo(b.getRight(), b.getBottom());
    p.lineTo(b.getX() + c, b.getBottom());
    p.lineTo(b.getX(), b.getBottom() - c);
    p.closeSubPath();
    return p;
}

Colour hudAccent(const Palette& p, int module) {
    if (module == Scope || module == VU || module == Sub)
        return p.ice;
    if (module == Field || module == Waterfall)
        return p.violet;
    return p.cyan;
}
} // namespace spectra
