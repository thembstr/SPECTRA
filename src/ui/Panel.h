#pragma once
#include "Instrument.h"
#include "DisplayClock.h"
#include "core/DisplayBudget.h"
#include <juce_gui_extra/juce_gui_extra.h>
namespace spectra {
struct Controls {
    std::function<FrameStore&()> feed;
    std::function<juce::String()> source;
    std::function<bool()> remoteMeasurements;
    std::function<void(juce::PopupMenu&)> sources, window;
    std::function<void(const Workspace&)> changed;
    std::function<void()> reset;
    std::function<void()> togglePhoneView;
    std::function<void(bool)> orbitWindow;
    std::function<void(const juce::MouseEvent&, bool)> move;
    bool desktop = false;
};
class Face : public juce::LookAndFeel_V4 {
  public:
    Palette p = palette(0);
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getPopupMenuFont() override;
};
class Panel : public juce::Component {
  public:
    Panel(Workspace, Controls);
    ~Panel() override;
    const Workspace& workspace() const { return ws; }
    void apply(Workspace);
    void clearHistory();
    void setPhoneView(bool enabled);
    void setOrbitStage(bool enabled);
    bool isOrbitStage() const { return stage; }
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void openSettings();
    void openFileWorkspace(bool save);

  private:
    Workspace ws;
    Controls control;
    Face face;
    Surface chassis;
    Frame frame;
    VisualHistory history;
    std::array<std::unique_ptr<Instrument>, ModuleCount> tiles;
    juce::TextButton sourceButton, layoutButton, holdButton, settingsButton, referenceButton, orbitButton;
    juce::OpenGLContext gl;
    bool phoneView = false, stage = false;
    bool gpuUnavailable = false, glAttached = false, held = false, live = false, degraded = false,
         dragResize = false, dragging = false;
    int focused = -1, compactTile = Field;
    bool compactView = false, studioView = false;
    int headerHeight() const { return phoneView ? getHeight() / 13 : getHeight() < 225 ? 34 : 46; }
    int footerHeight() const { return phoneView ? 0 : getHeight() < 160 ? 15 : 22; }
    void focusModule(int id);
    void stepGain(int id, int direction);
    void toggleReference();
    void updateReferenceButton();
    void exportHistory();
    int dragId = -1, hoverId = -1, dragSize = 0;
    float startWeight = 1, neighbourWeight = 1;
    int neighbour = -1;
    uint64_t cursor = 0, previewCursor = 0;
    int visualRate = 0, updates = 0;
    double rateStart = 0, lastAudible = 0;
    FrameStore* previousStore = nullptr;
    double sourceUpdate = 0, noContextSince = 0, lastData = 0, lastTick = 0;
    DisplayBudget displayBudget;
    std::vector<HistoryLine> delta;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String toast;
    double toastUntil = 0;
    DisplayClock clock{[this](auto) { return animate(); }};
    int animate();
    void timerCallback();
    void commit();
    void toggleHold();
    void showMenu(juce::PopupMenu, juce::Component*);
    void addTraceMenus(juce::PopupMenu&, int module);
    juce::PopupMenu colourMenu();
    juce::PopupMenu orbitMenu();
    juce::PopupMenu analysisMenu();
    juce::PopupMenu appearanceMenu();
    juce::PopupMenu layoutMenu();
    juce::PopupMenu moduleMenu();
    void tileDrag(int, const juce::MouseEvent&, int);
    void notify(juce::String s);
};
} // namespace spectra
