#include "ui/Panel.h"
#include "runtime/Link.h"
#include <juce_audio_processors/juce_audio_processors.h>
namespace spectra {
using namespace juce;
class Plugin;
class Editor final : public AudioProcessorEditor {
  public:
    Editor(Plugin&, Workspace);
    Panel panel;
    void resized() override { panel.setBounds(getLocalBounds()); }
};
class Plugin final : public AudioProcessor, private AsyncUpdater {
  public:
    Plugin()
        : AudioProcessor(BusesProperties()
                             .withInput("Input", AudioChannelSet::stereo(), true)
                             .withOutput("Output", AudioChannelSet::stereo(), true)),
          link(engine.store, false) {
        setLatencySamples(0);
    }
    ~Plugin() override { cancelPendingUpdate(); }
    Engine engine;
    Link link;
    const String getName() const override { return "SPECTRA"; }
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        auto in = b.getMainInputChannelSet();
        return (in == AudioChannelSet::mono() || in == AudioChannelSet::stereo()) &&
               in == b.getMainOutputChannelSet();
    }
    void prepareToPlay(double sr, int) override { engine.begin(sr, getTotalNumInputChannels()); }
    void releaseResources() override {}
    bool supportsDoublePrecisionProcessing() const override { return true; }
    template <class T> void analyze(AudioBuffer<T>& buffer) {
        auto count = std::min(getTotalNumInputChannels(), buffer.getNumChannels());
        if (count < 1)
            return;
        double bpm = 0, beat = -1;
        if (sync.load(std::memory_order_relaxed))
            if (auto* h = getPlayHead())
                if (auto pos = h->getPosition()) {
                    if (auto v = pos->getBpm())
                        bpm = *v;
                    if (auto v = pos->getPpqPosition())
                        beat = *v;
                }
        engine.tap(buffer.getReadPointer(0), count > 1 ? buffer.getReadPointer(1) : nullptr,
                   buffer.getNumSamples(), bpm, beat);
    }
    void processBlock(AudioBuffer<float>& b, MidiBuffer&) override { analyze(b); }
    void processBlock(AudioBuffer<double>& b, MidiBuffer&) override { analyze(b); }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override {
        Workspace copy;
        {
            std::scoped_lock g(stateMutex);
            copy = state;
        }
        return new Editor(*this, copy);
    }
    void update(const Workspace& w) {
        {
            std::scoped_lock g(stateMutex);
            state = w;
        }
        engine.configure(w.dsp, w.fps);
        sync = w.dsp.beatSync;
    }
    void getStateInformation(MemoryBlock& out) override {
        std::scoped_lock g(stateMutex);
        auto x = state.xml();
        x->setAttribute("send", link.selected());
        copyXmlToBinary(*x, out);
    }
    void setStateInformation(const void* data, int size) override {
        if (size <= 0 || size > 4 * 1024 * 1024)
            return;
        if (auto x = getXmlFromBinary(data, size)) {
            Workspace w;
            if (w.load(*x)) {
                update(w);
                link.select(x->getIntAttribute("send", 0));
                triggerAsyncUpdate();
            }
        }
    }

  private:
    std::mutex stateMutex;
    Workspace state;
    std::atomic<bool> sync{false};
    void handleAsyncUpdate() override {
        if (auto* ed = dynamic_cast<Editor*>(getActiveEditor())) {
            Workspace w;
            {
                std::scoped_lock g(stateMutex);
                w = state;
            }
            ed->panel.apply(w);
        }
    }
};
static Controls bindings(Plugin& p) {
    Controls c;
    c.feed = [&]() -> FrameStore& { return p.engine.store; };
    c.source = [&] {
        return p.link.selected()
                   ? "Mixer  /  Link " + String::charToString(juce_wchar('A' + p.link.selected() - 1))
                   : String("Mixer input");
    };
    c.sources = [&](PopupMenu& m) {
        m.addSectionHeader("DAW mixer input");
        m.addItem("Send link off", true, p.link.selected() == 0, [&] { p.link.select(0); });
        for (int i = 1; i <= 4; ++i)
            m.addItem("Send to desktop / " + String::charToString(juce_wchar('A' + i - 1)), true,
                      p.link.selected() == i, [&, i] { p.link.select(i); });
    };
    c.changed = [&](const Workspace& w) { p.update(w); };
    c.reset = [&] { p.engine.restartMeasurement(); };
    return c;
}
Editor::Editor(Plugin& p, Workspace w) : AudioProcessorEditor(p), panel(w, bindings(p)) {
    addAndMakeVisible(panel);
    setResizable(true, true);
    setResizeLimits(400, 132, 2700, 1500);
    setSize(1160, 480);
}
} // namespace spectra
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new spectra::Plugin;
}
