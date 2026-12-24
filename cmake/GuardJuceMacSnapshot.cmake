# JUCE 7.0.12's native window bitmap API is unavailable starting with SDK 15.
# SPECTRA does not use the native-window helper for rendering, capture or audio.
# Retain the old path with older SDKs; for new SDKs use AppKit's own-window
# content-view bitmap cache. This does not screen-capture other applications.
set(windowing "${JUCE_ROOT}/modules/juce_gui_basics/native/juce_Windowing_mac.mm")
file(READ "${windowing}" contents)
string(REPLACE "\r\n" "\n" contents "${contents}")
if(NOT contents MATCHES "SPECTRA_MAC_SNAPSHOT_GUARD")
    set(begin "static Image createNSWindowSnapshot (NSWindow* nsWindow)\n{")
    set(end "\nImage createSnapshotOfNativeWindow (void* nativeWindowHandle)\n{")
    string(FIND "${contents}" "${begin}" begin_at)
    string(FIND "${contents}" "${end}" end_at)
    if(begin_at EQUAL -1 OR end_at LESS begin_at OR NOT contents MATCHES "CGWindowListCreateImage")
        message(FATAL_ERROR "Unknown JUCE macOS native snapshot code. Use pinned JUCE 7.0.12.")
    endif()
    set(fallback [==[
#if MAC_OS_X_VERSION_MAX_ALLOWED >= 150000 // SPECTRA_MAC_SNAPSHOT_GUARD
static Image createNSWindowSnapshot (NSWindow* nsWindow)
{
    JUCE_AUTORELEASEPOOL
    {
        NSView* content = [nsWindow contentView];
        if (content == nil || NSIsEmptyRect ([content bounds]))
            return {};

        const auto bounds = [content bounds];
        NSBitmapImageRep* bitmap = [content bitmapImageRepForCachingDisplayInRect: bounds];
        if (bitmap == nil)
            return {};

        [content cacheDisplayInRect: bounds toBitmapImageRep: bitmap];
        CGImageRef screenshot = [bitmap CGImage];
        if (screenshot == nullptr)
            return {};

        const auto width = CGImageGetWidth (screenshot);
        const auto height = CGImageGetHeight (screenshot);
        if (width == 0 || height == 0)
            return {};

        Image result (Image::ARGB, (int) width, (int) height, true);
        CGContextDrawImage (juce_getImageContext (result), CGRectMake (0, 0, width, height), screenshot);
        return result;
    }
}
#else
]==])
    string(REPLACE "${begin}" "${fallback}${begin}" contents "${contents}")
    string(REPLACE "${end}" "\n#endif\n${end}" contents "${contents}")
    file(WRITE "${windowing}" "${contents}")
endif()
