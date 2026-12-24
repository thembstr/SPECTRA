#include "Sources.h"
#include "ui/Panel.h"
#include "ui/PortraitLayout.h"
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
        Workspace initial;
        initial.layout = 1;
        std::unique_ptr<XmlElement> persisted;
        if (!fresh && configFile.existsAsFile()) {
            persisted = XmlDocument::parse(configFile);
            if (persisted)
                initial.load(*persisted);
        }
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
        source.loop = has("--loop") || (persisted && persisted->getBoolAttribute("fileLoop", false));
        SourceStart selection;
        if (persisted && initial.restore) {
            selection.kind =
                Sources::Kind(std::clamp(persisted->getIntAttribute("source", int(selection.kind)), 0, 3));
            selection.channel = std::clamp(persisted->getIntAttribute("linkSlot", 1), 1, 4);
            auto last = persisted->getStringAttribute("audioFile");
            if (last.isNotEmpty() && File::isAbsolutePath(last))
                selection.file = File(last);
            if (selection.kind == Sources::FileInput && !selection.file.existsAsFile())
                selection = SourceStart{};
        }
        auto file = arg("--file");
        if (file.isNotEmpty()) {
            selection.file = File::getCurrentWorkingDirectory().getChildFile(file);
            selection.kind = Sources::FileInput;
        }
        if (has("--link")) {
            selection.kind = Sources::Plugin;
            selection.channel = std::clamp(arg("--link").getIntValue(), 1, 4);
        }
        source.select(selection.kind, selection.channel, selection.file);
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
        if (panel && !fresh) {
            auto w = panel->workspace();
            w.bounds = preOrbitState.isNotEmpty() ? preOrbitState
                                                  : (phoneView ? regularWindowState : getWindowStateAsString());
            auto xml = w.xml();
            xml->setAttribute("source", int(source.kind()));
            xml->setAttribute("linkSlot", std::max(1, source.slot()));
            xml->setAttribute("audioFile", source.file().getFullPathName());
            xml->setAttribute("fileLoop", source.loop.load());
            if (configFile.getParentDirectory().createDirectory().wasOk()) {
                TemporaryFile temp(configFile);
                if (temp.getFile().replaceWithText(xml->toString()))
                    temp.overwriteTargetFileWithTemporary();
            }
        }
        clearContentComponent();
        panel.reset();
    }
    void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    bool keyPressed(const KeyPress& k) override { return panel && panel->keyPressed(k); }

  private:
    struct SourceStart {
#if JUCE_WINDOWS || JUCE_MAC
        Sources::Kind kind = Sources::System;
#else
        Sources::Kind kind = Sources::Device;
#endif
        int channel = 1;
        File file;
    };
    Sources source;
    std::unique_ptr<Panel> panel;
    ComponentDragger mover;
    std::unique_ptr<FileChooser> chooser;
    File configFile;
    bool fresh = false, phoneView = false;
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
    void togglePhoneView() {
        if (!panel)
            return;
        if (!phoneView) {
            const auto& screens = Desktop::getInstance().getDisplays();
            const auto* display = screens.getDisplayForRect(getBounds());
            if (!display)
                display = screens.getPrimaryDisplay();
            if (!display)
                return;
            const auto fitArea = display->userArea.reduced(8);
            const int units = portrait::fit(fitArea.getWidth(), fitArea.getHeight());
            if (units < 1)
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
            setBounds(fitArea.withSizeKeepingCentre(units * portrait::unitsWide, units * portrait::unitsHigh));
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
        auto change = [this](Sources::Kind k, int slot = 1) {
            source.select(k, slot);
            panel->clearHistory();
        };
#if JUCE_WINDOWS
        m.addItem("System output / WASAPI", true, source.kind() == Sources::System,
                  [=] { change(Sources::System); });
#elif JUCE_MAC
        m.addItem("System output (screen/audio permission)", true, source.kind() == Sources::System, [=] {
            Sources::requestMacSystemPermission();
            change(Sources::System);
        });
#endif
        m.addItem("Default audio input", true, source.kind() == Sources::Device,
                  [=] { change(Sources::Device); });
        if (source.kind() == Sources::Device) {
            PopupMenu inputs;
            for (auto name : source.devices())
                inputs.addItem(name, [this, name] { source.setDevice(name); });
            m.addSubMenu("Input device", inputs);
        }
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
        m.addItem("Loop audio file", true, source.loop.load(), [this] {
            source.loop = !source.loop.load();
            if (source.kind() == Sources::FileInput)
                source.select(Sources::FileInput, 1, source.file());
        });
    }
    void windowMenu(PopupMenu& m) {
        auto w = panel->workspace();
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
    const String getApplicationVersion() override { return "0.7.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void initialise(const String& cmd) override {
        auto args = StringArray::fromTokens(cmd, true);
        for (auto& a : args)
            a = a.unquoted();
        window = std::make_unique<MainWindow>(args);
    }
    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted(const String&) override {}

  private:
    std::unique_ptr<MainWindow> window;
};
} // namespace spectra
START_JUCE_APPLICATION(spectra::SpectraApplication)
