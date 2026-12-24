#include "Surface.h"

namespace spectra {
using namespace juce;
namespace {
using Box = Rectangle<float>;
float noise(int x, int y) {
    uint32_t v = uint32_t(x) * 0x27d4eb2du + uint32_t(y) * 0x9e3779b9u;
    v ^= v >> 15;
    v *= 0x85ebca6bu;
    return float(v >> 24) / 255.f - .5f;
}
Path outline(Box b, float cut) {
    Path p;
    const float l = b.getX(), r = b.getRight(), y = b.getY(), d = b.getBottom();
    const float k = std::min({3.f, b.getHeight() * .1f, b.getWidth() * .1f});
    p.startNewSubPath(l + k, y);
    p.lineTo(r - cut, y);
    p.lineTo(r, y + cut);
    p.lineTo(r, d - k);
    p.quadraticTo(r, d, r - k, d);
    p.lineTo(l + cut, d);
    p.lineTo(l, d - cut);
    p.lineTo(l, y + k);
    p.quadraticTo(l, y, l + k, y);
    p.closeSubPath();
    return p;
}
Image mill(int w, int h, float scale, const Palette& p, float finish, int module) {
    const bool deck = module < 0;
    Image map(Image::RGB, w, h, false, SoftwareImageType{});
    Image::BitmapData bitmap(map, Image::BitmapData::writeOnly);
    const auto base = deck ? p.back : p.panel;
    const float height = h / scale;
    for (int j = 0; j < h; ++j) {
        const float y = j / scale, v = float(j) / h;
        const float grainRow = noise(91, j);
        for (int i = 0; i < w; ++i) {
            const float x = i / scale, u = float(i) / w;
            const int a = int(x), b = int(y);
            // Short correlated strokes of different lengths give the stock a directional grain.
            const float brush =
                noise(i / 17, j) * 2.9f + noise(i / 4, j) * 2.5f + grainRow * 1.8f + noise(i, j) * 2.4f;
            float light;
            if (deck) {
                const bool pore = ((a + (b / 4 % 2) * 3) % 7 == 0 && b % 4 == 0);
                light = 2.2f + brush * .64f + (pore ? 6.f : 0.f) + 4.f * (1.f - v) * (1.f - u);
            } else {
                // A short brushed shoulder and a shadow immediately below it give the panel its thickness.
                const float shoulder = height < 133.f ? 23.f : 33.f;
                const float crown = y < shoulder ? 10.f * (1.f - y / shoulder) : 0.f;
                const float sheen = std::max(0.f, 1.f - std::abs(u + .37f * v - .21f) * 2.0f);
                light = 1.5f - 4.f * v + 5.f * sheen + crown + brush;
                if (y >= shoulder - 2.f && y < shoulder - 1.f)
                    light -= 7.f;
                if (y >= shoulder - 1.f && y < shoulder)
                    light += 3.f;
                if (y > height - 3.f)
                    light -= 5.f;
            }
            auto channel = [&](int value, float tint) {
                return uint8(std::clamp(std::lround(value + finish * (light * tint)), 0l, 255l));
            };
            bitmap.setPixelColour(i, j,
                                  Colour(channel(base.getRed(), .78f), channel(base.getGreen(), .93f),
                                         channel(base.getBlue(), 1.10f)));
        }
    }
    return map;
}
} // namespace
void Surface::draw(Graphics& g, Rectangle<int> bounds, const Workspace& ws, const Palette& p, int module) {
    if (bounds.isEmpty())
        return;
    const float scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.f, 2.f);
    const int w = std::max(1, roundToInt(bounds.getWidth() * scale));
    const int h = std::max(1, roundToInt(bounds.getHeight() * scale));
    if (image.getWidth() != w || image.getHeight() != h || oldTheme != ws.theme || oldAccent != ws.accent ||
        oldModule != module || oldFinish != ws.finish || oldScale != scale) {
        oldTheme = ws.theme;
        oldAccent = ws.accent;
        oldModule = module;
        oldFinish = ws.finish;
        oldScale = scale;
        auto stock = mill(w, h, scale, p, ws.finish, module);
        if (module < 0) {
            image = stock;
        } else {
            image = Image(Image::ARGB, w, h, true, SoftwareImageType{});
            Graphics m(image);
            m.addTransform(AffineTransform::scale(scale));
            auto b = bounds.withPosition(0, 0).toFloat().reduced(1.f);
            float cut = std::min({9.f, b.getWidth() * .12f, b.getHeight() * .1f});
            auto body = outline(b, cut);
            m.setFillType(FillType(stock, AffineTransform::scale(1.f / scale)));
            m.fillPath(body);
            auto accent = module == Field || module == Waterfall             ? p.violet
                          : module == Scope || module == Sub || module == VU ? p.ice
                                                                             : p.cyan;
            auto rim = ColourGradient(p.border.interpolatedWith(p.ice, .28f * ws.finish), b.getTopLeft(),
                                      p.back.darker(.55f), b.getBottomRight(), false);
            rim.addColour(.44, p.border.interpolatedWith(p.dim, .12f * ws.finish));
            rim.addColour(.74, p.border.darker(.22f));
            m.setGradientFill(rim);
            m.strokePath(body, PathStrokeType(1.1f));
            // The chamfers expose a narrow polished edge above and a return lip below.
            m.setColour(accent.withAlpha(.46f * ws.finish));
            m.drawLine(b.getRight() - cut - 1, b.getY() + 1, b.getRight() - 1, b.getY() + cut + 1, 1.f);
            m.setColour(p.dim.withAlpha(.34f * ws.finish));
            m.drawLine(b.getX() + 1, b.getBottom() - cut - 1, b.getX() + cut + 1, b.getBottom() - 1, 1.05f);
            const float rail = std::min(43.f, b.getWidth() * .22f);
            m.setGradientFill(ColourGradient(accent.withAlpha(.44f * ws.finish), b.getX() + cut,
                                             b.getBottom() - 2, accent.withAlpha(0.f), b.getX() + cut + rail,
                                             b.getBottom() - 2, false));
            m.fillRect(b.getX() + cut, b.getBottom() - 2, rail, 1.f);
        }
    }
    g.setColour(Colours::white.withAlpha(ws.opacity));
    g.drawImage(image, bounds.toFloat());
}
void Surface::glass(Graphics& g, Box b, const Palette& p, float finish) {
    if (b.isEmpty() || finish <= 0)
        return;
    ColourGradient reflection(p.ice.withAlpha(.086f * finish), b.getX() + b.getWidth() * .27f, b.getY(),
                              p.ice.withAlpha(0.f), b.getRight(), b.getBottom(), true);
    reflection.addColour(.44, p.ice.withAlpha(.023f * finish));
    g.setGradientFill(reflection);
    g.fillRect(b);
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(.39f * finish), b.getX(), b.getY(),
                                     Colours::transparentBlack, b.getX(), b.getY() + 4, false));
    g.fillRect(b.withHeight(std::min(4.f, b.getHeight())));
    g.setColour(p.dim.withAlpha(.23f * finish));
    g.drawHorizontalLine(roundToInt(b.getBottom() - 1), b.getX(), b.getRight());
}
} // namespace spectra
