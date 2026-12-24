#include "ui/Hud.h"
#include "ui/Panel.h"
#include <iostream>
#include <functional>
#include <cmath>
#include <iterator>
#include <memory>

using namespace spectra;
using namespace juce;

// This is an illustrative UI fixture, not audio, a recording, an FFT
// validation or a GPU benchmark. It exercises the real Panel paint path.
static Frame telemetry(int n) {
    Frame f;
    f.stream = 1;
    f.position = uint64_t(n + 1) * 800;
    f.peak[0] = f.held[0] = -9.f;
    f.peak[1] = f.held[1] = -10.7f;
    f.rms[0] = -20.5f;
    f.rms[1] = -21.2f;
    f.momentary = -15.6f + 1.5f * std::sin(n * .028f);
    f.shortTerm = -16.3f;
    f.integrated = -13.2f;
    f.truePeak = -8.7f;
    f.maxTruePeak = -8.2f;
    f.correlation = .92f;
    f.mid = -15.1f;
    f.side = -28.f;
    f.crest = 12.1f;
    f.bassCorrelation = .97f;
    f.bassShare = .21f;
    f.fundamental = 58.27f;
    f.bassFast = .36f;
    f.bassBed = .21f;
    f.bassDistribution = {.52f, .24f, .14f, .07f, .03f};
    f.onset = .48f + .4f * std::sin(n * .52f);
    f.sustain = .32f;
    f.density = 4.7f;
    f.vu[0] = .18f;
    f.vu[1] = .15f;
    f.hf = .26f;
    for (int i = 0; i < bands; ++i) {
        const float x = float(i) / (bands - 1), drift = .09f * std::sin(n * .05f);
        const float low = 31.f * std::exp(-80.f * std::pow(x - .26f, 2.f));
        const float middle = 19.f * std::exp(-135.f * std::pow(x - .54f - drift, 2.f));
        const float harmonic = 9.f * std::pow(.5f + .5f * std::sin(i * .67f + .12f * n), 2.f);
        f.rawSpectrum[i] = -62.f - 13.f * x + low + middle + harmonic;
        f.spectrum[i] = f.rawSpectrum[i];
        f.spectrumHold[i] = std::min(-6.f, f.spectrum[i] + 3.f);
    }
    for (int i = 0; i < traceSize; ++i) {
        const float t = i * .076f;
        const float wave = .14f * std::sin(t) + .06f * std::sin(t * 2.7f) + .03f * std::cos(t * 4.1f);
        f.waveL[i] = f.fieldL[i] = wave;
        f.waveR[i] = f.fieldR[i] = .88f * wave + .036f * std::cos(t * 1.4f);
    }
    return f;
}

int runGuiTest(int argc, char** argv) {
    if (argc != 2)
        return 2;
    const File destination(String::fromUTF8(argv[1]));
    if (destination.createDirectory().failed())
        return 3;
    if (!hudFont(14.f).getTypefaceName().containsIgnoreCase("Chakra") ||
        !hudFont(14.f, true).getTypefaceName().containsIgnoreCase("Chakra")) {
        std::cerr << "Embedded HUD typeface did not load\n";
        return 4;
    }
    auto* messages = MessageManager::getInstance();
    FrameStore frames;
    for (int n = 0; n < 480; ++n)
        frames.publish(telemetry(n));

    Workspace workspace;
    workspace.gpu = false;
    workspace.ring.colour = 1;
    workspace.layout = 0;
    Controls controls;
    controls.feed = [&]() -> FrameStore& { return frames; };
    controls.source = [] { return String("SIMULATED SIGNAL"); };
    // Panel owns a large history array; avoid the Windows default 1 MiB stack.
    auto panel = std::make_unique<Panel>(workspace, controls);
    panel->setSize(1440, 620);
    panel->addToDesktop(0);
    panel->setVisible(true);
    int failed = 0, shot = 0;
    const char* names[]{"01-Studio.png", "02-Desktop-strip.png", "03-Phone.png", "04-Orbit.png"};
    std::function<void()> capture;
    capture = [&] {
        auto image = panel->createComponentSnapshot(panel->getLocalBounds(), true, 1.f);
        if (!image.isValid() || image.getWidth() != panel->getWidth() || image.getHeight() != panel->getHeight()) {
            failed = 5;
        } else {
            // A blank image should never be shipped as a verified preview.
            int bright = 0;
            for (int y = 0; y < image.getHeight(); y += 5)
                for (int x = 0; x < image.getWidth(); x += 5)
                    if (image.getPixelAt(x, y).getBrightness() > .22f)
                        ++bright;
            File file = destination.getChildFile(names[shot]);
            FileOutputStream stream(file);
            PNGImageFormat png;
            if (bright < 15 || !stream.openedOk() || !stream.setPosition(0) || stream.truncate().failed() ||
                !png.writeImageToStream(image, stream)) {
                failed = 6;
            } else {
                stream.flush();
                std::cout << names[shot] << ": " << image.getWidth() << "x" << image.getHeight() << '\n';
            }
        }
        if (failed || ++shot >= int(std::size(names))) {
            messages->stopDispatchLoop();
            return;
        }
        if (shot == 1) {
            workspace.layout = 1;
            panel->apply(workspace);
            panel->setSize(1588, 191);
        } else if (shot == 2) {
            panel->setPhoneView(true);
            panel->setSize(540, 960);
        } else {
            panel->setPhoneView(false);
            panel->setOrbitStage(true);
            panel->setSize(1280, 720);
        }
        frames.publish(telemetry(480 + shot * 8));
        Timer::callAfterDelay(140, capture);
    };
    Timer::callAfterDelay(160, capture);
    messages->runDispatchLoop();
    panel->setVisible(false);
    panel->removeFromDesktop();
    if (failed)
        return failed;
    if (shot != int(std::size(names))) {
        std::cerr << "Message loop ended after " << shot << " of " << std::size(names) << " captures\n";
        return 7;
    }
    for (const auto* name : names) {
        if (!ImageFileFormat::loadFrom(destination.getChildFile(name)).isValid()) {
            std::cerr << "Could not read back " << name << '\n';
            return 8;
        }
    }
    return 0;
}
