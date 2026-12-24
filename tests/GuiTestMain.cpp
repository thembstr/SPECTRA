#include <juce_events/juce_events.h>
#if JUCE_MAC
#import <AppKit/AppKit.h>
#endif

int runGuiTest(int argc, char** argv);

int main(int argc, char** argv) {
    JUCE_AUTORELEASEPOOL {
#if JUCE_MAC
        // These console tests enter JUCE's [NSApp run] without going through
        // JUCEApplicationBase::main, which normally creates the application.
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
#endif
        juce::ScopedJuceInitialiser_GUI gui;
        return runGuiTest(argc, argv);
    }
}
