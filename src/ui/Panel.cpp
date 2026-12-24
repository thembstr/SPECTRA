#include "Panel.h"
#include "Hud.h"
#include "PortraitLayout.h"
namespace spectra {
using namespace juce;
namespace {
template <class T, class Fn>
PopupMenu choice(std::initializer_list<std::pair<T, const char*>> items, T current, Fn set) {
    PopupMenu m;
    for (auto [value, name] : items) {
        m.addItem(name, true, value == current, [set, value] { set(value); });
    }
    return m;
}
void addFlag(PopupMenu& m, String name, bool current, std::function<void()> action) {
    m.addItem(name, true, current, std::move(action));
}
} // namespace
void Face::drawButtonBackground(Graphics& g, Button& b, const Colour&, bool hot, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(.8f);
    const bool on = b.getToggleState() || hot || down;
    const float opacity = down ? .24f : on ? .13f : .045f;
    auto frame = hudFrame(r, 6.f);
    g.setColour(p.panel.withAlpha(.88f));
    g.fillPath(frame);
    g.setGradientFill(ColourGradient(p.cyan.withAlpha(opacity), r.getTopLeft(),
                                     p.violet.withAlpha(opacity * .22f), r.getBottomRight(), false));
    g.fillPath(frame);
    g.setColour((on ? p.cyan : p.border).interpolatedWith(p.ice, on ? .24f : .08f));
    g.strokePath(frame, PathStrokeType(on ? 1.15f : .8f));
    g.setColour(p.cyan.withAlpha(on ? .95f : .36f));
    g.fillRect(r.getX() + 5, r.getBottom() - 2, std::max(0.f, std::min(r.getWidth() - 10, on ? 25.f : 8.f)), 1.2f);
}
void Face::drawButtonText(Graphics& g, TextButton& b, bool, bool) {
    textLine(g, b.getButtonText(), b.getLocalBounds().toFloat().reduced(5, 0), 13,
             b.getToggleState() ? p.cyan : p.ink, true, Justification::centred);
}
Font Face::getPopupMenuFont() { return hudFont(15.f); }
Panel::Panel(Workspace w, Controls c) : ws(std::move(w)), control(std::move(c)) {
    setLookAndFeel(&face);
    setWantsKeyboardFocus(true);
    for (int i = 0; i < ModuleCount; ++i) {
        tiles[i] = std::make_unique<Instrument>(i, ws, frame, history);
        addAndMakeVisible(*tiles[i]);
        tiles[i]->drag = [this](int id, const MouseEvent& e, int phase) { tileDrag(id, e, phase); };
        tiles[i]->zoom = [this](int id) {
            if (stage || (id == Field && ws.orbitView && focused < 0))
                setOrbitStage(!stage);
            else
                focusModule(focused == id ? -1 : id);
        };
        tiles[i]->scaleStep = [this](int id, int direction) { stepGain(id, direction); };
        tiles[i]->options = [this](int id) {
            if (stage) {
                auto m = orbitMenu();
                if (control.sources) {
                    PopupMenu sources;
                    control.sources(sources);
                    m.addSubMenu("Audio source", sources);
                }
                m.addItem(held ? "Resume   Space" : "Freeze   Space", [this] { toggleHold(); });
                m.addSeparator();
                m.addItem("Return to workspace   Esc", [this] { setOrbitStage(false); });
                showMenu(std::move(m), nullptr);
                return;
            }
            if (phoneView)
                return;
            PopupMenu m;
            auto name = (id == Field && ws.orbitView) ? "Orbit and correlation" : moduleNames[id];
            m.addItem(focused == id ? "Back to workspace   Esc" : "Enlarge " + String(name),
                      [this, id] { focusModule(focused == id ? -1 : id); });
            if (id == SpectrumView)
                m.addItem(referenceButton.getButtonText() + "   R", [this] { toggleReference(); });
            if (id == Scope || (id == Field && !ws.orbitView))
                addFlag(m, "Auto range", id == Field ? ws.autoField : ws.autoScope, [this, id] {
                    auto& enabled = id == Field ? ws.autoField : ws.autoScope;
                    enabled = !enabled;
                    commit();
                });
            addTraceMenus(m, id);
            m.addSeparator();
            m.addSubMenu("Analysis", analysisMenu());
            m.addSubMenu("Modules", moduleMenu());
            showMenu(std::move(m), nullptr);
        };
    }
    for (auto* b : {&sourceButton, &layoutButton, &holdButton, &settingsButton, &referenceButton})
        addAndMakeVisible(b);
    sourceButton.setTitle("Audio source");
    sourceButton.onClick = [this] {
        PopupMenu m;
        if (control.sources)
            control.sources(m);
        showMenu(std::move(m), &sourceButton);
    };
    layoutButton.setTitle("Workspace layout");
    layoutButton.onClick = [this] {
        if (focused >= 0)
            focusModule(-1);
        else
            showMenu(layoutMenu(), &layoutButton);
    };
    referenceButton.setTitle("Spectrum reference");
    referenceButton.onClick = [this] { toggleReference(); };
    updateReferenceButton();
    holdButton.setButtonText("Hold");
    holdButton.setTitle("Hold display");
    holdButton.onClick = [this] { toggleHold(); };
    settingsButton.setButtonText("Settings");
    settingsButton.onClick = [this] { openSettings(); };
    delta.reserve(1920);
    commit();
    clock.start(control.desktop);
}
Panel::~Panel() {
    clock.stop();
    PopupMenu::dismissAllActiveMenus();
    gl.detach();
    setLookAndFeel(nullptr);
}
void Panel::apply(Workspace w) {
    focused = -1;
    ws = std::move(w);
    commit();
}
void Panel::commit() {
    face.p = activePalette(ws);
    face.setColour(PopupMenu::backgroundColourId, face.p.panel);
    face.setColour(PopupMenu::textColourId, face.p.ink);
    face.setColour(PopupMenu::highlightedBackgroundColourId, face.p.grid);
    face.setColour(PopupMenu::highlightedTextColourId, face.p.cyan);

    sourceButton.setButtonText(control.source ? control.source() : "Input");
    ws.fps = boundFps(ws.fps);
    // Layered transparent windows require per-pixel software compositing on Windows.
    if (!ws.gpu)
        gpuUnavailable = false;
    bool useGL = ws.gpu && !gpuUnavailable && ws.opacity >= .999f;
    if (useGL != glAttached) {
        if (useGL) {
            gl.setComponentPaintingEnabled(true);
            gl.setContinuousRepainting(false);
            gl.attachTo(*this);
        } else
            gl.detach();
        glAttached = useGL;
    }
    setOpaque(ws.opacity >= .999f);
    if (control.changed)
        control.changed(ws);
    resized();
    repaint();
}
void Panel::setOrbitStage(bool enabled) {
    if (stage == enabled)
        return;
    stage = enabled;
    tiles[Field]->stage = enabled;
    if (control.orbitWindow)
        control.orbitWindow(enabled);
    dragId = hoverId = -1;
    dragging = dragResize = false;
    resized();
    repaint();
    if (isShowing())
        grabKeyboardFocus();
}
void Panel::setPhoneView(bool enabled) {
    if (phoneView == enabled)
        return;
    phoneView = enabled;
    for (auto& t : tiles)
        t->recording = enabled;
    if (phoneView) {
        dragId = hoverId = -1;
        dragging = dragResize = false;
    }
    resized();
    repaint();
    if (isShowing())
        grabKeyboardFocus();
}
void Panel::clearHistory() {
    history.clear();
    frame = Frame{};
    cursor = previewCursor = 0;
    previousStore = nullptr;
    tiles[Scope]->resetBeam();
    tiles[Field]->resetBeam();
    live = false;
    lastData = 0;
}
void Panel::focusModule(int id) {
    if (phoneView || (id >= 0 && (id >= ModuleCount || !ws.visible[id])))
        return;
    focused = id;
    dragId = hoverId = -1;
    dragging = dragResize = false;
    resized();
    repaint();
    if (isShowing())
        grabKeyboardFocus();
}
void Panel::stepGain(int id, int direction) {
    if (id == Field && (ws.orbitView || stage) && direction) {
        ws.ring.sensitivity = std::clamp(ws.ring.sensitivity + 3.f * direction, -18.f, 30.f);
        commit();
        return;
    }
    if (phoneView || (id != Scope && id != Field) || !direction)
        return;
    auto& automatic = id == Field ? ws.autoField : ws.autoScope;
    auto& fixed = id == Field ? ws.fieldGain : ws.gain;
    const float exponent = std::log2(automatic ? tiles[id]->displayedGain() : fixed);
    const auto next = direction > 0 ? std::floor(exponent + .0001f) + 1 : std::ceil(exponent - .0001f) - 1;
    fixed = std::clamp(std::exp2(next), trace::minGain, trace::maxGain);
    automatic = false;
    commit();
    notify(String(moduleNames[id]) + "  /  " +
           String(fixed, fixed < .5f ? 2
                         : fixed < 1 ? 1
                                     : 0) +
           "x    /    G for auto range");
}
void Panel::updateReferenceButton() {
    const bool active = tiles[SpectrumView]->reference.rate > 0;
    referenceButton.setButtonText(active ? "Clear ref" : "Capture ref");
    referenceButton.setToggleState(active, dontSendNotification);
}
void Panel::toggleReference() {
    auto& ref = tiles[SpectrumView]->reference;
    if (ref.rate > 0) {
        ref.clear();
        notify("Spectrum reference cleared");
    } else if (ref.capture(frame)) {
        notify("Reference captured    /    Hover over Spectrum for the difference in dB");
    } else {
        notify("Play audio to capture a spectrum reference");
    }
    updateReferenceButton();
}
void Panel::toggleHold() {
    held = !held;
    holdButton.setToggleState(held, dontSendNotification);
    holdButton.setButtonText(held ? "Held" : "Hold");
    repaint();
}
void Panel::notify(String s) {
    toast = std::move(s);
    toastUntil = Time::getMillisecondCounterHiRes() + 4000;
    repaint();
}
int Panel::animate() {
    if (!isShowing()) {
        lastTick = rateStart = 0;
        updates = 0;
        displayBudget.reset();
        return 15;
    }
    timerCallback();
    if (held || !live)
        return std::min(ws.fps, 30);
    // Never redraw digital silence hundreds of times a second. The meters
    // still receive every complete history row on their next observation.
    if (frame.peak[0] > -95 || frame.peak[1] > -95 || frame.bassFast > .00001f)
        lastAudible = lastTick;
    if (lastTick - lastAudible > 1800.)
        return std::min(ws.fps, 30);
    return displayBudget.rate();
}
void Panel::timerCallback() {
    if (!isShowing())
        return;
    const double now = Time::getMillisecondCounterHiRes();
    const auto elapsedSeconds = uint64_t(frame.position / frame.rate);
    const bool wasLive = live, wasReduced = degraded;
    const auto oldRate = frame.rate;
    const auto oldFFT = frame.fft;
    const auto oldDrops = frame.dropped;
    const auto oldChannels = frame.channels;
    bool dirty = false, onlyPreview = false;
    const bool expired = toastUntil > lastTick && toastUntil <= now;
    if (glAttached && gl.getRawContext() == nullptr) {
        if (noContextSince == 0)
            noContextSince = now;
        if (now - noContextSince > 2200) {
            gpuUnavailable = true;
            gl.detach();
            glAttached = false;
            noContextSince = 0;
            dirty = true;
            notify("OpenGL unavailable / software renderer");
        }
    } else
        noContextSince = 0;
    const bool active = lastTick > 0 && live && !held && now - lastAudible < 1800.;
    displayBudget.observe(ws.fps, ws.adaptive, active, now);
    degraded = displayBudget.reducedEffects();
    lastTick = now;
    auto& store = control.feed();
    if (previousStore != &store) {
        dirty = true;
        clearHistory();
        previousStore = &store;
    }
    if (!held) {
        Frame next;
        if (store.read(cursor, next, &delta, ws.fps > 60 ? &previewCursor : nullptr)) {
            onlyPreview =
                delta.empty() && next.position && frame.stream == next.stream && frame.rate == next.rate;
            ++updates;
            dirty = true;
            if (next.stream != frame.stream || next.rate != frame.rate || next.position < frame.position)
                history.clear();

            frame = next;
            auto& ref = tiles[SpectrumView]->reference;
            if (ref.rate > 0 && frame.position && !ref.matches(frame)) {
                ref.clear();
                updateReferenceButton();
                notify("Spectrum reference cleared    /    FFT or sample rate changed");
            }
            if (!delta.empty())
                history.update(delta, ws, face.p, frame.rate, tiles[Waterfall]->isVisible());
            lastData = now;
            live = frame.position > 0;
        } else if (live && now - lastData > 400) {
            dirty = true;
            live = false;
            auto past = frame;
            frame = Frame{};
            frame.rate = past.rate;
            frame.fft = past.fft;
            frame.channels = past.channels;
            frame.stream = past.stream;
            frame.position = past.position;
            frame.integrated = past.integrated;
            frame.maxTruePeak = past.maxTruePeak;
            frame.clips = past.clips;
            frame.dropped = past.dropped;
            tiles[Scope]->resetBeam();
            tiles[Field]->resetBeam();
        }
    }
    if (tiles[Waterfall]->isVisible() && history.needsColour(ws)) {
        history.update({}, ws, face.p, frame.rate);
        tiles[Waterfall]->repaint();
    }
    for (auto& tile : tiles)
        tile->coarse = degraded;
    if (now >= sourceUpdate) {
        sourceButton.setButtonText(control.source ? control.source() : "Input");
        sourceUpdate = now + 200;
    }
    const bool tickRate = now - rateStart >= 1000;
    if (tickRate) {
        visualRate = rateStart > 0 ? roundToInt(1000. * updates / (now - rateStart)) : 0;
        rateStart = now;
        updates = 0;
    }
    if (stage) {
        if (dirty || wasReduced != degraded)
            tiles[Field]->repaint();
        return;
    }
    const int top = phoneView ? getHeight() / 13 : getHeight() < 170 ? 34 : 46;
    const int foot = phoneView ? 0 : getHeight() < 160 ? 15 : 22;
    if (dirty && onlyPreview && wasReduced == degraded) {
        for (auto id : {Scope, Field, Loudness, VU})
            if (tiles[id]->isVisible())
                tiles[id]->repaint();
    } else if (dirty)
        repaint(0, top, getWidth(), std::max(0, getHeight() - top - foot));
    if (!phoneView && wasLive != live)
        repaint(0, 0, getWidth(), top);
    if (!phoneView && (tickRate || expired || elapsedSeconds != uint64_t(frame.position / frame.rate) ||
                       oldFFT != frame.fft || oldRate != frame.rate || oldDrops != frame.dropped ||
                       oldChannels != frame.channels || wasReduced != degraded))
        repaint(0, getHeight() - foot, getWidth(), foot);
}
void Panel::resized() {
    if (stage) {
        for (auto* b : {&settingsButton, &holdButton, &layoutButton, &sourceButton, &referenceButton})
            b->setVisible(false);
        for (auto& t : tiles)
            t->setVisible(t->id == Field);
        tiles[Field]->setBounds(getLocalBounds());
        return;
    }
    if (phoneView) {
        for (auto* b : {&settingsButton, &holdButton, &layoutButton, &sourceButton, &referenceButton})
            b->setVisible(false);
        constexpr std::array<int, 5> modules{Scope, SpectrumView, Field, Loudness, Waterfall};
        for (auto& t : tiles)
            t->setVisible(std::find(modules.begin(), modules.end(), t->id) != modules.end());
        const auto boxes = portrait::instruments(getWidth(), getHeight());
        for (size_t i = 0; i < modules.size(); ++i) {
            const auto& r = boxes[i];
            tiles[modules[i]]->setBounds(r.x, r.y, r.w, r.h);
        }
        return;
    }
    if (focused >= 0 && !ws.visible[focused])
        focused = -1;
    layoutButton.setButtonText(focused >= 0 ? "Back" : layoutNames[ws.layout]);
    const int W = getWidth(), H = getHeight(), header = H < 170 ? 34 : 46, foot = H < 160 ? 15 : 22;
    int right = W - 10;
    for (auto* b : {&settingsButton, &holdButton, &layoutButton, &sourceButton, &referenceButton}) {
        int width = b == &sourceButton     ? std::clamp(W / 7, 70, 175)
                    : b == &settingsButton ? 68
                    : b == &layoutButton   ? 64
                                           : 48;
        if (b == &referenceButton)
            width = W >= 840 && ws.visible[SpectrumView] && (focused < 0 || focused == SpectrumView) ? 84 : 0;
        if (W < 490 && b == &sourceButton)
            width = 0;
        if (W < 355 && b == &layoutButton)
            width = 0;
        b->setVisible(width > 0);
        right -= width;
        b->setBounds(right, (header - 25) / 2, width, 25);
        if (width)
            right -= 5;
    }
    Rectangle<int> area(8, header, W - 16, std::max(0, H - header - foot));
    if (focused >= 0) {
        for (auto& t : tiles)
            t->setVisible(t->id == focused);
        tiles[focused]->setBounds(area);
        return;
    }
    std::vector<int> ids;
    for (int id : ws.order) {
        tiles[id]->setVisible(ws.visible[id]);
        if (ws.visible[id])
            ids.push_back(id);
    }
    auto row = [&](Rectangle<int> r, size_t a, size_t end, bool vertical) {
        float sum = 0;
        for (size_t i = a; i < end; ++i)
            sum += ws.weight[ids[i]];
        if (sum <= 0)
            return;
        int total = (vertical ? r.getHeight() : r.getWidth()) - ws.gap * (int(end - a) - 1);
        int assigned = 0;
        float weights = 0;
        for (size_t i = a; i < end; ++i) {
            weights += ws.weight[ids[i]];
            int target = int(std::round(total * weights / sum));
            int k = std::max(0, target - assigned);
            assigned = target;
            tiles[ids[i]]->setBounds(vertical ? r.removeFromTop(k) : r.removeFromLeft(k));
            if (vertical)
                r.removeFromTop(ws.gap);
            else
                r.removeFromLeft(ws.gap);
        }
    };
    if (ws.layout == 0 && ids.size() > 2) {
        size_t middle = (ids.size() + 1) / 2;
        auto top = area.removeFromTop((area.getHeight() - ws.gap) / 2);
        area.removeFromTop(ws.gap);
        row(top, 0, middle, false);
        row(area, middle, ids.size(), false);
    } else
        row(area, 0, ids.size(), ws.layout == 2);
}
void Panel::paint(Graphics& g) {
    if (stage) {
        g.fillAll(Colours::black.withAlpha(ws.opacity));
        return;
    }
    auto p = face.p;
    auto b = getLocalBounds().toFloat();
    chassis.draw(g, getLocalBounds(), ws, p, -1);
    const int header = phoneView ? getHeight() / 13 : getHeight() < 170 ? 34 : 46;
    const int bottom = getHeight() - (getHeight() < 160 ? 15 : 22);
    const auto clip = g.getClipBounds();
    if (clip.getY() >= header && (phoneView || clip.getBottom() <= bottom))
        return;
    const float h = header * .49f, x = 15, y = (header - h) / 2;
    Path mark;
    const float ratios[] = {.47f, .82f, 1.f, .70f, .37f};
    for (int i = 0; i < 5; ++i) {
        const float length = h * ratios[i], a = x + 2.5f + 4.3f * i;
        mark.startNewSubPath(a - length * .175f, y + (h + length) * .5f);
        mark.lineTo(a + length * .175f, y + (h - length) * .5f);
    }
    ColourGradient logo(p.cyan, x, y, p.flare, x + 20, y + h, false);
    logo.addColour(.42, p.ice);
    logo.addColour(.71, p.violet);
    g.setGradientFill(logo);
    g.strokePath(mark, PathStrokeType(2.65f, PathStrokeType::curved, PathStrokeType::rounded));

    // A segmented structural rail, not a new animated effect.
    const float railY = float(header) - 1.5f;
    g.setColour(p.border.withAlpha(.86f));
    g.fillRect(10.f, railY, std::max(0.f, b.getWidth() - 20.f), .7f);
    g.setGradientFill(ColourGradient(p.cyan.withAlpha(.94f), 10.f, railY,
                                     p.violet.withAlpha(.45f), 158.f, railY, false));
    g.fillRect(10.f, railY - 1.f, std::min(148.f, std::max(0.f, b.getWidth() - 20.f)), 1.8f);
    if (getWidth() > 230)
        for (int i = 0; i < 5; ++i) {
            g.setColour(p.ice.withAlpha(i < 2 ? .46f : .18f));
            g.drawLine(167.f + 6.f * i, railY, 170.f + 6.f * i, railY - 3.f, .85f);
        }

    if (phoneView || getWidth() >= 290) {
        g.setColour(p.ink);
        g.setFont(hudFont(header < 40 ? 19.f : 23.f, true).withExtraKerningFactor(.085f));
        const float titleH = header < 40 ? float(header) : float(header) * .67f;
        g.drawFittedText("SPECTRA", Rectangle<int>(47, header < 40 ? 0 : 2, 121, int(titleH)),
                         Justification::centredLeft, 1, .83f);
        if (header >= 40)
            caption(g, "AUDIO // TELEMETRY", {47.f, titleH - 2.f, 123.f, float(header) - titleH - 1.f},
                    p.dim.withAlpha(.82f), 8.2f);
    }
    if (phoneView) {
        if (getWidth() > 300) {
            auto mode = Box(b.getWidth() - 129.f, 0.f, 107.f, float(header));
            textLine(g, "PORTRAIT / 9:16", mode, 10.f, p.dim, false, Justification::centredRight, true);
        }
        return;
    }
    // Reserve the exact space available before the first visible control.
    int buttonStart = getWidth();
    for (auto* button : {&settingsButton, &holdButton, &layoutButton, &sourceButton, &referenceButton})
        if (button->isVisible())
            buttonStart = std::min(buttonStart, button->getX());
    if (buttonStart > 304) {
        auto status = Box(179.f, 7.f, std::min(145.f, float(buttonStart - 190)), float(header) - 14.f);
        const auto state = held ? p.amber : live ? p.cyan : p.dim;
        auto frame = hudFrame(status, 5.f);
        g.setColour(p.panel.withAlpha(.68f));
        g.fillPath(frame);
        g.setColour(state.withAlpha(.35f));
        g.strokePath(frame, PathStrokeType(.8f));
        g.setColour(state);
        g.fillRect(status.getX() + 6.f, status.getCentreY() - 2.3f, 4.6f, 4.6f);
        caption(g, held ? "Display held" : live ? "Live input" : "Awaiting audio",
                status.withTrimmedLeft(17.f).withTrimmedRight(5.f), state.interpolatedWith(p.ink, .32f), 10.f);
    }
    float fy = b.getHeight() - (getHeight() < 160 ? 15 : 22);
    auto time = String(int(frame.position / frame.rate) / 60).paddedLeft('0', 2) + ":" +
                String(int(frame.position / frame.rate) % 60).paddedLeft('0', 2);
    String info = String(frame.rate / 1000, frame.rate == 44100 ? 1 : 0) + " kHz    /    " +
                  (frame.channels == 1 ? "MONO" : "STEREO") + "    /    " + String(frame.fft) + " FFT";
    if (frame.dropped)
        info += "    /    " + String(static_cast<int64>(frame.dropped)) + " samples missed";
    g.setColour(p.border.withAlpha(.85f));
    g.fillRect(10.f, fy, std::max(0.f, b.getWidth() - 20.f), .75f);
    g.setColour(p.ice.withAlpha(.78f));
    g.fillRect(10.f, fy + 4.f, 2.f, std::max(0.f, b.getHeight() - fy - 8.f));
    textLine(g, toastUntil > lastTick ? toast : info, {18, fy, b.getWidth() * .63f, b.getHeight() - fy}, 10,
             p.dim, false, Justification::centredLeft, true);
    String status = String(themeNames[ws.theme]) + "    /    " + time;
    if (degraded)
        status = "Reduced FX    /    " + String(displayBudget.rate()) + " Hz cap    /    " + time;
    if (getWidth() > 680)
        status = String(visualRate) + " Hz live   /   " + String(ws.fps) + " fps max   /   " + status;
    textLine(g, status, {b.getWidth() * .66f, fy, b.getWidth() * .34f - 12, b.getHeight() - fy}, 10, p.dim,
             false, Justification::centredRight, true);
}
void Panel::mouseDown(const MouseEvent& e) {
    if (phoneView && e.mods.isPopupMenu()) {
        openSettings();
        return;
    }
    if (e.y < (phoneView ? getHeight() / 13 : 46) && control.move)
        control.move(e, true);
}
void Panel::mouseDrag(const MouseEvent& e) {
    if (e.getMouseDownY() < (phoneView ? getHeight() / 13 : 46) && control.move)
        control.move(e, false);
}
void Panel::openCaptureMenu() {
    PopupMenu menu, sources;
    const bool current = live && Time::getMillisecondCounterHiRes() - lastData <= 400.;
    const bool silent = frame.peak[0] <= -95.f && frame.peak[1] <= -95.f;
    menu.addSectionHeader(control.source ? control.source() : String("Input"));
    menu.addSectionHeader(held ? "Display held" : !current ? "Waiting for data" :
                          silent ? "Receiving silence" : "Signal present");
    menu.addItem(held ? "Resume    Space" : "Hold    Space", [this] { toggleHold(); });
    if (control.sources) {
        control.sources(sources);
        menu.addSubMenu("Audio source", sources);
    }
    control.capture(menu);
    showMenu(std::move(menu), nullptr);
}
bool Panel::keyPressed(const KeyPress& k) {
    if (control.capture && !k.getModifiers().isAnyModifierKeyDown() &&
        (k.getKeyCode() == 'C' || k.getTextCharacter() == 'c')) {
        openCaptureMenu();
        return true;
    }
    if (!k.getModifiers().isAnyModifierKeyDown()) {
        if (k.getKeyCode() == 'O' || k.getTextCharacter() == 'o' ||
            (stage && k.getKeyCode() == KeyPress::escapeKey)) {
            setOrbitStage(!stage);
            return true;
        }
        if (k.getKeyCode() == 'V' || k.getTextCharacter() == 'v') {
            if (stage) {
                setOrbitStage(false);
                ws.orbitView = false;
            } else
                ws.orbitView = !ws.orbitView;
            commit();
            return true;
        }
    }
    if (stage && k == KeyPress::spaceKey) {
        toggleHold();
        return true;
    }
    if (stage && k.getTextCharacter() == ',') {
        openSettings();
        return true;
    }
    if (stage && !(k.getTextCharacter() == 'p' || k.getTextCharacter() == 'P'))
        return false;
    if (control.togglePhoneView &&
        ((phoneView && k.getKeyCode() == KeyPress::escapeKey) ||
         ((k.getTextCharacter() == 'p' || k.getTextCharacter() == 'P') && !k.getModifiers().isCommandDown() &&
          !k.getModifiers().isCtrlDown() && !k.getModifiers().isAltDown()))) {
        control.togglePhoneView();
        return true;
    }
    if (!phoneView && !k.getModifiers().isAnyModifierKeyDown()) {
        if (focused >= 0) {
            if (k.getKeyCode() == KeyPress::escapeKey) {
                focusModule(-1);
                return true;
            }
            if (k.getKeyCode() == KeyPress::leftKey || k.getKeyCode() == KeyPress::rightKey) {
                int index = int(std::find(ws.order.begin(), ws.order.end(), focused) - ws.order.begin());
                const int step = k.getKeyCode() == KeyPress::rightKey ? 1 : -1;
                do {
                    index = (index + step + ModuleCount) % ModuleCount;
                } while (!ws.visible[ws.order[index]]);
                focusModule(ws.order[index]);
                return true;
            }
        }
        if ((k.getKeyCode() == 'R' || k.getTextCharacter() == 'r') && ws.visible[SpectrumView]) {
            toggleReference();
            return true;
        }
        if (k.getKeyCode() == 'G' || k.getTextCharacter() == 'g') {
            ws.autoScope = ws.autoField = true;
            commit();
            notify("Auto range enabled    /    Oscilloscope and stereo field");
            return true;
        }
    }
    if (k == KeyPress::spaceKey) {
        toggleHold();
        return true;
    }
    if (k.getTextCharacter() == ',') {
        openSettings();
        return true;
    }
    return false;
}
void Panel::tileDrag(int id, const MouseEvent& e, int phase) {
    if (stage) {
        if (control.move && phase != 2)
            control.move(e, phase == 0);
        return;
    }
    if (phoneView || focused >= 0)
        return;
    auto& tile = *tiles[id];
    bool vertical = ws.layout == 2;
    if (phase == 0) {
        dragResize = vertical ? e.y >= tile.getHeight() - 7 : e.x >= tile.getWidth() - 7;
        dragId = (dragResize || e.y < 34) ? id : -1;
        dragging = false;
        startWeight = ws.weight[id];
        dragSize = vertical ? tile.getHeight() : tile.getWidth();
        neighbour = -1;
        Rectangle<int> b = tile.getBounds();
        int nearest = INT_MAX;
        for (auto& other : tiles)
            if (other->id != id && other->isVisible()) {
                auto r = other->getBounds();
                int distance = vertical ? r.getY() - b.getBottom() : r.getX() - b.getRight();
                if (distance >= 0 && distance < nearest && (vertical || b.getY() == r.getY())) {
                    nearest = distance;
                    neighbour = other->id;
                }
            }
        if (neighbour >= 0)
            neighbourWeight = ws.weight[neighbour];
        return;
    }
    if (dragId != id)
        return;
    if (phase == 1) {
        dragging |= e.getDistanceFromDragStart() > 4;
        if (!dragging)
            return;
        if (dragResize && neighbour >= 0) {
            int d = vertical ? e.getDistanceFromDragStartY() : e.getDistanceFromDragStartX();
            float sum = startWeight + neighbourWeight;
            ws.weight[id] = std::clamp(startWeight * (1 + float(d) / std::max(1, dragSize)),
                                       std::max(.4f, sum - 4), std::min(4.f, sum - .4f));
            ws.weight[neighbour] = sum - ws.weight[id];
            resized();
        } else {
            hoverId = -1;
            auto pt = getLocalPoint(&tile, e.getPosition());
            for (auto& other : tiles)
                if (other->isVisible() && other->getBounds().contains(pt))
                    hoverId = other->id;
        }
    } else {
        if (dragging && !dragResize && hoverId >= 0 && hoverId != id) {
            auto a = std::find(ws.order.begin(), ws.order.end(), id),
                 b = std::find(ws.order.begin(), ws.order.end(), hoverId);
            if (a < b)
                std::rotate(a, a + 1, b + 1);
            else
                std::rotate(b, a, a + 1);
        }
        if (dragging)
            commit();
        dragId = hoverId = -1;
        dragging = false;
    }
}
void Panel::showMenu(PopupMenu m, Component* anchor) {
    auto opts = PopupMenu::Options().withTargetComponent(anchor ? anchor : this);
    if (!anchor)
        opts = opts.withTargetScreenArea(Rectangle<int>(1, 1).withPosition(Desktop::getMousePosition()));
    m.setLookAndFeel(&face);
    m.showMenuAsync(opts);
}
PopupMenu Panel::layoutMenu() {
    auto menu = choice<int>({{0, "Studio grid"}, {1, "Horizontal strip"}, {2, "Vertical column"}}, ws.layout,
                            [this](int v) {
                                focused = -1;
                                ws.layout = v;
                                commit();
                            });
    if (control.togglePhoneView) {
        menu.addSeparator();
        menu.addItem("Phone view (9:16)   P", true, phoneView, control.togglePhoneView);
    }
    return menu;
}
PopupMenu Panel::moduleMenu() {
    PopupMenu m;
    for (int i = 0; i < ModuleCount; ++i) {
        bool sole = ws.visible[i] && std::count(ws.visible.begin(), ws.visible.end(), true) == 1;
        m.addItem(moduleNames[i], !sole, ws.visible[i], [this, i] {
            ws.visible[i] = !ws.visible[i];
            commit();
        });
    }
    return m;
}
PopupMenu Panel::appearanceMenu() {
    PopupMenu m, themes;
    for (int i = 0; i < 5; ++i)
        themes.addItem(themeNames[i], true, ws.theme == i, [this, i] {
            ws.chooseTheme(i);
            commit();
        });
    m.addSubMenu("Theme", themes);
    m.addSubMenu("Orbit palette", colourMenu());
    m.addSubMenu("Trace accent",
                 choice<int>({{0, "Theme default"}, {1, "Ice"}, {2, "Ultraviolet"}, {3, "Amber"}}, ws.accent,
                             [this](int v) {
                                 ws.accent = v;
                                 commit();
                             }));
    m.addSubMenu("Module spacing",
                 choice<int>({{3, "Tight"}, {6, "Standard"}, {12, "Wide"}}, ws.gap, [this](int v) {
                     ws.gap = v;
                     commit();
                 }));
    auto fx = [this](float Workspace::* field) {
        return choice<float>({{0, "Off"}, {.2f, "Subtle"}, {.5f, "Medium"}, {1, "Full"}}, ws.*field,
                             [this, field](float v) {
                                 ws.*field = v;
                                 commit();
                             });
    };
    m.addSubMenu("Sky and glass", fx(&Workspace::finish));
    m.addSubMenu("Trace highlights", fx(&Workspace::filament));
    m.addSubMenu("Trace bloom", fx(&Workspace::glow));
    m.addSubMenu("Bass illumination", fx(&Workspace::bassLight));
    m.addSubMenu("Onset pulses", fx(&Workspace::pulse));
    m.addSubMenu("Treble detail", fx(&Workspace::detail));
    m.addSubMenu("Stereo width response", fx(&Workspace::spatial));
    return m;
}
PopupMenu Panel::colourMenu() {
    return choice<int>(
        {{0, "Ion   /   Cyan to violet"}, {1, "Lagoon"}, {2, "Solar"}, {3, "Silver"}, {4, "Acid"}},
        ws.ring.colour, [this](int v) {
            ws.ring.colour = v;
            commit();
        });
}
PopupMenu Panel::orbitMenu() {
    PopupMenu m;
    auto slider = [this](float orbit::Settings::* field) {
        return choice<float>({{0, "Off"}, {.4f, "Gentle"}, {.7f, "Medium"}, {1, "Full"}, {1.5f, "Intense"}},
                             ws.ring.*field, [this, field](float v) {
                                 ws.ring.*field = v;
                                 commit();
                             });
    };
    m.addSubMenu("Colour", colourMenu());
    m.addSubMenu("Sensitivity", choice<float>({{-12, "-12 dB"},
                                               {-6, "-6 dB"},
                                               {0, "0 dB"},
                                               {6, "+6 dB"},
                                               {12, "+12 dB"},
                                               {18, "+18 dB"},
                                               {24, "+24 dB"},
                                               {30, "+30 dB"}},
                                              ws.ring.sensitivity, [this](float v) {
                                                  ws.ring.sensitivity = v;
                                                  commit();
                                              }));
    m.addSubMenu("Wobble depth", slider(&orbit::Settings::depth));
    m.addSubMenu("Bass pulse", slider(&orbit::Settings::bass));
    m.addSubMenu("Treble ripples", slider(&orbit::Settings::detail));
    m.addSubMenu("Ribbon texture",
                 choice<float>({{0, "Off"}, {.4f, "Subtle"}, {1, "Full"}}, ws.ring.silk, [this](float v) {
                     ws.ring.silk = v;
                     commit();
                 }));
    m.addSubMenu("Sparks", choice<float>({{0, "Off"}, {.35f, "Subtle"}, {.7f, "Medium"}, {1, "Full"}},
                                         ws.ring.sparks, [this](float v) {
                                             ws.ring.sparks = v;
                                             commit();
                                         }));
    addFlag(m, "Black background", ws.ring.black, [this] {
        ws.ring.black = !ws.ring.black;
        commit();
    });
    addFlag(m, "Centre mark", ws.ring.signature, [this] {
        ws.ring.signature = !ws.ring.signature;
        commit();
    });
    m.addItem("Reset Orbit", [this] {
        ws.ring = {};
        commit();
    });
    return m;
}
void Panel::addTraceMenus(PopupMenu& menu, int module) {
    if (module == Field) {
        menu.addItem("Orbit only   O", [this] { setOrbitStage(true); });
        menu.addItem(ws.orbitView ? "Switch to vectorscope   V" : "Switch to Orbit   V", [this] {
            ws.orbitView = !ws.orbitView;
            commit();
        });
        menu.addSubMenu("Orbit settings", orbitMenu());
        if (ws.orbitView)
            return;
        menu.addSubMenu(
            "Horizontal spread",
            choice<float>(
                {{1, "1x  /  true scale"}, {1.5f, "1.5x"}, {2, "2x"}, {2.5f, "2.5x"}, {3, "3x"}, {4, "4x"}},
                ws.spread, [this](float v) {
                    ws.spread = v;
                    commit();
                }));
        menu.addSubMenu("Curve smoothing",
                        choice<int>({{0, "Minimal"}, {1, "Light"}, {2, "Smooth"}, {3, "Extra smooth"}},
                                    ws.curve, [this](int v) {
                                        ws.curve = v;
                                        commit();
                                    }));
        menu.addSubMenu("Trace duration",
                        choice<int>({{6, "6 ms"}, {12, "12 ms"}, {24, "24 ms"}}, ws.fieldMs, [this](int v) {
                            ws.fieldMs = v;
                            commit();
                        }));
    } else if (module == Scope) {
        menu.addSubMenu("Channels", choice<int>({{trace::Overlay, "Overlay L + R"},
                                                 {trace::Split, "Split L / R"},
                                                 {trace::LeftOnly, "Left only"},
                                                 {trace::RightOnly, "Right only"},
                                                 {trace::MidOnly, "Mid only  /  (L + R) / 2"}},
                                                ws.scopeView, [this](int v) {
                                                    ws.scopeView = v;
                                                    commit();
                                                }));
    }
}
PopupMenu Panel::analysisMenu() {
    PopupMenu menu, spectrum, osc, field, vu, water, bass;
    auto gainMenu = [this](float Workspace::* member) {
        return choice<float>({{.25f, "0.25x"},
                              {.5f, "0.5x"},
                              {1, "1x"},
                              {2, "2x"},
                              {4, "4x"},
                              {8, "8x"},
                              {16, "16x"},
                              {32, "32x"}},
                             (member == &Workspace::gain ? ws.autoScope : ws.autoField) ? 0.f : ws.*member,
                             [this, member](float v) {
                                 (member == &Workspace::gain ? ws.autoScope : ws.autoField) = false;
                                 ws.*member = v;
                                 commit();
                             });
    };
    const bool local = !(control.remoteMeasurements && control.remoteMeasurements());
    if (!local)
        menu.addSectionHeader("FFT, trigger and onsets follow the sending insert");
    spectrum.addItem(referenceButton.getButtonText() + "   R", [this] { toggleReference(); });
    spectrum.addSubMenu(
        "FFT samples",
        choice<int>({{1024, "1024"}, {2048, "2048"}, {4096, "4096"}, {8192, "8192"}, {16384, "16384"}},
                    ws.dsp.fft,
                    [this](int v) {
                        ws.dsp.fft = v;
                        commit();
                    }),
        local);
    spectrum.addSubMenu(
        "Frequency smoothing",
        choice<float>({{0, "None"}, {.125f, "1/8 octave"}, {.33333f, "1/3 octave"}, {1, "1 octave"}},
                      ws.dsp.smoothOctaves,
                      [this](float v) {
                          ws.dsp.smoothOctaves = v;
                          commit();
                      }),
        local);
    spectrum.addSubMenu("Attack",
                        choice<float>({{8, "8 ms"}, {28, "28 ms"}, {75, "75 ms"}}, ws.dsp.attackMs,
                                      [this](float v) {
                                          ws.dsp.attackMs = v;
                                          commit();
                                      }),
                        local);
    spectrum.addSubMenu("Release",
                        choice<float>({{90, "90 ms"}, {220, "220 ms"}, {600, "600 ms"}}, ws.dsp.releaseMs,
                                      [this](float v) {
                                          ws.dsp.releaseMs = v;
                                          commit();
                                      }),
                        local);
    spectrum.addSubMenu("Visual style", choice<bool>({{true, "Aurora"}, {false, "Precision"}},
                                                     ws.auroraSpectrum, [this](bool v) {
                                                         ws.auroraSpectrum = v;
                                                         commit();
                                                     }));
    addFlag(spectrum, "Frequency labels", ws.labels, [this] {
        ws.labels = !ws.labels;
        commit();
    });
    addFlag(spectrum, "Peak holds", ws.peakHold, [this] {
        ws.peakHold = !ws.peakHold;
        commit();
    });
    osc.addSubMenu("Timebase",
                   choice<float>({{4, "4 ms"}, {12, "12 ms"}, {30, "30 ms"}, {80, "80 ms"}}, ws.dsp.scopeMs,
                                 [this](float v) {
                                     ws.dsp.scopeMs = v;
                                     commit();
                                 }),
                   local);
    addFlag(osc, "Auto range", ws.autoScope, [this] {
        ws.autoScope = !ws.autoScope;
        commit();
    });
    if (!ws.orbitView) {
        addFlag(field, "Auto range", ws.autoField, [this] {
            ws.autoField = !ws.autoField;
            commit();
        });
        addFlag(field, "Directional energy ring", ws.directionRing, [this] {
            ws.directionRing = !ws.directionRing;
            commit();
        });
        field.addSubMenu("Fixed display gain", gainMenu(&Workspace::fieldGain));
    }
    osc.addSubMenu("Fixed display gain", gainMenu(&Workspace::gain));
    addTraceMenus(osc, Scope);
    addTraceMenus(field, Field);
    osc.addItem("Rising zero-crossing trigger", local, ws.dsp.trigger, [this] {
        ws.dsp.trigger = !ws.dsp.trigger;
        commit();
    });
    osc.addItem("Sync to host 1/32 note", local, ws.dsp.beatSync, [this] {
        ws.dsp.beatSync = !ws.dsp.beatSync;
        commit();
    });
    water.addSubMenu("History",
                     choice<int>({{3, "3 seconds"}, {8, "8 seconds"}, {16, "16 seconds"}, {24, "24 seconds"}},
                                 ws.waterSeconds, [this](int v) {
                                     ws.waterSeconds = v;
                                     commit();
                                 }));
    water.addSubMenu("Frequency rows",
                     choice<int>({{64, "64"}, {120, "120"}, {240, "240"}}, ws.waterBins, [this](int v) {
                         ws.waterBins = v;
                         commit();
                     }));
    water.addSubMenu("Noise floor", choice<int>({{-60, "-60 dBFS"}, {-84, "-84 dBFS"}, {-96, "-96 dBFS"}},
                                                ws.waterFloor, [this](int v) {
                                                    ws.waterFloor = v;
                                                    commit();
                                                }));
    vu.addSubMenu("0 VU calibration (RMS)",
                  choice<float>({{-20, "-20 dBFS"}, {-18, "-18 dBFS"}, {-14, "-14 dBFS"}, {-12, "-12 dBFS"}},
                                ws.cal, [this](float v) {
                                    ws.cal = v;
                                    commit();
                                }));
    vu.addSubMenu("Scale bottom",
                  choice<float>({{12, "-12 VU"}, {20, "-20 VU"}, {30, "-30 VU"}}, ws.vuRange, [this](float v) {
                      ws.vuRange = v;
                      commit();
                  }));
    addFlag(vu, "Digital peak overlay", ws.vuPeak, [this] {
        ws.vuPeak = !ws.vuPeak;
        commit();
    });
    addFlag(bass, "Warn on high LF energy share", ws.warnSub, [this] {
        ws.warnSub = !ws.warnSub;
        commit();
    });
    bass.addSubMenu("Energy share warning", choice<float>({{.55f, "55%"}, {.72f, "72%"}, {.85f, "85%"}},
                                                          ws.bassWarning, [this](float v) {
                                                              ws.bassWarning = v;
                                                              commit();
                                                          }));
    menu.addSubMenu("Spectrum", spectrum);
    menu.addSubMenu("Oscilloscope", osc);
    menu.addSubMenu("Orbit / Stereo field", field);
    menu.addSubMenu("Loudness target", choice<int>({{-9, "-9 LUFS"},
                                                    {-12, "-12 LUFS"},
                                                    {-14, "-14 LUFS"},
                                                    {-16, "-16 LUFS"},
                                                    {-18, "-18 LUFS"},
                                                    {-23, "-23 LUFS"}},
                                                   ws.loudnessTarget, [this](int v) {
                                                       ws.loudnessTarget = v;
                                                       commit();
                                                   }));
    menu.addSubMenu("Spectrogram", water);
    menu.addSubMenu("Analog VU", vu);
    menu.addSubMenu("Sub-bass", bass);
    menu.addSubMenu(
        "Onset detection",
        choice<float>(
            {{.18f, "Sensitive"}, {.38f, "Balanced"}, {.55f, "Classic"}, {.72f, "Strong attacks only"}},
            ws.dsp.onsetThreshold,
            [this](float v) {
                ws.dsp.onsetThreshold = v;
                commit();
            }),
        local);
    return menu;
}
void Panel::openSettings() {
    PopupMenu m, perf, presets, sources, window;
    m.addItem(stage ? "Exit Orbit   Esc" : "Orbit only   O", [this] { setOrbitStage(!stage); });
    m.addSubMenu("Orbit settings", orbitMenu());
    if (control.capture)
        m.addItem("Capture setup    C", [this] { openCaptureMenu(); });
    if (stage) {
        showMenu(std::move(m), nullptr);
        return;
    }
    if (control.togglePhoneView) {
        m.addItem(phoneView ? "Exit Phone view   Esc" : "Phone view (9:16)   P", true, phoneView,
                  control.togglePhoneView);
        if (phoneView) {
            showMenu(std::move(m), nullptr);
            return;
        }
        m.addSeparator();
    }
    m.addSubMenu("Appearance", appearanceMenu());
    m.addSubMenu("Modules", moduleMenu());
    m.addSubMenu("Analysis", analysisMenu());
    if (control.sources) {
        control.sources(sources);
        m.addSubMenu("Audio source", sources);
    }
    if (control.window) {
        control.window(window);
        m.addSubMenu("Desktop window", window);
    }
    perf.addSubMenu("Frame limit", choice<int>({{24, "24 fps"},
                                                {30, "30 fps"},
                                                {60, "60 fps"},
                                                {90, "90 fps"},
                                                {120, "120 fps"},
                                                {144, "144 fps"},
                                                {165, "165 fps"},
                                                {180, "180 fps"},
                                                {240, "240 fps  /  limit"}},
                                               ws.fps, [this](int v) {
                                                   ws.fps = v;
                                                   commit();
                                               }));
    addFlag(perf, "OpenGL rendering", ws.gpu, [this] {
        ws.gpu = !ws.gpu;
        commit();
    });
    addFlag(perf, "Adaptive quality and frame pacing", ws.adaptive, [this] {
        ws.adaptive = !ws.adaptive;
        commit();
    });
    m.addSubMenu("Performance", perf);
    presets.addItem("Save workspace...", [this] { openFileWorkspace(true); });
    presets.addItem("Load workspace...", [this] { openFileWorkspace(false); });
    presets.addItem("Factory workspace", [this] { apply(Workspace{}); });
    m.addSubMenu("Workspace presets", presets);
    m.addSeparator();
    const bool local = !(control.remoteMeasurements && control.remoteMeasurements());
    m.addItem("Export recent measurements to CSV...", history.count > 0, false, [this] { exportHistory(); });
    m.addItem(local ? "Reset measurements" : "Reset at sending insert", local, false, [this] {
        if (control.reset)
            control.reset();
        clearHistory();
        notify("Measurements reset");
    });
    showMenu(m, &settingsButton);
}
void Panel::exportHistory() {
    if (!history.count)
        return;
    // Snapshot before the native dialog opens. Skip gap placeholders and retain sample time.
    auto data = history.csv(frame.rate);
    auto name =
        File::getSpecialLocation(File::userDocumentsDirectory).getNonexistentChildFile("SPECTRA", ".csv");
    chooser = std::make_unique<FileChooser>("Export recent measurements", name, "*.csv", true);
    Component::SafePointer<Panel> self(this);
    chooser->launchAsync(
        FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting |
            FileBrowserComponent::canSelectFiles,
        [self, data = std::move(data)](const FileChooser& fc) {
            if (!self)
                return;
            const auto selected = fc.getResult();
            if (selected == File{})
                return;
            auto file = selected.hasFileExtension("csv") ? selected : selected.withFileExtension(".csv");
            if (file != selected && file.existsAsFile()) {
                self->notify("CSV already exists. Select its full filename to replace it.");
                return;
            }
            self->notify(file.replaceWithData(data.data(), data.size()) ? "Measurements exported"
                                                                        : "Could not save CSV");
        });
}
void Panel::openFileWorkspace(bool save) {
    auto folder = Workspace::folder();
    folder.createDirectory();
    chooser = std::make_unique<FileChooser>(save ? "Save workspace" : "Load workspace",
                                            folder.getChildFile("Studio.spectra"), "*.spectra", true);
    auto flags = save ? (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting)
                      : FileBrowserComponent::openMode;
    Component::SafePointer<Panel> self(this);
    chooser->launchAsync(flags | FileBrowserComponent::canSelectFiles, [self, save](const FileChooser& fc) {
        if (!self)
            return;
        auto file = fc.getResult();
        if (file == File{})
            return;
        if (save) {
            self->notify(self->ws.save(file.withFileExtension("spectra")) ? "Workspace saved"
                                                                          : "Could not save workspace");
        } else {
            auto x = XmlDocument::parse(file);
            Workspace w;
            if (x && w.load(*x)) {
                self->apply(w);
                self->notify("Workspace loaded");
            } else
                self->notify("Invalid workspace");
        }
    });
}
} // namespace spectra
