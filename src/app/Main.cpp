#include "DesktopSession.h"
#include "ui/Panel.h"
#include <cstdio>
#if JUCE_WINDOWS
#include <windows.h>
#endif
namespace spectra {
using namespace juce;
class MainWindow final : public DocumentWindow {
  public:
    MainWindow(const StringArray& args) : DocumentWindow("SPECTRA Desktop", Colours::black, allButtons, false) {
        auto has = [&](String s) { return args.contains(s); };
        auto arg = [&](String s) {
            auto i = args.indexOf(s);
            return i >= 0 && i + 1 < args.size() ? args[i + 1] : String{};
        };
        fresh = has("--fresh");
        configFile = Workspace::folder().getChildFile("desktop.xml");
        DesktopSession selection;
        if (!fresh && !selection.read(configFile))
            settingsProtected = true;
        auto& initial = selection.workspace;
        phoneUnits = selection.phoneUnits;
        if (has("--phone-width"))
            for (int units : portrait::sizes)
                if (arg("--phone-width") == String(units * portrait::unitsWide))
                    phoneUnits = units;
        if (has("--studio"))
            initial.layout = 0;
        if (has("--strip"))
            initial.layout = 1;
        if (has("--column"))
            initial.layout = 2;
        if (has("--fps"))
            initial.fps = boundFps(arg("--fps").getIntValue());
        if (has("--software"))
            initial.gpu = false;
        for (int i = 0; i < 5; ++i)
            if (arg("--theme").equalsIgnoreCase(themeNames[i]) ||
                (i == 0 && arg("--theme").equalsIgnoreCase("Cybernetic")))
                initial.chooseTheme(i);
        source.loop = has("--loop") || selection.loop;
        auto file = arg("--file");
        if (file.isNotEmpty()) {
            selection.file = File::getCurrentWorkingDirectory().getChildFile(file);
            selection.kind = Sources::FileInput;
        }
        if (has("--link")) {
            selection.kind = Sources::Plugin;
            selection.channel = std::clamp(arg("--link").getIntValue(), 1, 4);
        }
        if (has("--no-input"))
            selection.kind = Sources::Off;
        source.select(selection.kind, selection.channel, selection.file, selection.device);
        panel = std::make_unique<Panel>(initial, bindings());
        setContentNonOwned(panel.get(), false);
        setResizable(true, false);
        configure(initial);
        addToDesktop();
        setResizeLimits(245, 110, 6000, 4000);
        if (!(initial.restore && initial.bounds.isNotEmpty() && restoreWindowStateFromString(initial.bounds)) ||
            has("--studio") || has("--strip") || has("--column"))
            dock(-1);
        setVisible(true);
        panel->grabKeyboardFocus();
        if (has("--phone"))
            togglePhoneView();
        if (has("--orbit"))
            panel->setOrbitStage(true);
    }
    ~MainWindow() override {
#if JUCE_WINDOWS
        clickThrough(false);
#endif
        if (panel && !fresh && !settingsProtected) {
            DesktopSession state;
            state.workspace = panel->workspace();
            state.workspace.bounds = preOrbitState.isNotEmpty() ? preOrbitState
                                       : (phoneView ? regularWindowState : getWindowStateAsString());
            state.kind = source.kind();
            state.channel = source.slot();
            state.device = source.device();
            state.file = source.file();
            state.loop = source.loop.load();
            state.phoneUnits = phoneUnits;
            if (!state.save(configFile))
                Logger::writeToLog("SPECTRA could not save desktop settings.");
        }
        clearContentComponent();
        panel.reset();
    }
    void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    bool keyPressed(const KeyPress& k) override { return panel && panel->keyPressed(k); }

    BorderSize<int> getBorderThickness() override {
        return phoneView ? BorderSize<int>{} : DocumentWindow::getBorderThickness();
    }

    // Run in the real application process, with an isolated, silent software window.
    int checkDesktop() {
        if (!isShowing() || !panel->isShowing() || !fresh || source.kind() != Sources::Off ||
            panel->workspace().gpu || !phoneView || getWidth() * 16 != getHeight() * 9 ||
            panel->getBounds() != getLocalBounds() || getWidth() > 360 || getWidth() <= 0)
            return 21;
        auto image = panel->createComponentSnapshot(panel->getLocalBounds());
        if (!image.isValid() || image.getBounds() != getLocalBounds())
            return 22;
        const auto* display = Desktop::getInstance().getDisplays().getDisplayForRect(getBounds());
        if (!display)
            return 27;
        const auto scaled = panel->createComponentSnapshot(panel->getLocalBounds(), true, display->scale);
        if (!scaled.isValid() || scaled.getWidth() * 16 != scaled.getHeight() * 9)
            return 28;
        std::printf("Phone View logical %dx%d, software snapshot at %.2fx %dx%d\n", getWidth(), getHeight(),
                    display->scale, scaled.getWidth(), scaled.getHeight());
        int bright = 0;
        for (int y = 0; y < image.getHeight(); y += 4)
            for (int x = 0; x < image.getWidth(); x += 4)
                if (image.getPixelAt(x, y).getBrightness() > .22f)
                    ++bright;
        if (bright < 10)
            return 23;
        const auto canvas = getBounds();
        const auto escape = KeyPress(KeyPress::escapeKey);
        if (!keyPressed(KeyPress('O', {}, 'o')) || !panel->isOrbitStage() || getBounds() != canvas ||
            !keyPressed(escape) || panel->isOrbitStage() || !phoneView || getBounds() != canvas)
            return 24;
        if (!keyPressed(escape) || phoneView || getBounds() != regularBounds)
            return 25;
        if (!keyPressed(KeyPress('P', {}, 'p')) || !phoneView || getBounds() != canvas ||
            !keyPressed(escape) || phoneView || getBounds() != regularBounds)
            return 26;
        std::printf("PASS Desktop software window, %dx%d portrait canvas, Orbit, Esc, P and restore\n",
                    canvas.getWidth(), canvas.getHeight());
        return 0;
    }

  private:
    Sources source;
    std::unique_ptr<Panel> panel;
    ComponentDragger mover;
    std::unique_ptr<FileChooser> chooser;
    File configFile;
    bool fresh = false, phoneView = false, settingsProtected = false;
    int phoneUnits = 0;
    juce::Rectangle<int> regularBounds;
    String regularWindowState, preOrbitState;
    int currentLayout = -1;
#if JUCE_WINDOWS
    HWND hotWindow = nullptr;
    bool transparent = false, hadLayer = false;
    static LRESULT CALLBACK hotProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCCREATE)
            SetWindowLongPtrW(h, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_HOTKEY && self) {
            MessageManager::callAsync([safe = Component::SafePointer<MainWindow>(self)] {
                if (safe)
                    safe->clickThrough(false);
            });
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
    void clickThrough(bool on) {
        if (on == transparent)
            return;
        auto* peer = getPeer();
        if (!peer)
            return;
        auto hwnd = (HWND)peer->getNativeHandle();
        LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (on) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = hotProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"SpectraOverlayRescue01";
            RegisterClassW(&wc);
            hotWindow = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                        wc.hInstance, this);
            if (!hotWindow || !RegisterHotKey(hotWindow, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F10)) {
                if (hotWindow)
                    DestroyWindow(hotWindow);
                hotWindow = nullptr;
                AlertWindow::showMessageBoxAsync(
                    MessageBoxIconType::WarningIcon, "Shortcut unavailable",
                    "Ctrl+Alt+F10 is in use. Click-through requires this recovery shortcut.");
                return;
            }
            hadLayer = (style & WS_EX_LAYERED) != 0;
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, style | WS_EX_TRANSPARENT | WS_EX_LAYERED);
            if (!hadLayer)
                SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
            transparent = true;
        } else {
            style &= ~WS_EX_TRANSPARENT;
            if (!hadLayer)
                style &= ~WS_EX_LAYERED;
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, style);
            if (hotWindow) {
                UnregisterHotKey(hotWindow, 1);
                DestroyWindow(hotWindow);
                hotWindow = nullptr;
            }
            transparent = false;
            repaint();
            toFront(true);
        }
    }
#endif
    Controls bindings() {
        Controls c;
        c.desktop = true;
        c.remoteMeasurements = [this] { return source.kind() == Sources::Plugin; };
        c.source = [this] { return source.label(); };
        c.feed = [this]() -> FrameStore& { return source.feed(); };
        c.changed = [this](const Workspace& w) {
            source.engine.configure(w.dsp, w.fps);
            if (panel)
                configure(w);
        };
        c.orbitWindow = [this](bool enabled) {
            if (!enabled && preOrbitState.isNotEmpty()) {
                if (phoneView)
                    regularWindowState = preOrbitState;
                else
                    restoreWindowStateFromString(preOrbitState);
                preOrbitState.clear();
            } else if (enabled && !phoneView) {
                if (const auto* monitor = Desktop::getInstance().getDisplays().getDisplayForRect(getBounds())) {
                    preOrbitState = getWindowStateAsString();
                    const auto area = monitor->userArea.reduced(10);
                    const int unit =
                        std::max(1, std::min({80, (area.getWidth() - 8) / 16, (area.getHeight() - 8) / 9}));
                    setBounds(area.withSizeKeepingCentre(16 * unit + 8, 9 * unit + 8));
                }
            }
        };
        c.togglePhoneView = [this] { togglePhoneView(); };
        c.capture = [this](PopupMenu& menu) { captureMenu(menu); };
        c.reset = [this] { source.engine.restartMeasurement(); };
        c.sources = [this](PopupMenu& m) { sourceMenu(m); };
        c.window = [this](PopupMenu& m) { windowMenu(m); };
        c.move = [this](const MouseEvent& e, bool start) {
            if (start)
                mover.startDraggingComponent(this, e);
            else
                mover.dragComponent(this, e, getConstrainer());
        };
        return c;
    }
    void configure(const Workspace& w) {
        if (phoneView)
            return;
        setUsingNativeTitleBar(w.framed);
        setTitleBarHeight(w.framed ? 26 : 0);
        setTitleBarButtonsRequired(w.framed ? allButtons : 0, false);
        setBackgroundColour(w.opacity < .999f ? Colours::transparentBlack : activePalette(w).back);
        setOpaque(w.opacity >= .999f);
        setAlwaysOnTop(w.top);
        if (currentLayout != w.layout) {
            bool existing = currentLayout != -1;
            currentLayout = w.layout;
            if (existing)
                dock(-1);
        }
    }
    juce::Rectangle<int> phoneCanvas(int preference) const {
        const auto& screens = Desktop::getInstance().getDisplays();
        const auto* display = screens.getDisplayForRect(getBounds());
        if (!display)
            display = screens.getPrimaryDisplay();
        if (!display)
            return {};
        const auto area = display->userArea.reduced(8);
        const int units = portrait::scaledUnits(area.getWidth(), area.getHeight(), preference, display->scale);
        return area.withSizeKeepingCentre(units * portrait::unitsWide, units * portrait::unitsHigh);
    }
    void captureMenu(PopupMenu& menu) {
        const auto rect = phoneCanvas(phoneUnits);
        auto dimensions = [](int w, int h) { return String(w) + " x " + String(h); };
        menu.addSectionHeader("Phone View   /   logical pixels");
        menu.addItem("Fit display   " + dimensions(phoneCanvas(0).getWidth(), phoneCanvas(0).getHeight()),
                     true, phoneUnits == 0, [this] { setPhoneSize(0); });
        for (const int units : portrait::sizes) {
            const int width = units * portrait::unitsWide;
            const bool fits = phoneCanvas(units).getWidth() == width;
            menu.addItem(dimensions(width, units * portrait::unitsHigh) + (fits ? "" : "   /   too large"),
                         fits, phoneUnits == units, [this, units] { setPhoneSize(units); });
        }
        menu.addSeparator();
        menu.addItem(phoneView ? "Exit Phone View    P" :
                     "Open Phone View    " + dimensions(rect.getWidth(), rect.getHeight()) + "    P",
                     !rect.isEmpty() || phoneView, false, [this] { togglePhoneView(); });
    }
    void setPhoneSize(int units) {
        phoneUnits = units;
        const auto canvas = phoneCanvas(units);
        if (phoneView && !canvas.isEmpty())
            setBounds(canvas);
    }
    void togglePhoneView() {
        if (!panel)
            return;
        if (!phoneView) {
            const auto canvas = phoneCanvas(phoneUnits);
            if (canvas.isEmpty())
                return;
            regularBounds = getBounds();
            regularWindowState = getWindowStateAsString();
#if JUCE_WINDOWS
            clickThrough(false);
#endif
            phoneView = true;
            // A borderless, fixed 9:16 rectangle lets an area recording use
            // the exact canvas without titlebar or changing the normal layout.
            setUsingNativeTitleBar(false);
            setTitleBarHeight(0);
            setTitleBarButtonsRequired(0, false);
            setResizable(false, false);
            setOpaque(true);
            setBackgroundColour(activePalette(panel->workspace()).back);
            setBounds(canvas);
        } else {
            phoneView = false;
            setResizable(true, false);
            configure(panel->workspace());
            if (!restoreWindowStateFromString(regularWindowState))
                setBounds(regularBounds);
        }
        panel->setPhoneView(phoneView);
    }
    void dock(int display) {
        auto& screens = Desktop::getInstance().getDisplays();
        const auto* d = display >= 0 && display < screens.displays.size()
                            ? &screens.displays.getReference(display)
                            : screens.getDisplayForRect(getBounds());
        if (!d)
            d = screens.getPrimaryDisplay();
        if (!d)
            return;
        auto a = d->userArea.reduced(6);
        int w, h;
        if (currentLayout == 0) {
            w = std::min(1440, a.getWidth());
            h = std::min(542, a.getHeight());
            setBounds(a.withSizeKeepingCentre(w, h));
        } else if (currentLayout == 1) {
            h = std::min(191, a.getHeight());
            setBounds(a.removeFromBottom(h));
        } else {
            w = std::min(300, a.getWidth());
            setBounds(a.removeFromRight(w));
        }
    }
    void sourceMenu(PopupMenu& m) {
        auto change = [this](Sources::Kind k, int slot = 1, String input = {}) {
            source.select(k, slot, {}, input);
            panel->clearHistory();
        };
        m.addItem("Turn input off", true, source.kind() == Sources::Off, [=] { change(Sources::Off); });
#if JUCE_WINDOWS
        m.addItem("System output / WASAPI", true, source.kind() == Sources::System,
                  [=] { change(Sources::System); });
#elif JUCE_MAC
        m.addItem("System output (screen/audio permission)", true, source.kind() == Sources::System, [=] {
            Sources::requestMacSystemPermission();
            change(Sources::System);
        });
#endif
        const bool device = source.kind() == Sources::Device;
        m.addItem("Default audio input", true, device && source.device().isEmpty(),
                  [=] { change(Sources::Device); });
        PopupMenu inputs;
        if (device && source.device().isNotEmpty()) {
            const auto selected = source.device();
            inputs.addItem("Retry " + selected, [=] { change(Sources::Device, 1, selected); });
            inputs.addSeparator();
        }
        const auto available = source.devices();
        for (const auto& name : available)
            inputs.addItem(name, Sources::hasExactInput(available, name), device && source.device() == name,
                           [=] { change(Sources::Device, 1, name); });
        if (available.isEmpty())
            inputs.addSectionHeader("No inputs found");
        m.addSubMenu("Input device", inputs);
        PopupMenu links;
        for (int i = 1; i <= 4; ++i)
            links.addItem("Link " + String::charToString(juce_wchar('A' + i - 1)), true,
                          source.kind() == Sources::Plugin && source.slot() == i,
                          [=] { change(Sources::Plugin, i); });
        m.addSubMenu("Plugin measurements", links);
        if (source.kind() == Sources::Plugin)
            m.addSectionHeader("FFT, trigger and reset follow the sending insert");
        m.addItem("Open audio file...", [this] {
            chooser =
                std::make_unique<FileChooser>("Analyze an audio file", File{}, "*.wav;*.aif;*.aiff", true);
            auto safe = Component::SafePointer<MainWindow>(this);
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                                 [safe](const FileChooser& fc) {
                                     if (safe && fc.getResult().existsAsFile()) {
                                         safe->source.select(Sources::FileInput, 1, fc.getResult());
                                         safe->panel->clearHistory();
                                     }
                                 });
        });
        if (source.kind() == Sources::FileInput)
            m.addItem("Restart / retry " + source.file().getFileName(), [this] {
                source.select(Sources::FileInput, 1, source.file());
                panel->clearHistory();
            });
        m.addItem("Loop audio file", true, source.loop.load(), [this] {
            source.loop = !source.loop.load();
            if (source.kind() == Sources::FileInput) {
                source.select(Sources::FileInput, 1, source.file());
                panel->clearHistory();
            }
        });
    }
    void windowMenu(PopupMenu& m) {
        auto w = panel->workspace();
        if (settingsProtected) {
            m.addSectionHeader("Unknown settings preserved / saving paused");
            m.addItem("Replace settings on exit", [this] { settingsProtected = false; });
        }
        m.addItem("Always on top", true, w.top, [this, w]() mutable {
            w.top = !w.top;
            panel->apply(w);
        });
        m.addItem("Native window frame", true, w.framed, [this, w]() mutable {
            w.framed = !w.framed;
            panel->apply(w);
        });
        m.addItem("Restore position and source at startup", true, w.restore, [this, w]() mutable {
            w.restore = !w.restore;
            panel->apply(w);
        });
        PopupMenu opacity;
        for (auto alpha : {1.f, .88f, .70f, .50f})
            opacity.addItem(String(int(std::round(alpha * 100))) + "%", true,
                            std::abs(w.opacity - alpha) < .01f, [this, w, alpha]() mutable {
                                w.opacity = alpha;
                                panel->apply(w);
                            });
        m.addSubMenu("Background opacity", opacity);
        PopupMenu displays;
        auto& screens = Desktop::getInstance().getDisplays();
        for (int i = 0; i < screens.displays.size(); ++i) {
            auto d = screens.displays.getReference(i);
            displays.addItem("Monitor " + String(i + 1) + " / " + String(d.totalArea.getWidth()) + " x " +
                                 String(d.totalArea.getHeight()),
                             [this, i] { dock(i); });
        }
        m.addSubMenu("Dock on monitor", displays);
        m.addItem("Compact bottom strip", [this, w]() mutable {
            w.layout = 1;
            panel->apply(w);
            dock(-1);
            auto b = getBounds();
            b.setY(b.getBottom() - 132);
            b.setHeight(132);
            setBounds(b);
        });
#if JUCE_WINDOWS
        m.addItem("Click-through / restore with Ctrl+Alt+F10", [this] { clickThrough(true); });
#endif
        m.addSeparator();
        m.addItem("Quit SPECTRA", [this] { closeButtonPressed(); });
    }
};
class SpectraApplication final : public JUCEApplication {
  public:
    const String getApplicationName() override { return "SPECTRA Desktop"; }
    const String getApplicationVersion() override { return SPECTRA_VERSION; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void initialise(const String& cmd) override {
        auto args = StringArray::fromTokens(cmd, true);
        for (auto& a : args)
            a = a.unquoted();
        const bool check = args.contains("--check-desktop");
        if (check && args.contains("--scale-125"))
            Desktop::getInstance().setGlobalScaleFactor(1.25f);
        if (check)
            args = StringArray{"--fresh", "--software", "--no-input", "--strip", "--phone-width", "360", "--phone"};
        window = std::make_unique<MainWindow>(args);
        if (check) {
            setApplicationReturnValue(20);
            Timer::callAfterDelay(300, [this] {
                setApplicationReturnValue(window->checkDesktop());
                quit();
            });
        }
    }
    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted(const String&) override {}

  private:
    std::unique_ptr<MainWindow> window;
};
} // namespace spectra
START_JUCE_APPLICATION(spectra::SpectraApplication)
