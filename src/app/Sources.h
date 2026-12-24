#pragma once
#include "runtime/Link.h"
#include <juce_audio_utils/juce_audio_utils.h>
namespace spectra {
class Sources : private juce::AudioIODeviceCallback {
  public:
    enum Kind { System, Device, FileInput, Plugin, Off };
    Sources();
    ~Sources() override;
    void select(Kind, int linkSlot = 1, juce::File file = {}, juce::String device = {});
#if JUCE_MAC
    static void requestMacSystemPermission();
#endif
    const juce::String& device() const { return selectedDevice; }
    static bool hasExactInput(const juce::StringArray& names, const juce::String& name) {
        return name.isNotEmpty() && std::count(names.begin(), names.end(), name) == 1;
    }
    juce::StringArray devices();
    juce::String label() const;
    Kind kind() const { return active; }
    int slot() const { return receiver.selected(); }
    const juce::File& file() const { return currentFile; }
    std::atomic<bool> loop{false};
    FrameStore& feed() { return active == Plugin ? remote : engine.store; }
    Engine engine;

  private:
    FrameStore remote;
    Link receiver;
    Kind active = System;
    juce::AudioDeviceManager manager;
    juce::AudioFormatManager formats;
    mutable std::mutex lock;
    juce::String status;
    std::atomic<bool> running{false};
    std::thread thread;
    juce::File currentFile;
    juce::String selectedDevice;
    void stop();
    void statusText(juce::String);
    void readFile(juce::File);
    void captureSystem();
    void audioDeviceAboutToStart(juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const*, int, int,
                                          const juce::AudioIODeviceCallbackContext&) override;
};
} // namespace spectra
