#include "Surface.h"
#include "Hud.h"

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
// A stable, instrument-specific patch of sky. Clouds are sampled once at
// quarter scale. The small stars and the rim stay sharp at the panel DPI.
Image sky(int w, int h, float scale, const Palette& p, float finish, int id, bool stars) {
    const bool deck = id < 0;
    const auto base = deck ? p.back : p.panel;
    Image result(Image::RGB, w, h, false, SoftwareImageType{});
    Graphics g(result);
    g.fillAll(base);
    if (finish <= 0)
        return result;
    const int cw = std::max(2, (w + 3) / 4), ch = std::max(2, (h + 3) / 4);
    Image clouds(Image::RGB, cw, ch, false, SoftwareImageType{});
    {
        Image::BitmapData map(clouds, Image::BitmapData::writeOnly);
        auto gas = [&](float x, float y) {
            int i = int(std::floor(x)), j = int(std::floor(y));
            float tx = x - i, ty = y - j;
            tx *= tx * (3 - 2 * tx);
            ty *= ty * (3 - 2 * ty);
            i += id * 193;
            return std::lerp(std::lerp(noise(i, j), noise(i + 1, j), tx),
                             std::lerp(noise(i, j + 1), noise(i + 1, j + 1), tx), ty);
        };
        for (int j = 0; j < ch; ++j) {
            auto* row = reinterpret_cast<PixelRGB*>(map.getLinePointer(j));
            const float v = float(j) / ch;
            for (int i = 0; i < cw; ++i) {
                const float u = float(i) / cw;
                const float x = (u - .5f) * cw / ch, y = v - .5f;
                const float s = x * 4.f - y * 3.f, t = y * 7.f + x * 2.5f;
                const float haze = .53f + .55f * gas(s, t) + .30f * gas(s * 2.4f, t * 2.4f) +
                                   .14f * gas(s * 6.f, t * 6.f) + .09f * noise(i, j);
                const float axis = (y + .28f * x + .085f * noise(id, 30) + .085f * gas(s, t)) * 4.7f;
                float amount = finish * haze * (.022f + .085f / (1 + axis * axis));
                auto colour = base.interpolatedWith(
                    p.ice.interpolatedWith(p.violet, std::clamp(u + .22f * y, 0.f, 1.f)), amount);
                row[i].setARGB(255, colour.getRed(), colour.getGreen(), colour.getBlue());
            }
        }
    }
    g.drawImage(clouds, result.getBounds().toFloat());
    g.addTransform(AffineTransform::scale(scale));
    const float width = w / scale, height = h / scale;
    if (stars) {
        const int count = std::min(420, int(width * height / (deck ? 3500.f : 2800.f)));
        Path dots[3];
        for (int k = 0; k < count; ++k) {
            float x = (.5f + noise(k * 7, id + 41)) * width;
            float y = (.5f + noise(k * 11, id + 55)) * height;
            if (!deck && y < 27.f)
                continue;
            int layer = k % 17 == 0 ? 2 : k % 4 == 0 ? 1 : 0;
            float r = .72f + .23f * layer;
            dots[layer].addEllipse(x, y, r, r);
            if (layer == 2)
                dots[0].addEllipse(x - .99f, y - .99f, r + 2.f, r + 2.f);
        }
        for (int i = 0; i < 3; ++i) {
            g.setColour(p.ink.withAlpha((.07f + .085f * i) * finish));
            g.fillPath(dots[i]);
        }
    }
    // Fine architectural edges stay behind the data. Cache them with the
    // material map rather than redrawing particles or ornament every tick.
    if (deck) {
        Path engraving;
        const float inset = std::min(12.f, width * .025f);
        for (float y : {height * .22f, height * .49f, height * .76f}) {
            engraving.startNewSubPath(inset, y);
            engraving.lineTo(inset + 8.f, y + 8.f);
            engraving.lineTo(inset + 15.f, y + 8.f);
            engraving.startNewSubPath(width - inset, y);
            engraving.lineTo(width - inset - 8.f, y + 8.f);
            engraving.lineTo(width - inset - 15.f, y + 8.f);
        }
        g.setColour(p.ice.withAlpha(.17f * finish));
        g.strokePath(engraving, PathStrokeType(.75f));
    }
    float crown = deck ? 49.f : (height < 133.f ? 23.f : 34.f);
    ColourGradient sheen(p.ice.withAlpha(.098f * finish), 0, 0, p.ice.withAlpha(0.f), 0, crown, false);
    g.setGradientFill(sheen);
    g.fillRect(0.f, 0.f, width, crown);
    return result;
}
} // namespace
void Surface::draw(Graphics& g, Rectangle<int> bounds, const Workspace& ws, const Palette& p, int module) {
    if (bounds.isEmpty())
        return;
    const float scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.f, 2.f);
    const int w = std::max(1, roundToInt(bounds.getWidth() * scale));
    const int h = std::max(1, roundToInt(bounds.getHeight() * scale));
    if (image.getWidth() != w || image.getHeight() != h || oldTheme != ws.theme || oldAccent != ws.accent ||
        oldRamp != ws.ring.colour || oldModule != module || oldFinish != ws.finish || oldScale != scale) {
        oldTheme = ws.theme;
        oldAccent = ws.accent;
        oldRamp = ws.ring.colour;
        oldModule = module;
        oldFinish = ws.finish;
        oldScale = scale;
        auto stock = sky(w, h, scale, p, ws.finish, module, ws.theme == 0 || ws.theme == 4);
        if (module < 0) {
            image = stock;
        } else {
            image = Image(Image::ARGB, w, h, true, SoftwareImageType{});
            Graphics m(image);
            m.addTransform(AffineTransform::scale(scale));
            auto b = bounds.withPosition(0, 0).toFloat().reduced(1.f);
            const float bevel = std::min({13.f, b.getWidth() * .15f, b.getHeight() * .17f});
            const auto accent = hudAccent(p, module);
            const auto shell = hudFrame(b, bevel);
            m.setFillType(FillType(stock, AffineTransform::scale(1.f / scale)));
            m.fillPath(shell);
            {
                Graphics::ScopedSaveState clip(m);
                m.reduceClipRegion(shell);
                const float y = b.getY() + (b.getHeight() < 131.f ? 21.f : 30.f);
                // A solid, data-first header visor and a dark plot bed.
                m.setColour(p.back.interpolatedWith(p.panel, .30f).withAlpha(.73f));
                m.fillRect(b.withHeight(y - b.getY()));
                ColourGradient visor(accent.withAlpha(.19f * ws.finish), b.getX(), y,
                                      accent.withAlpha(0.f), b.getRight() * .92f, y, false);
                m.setGradientFill(visor);
                m.fillRect(b.withHeight(y - b.getY()));
                m.setColour(p.border.withAlpha(.79f));
                m.fillRect(b.getX(), y, b.getWidth(), .75f);
                m.setGradientFill(ColourGradient(accent.withAlpha(.89f), b.getX(), y,
                                                 accent.withAlpha(0.f), b.getX() + b.getWidth() * .53f, y, false));
                m.fillRect(b.getX(), y - 1.f, b.getWidth() * .53f, 1.5f);
                // A stamped three-mark detail at the upper chamfer.
                if (b.getWidth() > 115.f && b.getHeight() > 43.f)
                    for (int k = 0; k < 3; ++k) {
                        m.setColour(accent.withAlpha(k == 0 ? .66f : .24f));
                        const float x = b.getRight() - bevel - 4.f - 5.f * k;
                        m.drawLine(x, b.getY() + 2.f, x + 3.f, b.getY() + 5.f, .8f);
                    }
                m.setColour(accent.withAlpha(.13f * ws.finish));
                m.fillRect(b.getX() + 1.5f, y + 9.f, 1.15f,
                           std::min(42.f, std::max(0.f, b.getBottom() - y - 16.f)));
            }
            m.setGradientFill(ColourGradient(p.border.interpolatedWith(accent, .34f), b.getTopLeft(),
                                             p.border.interpolatedWith(p.flare, .12f), b.getBottomRight(), false));
            m.strokePath(shell, PathStrokeType(.9f));
            // Two opposed precision brackets define the frame silhouette.
            Path corners;
            const float arm = std::min(20.f, b.getWidth() * .19f);
            corners.startNewSubPath(b.getX(), b.getY() + arm * .58f);
            corners.lineTo(b.getX(), b.getY());
            corners.lineTo(b.getX() + arm, b.getY());
            corners.startNewSubPath(b.getRight() - arm, b.getBottom());
            corners.lineTo(b.getRight(), b.getBottom());
            corners.lineTo(b.getRight(), b.getBottom() - arm * .58f);
            m.setColour(accent.withAlpha(.84f));
            m.strokePath(corners, PathStrokeType(1.6f, PathStrokeType::mitered, PathStrokeType::butt));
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
