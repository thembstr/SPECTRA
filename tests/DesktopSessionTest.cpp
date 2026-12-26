#include "app/DesktopSession.h"
#include <iostream>

int main() {
    using namespace spectra;
    using namespace juce;
    TemporaryFile scratch(".xml");
    const auto config = scratch.getFile();
    DesktopSession a;
    a.kind = Sources::Device;
    a.device = "USB * (2) & line";
    a.file = config;
    a.workspace.bounds = "14 25 1080 190";
    a.phoneUnits = 60;
    a.loop = true;
    DesktopSession b;
    if (!a.save(config) || !b.read(config) || b.kind != Sources::Device || a.device != b.device ||
        b.file != File{} || a.workspace.bounds != b.workspace.bounds || b.phoneUnits != 60 || !b.loop)
        return 1;
    if (!Sources::hasExactInput({"Other", a.device}, a.device) ||
        Sources::hasExactInput({"USB 1"}, "USB *") || Sources::hasExactInput({"A", "A"}, "A"))
        return 2;
    a.kind = Sources::Plugin;
    a.channel = 3;
    DesktopSession linked;
    if (!a.save(config) || !linked.read(config) || linked.channel != 3 || linked.kind != Sources::Plugin ||
        linked.device.isNotEmpty() || linked.file != File{})
        return 3;
    a.workspace.restore = false;
    a.workspace.theme = 2;
    if (!a.save(config))
        return 4;
    auto xml = XmlDocument::parse(config);
    if (!xml)
        return 5;
    for (auto key : {"audioFile", "source", "inputDevice", "fileLoop", "bounds", "linkSlot"})
        if (xml->hasAttribute(key))
            return 6;
    DesktopSession disabled;
    if (!disabled.read(config) || disabled.workspace.theme != 2 || disabled.workspace.restore || disabled.loop ||
        disabled.kind != DesktopSession{}.kind)
        return 7;
    for (auto invalid : {"<SPECTRA version='2' source='1' fileLoop='1'/>", "<WRONG source='0'/>", "<bad"}) {
        DesktopSession broken;
        if (!config.replaceWithText(invalid) || broken.read(config) || broken.kind != Sources::Off || broken.loop)
            return 8;
    }
    for (auto attributes : {"source='2' audioFile='relative.wav'", "source='3' linkSlot='0'", "source='1x'",
                            "source='1' inputDevice='  '", "source='99'"}) {
        DesktopSession repaired;
        if (!config.replaceWithText(String("<SPECTRA version='1' ") + attributes + "/>") ||
            !repaired.read(config) || repaired.kind != Sources::Off)
            return 9;
    }
    if (!config.replaceWithText("<SPECTRA version='1' source='1'/>"))
        return 10;
    DesktopSession legacy;
    if (!legacy.read(config) || legacy.kind != Sources::Device || legacy.device.isNotEmpty())
        return 11;
    for (auto size : {0, 40, 60, 80, 120}) {
        const int units = portrait::canvasUnits(1200, 900, size);
        if (units != (size == 40 ? 40 : 56) || portrait::canvasUnits(8, 20, size) != 0)
            return 12;
    }
    for (double scale : {1., 1.25, 1.5, 1.75, 2., 2.25})
        for (auto height : {720, 901, 1080, 1440, 2160}) {
            const int units = portrait::scaledUnits(1280, height, 0, scale);
            if (units < height / 16 - 3 || units > height / 16 ||
                std::round(units * 9 * scale) * 16 != std::round(units * 16 * scale) * 9)
                return 13;
        }
    std::cout << "PASS desktop privacy, exact devices, invalid and legacy preferences, phone fit\n";
}
