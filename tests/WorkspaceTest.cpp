#include "ui/Workspace.h"
#include <iostream>
int main() {
    using namespace spectra;
    Workspace w;
    w.chooseTheme(4);
    w.layout = 2;
    w.orbitView = false;
    w.ring = {1.5f, .4f, .7f, 12, 1, .4f, 3, false, true};
    w.ring.reducedMotion = true;
    w.highContrast = true;
    w.visible[2] = false;
    w.weight[1] = 3.25;
    std::swap(w.order[0], w.order[5]);
    w.dsp.fft = 8192;
    w.scopeView = trace::MidOnly;
    w.spread = 3.f;
    w.curve = 3;
    w.fieldMs = 6;
    w.auroraSpectrum = false;
    w.autoScope = true;
    w.autoField = false;
    w.loudnessTarget = -23;
    w.dsp.onsetThreshold = .55f;
    w.directionRing = false;
    w.gain = 8.f;
    w.fieldGain = 16.f;
    w.filament = .2f;
    w.finish = .5f;
    w.opacity = .7f;
    auto name = juce::File::getSpecialLocation(juce::File::tempDirectory)
                    .getNonexistentChildFile("SpectraWorkspaceTest", ".spectra");
    if (!w.save(name))
        return 1;
    auto xml = juce::XmlDocument::parse(name);
    name.deleteFile();
    Workspace copy;
    if (!xml || !copy.load(*xml) || !copy.xml()->isEquivalentTo(w.xml().get(), false))
        return 2;
    if (!copy.autoScope || copy.autoField || copy.loudnessTarget != -23 || copy.directionRing ||
        copy.dsp.onsetThreshold != .55f)
        return 6;
    if (copy.orbitView || copy.ring != w.ring)
        return 9;
    if (!copy.highContrast || !copy.spotlight || !copy.ring.stereoRibbons || !copy.ring.reducedMotion)
        return 11;
    for (auto key : {"spotlight", "highContrast", "ring.stereoRibbons", "ring.reducedMotion"})
        xml->removeAttribute(key);
    if (!copy.load(*xml) || copy.spotlight || copy.highContrast || copy.ring.stereoRibbons || copy.ring.reducedMotion)
        return 12;
    xml->removeAttribute("orbitView");
    xml->setAttribute("ring.colour", 9);
    xml->setAttribute("ring.depth", -2.);
    xml->setAttribute("ring.sensitivity", 120.);
    if (!copy.load(*xml) || !copy.orbitView || copy.ring.colour != 4 || copy.ring.depth != 0 ||
        copy.ring.sensitivity != 30)
        return 10;
    xml->removeAttribute("scopeView");
    xml->removeAttribute("spread");
    xml->removeAttribute("curve");
    xml->removeAttribute("fieldMs");
    xml->setAttribute("split", true);
    xml->setAttribute("trails", 1.);
    if (!copy.load(*xml) || copy.scopeView != trace::Split || copy.curve != 2 || copy.spread != 2.f ||
        copy.fieldMs != 12 || copy.xml()->hasAttribute("trails"))
        return 7;
    xml->removeAttribute("autoScope");
    xml->removeAttribute("autoField");
    xml->removeAttribute("loudnessTarget");
    xml->removeAttribute("filament");
    xml->removeAttribute("finish");
    xml->removeAttribute("fieldGain");
    xml->removeAttribute("auroraSpectrum");
    xml->setAttribute("theme", 3);
    if (!copy.load(*xml) || copy.filament != 0.f || copy.finish != .2f || copy.gain != 8.f ||
        copy.fieldGain != trace::defaultFieldGain || !copy.auroraSpectrum || copy.autoScope ||
        !copy.autoField || copy.loudnessTarget != -14)
        return 5;
    xml->setAttribute("spread", 30.);
    xml->setAttribute("curve", -1);
    xml->setAttribute("scopeView", 888);
    xml->setAttribute("fieldMs", 18);
    if (!copy.load(*xml) || copy.spread != 4.f || copy.curve != 0 || copy.scopeView != trace::MidOnly ||
        copy.fieldMs != 12)
        return 8;
    xml->setAttribute("fft", 4001);
    xml->setAttribute("fps", 9999);
    xml->setAttribute("fieldGain", 1000.);
    xml->setAttribute("gain", .01);
    for (auto* m : xml->getChildIterator()) {
        m->setAttribute("id", 1);
        m->setAttribute("shown", false);
        m->setAttribute("weight", -7);
    }
    if (!copy.load(*xml) || copy.dsp.fft != 4096 || copy.fps != maxLiveFps || copy.weight[1] != .4f ||
        copy.fieldGain != trace::maxGain || copy.gain != trace::minGain)
        return 3;
    auto ids = copy.order;
    std::sort(ids.begin(), ids.end());
    for (int i = 0; i < ModuleCount; ++i)
        if (ids[i] != i)
            return 4;
    std::cout << "PASS workspace persistence, repair and format validation\n";
}
