#include "Workspace.h"
namespace spectra {
using juce::Colour;
static Colour rgb(uint32_t n) {
    return Colour(n | 0xff000000);
}
Palette palette(int t) {
    const uint32_t c[][10] = {
        {0x060912, 0x0d1421, 0x283549, 0x243349, 0xf3f8ff, 0xa8bcd0, 0x17f2ee, 0xb36aff, 0x529eff, 0xffbb73},
        {0x111416, 0x181c1e, 0x3b4347, 0x30383c, 0xf1f4f5, 0xb0babe, 0xe4edee, 0xa3abae, 0xc0cbd0, 0xf4dcad},
        {0x181410, 0x231d18, 0x493b2d, 0x3d332a, 0xf9ecd6, 0xc4af94, 0xf3b46a, 0xcd8c77, 0xf2d5a2, 0xf4c46e},
        {0x030407, 0x080a0e, 0x20242c, 0x181e25, 0xe0e7ed, 0x88929c, 0x9db5cb, 0x9394ab, 0xc4d8eb, 0xc8b69a},
        {0x0b0b18, 0x121324, 0x302b4a, 0x29263b, 0xf2edff, 0xb0a4c6, 0x55f2e6, 0xc186ff, 0x8ad3ff, 0xffbd82}};
    auto* a = c[std::clamp(t, 0, 4)];
    return {rgb(a[0]),
            rgb(a[1]),
            rgb(a[2]),
            rgb(a[3]),
            rgb(a[4]),
            rgb(a[5]),
            rgb(a[6]),
            rgb(a[7]),
            rgb(a[8]),
            rgb(a[9]),
            rgb(t == 0 || t == 4 ? 0xff42bf : a[7])};
}
Palette activePalette(const Workspace& ws) {
    auto p = palette(ws.theme);
    // Orbit's four stops also light the meters, without changing warning colours.
    if (ws.theme == 0 || ws.theme == 4) {
        const auto& ramp = orbit::ramp(ws.ring.colour);
        p.cyan = rgb(ramp[0]);
        p.ice = rgb(ramp[1]).interpolatedWith(p.ink, .19f);
        p.violet = rgb(ramp[2]).interpolatedWith(p.ink, .27f);
        p.flare = rgb(ramp[3]).interpolatedWith(p.ink, .10f);
    }
    if (ws.accent == 1)
        std::swap(p.cyan, p.ice);
    if (ws.accent == 2)
        std::swap(p.cyan, p.violet);
    if (ws.accent == 3)
        std::swap(p.cyan, p.amber);
    if (ws.highContrast) {
        p.ink = juce::Colours::white;
        p.dim = rgb(0xe3efff);
        p.border = rgb(0x71839e);
        p.grid = rgb(0x42516b);
        p.cyan = p.cyan.interpolatedWith(p.ink, .26f);
        p.ice = p.ice.interpolatedWith(p.ink, .32f);
        p.violet = p.violet.interpolatedWith(p.ink, .38f);
    }
    return p;
}
void Workspace::chooseTheme(int t) {
    theme = std::clamp(t, 0, 4);
    const float fx[] = {.28f, 0.f, .12f, .02f, .78f};
    constexpr float wires[]{1.f, 0.f, .5f, 0.f, 1.f};
    constexpr float metal[]{1.f, .5f, 1.f, .2f, 1.f};
    filament = wires[theme];
    finish = metal[theme];
    glow = fx[theme];
    bassLight = glow * .75f;
    pulse = glow * .7f;
    spatial = glow;
    detail = glow;
    accent = 0;
}
juce::File Workspace::folder() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("SpectraAudio")
        .getChildFile("SPECTRA");
}
std::unique_ptr<juce::XmlElement> Workspace::xml() const {
    auto x = std::make_unique<juce::XmlElement>("SPECTRA");
    x->setAttribute("version", 1);
    auto put = [&](auto name, auto v) { x->setAttribute(name, v); };
#define SAVE(key) put(#key, key)
    SAVE(theme);
    SAVE(layout);
    SAVE(fps);
    SAVE(gap);
    SAVE(waterSeconds);
    SAVE(waterBins);
    SAVE(waterFloor);
    SAVE(accent);
    SAVE(gain);
    SAVE(fieldGain);
    SAVE(autoScope);
    SAVE(autoField);
    SAVE(directionRing);
    SAVE(orbitView);
    SAVE(spotlight);
    SAVE(highContrast);
    SAVE(ring.stereoRibbons);
    SAVE(ring.reducedMotion);
    SAVE(ring.depth);
    SAVE(ring.bass);
    SAVE(ring.detail);
    SAVE(ring.sensitivity);
    SAVE(ring.sparks);
    SAVE(ring.silk);
    SAVE(ring.colour);
    SAVE(ring.signature);
    SAVE(ring.black);
    SAVE(loudnessTarget);
    SAVE(cal);
    SAVE(vuRange);
    SAVE(bassWarning);
    SAVE(opacity);
    SAVE(bassLight);
    SAVE(pulse);
    SAVE(detail);
    SAVE(spatial);
    SAVE(glow);
    SAVE(spread);
    SAVE(curve);
    SAVE(fieldMs);
    SAVE(filament);
    SAVE(finish);
    SAVE(labels);
    SAVE(scopeView);
    put("split", scopeView == trace::Split);
    SAVE(peakHold);
    SAVE(auroraSpectrum);
    SAVE(vuPeak);
    SAVE(warnSub);
    SAVE(gpu);
    SAVE(adaptive);
    SAVE(top);
    SAVE(framed);
    SAVE(restore);
    SAVE(bounds);
#undef SAVE
    put("fft", dsp.fft);
    put("smooth", dsp.smoothOctaves);
    put("attack", dsp.attackMs);
    put("release", dsp.releaseMs);
    put("scopeMs", dsp.scopeMs);
    put("trigger", dsp.trigger);
    put("beatSync", dsp.beatSync);
    put("onsetThreshold", dsp.onsetThreshold);
    for (auto id : order) {
        auto* m = x->createNewChildElement("Module");
        m->setAttribute("id", id);
        m->setAttribute("weight", weight[id]);
        m->setAttribute("shown", visible[id]);
    }
    return x;
}
bool Workspace::load(const juce::XmlElement& x) {
    if (!x.hasTagName("SPECTRA") || x.getIntAttribute("version") != 1)
        return false;
    Workspace n;
    auto integer = [&](const char* k, int& dst, int lo, int hi) {
        dst = std::clamp(x.getIntAttribute(k, dst), lo, hi);
    };
    auto real = [&](const char* k, float& dst, float lo, float hi) {
        auto v = x.getDoubleAttribute(k, dst);
        if (std::isfinite(v))
            dst = float(std::clamp(v, double(lo), double(hi)));
    };
    auto flag = [&](const char* k, bool& b) { b = x.getBoolAttribute(k, b); };
#define I(k, lo, hi) integer(#k, n.k, lo, hi)
#define F(k, lo, hi) real(#k, n.k, lo, hi)
#define B(k) flag(#k, n.k)
    I(theme, 0, 4);
    Workspace defaults;
    defaults.chooseTheme(n.theme);
    n.filament = defaults.filament;
    n.finish = defaults.finish;
    F(filament, 0, 1);
    F(finish, 0, 1);
    I(layout, 0, 2);
    I(fps, 15, maxLiveFps);
    I(gap, 2, 18);
    I(waterSeconds, 2, 24);
    I(waterBins, 32, 240);
    I(waterFloor, -100, -48);
    I(accent, 0, 3);
    F(gain, trace::minGain, trace::maxGain);
    F(fieldGain, trace::minGain, trace::maxGain);
    // Preserve a custom fixed zoom in older presets. Old factory gains opt into Auto.
    n.autoScope = n.gain == trace::defaultScopeGain;
    n.autoField = n.fieldGain == trace::defaultFieldGain;
    B(autoScope);
    B(autoField);
    B(directionRing);
    B(orbitView);
    // Keep the original grid and ribbon behaviour in existing workspaces.
    n.spotlight = n.ring.stereoRibbons = false;
    B(spotlight);
    B(highContrast);
    B(ring.stereoRibbons);
    B(ring.reducedMotion);
    F(ring.depth, 0, 2);
    F(ring.bass, 0, 1.5f);
    F(ring.detail, 0, 1.5f);
    F(ring.sensitivity, -18, 30);
    F(ring.sparks, 0, 1);
    F(ring.silk, 0, 1);
    I(ring.colour, 0, 4);
    B(ring.signature);
    B(ring.black);
    I(loudnessTarget, -36, -5);
    F(cal, -24, -8);
    F(vuRange, 12, 30);
    F(bassWarning, .1, 1);
    F(opacity, .25, 1);
    F(bassLight, 0, 1);
    F(pulse, 0, 1);
    F(detail, 0, 1);
    F(spatial, 0, 1);
    F(glow, 0, 1);
    F(spread, 1, 4);
    I(curve, 0, 3);
    I(fieldMs, 6, 24);
    if (n.fieldMs != 6 && n.fieldMs != 24)
        n.fieldMs = 12;
    B(labels);
    n.scopeView = x.getBoolAttribute("split", false) ? trace::Split : trace::Overlay;
    I(scopeView, trace::Overlay, trace::MidOnly);
    B(peakHold);
    B(auroraSpectrum);
    B(vuPeak);
    B(warnSub);
    B(gpu);
    B(adaptive);
    B(top);
    B(framed);
    B(restore);
#undef I
#undef F
#undef B
    integer("fft", n.dsp.fft, 1024, 16384);
    if ((n.dsp.fft & (n.dsp.fft - 1)) != 0)
        n.dsp.fft = 4096;
    real("smooth", n.dsp.smoothOctaves, 0, 1);
    real("attack", n.dsp.attackMs, 1, 500);
    real("release", n.dsp.releaseMs, 10, 2000);
    real("scopeMs", n.dsp.scopeMs, 2, 100);
    flag("trigger", n.dsp.trigger);
    flag("beatSync", n.dsp.beatSync);
    real("onsetThreshold", n.dsp.onsetThreshold, .15f, .8f);
    n.bounds = x.getStringAttribute("bounds");
    std::array<bool, ModuleCount> used{};
    int at = 0;
    for (auto* m : x.getChildIterator())
        if (m->hasTagName("Module")) {
            int id = m->getIntAttribute("id", -1);
            if (id < 0 || id >= ModuleCount || used[id])
                continue;
            n.order[at++] = id;
            used[id] = true;
            auto weight = m->getDoubleAttribute("weight", 1);
            if (std::isfinite(weight))
                n.weight[id] = float(std::clamp(weight, .4, 4.0));
            n.visible[id] = m->getBoolAttribute("shown", true);
        }
    for (int i = 0; i < ModuleCount; ++i)
        if (!used[i])
            n.order[at++] = i;
    if (std::none_of(n.visible.begin(), n.visible.end(), [](bool v) { return v; }))
        n.visible[0] = true;
    *this = n;
    return true;
}
bool Workspace::save(const juce::File& file) const {
    if (file.getParentDirectory().createDirectory().failed())
        return false;
    juce::TemporaryFile temp(file);
    return temp.getFile().replaceWithText(xml()->toString()) && temp.overwriteTargetFileWithTemporary();
}
} // namespace spectra
