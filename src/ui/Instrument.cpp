#include "Instrument.h"
#include "Hud.h"
#include <iomanip>
#include <sstream>
namespace spectra {
using namespace juce;
static float clamp01(float v) {
    return std::clamp(v, 0.f, 1.f);
}
static void line(Graphics& g, float x, float y, float xx, float yy, Colour c, float stroke = 1) {
    g.setColour(c);
    g.drawLine(x, y, xx, yy, stroke);
}
void textLine(Graphics& g, String s, Box b, float size, Colour c, bool bold, int align, bool mono) {
    if (b.getWidth() <= 2 || b.getHeight() <= 2)
        return;
    g.setFont(hudFont(size, bold, mono));
    g.setColour(c);
    g.drawFittedText(s, b.toNearestInt(), align, 1, .88f);
}
void caption(Graphics& g, String s, Box b, Colour c, float size) {
    g.setFont(hudFont(size, true).withExtraKerningFactor(.075f));
    g.setColour(c);
    g.drawFittedText(s.toUpperCase(), b.toNearestInt(), Justification::centredLeft, 1, .83f);
}
String dbText(float v, int places) {
    return v <= -115 ? String::fromUTF8("\xe2\x80\x94")
                     : (places ? String(v, places) : String(int(std::lround(v))));
}
static String pitchLabel(double hz, bool cents) {
    const auto pitch = pitchFor(hz);
    if (!pitch)
        return {};
    const char* notes[]{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    auto label = String(notes[(pitch->midi % 12 + 12) % 12]) + String(int(std::floor(pitch->midi / 12.)) - 1);
    if (cents)
        label += (pitch->cents >= 0 ? " +" : " ") + String(pitch->cents) + " ct";
    return label;
}
static Colour rainbow(const Palette& p, float t) {
    t = clamp01(t);
    if (t < .34f)
        return p.cyan.interpolatedWith(p.ice, t / .34f);
    if (t < .68f)
        return p.ice.interpolatedWith(p.violet, (t - .34f) / .34f);
    return p.violet.interpolatedWith(p.flare, (t - .68f) / .32f);
}
static Colour heat(float v, float freq, const Palette& p) {
    // Pitch selects a hue, intensity sets lightness. Leave a dark floor so
    // low-level harmonics read separately from the strongest partials.
    v = clamp01(v);
    auto hue = rainbow(p, 1 - freq);
    if (v < .12f)
        return p.back.interpolatedWith(p.panel, v / .12f);
    if (v < .72f) {
        float k = (v - .12f) / .60f;
        return p.panel.interpolatedWith(hue, k * (.42f + .58f * k));
    }
    return hue.interpolatedWith(p.ink, (v - .72f) * 3.3f);
}
void VisualHistory::clear() {
    head = count = 0;
    position = 0;
    waterfall = Image();
    colourTheme = -1;
}
std::string VisualHistory::csv(double rate) const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "sample,time_s,momentary_LUFS,short_term_LUFS,integrated_LUFS,true_peak_dBTP,rms_L_dBFS,rms_R_dBFS,"
           "correlation,onset,sustain,low_fast,low_slow\r\n";
    out << std::fixed << std::setprecision(6);
    for (int i = count - 1; i >= 0; --i) {
        const auto& r = ago(i);
        if (!r.position)
            continue;
        out << r.position << ',' << r.position / rate << ',' << r.momentary << ',' << r.shortTerm << ','
            << r.integrated << ',' << r.truePeak << ',' << r.rmsL << ',' << r.rmsR << ',' << r.correlation
            << ',' << r.onset << ',' << r.sustain << ',' << r.kick << ',' << r.bass << "\r\n";
    }
    return out.str();
}
void VisualHistory::update(const std::vector<HistoryLine>& rows, const Workspace& w, const Palette& p,
                           double rate, bool render) {
    const auto hop = std::max(1., std::round(rate / 60));
    int changed = 0;
    auto append = [&](const HistoryLine& row) {
        lines[head] = row;
        head = (head + 1) % length;
        count = std::min(length, count + 1);
        ++changed;
    };
    // Walk backwards to find the visible suffix. A batch of widely spaced
    // positions should write at most one ring of rows, including blank gaps.
    size_t start = rows.size();
    int remaining = length;
    while (start && remaining > 0) {
        --start;
        --remaining;
        const auto previous = start ? rows[start - 1].position : position;
        if (previous && rows[start].position > previous + hop * 1.6)
            remaining -= int(std::min(double(length), std::round((rows[start].position - previous) / hop) - 1));
    }
    if (start)
        position = rows[start - 1].position;
    for (size_t index = start; index < rows.size(); ++index) {
        const auto& row = rows[index];
        if (position && row.position > position + hop * 1.6) {
            const int gap = int(std::min(double(length), std::round((row.position - position) / hop) - 1));
            HistoryLine blank;
            blank.db.fill(floorDb);
            for (int i = index == start ? std::max(0, -remaining) : 0; i < gap; ++i)
                append(blank);
        }
        append(row);
        position = row.position;
    }
    // Keep sample history for all views. Only build the heatmap while it is on screen.
    if (!render) {
        dirty |= changed > 0;
        return;
    }
    if (needsColour(w)) {
        colourTheme = w.theme;
        colourAccent = w.accent;
        colourRamp = w.ring.colour;
        levels = w.waterBins;
        floor = w.waterFloor;
        waterfall = Image(Image::RGB, length, levels, true);
        waterfall.clear(waterfall.getBounds(), p.back);
        changed = count;
        dirty = false;
    }
    if (!changed)
        return;
    // One bitmap acquisition per batch, including large seeks and palette changes.
    Image::BitmapData pix(waterfall, Image::BitmapData::readWrite);
    const int columns = std::min(count, changed);
    for (int y = 0; y < levels; ++y) {
        const float norm = 1 - float(y) / (levels - 1);
        const int k = bin(y, levels);
        for (int i = 0; i < columns; ++i) {
            const int x = (head + length - 1 - i) % length;
            pix.setPixelColour(x, y, heat((lines[x].db[k] - floor) / (-floor), norm, p));
        }
    }
}
Instrument::Instrument(int i, const Workspace& w, const Frame& fr, const VisualHistory& h)
    : id(i), ws(w), f(fr), hist(h) {
    setName(moduleNames[id]);
    setTitle(getName());
}
void Instrument::mouseDown(const MouseEvent& e) {
    if (e.mods.isPopupMenu()) {
        if (options)
            options(id);
        return;
    }
    if (drag)
        drag(id, e, 0);
}
void Instrument::mouseDrag(const MouseEvent& e) {
    if (drag && !e.mods.isPopupMenu())
        drag(id, e, 1);
}
void Instrument::mouseUp(const MouseEvent& e) {
    if (drag && !e.mods.isPopupMenu())
        drag(id, e, 2);
}
void Instrument::mouseDoubleClick(const MouseEvent& e) {
    if (zoom && !e.mods.isPopupMenu() && (!recording || stage))
        zoom(id);
}
void Instrument::mouseExit(const MouseEvent&) {
    if (pointer.x >= 0) {
        pointer = {-1, -1};
        repaint();
    }
}
void Instrument::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& d) {
    if (recording || !scaleStep || (id != Field && id != Scope))
        return;
    wheel += d.deltaY;
    if (std::abs(wheel) >= .09f) {
        scaleStep(id, wheel > 0 ? 1 : -1);
        wheel = 0;
    }
}
void Instrument::mouseMove(const MouseEvent& e) {
    if (!recording && (id == SpectrumView || id == Waterfall)) {
        pointer = e.position;
        repaint();
    }
    if (stage) {
        setMouseCursor(MouseCursor::NormalCursor);
        return;
    }
    const bool grip = ws.layout == 2 ? e.y >= getHeight() - 7 : e.x >= getWidth() - 7;
    setMouseCursor(grip
                       ? (ws.layout == 2 ? MouseCursor::UpDownResizeCursor : MouseCursor::LeftRightResizeCursor)
                   : e.y < 34                                              ? MouseCursor::DraggingHandCursor
                   : !recording && (id == SpectrumView || id == Waterfall) ? MouseCursor::CrosshairCursor
                                                                           : MouseCursor::NormalCursor);
}
static void grid(Graphics& g, Box b, const Palette& p, int nx = 5, int ny = 4) {
    for (int i = 0; i <= ny; ++i) {
        float y = b.getY() + b.getHeight() * i / ny;
        line(g, b.getX(), y, b.getRight(), y, p.grid.withAlpha(.7f), .65f);
    }
    for (int i = 0; i <= nx; ++i) {
        float x = b.getX() + b.getWidth() * i / nx;
        line(g, x, b.getY(), x, b.getBottom(), p.grid.withAlpha(.52f), .65f);
    }
}
static void stroke(Graphics& g, const Path& path, Colour c, float width, float glow) {
    if (glow > .04f) {
        g.setColour(c.withAlpha(.10f * glow));
        g.strokePath(path, PathStrokeType(width + 5));
        g.setColour(c.withAlpha(.20f * glow));
        g.strokePath(path, PathStrokeType(width + 2.5f));
    }
    g.setColour(c);
    g.strokePath(path, PathStrokeType(width, PathStrokeType::curved, PathStrokeType::rounded));
}
static void note(Graphics& g, Box b, String l, String r, const Palette& p) {
    textLine(g, l, b.withWidth(b.getWidth() * .56f), 10.5f, p.dim, false, Justification::centredLeft, true);
    textLine(g, r, b.withTrimmedLeft(b.getWidth() * .42f), 10.5f, p.dim, false, Justification::centredRight,
             true);
}
// The same glyphs are used at every size, independent of the audio data.
static void glyph(Graphics& g, int id, Box header, const Palette& p) {
    const float x = header.getX(), y = header.getCentreY();
    Path symbol;
    switch (id) {
    case SpectrumView:
        for (int i = 0; i < 5; ++i) {
            constexpr float h[]{3, 7, 10, 5, 2};
            symbol.startNewSubPath(i * 2.8f, 5);
            symbol.lineTo(i * 2.8f, 5 - h[i]);
        }
        break;
    case Scope:
        symbol.startNewSubPath(0, 0);
        symbol.cubicTo(2, -12, 4, 12, 6, 0);
        symbol.cubicTo(8, -12, 10, 12, 12, 0);
        break;
    case Field:
        symbol.addEllipse(1, -5, 10, 10);
        symbol.addEllipse(-1, -2, 14, 4);
        symbol.applyTransform(AffineTransform::rotation(-.54f, 6, 0));
        break;
    case Loudness:
        for (int i = 0; i < 3; ++i) {
            symbol.startNewSubPath(0, i * 4.f - 4);
            symbol.lineTo(i == 1 ? 12.f : 8.f - i * 1.5f, i * 4.f - 4);
        }
        break;
    case Waterfall:
        for (int i = 0; i < 5; ++i) {
            symbol.startNewSubPath(0, i * 2.5f - 5);
            symbol.lineTo(i % 2 == 0 ? 12.f : 7.f, i * 2.5f - 5);
        }
        break;
    case VU:
        symbol.startNewSubPath(0, 2);
        symbol.cubicTo(0, -6, 12, -6, 12, 2);
        symbol.startNewSubPath(6, 3);
        symbol.lineTo(9, -1);
        break;
    case Sub:
        for (float sign : {-1.f, 1.f}) {
            symbol.startNewSubPath(0, sign * 4.f);
            symbol.quadraticTo(6, sign * -1.f, 12, sign * 4.f);
        }
        break;
    case Transient:
        symbol.startNewSubPath(0, 0);
        symbol.lineTo(3, 0);
        symbol.lineTo(5, -5);
        symbol.lineTo(7, 5);
        symbol.lineTo(9, 0);
        symbol.lineTo(12, 0);
    }
    auto fill = ColourGradient(p.cyan, x, y, p.flare, x + 13, y, false);
    fill.addColour(.56, p.violet);
    g.setGradientFill(fill);
    g.strokePath(symbol, PathStrokeType(1.38f, PathStrokeType::curved, PathStrokeType::rounded),
                 AffineTransform::translation(x, y));
}
void Instrument::paint(Graphics& g) {
    auto p = activePalette(ws);
    if (id == Field && stage) {
        if (!orbitScene)
            orbitScene = std::make_unique<orbit::Renderer>();
        orbitScene->draw(g, *this, getLocalBounds().toFloat(), f, ws.ring, ws.glow, coarse, true, ws.opacity);
        return;
    }
    auto card = getLocalBounds().toFloat().reduced(.8f);
    plate.draw(g, getLocalBounds(), ws, p, id);
    const bool tiny = getHeight() < 133;
    float pad = getWidth() < 125 ? 7.f : 12.f;
    auto b = card.reduced(pad, tiny ? 4.f : 8.f);
    Box header = b.removeFromTop(tiny ? 19.f : 25.f);
    const auto accent = hudAccent(p, id);
    const bool orbiting = id == Field && ws.orbitView;
    const bool compact = getWidth() < 134;
    // Reserve the live readout independently of the title: names and values
    // never fight for the same pixels at compact widths.
    float reserved = 6.f;
    if (orbiting && header.getWidth() > 144)
        reserved = 73.f;
    else if ((id == Scope || id == Field) && header.getWidth() > 187)
        reserved = 77.f;
    else if (id == SpectrumView && reference.matches(f) && header.getWidth() > 160 && !recording)
        reserved = 42.f;
    else if (id == Loudness && (f.maxTruePeak >= 0 || f.clips) && header.getWidth() > 155)
        reserved = 78.f;
    auto title = header.withTrimmedRight(reserved);
    if (!compact) {
        auto icon = header.withWidth(18.f).withSizeKeepingCentre(18.f, 16.f);
        auto surround = hudFrame(icon, 4.f);
        g.setColour(accent.withAlpha(.16f));
        g.fillPath(surround);
        g.setColour(accent.withAlpha(.45f));
        g.strokePath(surround, PathStrokeType(.65f));
        glyph(g, id, header.withTrimmedLeft(2.f), p);
        title.removeFromLeft(23.f);
    }
    if (header.getWidth() > 320.f && reserved == 6.f) {
        auto index = title.removeFromRight(33.f);
        textLine(g, "M/" + String(id + 1).paddedLeft('0', 2), index, 9.f, accent.withAlpha(.75f),
                 false, Justification::centredRight, true);
    }
    caption(g, orbiting ? "Orbit" : moduleNames[id], title, p.ink, compact ? 10.f : 12.5f);
    if (orbiting && header.getWidth() > 144) {
        const String value = ws.ring.sensitivity == 0 ? "RING"
                                                      : (ws.ring.sensitivity > 0 ? "+" : "") +
                                                            String(ws.ring.sensitivity, 0) + " dB";
        textLine(g, value, header.withTrimmedRight(13).withTrimmedLeft(65), 10,
                 p.violet.interpolatedWith(p.ink, .32f), false, Justification::centredRight, true);
    }
    if (id == Scope || (id == Field && !orbiting)) {
        const bool field = id == Field;
        const bool automatic = field ? ws.autoField : ws.autoScope;
        if (field)
            trajectory.prepare(f, ws);
        if (automatic)
            drawGain = field ? range.update(f, true, trajectory.peak, ws.fieldMs * 4 + ws.curve, ws.spread)
                             : range.update(f, false, trace::scopePeak(f, ws.scopeView), ws.scopeView);
        else {
            range.reset();
            drawGain = field ? ws.fieldGain : ws.gain;
        }
        if (header.getWidth() > 187) {
            const String reading = (automatic ? "AUTO " : "") + String(drawGain, drawGain < 1 ? 2 : 1) + "x";
            textLine(g, reading, header.withTrimmedRight(13).withTrimmedLeft(114), 10,
                     automatic ? accent.interpolatedWith(p.ink, .38f) : p.dim, false,
                     Justification::centredRight, true);
        }
    }
    if (id == SpectrumView && reference.matches(f) && header.getWidth() > 160 && !recording)
        textLine(g, "REF", header.withTrimmedRight(13), 10, p.amber, true, Justification::centredRight, true);
    if (id == Loudness && (f.maxTruePeak >= 0 || f.clips) && header.getWidth() > 155) {
        auto badge = header.withTrimmedLeft(header.getWidth() - 78).withTrimmedRight(16);
        caption(g, f.clips ? "CLIP" : "TP OVER", badge, p.amber, 9);
    }
    if (header.getWidth() > 130 && isMouseOver() && !recording)
        for (int i = 0; i < 3; ++i) {
            g.setColour(accent.withAlpha(.7f));
            g.fillEllipse(header.getRight() - 5.f, header.getCentreY() + i * 4.f - 5.f, 2, 2);
        }
    if (b.getHeight() < 24 || b.getWidth() < 25)
        return;
    Graphics::ScopedSaveState save(g);
    g.reduceClipRegion(b.toNearestInt());
    switch (id) {
    case SpectrumView:
        spectrum(g, b, p);
        break;
    case Scope:
        scope(g, b, p);
        break;
    case Field:
        field(g, b, p);
        break;
    case Loudness:
        loudnessView(g, b, p);
        break;
    case Waterfall:
        water(g, b, p);
        break;
    case VU:
        vu(g, b, p);
        break;
    case Sub:
        bass(g, b, p);
        break;
    case Transient:
        transients(g, b, p);
        break;
    }
}
void Instrument::spectrum(Graphics& g, Box b, const Palette& p) {
    auto foot = b.removeFromBottom(16);
    b.removeFromTop(5);
    const bool scale = ws.labels && b.getWidth() > 170;
    if (scale)
        b.removeFromLeft(22);
    const double upper = std::clamp(f.rate / 2, 21., 20000.);
    const bool aurora = ws.auroraSpectrum;
    const bool showcase = aurora && !coarse && b.getWidth() >= 145 && b.getHeight() >= 64;
    auto fx = [&](double hz) {
        return b.getX() + float(std::log(hz / 20) / std::log(upper / 20)) * b.getWidth();
    };
    auto yy = [&](float db) { return b.getBottom() - clamp01((db + 84) / 84) * b.getHeight(); };
    if (aurora) {
        Surface::glass(g, b, p, ws.finish * ws.opacity * .62f);
        const auto tint = p.panel.interpolatedWith(p.violet, .22f);
        ColourGradient well(p.back.withAlpha(.48f), b.getCentreX(), b.getBottom(), tint.withAlpha(.22f),
                            b.getCentreX(), b.getY(), false);
        g.setGradientFill(well);
        g.fillRect(b);
    }
    for (int level : {0, -24, -48, -72}) {
        float y = yy(float(level));
        line(g, b.getX(), y, b.getRight(), y, p.grid, .7f);
        if (scale)
            textLine(g, String(level), {b.getX() - 24, y - 5, 19, 10}, 9, p.dim, false,
                     Justification::centredRight, true);
    }
    for (double hz : {20., 50., 100., 200., 500., 1000., 2000., 5000., 10000., 20000.})
        if (hz <= upper) {
            float x = fx(hz);
            line(g, x, b.getY(), x, b.getBottom(), p.grid.withAlpha(.7f), .65f);
        }
    Path curve, hold;
    const float span = b.getWidth(), floorY = b.getBottom();
    const int maxBand =
        int(std::distance(f.spectrum.begin(), std::max_element(f.spectrum.begin(), f.spectrum.end())));
    const float maxDb = f.spectrum[maxBand];
    const bool liveTrace = maxDb > -83.f;
    const auto tintAt = [&](float t) { return rainbow(p, t); };
    auto colorize = [&](float opacity, float white = 0.f) {
        auto ink = [&](float t) { return tintAt(t).interpolatedWith(p.ink, white).withAlpha(opacity); };
        ColourGradient gradient(ink(0), b.getX(), 0, ink(1), b.getRight(), 0, false);
        gradient.addColour(.34, ink(.34f));
        gradient.addColour(.68, ink(.68f));
        return gradient;
    };
    for (int i = 0; i < bands; ++i) {
        float x = b.getX() + i * b.getWidth() / (bands - 1);
        if (!i) {
            curve.startNewSubPath(x, yy(f.spectrum[i]));
            hold.startNewSubPath(x, yy(f.spectrumHold[i]));
        } else {
            curve.lineTo(x, yy(f.spectrum[i]));
            hold.lineTo(x, yy(f.spectrumHold[i]));
        }
    }
    Path fill = curve;
    fill.lineTo(b.getRight(), b.getBottom());
    fill.lineTo(b.getX(), b.getBottom());
    fill.closeSubPath();
    if (aurora && liveTrace) {
        // Layered curtains stay below the measured edge. A narrow rim at
        // the crest gives depth without changing the graph's height or shape.
        g.setGradientFill(colorize(.082f + .10f * ws.bassLight * f.bassShare));
        g.fillPath(fill);
        auto ribbon = [&](float fraction, float opacity) {
            Path rim = curve;
            for (int i = bands - 1; i >= 0; --i) {
                const float x = b.getX() + i * span / (bands - 1);
                const float y = yy(f.spectrum[i]);
                rim.lineTo(x, y + fraction * (floorY - y));
            }
            rim.closeSubPath();
            g.setGradientFill(colorize(opacity));
            g.fillPath(rim);
        };
        ribbon(.68f, .088f);
        if (!showcase && span >= 145)
            ribbon(.18f, .22f);
        if (showcase) {
            ribbon(.38f, .14f);
            ribbon(.16f, .19f);
            ribbon(.055f, .29f);
            // One ray per display column group; its length is purely a
            // fraction of the plotted level, never an invented frequency.
            const int rays = std::clamp(int(span / 5), 24, 114);
            const float detail = ws.detail * clamp01(f.hf * 30.f);
            for (int j = 1; j < rays; ++j) {
                const float t = float(j) / rays;
                const float at = t * (bands - 1);
                const int i = int(at);
                const float y = std::lerp(yy(f.spectrum[i]), yy(f.spectrum[i + 1]), at - i);
                const float reach = floorY - y;
                if (reach < 3)
                    continue;
                const float ripple = clamp01((f.rawSpectrum[i] + 84.f) / 71.f);
                const float x = b.getX() + t * span;
                line(g, x, y + 1, x, y + reach * (.44f + ripple * .41f),
                     tintAt(t).withAlpha(.11f + .26f * ripple + detail * .18f), .78f);
            }
        }
    } else if (!aurora) {
        ColourGradient area(p.cyan.withAlpha(.28f + ws.bassLight * .16f * f.bassShare), b.getX(), b.getY(),
                            p.violet.withAlpha(.025f), b.getRight(), b.getBottom(), false);
        g.setGradientFill(area);
        g.fillPath(fill);
    }
    if (ws.peakHold) {
        g.setColour(p.ice.withAlpha(.39f));
        float dash[] = {2.f, 3.f};
        Path dotted;
        PathStrokeType(.8f).createDashedStroke(dotted, hold, dash, 2);
        g.fillPath(dotted);
    }
    const bool compare = reference.matches(f) && !recording;
    if (compare) {
        Path ref;
        for (int i = 0; i < bands; ++i) {
            const float x = b.getX() + span * i / (bands - 1), y = yy(reference.db[i]);
            if (i)
                ref.lineTo(x, y);
            else
                ref.startNewSubPath(x, y);
        }
        stroke(g, ref, p.amber.withAlpha(.9f), 1.2f, 0);
    }
    const bool probe = !recording && b.contains(pointer) && span >= 145;
    if (aurora && liveTrace) {
        if (showcase && ws.glow > .01f) {
            g.setGradientFill(colorize(ws.glow * .24f));
            g.strokePath(curve, PathStrokeType(8.5f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setGradientFill(colorize(ws.glow * .55f));
            g.strokePath(curve, PathStrokeType(4.4f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setGradientFill(colorize(.96f, showcase ? .44f : .21f));
        g.strokePath(curve,
                     PathStrokeType(showcase ? 1.6f : 1.15f, PathStrokeType::curved, PathStrokeType::rounded));
        if (ws.labels && !probe && span > 235.f && b.getHeight() > 70) {
            const float t = float(maxBand) / (bands - 1);
            const float x = b.getX() + t * span, y = yy(maxDb);
            const auto dot = tintAt(t);
            const double hz = 20. * std::pow(upper / 20., t);
            const auto band = hz < 1000 ? String(int(std::lround(hz))) + " Hz" : String(hz / 1000, 2) + " kHz";
            const Box badge(b.getRight() - 124.f, b.getY() + 4.f, 120.f, 15.f);
            // Flip the label to the opposite side on loud upper-right peaks
            // instead of covering the curve it describes.
            const auto tag = (x > b.getCentreX() && y < b.getY() + 26.f) ? badge.withX(b.getX() + 4.f) : badge;
            g.setColour(p.back.withAlpha(.91f));
            g.fillRoundedRectangle(tag, 3.f);
            g.setColour(p.border.withAlpha(.85f));
            g.drawRoundedRectangle(tag, 3.f, .65f);
            textLine(g, band + "  /  " + dbText(maxDb, 0) + " dB", tag.reduced(4.f, 0.f), 9.5f,
                     dot.interpolatedWith(p.ink, .45f), true, Justification::centred, true);
            g.setColour(dot.withAlpha(.82f));
            g.drawEllipse(x - 3.4f, y - 3.4f, 6.8f, 6.8f, .85f);
            g.setColour(p.ink);
            g.fillEllipse(x - 1.15f, y - 1.15f, 2.3f, 2.3f);
        }
    } else if (!aurora) {
        if (!coarse && ws.glow > 0) {
            g.setColour(p.cyan.withAlpha(ws.glow * .2f));
            g.strokePath(curve, PathStrokeType(4));
        }
        ColourGradient spectral(p.cyan, b.getX(), 0, p.violet, b.getRight(), 0, false);
        spectral.addColour(.43, p.ice);
        g.setGradientFill(spectral);
        g.strokePath(curve, PathStrokeType(ws.theme == 3 ? 1 : 1.7f));
    }
    if (!aurora && !coarse && ws.detail > 0 && f.hf > .00001f) {
        g.setColour(p.ice.withAlpha(std::min(.8f, ws.detail * std::sqrt(f.hf) * 2.5f)));
        for (int i = 2 * bands / 3; i < bands - 1; ++i)
            if (f.rawSpectrum[i] > -64 && f.rawSpectrum[i] > f.rawSpectrum[i - 1] &&
                f.rawSpectrum[i] >= f.rawSpectrum[i + 1]) {
                float x = b.getX() + i * b.getWidth() / (bands - 1);
                g.fillEllipse(x - .8f, yy(f.rawSpectrum[i]) - .8f, 1.6f, 1.6f);
            }
    }
    if (probe) {
        const int i = std::clamp(roundToInt((pointer.x - b.getX()) * (bands - 1) / span), 0, bands - 1);
        const float x = b.getX() + span * i / (bands - 1), y = yy(f.spectrum[i]);
        const double hz = bandFrequency(i, f.rate);
        line(g, x, b.getY(), x, b.getBottom(), p.ice.withAlpha(.64f), .8f);
        line(g, b.getX(), y, b.getRight(), y, p.ice.withAlpha(.3f), .65f);
        g.setColour(p.ink);
        g.fillEllipse(x - 2.4f, y - 2.4f, 4.8f, 4.8f);
        const float width = std::min(176.f, span - 4.f);
        const float left =
            std::clamp(x > b.getCentreX() ? x - width - 7 : x + 7, b.getX(), b.getRight() - width);
        const bool delta = compare && f.spectrum[i] > -115 && reference.db[i] > -115;
        Box box(left, b.getY() + 3, width, delta ? 45.f : 30.f);
        if (b.getHeight() > box.getHeight() + 2) {
            g.setColour(p.back.withAlpha(.96f));
            g.fillRoundedRectangle(box, 3);
            g.setColour(p.border);
            g.drawRoundedRectangle(box, 3, .85f);
            box.reduce(6, 0);
            textLine(g, (hz < 1000 ? String(hz, 1) : String(roundToInt(hz))) + " Hz   " + pitchLabel(hz, false),
                     box.removeFromTop(15), 11.5f, p.ink, true, Justification::centredLeft, true);
            textLine(g, "BAND  " + dbText(f.spectrum[i]) + " dB", box.removeFromTop(14), 10.5f, p.cyan, false,
                     Justification::centredLeft, true);
            if (delta) {
                const float diff = f.spectrum[i] - reference.db[i];
                textLine(g, "vs REF   " + String(diff >= 0 ? "+" : "") + String(diff, 1) + " dB", box, 10.5f,
                         p.amber, false, Justification::centredLeft, true);
            }
        } else {
            textLine(g, String(roundToInt(hz)) + " Hz  " + dbText(f.spectrum[i]) + " dB", foot, 10.5f, p.ink);
            return;
        }
    }
    if (ws.labels) {
        for (auto hz : {20, 100, 1000, 10000})
            if (hz <= upper) {
                float x = fx(hz);
                String s = hz < 1000 ? String(hz) : String(hz / 1000) + "k";
                textLine(g, s, {x - 1, foot.getY(), 30, foot.getHeight()}, 9.5f, p.dim, false,
                         Justification::centredLeft, true);
            }
    } else
        note(g, foot, String(f.fft) + " FFT", "Hz", p);
}
void Instrument::scope(Graphics& g, Box b, const Palette& p) {
    auto foot = b.removeFromBottom(15);
    b.reduce(0, 2);
    g.setColour(p.back.withAlpha(ws.opacity * .22f));
    g.fillRect(b);
    Surface::glass(g, b, p, ws.finish * ws.opacity);
    grid(g, b, p, 6, 4);
    const bool split = ws.scopeView == trace::Split;
    const bool overlay = ws.scopeView == trace::Overlay;
    if (split) {
        for (float ratio : {.25f, .75f}) {
            const float y = b.getY() + b.getHeight() * ratio;
            line(g, b.getX(), y, b.getRight(), y, p.dim.withAlpha(.42f), .72f);
        }
    }
    const float centre = b.getCentreY();
    for (int i = 0; i <= 30; ++i) {
        float x = b.getX() + i * b.getWidth() / 30;
        float tick = i % 5 == 0 ? 3.2f : 1.4f;
        line(g, x, centre - tick, x, centre + tick, p.dim.withAlpha(.42f), .7f);
    }
    auto draw = [&](const Trace& t, int channel, Colour ink) {
        const auto path = trace::scopePath(t, b, drawGain, split, channel);
        float peak = 0;
        for (float v : t)
            peak = std::max(peak, std::abs(v));
        const float signal = clamp01((amplitudeDb(peak) + 78.f) / 42.f);
        trace::draw(g, path, b, ink, p, ws, signal, ws.theme == 3 ? .85f : 1.22f, false, coarse);
    };
    const bool mono = overlay && f.waveL == f.waveR;
    if (ws.scopeView == trace::MidOnly) {
        Trace mid;
        for (int i = 0; i < traceSize; ++i)
            mid[i] = .5f * (f.waveL[i] + f.waveR[i]);
        draw(mid, 0, p.ice.interpolatedWith(p.ink, .32f));
    } else {
        if ((overlay && !mono) || split || ws.scopeView == trace::RightOnly)
            draw(f.waveR, 1, p.violet);
        if (overlay || split || ws.scopeView == trace::LeftOnly)
            draw(f.waveL, 0, p.cyan);
    }
    if (b.getWidth() > 220 && b.getHeight() > 80 && (split || (overlay && !mono))) {
        const float y = b.getY() + 8;
        for (int i = 0; i < 2; ++i) {
            float x = b.getX() + 8 + i * 30.f;
            line(g, x, y, x + 9, y, i ? p.violet : p.cyan, 1.8f);
            textLine(g, i ? "R" : "L", {x + 12, y - 6, 12, 12}, 9, p.dim, true);
        }
    }
    constexpr const char* labels[]{"L + R", "L / R SPLIT", "LEFT", "RIGHT", "MID"};
    note(g, foot, mono ? "L = R" : labels[ws.scopeView], String(f.scopeMs, 1) + " ms", p);
}
void Instrument::field(Graphics& g, Box b, const Palette& p) {
    auto foot = b.removeFromBottom(17);
    const float r = std::min(b.getWidth(), b.getHeight()) * trace::fieldRadius;
    if (r < 2)
        return;
    const float x = b.getCentreX(), y = b.getCentreY();
    if (ws.orbitView) {
        if (!orbitScene)
            orbitScene = std::make_unique<orbit::Renderer>();
        orbitScene->draw(g, *this, b, f, ws.ring, ws.glow, coarse, false, ws.opacity);
    } else {
        g.setColour(p.back.withAlpha(ws.opacity * .22f));
        g.fillRect(b);
        Surface::glass(g, b, p, ws.finish * ws.opacity);
        g.setColour(p.grid.withAlpha(.85f));
        for (float k : {.25f, .5f, .75f, 1.f})
            g.drawEllipse(x - r * k, y - r * k, 2 * r * k, 2 * r * k, k == 1 ? .85f : .55f);
        const float axisX = ws.spread / std::hypot(ws.spread, 1.f);
        const float axisY = 1.f / std::hypot(ws.spread, 1.f);
        line(g, x - r, y, x + r, y, p.grid, .65f);
        line(g, x, y - r, x, y + r, p.grid, .65f);
        for (float sign : {-1.f, 1.f})
            line(g, x - sign * r * axisX, y - r * axisY, x + sign * r * axisX, y + r * axisY, p.grid, .65f);
        if (r > 32)
            for (int i = 0; i < 48; ++i) {
                float a = float(i * pi / 24), dx = std::cos(a), dy = std::sin(a),
                      inner = r - (i % 6 == 0 ? 4.5f : 1.8f);
                line(g, x + dx * inner, y + dy * inner, x + dx * r, y + dy * r,
                     p.dim.withAlpha(i % 6 == 0 ? .68f : .34f), .75f);
            }
        const bool ringVisible = ws.directionRing && r > 31;
        DirectionEnergy ring;
        float energy = 0;
        for (int i = trajectory.first; i < traceSize; ++i) {
            const float l = f.fieldL[i], right = f.fieldR[i];
            if (ringVisible)
                ring.add((l - right) * .5f, (l + right) * .5f, ws.spread);
            energy += l * l + right * right;
        }
        if (ringVisible && energy > (traceSize - trajectory.first) * 2.e-7f) {
            const float peak = *std::max_element(ring.energy.begin(), ring.energy.end());
            for (int i = 0; i < DirectionEnergy::sectors; ++i) {
                const float value = ring.relative(i, peak);
                if (value < .025f)
                    continue;
                const float angle = float(2 * pi * i / DirectionEnergy::sectors);
                const float dx = std::cos(angle), dy = std::sin(angle);
                const auto colour = p.violet.interpolatedWith(p.cyan, dy * dy);
                const float inner = r - .7f - std::min(16.f, .14f * r) * value;
                const float thickness = std::clamp(.024f * r, 1.1f, 3.f);
                line(g, x + dx * inner, y + dy * inner, x + dx * r, y + dy * r,
                     colour.withAlpha(.22f + .70f * value), thickness);
            }
        }
        if (trajectory.peak > 1.e-6f) {
            const auto path = trajectory.path({x, y}, r, drawGain);
            const float width = ws.theme == 3 ? .85f : 1.12f + .12f * ws.spatial * (1.f - f.correlation);
            const float signal = clamp01((amplitudeDb(trajectory.peak) + 78.f) / 42.f);
            trace::draw(g, path, Box(x - r, y - r, 2 * r, 2 * r), p.violet, p, ws, signal, width, true, coarse);
        }
        if (b.getWidth() > 140 && b.getHeight() > 54) {
            const String scale = "X " + String(ws.spread, 1) + "x";
            textLine(g, scale, {b.getRight() - 47, b.getY() + 1, 46, 12}, 9.5f, p.dim, false,
                     Justification::centredRight, true);
            if (b.getWidth() > 190)
                textLine(g, String(ws.fieldMs) + " ms", {b.getRight() - 47, b.getBottom() - 13, 46, 12}, 9.5f,
                         p.dim, false, Justification::centredRight, true);
        }
        if (b.getWidth() > 150) {
            textLine(g, "M", Box(x + 4, y - r + 2, 13, 12), 9, p.dim);
            textLine(g, "S", Box(x + r - 11, y + 2, 11, 12), 9, p.dim);
            if (r > 52 && (b.getWidth() > 2 * r + 70 || r > 92)) {
                textLine(g, "R", Box(x - r * axisX - 5, y - r * axisY - 15, 10, 12), 9, p.dim);
                textLine(g, "L", Box(x + r * axisX - 5, y - r * axisY - 15, 10, 12), 9, p.dim);
            }
        }
    }
    if (b.getWidth() > 136 && b.getHeight() > 54) {
        auto rail = Box(b.getX() + std::min(74.f, b.getWidth() * .35f), foot.getCentreY() - 1,
                        b.getWidth() - std::min(74.f, b.getWidth() * .35f) - 48, 2);
        if (rail.getWidth() > 24) {
            ColourGradient colour(p.amber, rail.getTopLeft(), p.cyan, rail.getTopRight(), false);
            colour.addColour(.5, p.dim.withAlpha(.55f));
            g.setGradientFill(colour);
            g.fillRect(rail);
            line(g, rail.getCentreX(), rail.getY() - 2, rail.getCentreX(), rail.getBottom() + 2, p.dim, .8f);
            if (std::max(f.rms[0], f.rms[1]) > -90) {
                const float cx = rail.getX() + clamp01((1 + f.correlation) * .5f) * rail.getWidth();
                g.setColour(p.back);
                g.fillEllipse(cx - 4, rail.getCentreY() - 4, 8, 8);
                g.setColour(f.correlation < -.25f ? p.amber : p.ink);
                g.fillEllipse(cx - 2.45f, rail.getCentreY() - 2.45f, 4.9f, 4.9f);
            }
        }
    }
    const bool alert = f.correlation < -.25f && std::max(f.rms[0], f.rms[1]) > -55;
    textLine(g, alert ? "MONO RISK" : "CORR", foot.withWidth(foot.getWidth() * .52f), 10,
             alert ? p.amber : p.dim, true);
    textLine(g, (f.correlation >= 0 ? "+" : "") + String(f.correlation, 2),
             foot.withTrimmedLeft(foot.getWidth() * .43f), 13, alert ? p.amber : p.ink, true,
             Justification::centredRight, true);
    if (ws.orbitView)
        return;
    if (b.getWidth() > 2 * r + 305 && r > 58) {
        auto readout = [&](float left, const String& name, float value, Colour colour) {
            const Box box(left, y - 30, 115, 19);
            caption(g, name, box, p.dim, 11);
            textLine(g, dbText(value), box.translated(0, 20).withHeight(37), 33, colour, true);
            const auto bar = box.translated(0, 66).withHeight(3);
            g.setColour(p.grid);
            g.fillRect(bar);
            g.setColour(colour);
            g.fillRect(bar.withWidth(bar.getWidth() * clamp01((value + 60) / 60)));
        };
        const float inset = (b.getWidth() - 2 * r) * .25f;
        readout(b.getX() + inset - 57, "Mid   /   dBFS", f.mid, p.cyan);
        readout(b.getRight() - inset - 57, "Side   /   dBFS", f.side, p.violet);
    } else if (b.getWidth() > 195 && b.getWidth() > 2 * r + 58) {
        textLine(g, "M " + dbText(f.mid, 0) + " dB", {b.getX(), b.getY() + 1, 48, 13}, 10, p.dim);
        textLine(g, "S " + dbText(f.side, 0) + " dB", {b.getX(), b.getY() + 15, 48, 13}, 10, p.dim);
    }
}
void Instrument::drawHistory(Graphics& g, Box b, const Palette& p, bool expanded) {
    if (b.getWidth() < 45 || b.getHeight() < 16)
        return;
    const int span = expanded ? 1440 : 480;
    const int count = std::min(hist.count, span);
    if (expanded) {
        auto title = b.removeFromTop(23);
        caption(g, "Loudness   /   24 s", title, p.ink, 11);
        auto axis = b.removeFromBottom(18).withTrimmedLeft(27);
        for (int i = 0; i <= 6; ++i) {
            const float dx = i * (axis.getWidth() - 32) / 6;
            textLine(g, i == 6 ? "NOW" : String(-24 + 4 * i) + " s", axis.withTrimmedLeft(dx).withWidth(32), 10,
                     p.dim, false, Justification::centred, true);
        }
        textLine(g, "M", title.withTrimmedRight(46), 11, p.cyan, true, Justification::centredRight);
        textLine(g, "S", title.withTrimmedRight(23), 11, p.violet, true, Justification::centredRight);
        b.removeFromLeft(27);
    }
    g.setColour(p.back.withAlpha(.67f));
    g.fillRoundedRectangle(b, 2.f);
    const auto yy = [&](float value) { return b.getBottom() - clamp01((value + 48.f) / 48.f) * b.getHeight(); };
    if (expanded) {
        grid(g, b, p, 6, 4);
        for (int db : {-12, -24, -36})
            textLine(g, String(db), {b.getX() - 29, yy(db) - 7, 25, 14}, 10, p.dim, false,
                     Justification::centredRight, true);
    }
    const float target = yy(float(ws.loudnessTarget));
    line(g, b.getX(), target, b.getRight(), target, p.amber.withAlpha(.58f), .78f);
    if (expanded)
        textLine(g, String(ws.loudnessTarget) + " LUFS", {b.getX() + 5, target - 15, 86, 14}, 10, p.amber);
    auto plot = [&](float HistoryLine::* member, Colour ink) {
        Path path;
        bool started = false;
        for (int i = count - 1; i >= 0; --i) {
            const float value = hist.ago(i).*member;
            if (value <= -115) {
                started = false;
                continue;
            }
            const float x = b.getRight() - i * b.getWidth() / (span - 1);
            if (started)
                path.lineTo(x, yy(value));
            else
                path.startNewSubPath(x, yy(value));
            started = true;
        }
        stroke(g, path, ink, expanded ? 1.55f : 1.f, 0);
    };
    plot(&HistoryLine::momentary, p.cyan);
    plot(&HistoryLine::shortTerm, p.violet);
}
void Instrument::loudnessView(Graphics& g, Box b, const Palette& p) {
    const float full = b.getWidth();
    const bool small = b.getHeight() < 86;
    auto meters = b.removeFromRight(std::min(30.f, full * .20f));
    b.removeFromRight(5);
    for (int c = 0; c < 2; ++c) {
        float x = meters.getX() + meters.getWidth() * (.24f + .5f * c), wy = meters.getY() + 3,
              h = meters.getHeight() - 16;
        int steps = std::clamp(int(h / 4), 6, 44);
        for (int j = 0; j < steps; ++j) {
            float db = -60 + 60.f * (j + .4f) / steps;
            auto col = db >= -3 ? p.amber : rainbow(p, clamp01((db + 60) / 59));
            g.setColour(f.peak[c] >= db ? col : p.grid);
            g.fillRect(x - 3.6f, wy + h - (j + 1) * h / steps, 7.2f, std::max(1.f, h / steps - 1));
        }
        if (ws.peakHold && f.held[c] > -60)
            line(g, x - 4, wy + h * (1 - clamp01((f.held[c] + 60) / 60)), x + 4,
                 wy + h * (1 - clamp01((f.held[c] + 60) / 60)), p.ink, 1.2f);
        textLine(g, c ? "R" : "L", {x - 5, meters.getBottom() - 13, 10, 12}, 9, p.dim, false,
                 Justification::centred, true);
    }
    const bool wide = b.getWidth() > 420 && b.getHeight() >= 140;
    if (wide) {
        auto lane = b.removeFromRight(b.getWidth() * .64f);
        drawHistory(g, lane.reduced(10, 5), p, true);
    }
    if (!small)
        caption(g, "Integrated  /  LUFS", b.removeFromTop(14), p.dim, 9);
    const bool large = wide && b.getWidth() > 215 && b.getHeight() > 256;
    auto num = b.removeFromTop(std::min(small ? 25.f : large ? 74.f : 42.f, b.getHeight() * .38f));
    if (!wide && !small && num.getWidth() > 142)
        drawHistory(g, num.removeFromRight(num.getWidth() * .43f).reduced(2, 5), p, false);
    textLine(g, dbText(f.integrated) + (small ? " I" : ""), num, num.getHeight() * 1.06f, p.ink, true);
    const bool detailed = !small && b.getHeight() > 71;
    std::array<std::pair<String, String>, 5> rows{{{"M  LUFS", dbText(f.momentary)},
                                                   {"S  LUFS", dbText(f.shortTerm)},
                                                   {"TP  dBTP", dbText(f.truePeak)},
                                                   {"RMS  dBFS", dbText(std::max(f.rms[0], f.rms[1]))},
                                                   {"CREST  dB", String(f.crest, 1)}}};
    int numRows = detailed ? 5 : 3;
    float row = std::min(large ? 36.f : 22.f, (b.getHeight() - (large ? 28 : 0)) / numRows);
    for (int i = 0; i < numRows; ++i) {
        const auto& [label, value] = rows[i];
        auto rect = b.removeFromTop(row);
        line(g, rect.getX(), rect.getY(), rect.getRight(), rect.getY(), p.grid, .65f);
        textLine(g, label, rect.withWidth(rect.getWidth() * .45f), std::min(large ? 13.f : 10.5f, row), p.dim,
                 true);
        textLine(
            g, value, rect.withTrimmedLeft(rect.getWidth() * .43f), std::min(large ? 19.f : 13.5f, row + 1),
            label.startsWith("TP") && f.maxTruePeak >= 0 ? p.amber
                                                         : rainbow(p, .16f * i).interpolatedWith(p.ink, .44f),
            false, Justification::centredRight, true);
    }
    if (wide && b.getHeight() >= 24 && f.integrated > -115) {
        const float diff = f.integrated - ws.loudnessTarget;
        textLine(
            g, String(diff >= 0 ? "+" : "") + String(diff, 1) + " LU vs " + String(ws.loudnessTarget) + " LUFS",
            b.removeFromTop(24), 13, p.amber, false, Justification::centredLeft, true);
    }
    if (f.clips) {
        g.setColour(p.amber);
        g.fillEllipse(meters.getCentreX() - 2, meters.getY(), 4, 4);
    }
}
void Instrument::water(Graphics& g, Box b, const Palette& p) {
    auto foot = b.removeFromBottom(16);
    b.reduce(0, 2);
    int span = std::min(VisualHistory::length, ws.waterSeconds * 60), count = std::min(hist.count, span);
    g.setColour(p.back);
    g.fillRect(b);
    if (count > 0 && hist.waterfall.isValid()) {
        int start = (hist.head + VisualHistory::length - count) % VisualHistory::length;
        float x = b.getRight() - b.getWidth() * count / span;
        auto piece = [&](int offset, int n) {
            if (n <= 0)
                return;
            float width = b.getWidth() * n / span;
            g.setColour(Colours::white);
            g.setImageResamplingQuality(Graphics::lowResamplingQuality);
            g.drawImage(hist.waterfall, int(std::round(x)), int(b.getY()), std::max(1, int(std::ceil(width))),
                        int(b.getHeight()), offset, 0, n, hist.levels);
            x += width;
        };
        int n = std::min(count, VisualHistory::length - start);
        piece(start, n);
        piece(0, count - n);
    }
    if (ws.labels && b.getHeight() > 69)
        for (auto hz : {100, 1000, 10000}) {
            float y = b.getBottom() -
                      float(std::log(hz / 20.) / std::log(std::min(20000., f.rate / 2) / 20)) * b.getHeight();
            line(g, b.getX(), y, b.getRight(), y, p.ink.withAlpha(.12f), .6f);
            textLine(g, hz < 1000 ? "100" : String(hz / 1000) + "k", {b.getX() + 3, y - 11, 33, 11}, 9, p.ink,
                     false, Justification::centredLeft, true);
        }
    if (!recording && b.contains(pointer) && count > 0 && hist.levels > 1) {
        const int age = std::clamp(int((b.getRight() - pointer.x) * span / b.getWidth()), 0, span - 1);
        const int row =
            std::clamp(int((pointer.y - b.getY()) * hist.levels / b.getHeight()), 0, hist.levels - 1);
        const int band = VisualHistory::bin(row, hist.levels);
        if (age < count && hist.ago(age).position) {
            line(g, pointer.x, b.getY(), pointer.x, b.getBottom(), p.ink.withAlpha(.74f), .8f);
            line(g, b.getX(), pointer.y, b.getRight(), pointer.y, p.ink.withAlpha(.64f), .8f);
            const double ageSec = (hist.position - hist.ago(age).position) / f.rate;
            textLine(g,
                     "-" + String(ageSec, 2) + " s   " + String(roundToInt(bandFrequency(band, f.rate))) +
                         " Hz   " + dbText(hist.ago(age).db[band]) + " dB",
                     foot, 10, p.ink, false, Justification::centredLeft, true);
            return;
        }
    }
    note(g, foot, "-" + String(ws.waterSeconds) + " s", "NOW", p);
}
void Instrument::vu(Graphics& g, Box b, const Palette& p) {
    auto foot = b.removeFromBottom(16);
    b.reduce(1, 2);
    const bool brass = ws.theme == 2;
    const auto faceColour = brass ? Colour(0xffcabb9b) : p.back.interpolatedWith(p.panel, .50f);
    const auto tick = brass ? Colour(0xff463729) : p.dim;
    const auto red = brass ? Colour(0xffa04129) : p.amber;
    g.setColour(faceColour.withAlpha(brass ? .98f : .16f));
    g.fillRoundedRectangle(b, 3);
    if (brass) {
        g.setColour(p.border);
        g.drawRoundedRectangle(b, 3, .65f);
    }
    const float rx = b.getWidth() * .555f, ry = b.getHeight() * .92f, cx = b.getCentreX(),
                cy = b.getBottom() - 4;
    const float level = std::max(f.vu[0], f.vu[1]), value = amplitudeDb(level) - ws.cal;
    const float lo = std::pow(10.f, -ws.vuRange / 20), hi = std::pow(10.f, 3.f / 20);
    auto angle = [&](float db) { return -1.04f + 2.08f * clamp01((std::pow(10.f, db / 20) - lo) / (hi - lo)); };
    auto pt = [&](float a, float r) {
        return Point<float>(cx + rx * r * std::sin(a), cy - ry * r * std::cos(a));
    };
    auto arc = [&](float a, float z, float r, Colour col, float thick) {
        Path path;
        for (int i = 0; i <= 64; ++i) {
            auto q = pt(std::lerp(a, z, i / 64.f), r);
            if (i)
                path.lineTo(q);
            else
                path.startNewSubPath(q);
        }
        if (!brass && r > .96f) {
            ColourGradient band(p.cyan, b.getX(), cy, p.flare, b.getRight(), cy, false);
            band.addColour(.34, p.ice);
            band.addColour(.7, p.violet);
            band.multiplyOpacity(col.getFloatAlpha());
            g.setGradientFill(band);
        } else
            g.setColour(col);
        g.strokePath(path, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));
    };
    if (brass) {
        arc(-1.04f, 1.04f, .95f, tick.withAlpha(.43f), .85f);
        arc(angle(0), 1.04f, .95f, red.withAlpha(.85f), 2.7f);
    } else {
        const float end = angle(value);
        arc(-1.04f, 1.04f, .982f, tick.withAlpha(.22f), 2.4f);
        if (end > -1.039f) {
            if (ws.glow > .01f && !coarse)
                arc(-1.04f, end, .982f, tick.withAlpha(ws.glow * .5f), 8.f);
            arc(-1.04f, end, .982f, tick, 2.6f);
        }
    }
    for (int i = -int(ws.vuRange); i <= 3; ++i) {
        if (i < -10 && i % 5 != 0)
            continue;
        const bool major = i == -int(ws.vuRange) || i == -10 || i == -5 || i == -3 || i == 0 || i == 3;
        float a = angle(float(i));
        auto q = pt(a, .94f), r = pt(a, major ? .83f : .885f);
        line(g, q.x, q.y, r.x, r.y, i >= 0 ? red : tick, major ? 1.3f : .8f);
        if (major && rx > 45 && ry > 30) {
            auto t = pt(a, .72f);
            textLine(g, i > 0 ? "+" + String(i) : String(i), {t.x - 12, t.y - 6, 24, 12}, brass ? 11.f : 10.f,
                     i >= 0 ? red : tick, false, Justification::centred, true);
        }
    }
    if (ry > 55)
        textLine(g, "VU", {cx - rx * .23f, cy - ry * .41f, rx * .46f, ry * .18f}, std::min(17.f, ry * .14f),
                 tick.withAlpha(.8f), true, Justification::centred);
    auto n = pt(angle(value), .92f);
    line(g, cx + 1, cy + 1, n.x + 1, n.y + 1, Colours::black.withAlpha(.42f), 2.4f);
    const auto needle = brass ? red : rainbow(p, (angle(value) + 1.04f) / 2.08f);
    if (!brass) {
        line(g, cx, cy, n.x, n.y, needle.withAlpha(.65f * ws.glow), 4.6f);
        g.setColour(needle.withAlpha(.23f));
        g.fillEllipse(cx - 6, cy - 6, 12, 12);
    }
    line(g, cx, cy, n.x, n.y, brass ? red : needle.interpolatedWith(p.ink, .55f), 1.7f);
    g.setColour(brass ? tick : needle);
    g.fillEllipse(cx - 3.5f, cy - 3.5f, 7, 7);
    g.setColour(faceColour);
    g.fillEllipse(cx - 1.3f, cy - 1.3f, 2.6f, 2.6f);
    note(g, foot, String(int(ws.cal)) + " dBFS",
         ws.vuPeak ? "PK " + dbText(std::max(f.peak[0], f.peak[1])) : "0 VU", p);
}
void Instrument::bass(Graphics& g, Box b, const Palette& p) {
    auto foot = b.removeFromBottom(15);
    bool warn = ws.warnSub && f.bassShare > ws.bassWarning && std::max(f.rms[0], f.rms[1]) > -50;
    auto top = b.removeFromTop(std::min(31.f, b.getHeight() * .30f));
    const bool narrow = top.getWidth() < 155;
    if (top.getWidth() >= 94) {
        auto shareArea = top.removeFromRight(narrow ? 32.f : 46.f);
        textLine(g, String(int(100 * f.bassShare)) + "%", shareArea, narrow ? 12.f : 14.f,
                 warn ? p.amber : p.ice, true, Justification::centredRight, true);
    }
    String frequency = String::fromUTF8("\xe2\x80\x94 Hz");
    if (f.fundamental > 0) {
        const auto value = narrow ? String(roundToInt(f.fundamental)) : String(f.fundamental, 1);
        frequency = String::fromUTF8("\xe2\x89\x88 ") + value + " Hz";
    }
    if (f.fundamental > 0 && top.getWidth() >= 166)
        textLine(g, pitchLabel(f.fundamental, true), top.removeFromRight(74), 10.5f, p.cyan, true,
                 Justification::centredRight, true);
    textLine(g, frequency, top, std::min(narrow ? 15.f : 24.f, top.getHeight()), p.ink, true);
    if (b.getHeight() > 53) {
        auto env = b.removeFromBottom(std::min(34.f, b.getHeight() * .33f));
        int n = std::min(hist.count, 120);
        Path fast, bed;
        for (int i = 0; i < n; ++i) {
            const auto& h = hist.ago(n - 1 - i);
            float x = env.getRight() - (n - 1 - i) * env.getWidth() / 119;
            float a = env.getBottom() - env.getHeight() * clamp01(h.kick * 1.6f),
                  v = env.getBottom() - env.getHeight() * clamp01(h.bass * 1.6f);
            if (!i) {
                fast.startNewSubPath(x, a);
                bed.startNewSubPath(x, v);
            } else {
                fast.lineTo(x, a);
                bed.lineTo(x, v);
            }
        }
        stroke(g, fast, p.ice, 1, 0);
        stroke(g, bed, p.violet, 1.2f, 0);
        if (env.getWidth() > 170)
            textLine(g, "LF EDGE / BED", env.withHeight(11), 9, p.dim);
    }
    const char* labels[]{"20", "35", "55", "85", "130"};
    auto axis = b.removeFromBottom(13);
    const float sw = b.getWidth() / 5;
    for (int i = 0; i < 5; ++i) {
        float x = b.getX() + i * sw, hh = b.getHeight() * std::sqrt(clamp01(f.bassDistribution[i]));
        auto rect = Box(x + 1, b.getY() + 2, std::max(1.f, sw - 3), std::max(1.f, b.getHeight() - 2));
        g.setColour(p.grid.withAlpha(.37f));
        g.fillRect(rect);
        if (hh > .2f) {
            const auto colour = rainbow(p, i * .25f);
            auto active = rect.withHeight(std::min(rect.getHeight(), hh)).withBottomY(b.getBottom());
            g.setGradientFill(ColourGradient(colour.withAlpha(.91f), active.getTopLeft(),
                                             colour.withAlpha(.14f), active.getBottomLeft(), false));
            g.fillRect(active);
            line(g, active.getX(), active.getY(), active.getRight(), active.getY(),
                 colour.interpolatedWith(p.ink, .5f), 1.25f);
            if (active.getHeight() > 20 && sw > 38)
                textLine(g, String(roundToInt(100 * f.bassDistribution[i])) + "%", active.withHeight(16), 10,
                         p.ink, true, Justification::centred, true);
        }
        textLine(g, labels[i], {x + 1, axis.getY(), sw, 12}, 9, p.dim, false, Justification::centredLeft, true);
    }
    note(g, foot, warn ? "SUB HIGH" : "LF CORR",
         (f.bassCorrelation >= 0 ? "+" : "") + String(f.bassCorrelation, 2), p);
}
void Instrument::transients(Graphics& g, Box b, const Palette& p) {
    auto foot = b.removeFromBottom(15);
    if (b.getHeight() > 63) {
        auto head = b.removeFromTop(24);
        textLine(g, String(f.density, 1) + " /s", head.withWidth(head.getWidth() * .53f), 21, p.ink, true);
        textLine(g, "ONSETS", head.withTrimmedLeft(head.getWidth() * .55f), 9, p.dim, true,
                 Justification::centredRight);
    }
    grid(g, b, p, 6, 3);
    Path sustain, edge;
    int n = std::min(180, hist.count);
    for (int i = 0; i < n; ++i) {
        auto& h = hist.ago(n - 1 - i);
        float x = b.getRight() - (n - 1 - i) * b.getWidth() / 179;
        float y = b.getBottom() - clamp01(h.sustain * 2.2f) * b.getHeight();
        float up = b.getBottom() - clamp01(h.onset) * b.getHeight();
        if (!i) {
            sustain.startNewSubPath(x, y);
            edge.startNewSubPath(x, up);
        } else {
            sustain.lineTo(x, y);
            edge.lineTo(x, up);
        }
        if (h.onset > .18f)
            line(g, x, b.getBottom(), x, up, p.violet.withAlpha(.25f), 1);
    }
    if (n > 1) {
        auto area = sustain;
        area.lineTo(b.getRight(), b.getBottom());
        area.lineTo(b.getRight() - (n - 1) * b.getWidth() / 179, b.getBottom());
        area.closeSubPath();
        g.setGradientFill(ColourGradient(p.cyan.withAlpha(.50f), b.getTopLeft(), p.ice.withAlpha(.035f),
                                         b.getBottomLeft(), false));
        g.fillPath(area);
    }
    stroke(g, sustain, p.cyan.withAlpha(.87f), 1.1f, 0);
    if (n > 1) {
        Path veil = edge;
        veil.lineTo(b.getRight(), b.getBottom());
        veil.lineTo(b.getRight() - (n - 1) * b.getWidth() / 179, b.getBottom());
        veil.closeSubPath();
        g.setGradientFill(ColourGradient(p.flare.withAlpha(.46f + ws.pulse * f.onset * .26f), b.getTopLeft(),
                                         p.violet.withAlpha(.04f), b.getBottomLeft(), false));
        g.fillPath(veil);
        g.setGradientFill(ColourGradient(p.flare.interpolatedWith(p.ink, .45f), b.getTopLeft(), p.violet,
                                         b.getBottomLeft(), false));
        g.strokePath(edge, PathStrokeType(1.4f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    note(g, foot, b.getWidth() > 175 ? "BED / ONSET" : "-3 s",
         f.lastOnsetSeconds >= 0 ? String(int(f.lastOnsetSeconds * 1000)) + " ms" : "ONSET", p);
}
} // namespace spectra
