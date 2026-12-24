#pragma once
#include "Sources.h"
#include "ui/Workspace.h"
#include "ui/PortraitLayout.h"

namespace spectra {
// Desktop-only state stays out of portable presets and DAW projects.
struct DesktopSession {
    Workspace workspace;
#if JUCE_WINDOWS || JUCE_MAC
    Sources::Kind kind = Sources::System;
#else
    Sources::Kind kind = Sources::Device;
#endif
    juce::String device;
    juce::File file;
    int channel = 1, phoneUnits = 0;
    bool loop = false;

    DesktopSession() { workspace.layout = 1; }

    bool read(const juce::File& config) {
        if (!config.existsAsFile())
            return true;
        // Never act on source attributes from unreadable or newer settings.
        auto xml = config.getSize() <= 1024 * 1024 ? juce::XmlDocument::parse(config) : nullptr;
        if (!xml || xml->getStringAttribute("version") != "1" || !workspace.load(*xml)) {
            kind = Sources::Off;
            return false;
        }
        const auto units = xml->getStringAttribute("phoneUnits");
        for (int size : portrait::sizes)
            if (units == juce::String(size))
                phoneUnits = size;

        if (!workspace.restore) {
            workspace.bounds.clear();
            return true;
        }
        loop = xml->getBoolAttribute("fileLoop", false);
        const auto source = xml->getStringAttribute("source");
        kind = Sources::Off;
        if (source == juce::String(Sources::Device)) {
            device = xml->getStringAttribute("inputDevice");
            if (device.isEmpty() || (device.trim().isNotEmpty() && device.length() <= 1024))
                kind = Sources::Device;
        } else if (source == juce::String(Sources::FileInput)) {
            const auto path = xml->getStringAttribute("audioFile");
            if (juce::File::isAbsolutePath(path)) {
                file = juce::File(path);
                kind = Sources::FileInput;
            }
        } else if (source == juce::String(Sources::Plugin)) {
            const auto slot = xml->getStringAttribute("linkSlot", "1");
            if (slot.length() == 1 && slot.containsOnly("1234")) {
                channel = slot.getIntValue();
                kind = Sources::Plugin;
            }
#if JUCE_WINDOWS || JUCE_MAC
        } else if (source == juce::String(Sources::System)) {
            kind = Sources::System;
#endif
        }
        return true;
    }

    bool save(const juce::File& config) const {
        auto xml = workspace.xml();
        xml->setAttribute("phoneUnits", phoneUnits);
        if (workspace.restore) {
            xml->setAttribute("source", int(kind));
            xml->setAttribute("fileLoop", loop);
            if (kind == Sources::Plugin)
                xml->setAttribute("linkSlot", channel);
            if (kind == Sources::Device && device.isNotEmpty())
                xml->setAttribute("inputDevice", device);
            if (kind == Sources::FileInput)
                xml->setAttribute("audioFile", file.getFullPathName());
        } else {
            xml->removeAttribute("bounds");
        }
        if (config.getParentDirectory().createDirectory().failed())
            return false;
        juce::TemporaryFile temp(config);
        return temp.getFile().replaceWithText(xml->toString()) && temp.overwriteTargetFileWithTemporary();
    }
};
} // namespace spectra
