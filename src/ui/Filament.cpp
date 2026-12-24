#include "Filament.h"

namespace spectra::trace {
using namespace juce;

void FieldCurve::prepare(const Frame& frame, const Workspace& w) {
    first = traceSize - traceSize * std::clamp(w.fieldMs, 6, 24) / 24;
    for (int i = first; i < traceSize; ++i) {
        const float l = frame.fieldL[i], r = frame.fieldR[i];
        samples[i] = {.5f * (l - r) * w.spread, .5f * (l + r)};
    }
    // Four short symmetric passes reduce fast zigzags in the 24 ms display buffer.
    // Mirror endpoints, never wrap a line from the end back to the start. Applying the
    // same normalized kernel to both axes keeps mono and anti-phase exactly collinear.
    constexpr int radii[]{0, 1, 2, 4};
    const int radius = radii[std::clamp(w.curve, 0, 3)];
    if (radius) {
        std::array<FieldPoint, traceSize> scratch;
        const float reciprocal = 1.f / float(2 * radius + 1);
        auto filter = [&](const auto& in, auto& out) {
            for (int i = first; i < traceSize; ++i) {
                auto sum = in[i];
                for (int j = 1; j <= radius; ++j) {
                    const auto a = in[i - j < first ? 2 * first - i + j : i - j];
                    const auto b = in[i + j >= traceSize ? 2 * (traceSize - 1) - i - j : i + j];
                    sum.side += a.side + b.side;
                    sum.mid += a.mid + b.mid;
                }
                out[i] = {sum.side * reciprocal, sum.mid * reciprocal};
            }
        };
        for (int pass = 0; pass < 2; ++pass) {
            filter(samples, scratch);
            filter(scratch, samples);
        }
    }
    peak = 0;
    for (int i = first; i < traceSize; ++i) {
        const auto v = samples[i];
        peak = std::max(peak, v.side * v.side + v.mid * v.mid);
    }
    peak = std::sqrt(peak);
}

Path FieldCurve::path(Point<float> centre, float radius, float gain) const {
    Path result;
    result.preallocateSpace(3 + 7 * (traceSize - first + 1));
    auto point = [&](int i) {
        const auto v = project(samples[std::clamp(i, first, traceSize - 1)], gain);
        return centre + Point<float>{v.side, -v.mid} * radius;
    };
    // Uniform cubic B-spline expressed as exact Bezier spans. Triple end controls
    // make the path reach each endpoint. All controls lie inside the display disc.
    auto a = point(first), b = a;
    result.startNewSubPath(a);
    for (int i = first; i <= traceSize; ++i) {
        const auto c = point(i + 1);
        result.cubicTo((a * 2.f + b) / 3.f, (a + b * 2.f) / 3.f, (a + b * 4.f + c) / 6.f);
        a = b;
        b = c;
    }
    return result;
}

float scopePeak(const Frame& f, int mode) {
    float peak = 0.f;
    for (int i = 0; i < traceSize; ++i) {
        const float l = f.waveL[i], r = f.waveR[i];
        const float a = mode == LeftOnly    ? std::abs(l)
                        : mode == RightOnly ? std::abs(r)
                        : mode == MidOnly   ? .5f * std::abs(l + r)
                                            : std::max(std::abs(l), std::abs(r));
        peak = std::max(peak, a);
    }
    return peak;
}

Path scopePath(const Trace& samples, Rectangle<float> box, float gain, bool split, int channel) {
    // Shape-preserving Hermite interpolation. Pass through all measured points,
    // with a horizontal tangent at every extremum so no new peaks appear.
    Path path;
    const float dx = box.getWidth() / (traceSize - 1);
    const auto y = [&](int i) {
        return box.getY() + box.getHeight() * scopeY(samples[i], gain, split, channel);
    };
    float a = y(0), b = y(1), m = b - a;
    path.preallocateSpace(3 + 7 * (traceSize - 1));
    path.startNewSubPath(box.getX(), a);
    for (int i = 1; i < traceSize; ++i) {
        float c = i + 1 < traceSize ? y(i + 1) : b;
        float prev = b - a, next = c - b;
        float n = prev * next > 0.f ? 2.f * prev * next / (prev + next) : 0.f;
        if (i == traceSize - 1)
            n = prev;
        float x = box.getX() + i * dx;
        path.cubicTo(x - 2.f * dx / 3.f, a + m / 3.f, x - dx / 3.f, b - n / 3.f, x, b);
        a = b;
        b = c;
        m = n;
    }
    return path;
}

void draw(Graphics& g, const Path& path, Rectangle<float> plot, Colour ink, const Palette& p,
          const Workspace& w, float signal, float width, bool field, bool reduced) {
    const float opacity = .34f + .66f * signal;
    // A tight concentric edge on the very same path. No convolution, off-axis
    // geometry, offsets, previous frames or additive brightness at intersections.
    if (w.glow > .01f && signal > .01f && !reduced) {
        g.setColour(ink.withAlpha(.17f * std::sqrt(w.glow) * signal));
        g.strokePath(path, PathStrokeType(width + 1.45f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    const auto base = ink.interpolatedWith(p.ink, .075f * signal).withAlpha(opacity);
    const auto hot = base.interpolatedWith(p.ink, .38f * w.filament * signal).withAlpha(opacity);
    if (w.filament > 0.f && signal > 0.f) {
        // One luminous strand per channel. The colours meet only at bright
        // highlights, never through a delayed or horizontally shifted path.
        const bool right = ink == p.violet;
        const auto tip =
            base.interpolatedWith(right ? p.flare : p.ice, .64f * w.filament * signal).withAlpha(opacity);
        ColourGradient colour(field ? tip : base, plot.getX(), plot.getY(), field ? base : tip, plot.getRight(),
                              plot.getBottom(), false);
        colour.addColour(.22, hot);
        colour.addColour(.46, base);
        colour.addColour(.71, field ? base.interpolatedWith(p.ice, .5f * w.filament * signal) : hot);
        g.setGradientFill(colour);
    } else
        g.setColour(base);
    Path solid;
    const float accuracy = reduced ? 1.f : field ? 3.f : 1.6f;
    PathStrokeType(width, PathStrokeType::curved, PathStrokeType::rounded)
        .createStrokedPath(solid, path, {}, accuracy);
    g.fillPath(solid);
}
} // namespace spectra::trace
