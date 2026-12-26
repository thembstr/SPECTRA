#include "ui/Instrument.h"
#include "ui/Panel.h"
#include "ui/PortraitLayout.h"
#include "ui/Filament.h"
#include "ui/Surface.h"
#include <iostream>
#include <stdexcept>

using namespace juce;
using namespace spectra;
namespace {
void require(bool result, const char* message) {
    if (!result)
        throw std::runtime_error(message);
}
int light(const Image& im, int x, int y) {
    auto c = im.getPixelAt(x, y);
    return c.getRed() + c.getGreen() + c.getBlue();
}
int total(const Image& im) {
    int sum = 0;
    for (int y = 0; y < im.getHeight(); ++y)
        for (int x = 0; x < im.getWidth(); ++x)
            sum += light(im, x, y);
    return sum;
}
void checkAuroraSpectrum() {
    Workspace w;
    w.peakHold = false;
    w.glow = 0.f;
    w.labels = false;
    Frame frame;
    auto history = std::make_unique<VisualHistory>();
    Instrument spectrum(SpectrumView, w, frame, *history);
    spectrum.setBounds(0, 0, 480, 210);
    auto render = [&] {
        Image image(Image::RGB, 480, 210, true, SoftwareImageType{});
        Graphics g(image);
        spectrum.paint(g);
        return image;
    };
    auto equal = [](const Image& a, const Image& b) {
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt(x, y) != b.getPixelAt(x, y))
                    return false;
        return true;
    };
    const auto silence = render();
    require(!spectrum.reference.capture(frame), "captured empty frame");
    frame.position += 4000;
    require(equal(silence, render()), "Aurora displayed a moving signal in silence");
    for (int i = 0; i < bands; ++i) {
        const float t = (i - 100.f) / 20.f;
        frame.spectrum[i] = -84.f + 70.f * std::exp(-t * t);
    }
    const auto aurora = render();
    require(!equal(silence, aurora), "Aurora failed to respond to measured bins");
    require(equal(aurora, render()), "Aurora changed on a held frame");
    require(spectrum.reference.capture(frame) && spectrum.reference.matches(frame), "capture failed");
    require(!equal(aurora, render()), "reference not shown");
    frame.fft *= 2;
    require(!spectrum.reference.matches(frame), "mixed FFT references");
    frame.fft /= 2;
    frame.rate *= 2;
    require(!spectrum.reference.matches(frame), "mixed sample rates");
    frame.rate /= 2;
    spectrum.reference.clear();
    require(equal(aurora, render()), "residual reference");
    w.auroraSpectrum = false;
    const auto precision = render();
    require(!equal(aurora, precision), "Precision style failed to switch");
    // Full-height graph crest must stay on the same measured band in either skin.
    auto crest = [](const Image& im) {
        for (int y = 40; y < 100; ++y)
            for (int x = 178; x < 232; ++x)
                if (light(im, x, y) > 370)
                    return y;
        return -1;
    };
    require(crest(aurora) > 0 && crest(precision) > 0 && std::abs(crest(aurora) - crest(precision)) <= 2,
            "spectrum skin shifted the measured crest");
    std::cout << "PASS Aurora spectrum: signal response, stable Hold, style toggle, measured crest unchanged\n";
}
void checkPortraitLayout() {
    constexpr std::array<int, 5> expected{Scope, SpectrumView, Field, Loudness, Waterfall};
    for (const auto space : {std::pair{1600, 1000}, std::pair{320, 950}, std::pair{640, 480}}) {
        const int units = portrait::fit(space.first, space.second);
        const int w = units * portrait::unitsWide, h = units * portrait::unitsHigh;
        require(w <= space.first && h <= space.second && w * 16 == h * 9, "portrait ratio/monitor fit");
        const auto boxes = portrait::instruments(w, h);
        for (size_t i = 0; i < boxes.size(); ++i) {
            const auto& b = boxes[i];
            require(b.x > 0 && b.y > 0 && b.w > 0 && b.h > 0 && b.x + b.w < w && b.y + b.h < h,
                    "portrait instrument outside canvas");
            for (size_t j = i + 1; j < boxes.size(); ++j) {
                const auto& q = boxes[j];
                require(b.x + b.w <= q.x || q.x + q.w <= b.x || b.y + b.h <= q.y || q.y + q.h <= b.y,
                        "portrait instrument overlaps another");
            }
        }
    }
    Workspace w;
    w.gpu = false;
    w.visible[Scope] = false;
    w.layout = 2;
    auto store = std::make_unique<FrameStore>();
    Controls control;
    control.feed = [&]() -> FrameStore& { return *store; };
    Panel* p = nullptr;
    bool active = false;
    control.togglePhoneView = [&] {
        active = !active;
        p->setPhoneView(active);
    };
    auto panel = std::make_unique<Panel>(w, control);
    p = panel.get();
    p->setBounds(0, 0, 540, 960);
    require(p->keyPressed(KeyPress('P', ModifierKeys{}, 'p')) && active, "P did not enable phone view");
    int shown = 0;
    for (auto* child : p->getChildren()) {
        if (auto* tile = dynamic_cast<Instrument*>(child)) {
            const bool want = std::find(expected.begin(), expected.end(), tile->id) != expected.end();
            require(tile->isVisible() == want, "wrong modules in phone view");
            shown += tile->isVisible() ? 1 : 0;
        } else
            require(!child->isVisible(), "control appeared on recording canvas");
    }
    require(shown == 5, "portrait instrument count");
    for (auto* child : p->getChildren())
        if (auto* tile = dynamic_cast<Instrument*>(child); tile && tile->id == Field)
            require(tile->getHeight() > 300 && tile->getWidth() > 470, "portrait hero size");
    require(p->keyPressed(KeyPress(KeyPress::escapeKey)) && !active, "Escape did not exit phone view");
    require(p->workspace().layout == 2 && !p->workspace().visible[Scope],
            "phone view overwrote the normal workspace");
    Instrument* field = nullptr;
    for (auto* c : p->getChildren()) {
        if (auto* t = dynamic_cast<Instrument*>(c); t && t->id == Field)
            field = t;
    }
    require(field && !field->recording, "missing field");
    const auto normal = field->getBounds();
    field->zoom(Field);
    require(p->isOrbitStage() && field->stage, "Orbit double click");
    field->zoom(Field);
    require(!p->isOrbitStage() && field->getBounds() == normal, "Orbit double click restore");
    require(p->keyPressed(KeyPress('V')) && !p->workspace().orbitView, "switch to phase");
    field->zoom(Field);
    require(field->getHeight() > 800, "did not enlarge");
    require(p->keyPressed(KeyPress(KeyPress::leftKey)) && !field->isVisible(), "cycle failed");
    require(p->keyPressed(KeyPress(KeyPress::rightKey)) && field->isVisible(), "cycle back failed");
    require(p->keyPressed(KeyPress(KeyPress::escapeKey)) && field->getBounds() == normal, "restore failed");
    require(p->keyPressed(KeyPress('V')) && p->workspace().orbitView, "switch to Orbit");
    require(p->keyPressed(KeyPress('O')) && p->isOrbitStage() && field->stage &&
                field->getBounds() == p->getLocalBounds(),
            "orbit stage");
    field->scaleStep(Field, 1);
    require(p->workspace().ring.sensitivity == 3 && p->workspace().autoField,
            "Orbit sensitivity affected vectorscope gain");
    require(p->keyPressed(KeyPress(KeyPress::escapeKey)) && !p->isOrbitStage() && field->getBounds() == normal,
            "exit orbit");
    require(p->keyPressed(KeyPress('V')) && !p->workspace().orbitView, "vectorscope switch");
    field->scaleStep(Field, 1);
    require(!p->workspace().autoField && p->workspace().autoScope, "wheel changed wrong instrument");
    for (int i = 0; i < 10; ++i)
        field->scaleStep(Field, -1);
    require(p->workspace().fieldGain == trace::minGain, "manual lower limit failed");
    require(p->keyPressed(KeyPress('G')) && p->workspace().autoField, "G did not reset range");
    Workspace studio;
    studio.gpu = false;
    p->apply(studio);
    for (const auto [width, height] : {std::pair{1440,620}, {1160,480}, {940,420}, {760,295}, {400,132}, {237,102}}) {
        p->setSize(width,height);
        int visible = 0;
        for (auto* c : p->getChildren()) {
            if (!c->isVisible())
                continue;
            require(p->getLocalBounds().contains(c->getBounds()), "child outside panel");
            for (auto* d : p->getChildren())
                if (d != c && d->isVisible())
                    require(!d->getBounds().intersects(c->getBounds()), "overlapping children");
            visible += dynamic_cast<Instrument*>(c) != nullptr;
        }
        require(visible == (height < 150 ? 1 : 8), "compact fallback");
        if (width >= 940)
            require(field->getHeight() > height - 80, "studio centre is not full height");
    }
    p->keyPressed(KeyPress(KeyPress::rightKey));
    require(!field->isVisible(), "compact navigation");
    std::cout << "PASS 9:16 monitor fit, capture canvas, shortcuts and workspace restoration\n";
}
void checkAutoAndHistory() {
    Frame f;
    f.position = 800;
    f.waveL[0] = f.fieldL[0] = .06309573f;
    DirectionEnergy ring;
    ring.add(0, 0);
    require(ring.relative(0, 0) == 0, "silence in direction ring");
    ring.add(0, 1);
    ring.add(0, -1);
    ring.add(1, 0);
    require(ring.energy[54] == 1 && ring.energy[18] == 1 && ring.energy[0] == 1 && ring.relative(36, 1) == 0,
            "mid and side sectors reversed");
    DisplayRange scope, field;
    trace::FieldCurve curve;
    Workspace calibrated;
    calibrated.curve = 0;
    calibrated.fieldMs = 24;
    calibrated.spread = 1;
    curve.prepare(f, calibrated);
    const float s = scope.update(f, false, trace::scopePeak(f, trace::Overlay)),
                v = field.update(f, true, curve.peak);
    require(std::abs(s - 13.63f) < .01f && std::abs(v - 19.95f) < .01f, "incorrect -24 dBFS scale");
    require(s == scope.update(f, false, trace::scopePeak(f, trace::Overlay)), "held drift");
    f.position += 800;
    f.waveR[1] = .99f;
    auto limited = scope.update(f, false, trace::scopePeak(f, trace::Overlay));
    require(limited < .87f && limited > .86f, "did not protect louder channel");
    f.position += 4800;
    f.waveR[1] = 0;
    require(scope.update(f, false, trace::scopePeak(f, trace::Overlay)) == limited,
            "gain pumped during peak hold");
    f.position += 9600;
    const auto recovering = scope.update(f, false, trace::scopePeak(f, trace::Overlay));
    require(recovering > limited && recovering < 1.1f, "unbounded release");
    f.position += 48000;
    f.waveL[0] = .0001f;
    require(scope.update(f, false, trace::scopePeak(f, trace::Overlay)) == recovering,
            "amplified near-silence");
    f.position += 800;
    f.waveL[0] = .005f;
    require(scope.update(f, false, trace::scopePeak(f, trace::Overlay)) == 32, "did not recover after silence");
    f.position = 10;
    f.waveL[0] = .5f;
    require(scope.update(f, false, trace::scopePeak(f, trace::Overlay)) == 1.72f, "rewind did not reset");
    require(!pitchFor(0) && pitchFor(440)->midi == 69 && pitchFor(440)->cents == 0 && pitchFor(55)->midi == 33,
            "pitch labels");
    require(std::abs(bandFrequency(bands - 1, 32000) - 16000) < 1.e-5, "frequency above Nyquist");
    auto h = std::make_unique<VisualHistory>();
    Workspace w;
    auto colours = activePalette(w);
    HistoryLine a, b;
    a.position = 800;
    a.momentary = -16.5f;
    a.db.fill(-88);
    b.position = 2400;
    b.shortTerm = -12;
    b.db.fill(-7);
    h->update({a, b}, w, colours, 48000, false);
    require(!h->waterfall.isValid() && h->count == 3 && h->ago(1).position == 0, "hidden waterfall or gap");
    const auto rows = h->csv(48000);
    require(std::count(rows.begin(), rows.end(), '\n') == 3 &&
                rows.find("800,0.016667,-16.500000") < rows.find("2400,0.050000,-120.000000,-12.000000") &&
                rows.find("2400,0.050000,-120.000000,-12.000000") != std::string::npos,
            "CSV data or gap");
    h->update({}, w, colours, 48000);
    require(h->waterfall.isValid() && !h->needsColour(w) &&
                h->waterfall.getPixelAt(0, 0) != h->waterfall.getPixelAt(2, 0),
            "deferred colour");
    a.position = 4000;
    h->update({a}, w, colours, 48000, false);
    require(h->needsColour(w), "missing invalidation");
    std::cout << "PASS auto gain, focus helpers, pitch, deferred spectrogram and CSV gaps\n";
}
void checkTraceSensitivity() {
    constexpr float peak = .063095734f; // -24 dBFS peak.
    Workspace w;
    w.glow = w.finish = w.filament = 0.f;
    w.orbitView = false;
    w.autoScope = w.autoField = false;
    w.directionRing = false; // Measure XY extent separately from the scale-independent rim.
    w.gain = 1.f;
    w.fieldGain = 1.f;
    Frame f;
    f.position = 2048;
    f.rms[0] = f.rms[1] = -27.f;
    f.correlation = 0.f;
    for (int i = 0; i < traceSize; ++i) {
        const double phase = 4 * pi * i / (traceSize - 1);
        f.fieldL[i] = f.waveL[i] = peak * float(std::sin(phase));
        f.fieldR[i] = f.waveR[i] = peak * float(std::cos(phase));
    }
    auto history = std::make_unique<VisualHistory>();
    Instrument scope(Scope, w, f, *history), field(Field, w, f, *history);
    scope.setBounds(0, 0, 300, 210);
    field.setBounds(0, 0, 300, 210);
    auto render = [](Instrument& instrument) {
        Image image(Image::RGB, 300, 210, true, SoftwareImageType{});
        Graphics g(image);
        instrument.paint(g);
        return image;
    };
    auto equal = [](const Image& a, const Image& b) {
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt(x, y) != b.getPixelAt(x, y))
                    return false;
        return true;
    };
    auto scopeExtent = [](const Image& im) {
        int top = 190, bottom = 40;
        for (int y = 40; y < 190; ++y)
            for (int x = 48; x < 252; ++x) {
                const auto c = im.getPixelAt(x, y);
                if (c.getGreen() > 125 && c.getGreen() > c.getRed() + 35) {
                    top = std::min(top, y);
                    bottom = std::max(bottom, y);
                }
            }
        return bottom - top + 1;
    };
    auto fieldExtent = [](const Image& im) {
        int left = 248, right = 52;
        for (int y = 54; y < 157; ++y)
            for (int x = 52; x < 248; ++x) {
                const auto c = im.getPixelAt(x, y);
                if (c.getBlue() > 135 && c.getBlue() > c.getGreen() + 30) {
                    left = std::min(left, x);
                    right = std::max(right, x);
                }
            }
        return right - left + 1;
    };
    const auto scope1 = render(scope);
    const auto field1 = render(field);
    w.directionRing = true;
    require(!equal(field1, render(field)), "direction display did not respond");
    w.directionRing = false;
    w.fieldGain = 8.f;
    const auto field8 = render(field);
    require(equal(scope1, render(scope)), "field gain changed scope pixels");
    require(fieldExtent(field1) > 3 && fieldExtent(field8) > 5 * fieldExtent(field1),
            "quiet stereo trace did not expand above the old ceiling");
    w.gain = 8.f;
    const auto scope8 = render(scope);
    require(equal(field8, render(field)), "scope gain changed field pixels");
    require(scopeExtent(scope1) > 4 && scopeExtent(scope8) > 5 * scopeExtent(scope1),
            "quiet oscilloscope did not expand");
    const auto limited = trace::project({.25f, .75f}, trace::maxGain);
    require(std::abs(std::hypot(limited.side, limited.mid) - 1.f) < 1.e-5f &&
                std::abs(limited.mid / limited.side - 3.f) < 1.e-5f,
            "over-range field changed direction or exceeded outer ring");
    require(trace::scopeY(-1.f, trace::maxGain, true, 0) < .5f &&
                trace::scopeY(1.f, trace::maxGain, true, 1) > .5f,
            "over-range scope crossed channel lanes");
    std::cout << "PASS -24 dBFS peak: scope 1x/8x " << scopeExtent(scope1) << "/" << scopeExtent(scope8)
              << " pixels, stereo field 1x/8x " << fieldExtent(field1) << "/" << fieldExtent(field8)
              << " pixels; controls independent\n";
}
void checkCurves() {
    Workspace w;
    Frame f;
    f.position = 800;
    f.stream = 1;
    f.correlation = .31f;
    f.side = -18;
    f.mid = -10;
    for (int i = 0; i < traceSize; ++i) {
        const float t = float(2 * pi * i / 96.);
        const float m = .5f * std::cos(t), s = .14f * std::sin(t);
        f.fieldL[i] = f.waveL[i] = m + s;
        f.fieldR[i] = f.waveR[i] = m - s;
    }
    trace::FieldCurve curve;
    curve.prepare(f, w);
    require(curve.first == traceSize / 2 && w.spread == 2.f, "unexpected default field scale or time");
    const auto wide = curve.path({0, 0}, 100, 1);
    w.spread = 1;
    curve.prepare(f, w);
    auto base = curve.path({0, 0}, 100, 1);
    require(std::abs(wide.getBounds().getWidth() / base.getBounds().getWidth() - 2) < .001f &&
                std::abs(wide.getBounds().getHeight() - base.getBounds().getHeight()) < .001f,
            "horizontal spread leaked into Mid");
    for (const int duration : {6, 12, 24})
        for (int smooth = 0; smooth < 4; ++smooth) {
            w.fieldMs = duration;
            w.curve = smooth;
            w.spread = 4;
            curve.prepare(f, w);
            const auto path = curve.path({0, 0}, 96, trace::maxGain);
            int moves = 0, curves = 0;
            Point<float> end, tangent, curvature;
            for (Path::Iterator it(path); it.next();) {
                if (it.elementType == Path::Iterator::startNewSubPath) {
                    ++moves;
                    end = {it.x1, it.y1};
                    continue;
                }
                require(it.elementType == Path::Iterator::cubicTo, "straight segment inside field trajectory");
                Point<float> a{it.x1, it.y1}, b{it.x2, it.y2}, c{it.x3, it.y3};
                for (auto pt : {a, b, c})
                    require(std::hypot(pt.x, pt.y) < 96.001f, "field escaped bounds");
                if (curves) {
                    require((a - end).getDistanceFrom(tangent) < .0001f, "corner between curve spans");
                    require((end - a * 2.f + b).getDistanceFrom(curvature) < .0002f, "discontinuous curvature");
                }
                tangent = c - b;
                curvature = a - b * 2.f + c;
                end = c;
                ++curves;
            }
            require(moves == 1 && curves == traceSize * duration / 24 + 1, "disconnected stereo curve");
        }
    require(f.side == -18 && f.mid == -10 && f.correlation == .31f, "display settings altered measurements");
    f.fieldR = f.fieldL;
    curve.prepare(f, w);
    require(curve.path({0, 0}, 100, 1).getBounds().getWidth() == 0, "mono gained artificial width");
    for (int i = 0; i < traceSize; ++i)
        f.fieldR[i] = -f.fieldL[i];
    curve.prepare(f, w);
    require(curve.path({0, 0}, 100, 1).getBounds().getHeight() == 0, "antiphase gained mid energy");
    for (int i = 0; i < traceSize; ++i)
        f.fieldR[i] = f.fieldL[i] = i % 2 ? .3f : -.3f;
    curve.prepare(f, w);
    require(curve.peak < .001f, "fast zigzag not attenuated");
    w.curve = 0;
    curve.prepare(f, w);
    require(curve.peak == .3f, "minimal smoothing altered sample values");
    const auto path = trace::scopePath(f.waveL, {0, 0, 383, 100}, 1, false, 0);
    int i = 0;
    for (Path::Iterator it(path); it.next();) {
        const auto level = [&](int k) { return 100 * trace::scopeY(f.waveL[k], 1, false, 0); };
        if (!i)
            require(it.elementType == Path::Iterator::startNewSubPath && it.y1 == level(0), "scope start");
        else {
            require(it.elementType == Path::Iterator::cubicTo && it.x3 == float(i) && it.y3 == level(i),
                    "scope missed measured sample");
            const float lo = std::min(level(i - 1), level(i)), hi = std::max(level(i - 1), level(i));
            require(it.y1 >= lo && it.y1 <= hi && it.y2 >= lo && it.y2 <= hi, "scope cubic added an extremum");
        }
        ++i;
    }
    require(i == traceSize, "scope point count");
    std::cout << "PASS continuous cubic field, spread, smoothing, mono, antiphase and scope interpolation\n";
}
void checkOrbitPixels() {
    orbit::Renderer scene;
    Component component;
    orbit::Settings s;
    s.signature = false;
    s.black = true;
    Frame f;
    f.stream = 1;
    f.position = 800;
    f.fieldL.fill(.28f);
    f.fieldR.fill(.16f);
    f.rawSpectrum.fill(-28.f);
    f.bassFast = .25f;
    f.hf = .08f;
    auto paint = [&](int n) {
        Image image(Image::RGB, n, n, true, SoftwareImageType{});
        Graphics g(image);
        scene.draw(g, component, image.getBounds().toFloat(), f, s, .28f, false, true);
        return image;
    };
    const auto active = paint(360);
    const auto held = paint(360);
    require(!scene.usedShader() && total(held) == total(active), "Orbit held frame");
    require(light(active, 180, 180) == 0 && light(active, 1, 1) == 0, "Orbit cutout and black backdrop");
    for (int k = 0; k < 720; ++k) {
        const auto theta = 2 * spectra::pi * k / 720;
        int peak = 0;
        for (int j = 36; j < 178; ++j) {
            int x = int(180 + j * std::cos(theta)), y = int(180 + j * std::sin(theta));
            peak = std::max(peak, light(active, x, y));
            require(active.getPixelAt(x, y) == held.getPixelAt(x, y), "hold drift");
        }
        require(peak > 350, "gap in Orbit edge");
    }
    s.stereoRibbons = false;
    require(total(paint(360)) != total(active), "stereo ribbons ignored");
    s.stereoRibbons = true;
    s.reducedMotion = true;
    const auto calm = paint(360);
    scene.motion.travel += 1.0;
    require(total(calm) == total(paint(360)), "reduced motion still rotates");
    scene.motion.travel -= 1.0;
    s.reducedMotion = false;
    s.signature = true;
    require(total(paint(360)) > total(active), "centre mark missing");
    s.signature = false;
    s.colour = 2;
    require(total(paint(360)) != total(active), "palette ignored");
    f = Frame{};
    const auto idle = paint(360);
    require(total(idle) < total(active) / 5, "lingering illumination");
    std::cout << "PASS Orbit 720 radial scans, clear centre, colour, held pixels and stream reset\n";
}
void checkNoGhosts() {
    Workspace w;
    w.orbitView = false;
    w.autoField = w.autoScope = false;
    w.gain = w.fieldGain = 1;
    w.glow = w.filament = 1;
    auto history = std::make_unique<VisualHistory>();
    Frame f;
    f.position = 800;
    f.stream = 1;
    f.waveL.fill(.5f);
    f.waveR.fill(-.5f);
    require(trace::scopePeak(f, trace::MidOnly) == 0, "mid did not cancel");
    f.waveR.fill(-.25f);
    require(trace::scopePeak(f, trace::MidOnly) == .125f && trace::scopePeak(f, trace::RightOnly) == .25f &&
                trace::scopePeak(f, trace::LeftOnly) == .5f,
            "wrong trace selection");
    auto render = [](Instrument& tile) {
        tile.setBounds(0, 0, 360, 240);
        Image im(Image::RGB, 360, 240, true, SoftwareImageType{});
        Graphics g(im);
        tile.paint(g);
        return im;
    };
    auto same = [](const Image& a, const Image& b) {
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt(x, y) != b.getPixelAt(x, y))
                    return false;
        return true;
    };
    Instrument scope(Scope, w, f, *history);
    Instrument field(Field, w, f, *history);
    for (int mode = 0; mode <= trace::MidOnly; ++mode) {
        w.scopeView = mode;
        auto im = render(scope);
        int runs = 0, thickness = 0;
        bool lit = false;
        for (int y = 58; y < 205; ++y) {
            const bool active = light(im, 185, y) > 365;
            if (active && !lit)
                ++runs;
            if (active)
                ++thickness;
            lit = active;
        }
        int expected = mode <= trace::Split ? 2 : 1;
        require(runs == expected && thickness <= 3 * expected, "extra or blurred trace");
    }
    w.scopeView = trace::Overlay;
    f.waveR = f.waveL;
    const auto mono = render(scope);
    w.scopeView = trace::LeftOnly;
    const auto left = render(scope);
    for (int y = 52; y < 210; ++y)
        require(mono.getPixelAt(110, y) == left.getPixelAt(110, y), "mono drawn twice");
    for (int i = 0; i < traceSize; ++i) {
        f.fieldL[i] = .3f * std::sin(i * .05f);
        f.fieldR[i] = .28f * std::cos(i * .09f);
    }
    auto shape = render(field);
    require(same(shape, render(field)), "held field changed");
    w.spread = 1;
    require(!same(shape, render(field)), "held field did not reproject");
    f.position += 800;
    f.waveL.fill(-.3f);
    f.fieldR = f.fieldL;
    Instrument freshScope(Scope, w, f, *history), freshField(Field, w, f, *history);
    require(same(render(scope), render(freshScope)) && same(render(field), render(freshField)),
            "old frame leaked into new trace");
    w.glow = 0;
    f.waveL.fill(0);
    f.fieldL.fill(0);
    f.fieldR.fill(0);
    f.stream++;
    auto dark = render(scope);
    w.glow = 1;
    require(same(dark, render(scope)), "silence excited the edge");
    std::cout << "PASS single frame, channel count and width, held redraw, no afterimage or doubled mono\n";
}
void checkSurface() {
    auto p = palette(0);
    Surface surface;
    Workspace w;
    auto plate = [&] {
        Image im(Image::RGB, 202, 80, true, SoftwareImageType{});
        Graphics g(im);
        surface.draw(g, im.getBounds(), w, p, Scope);
        return im;
    };
    auto stock = plate();
    require(light(stock, 10, 2) > light(stock, 10, 70), "panel shoulder lighting");
    require(light(stock, 201, 0) == 0 && light(stock, 100, 3) > 0, "machined corner coverage");
    w.finish = 0;
    auto plain = plate();
    require(plain.getPixelAt(90, 50) == p.panel && stock.getPixelAt(90, 50) != plain.getPixelAt(90, 50),
            "surface finish control");
}
} // namespace
int main() {
    ScopedJuceInitialiser_GUI initialise;
    try {
        checkSurface();
        checkTraceSensitivity();
        checkAutoAndHistory();
        checkPortraitLayout();
        checkAuroraSpectrum();
        checkCurves();
        checkNoGhosts();
        checkOrbitPixels();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
