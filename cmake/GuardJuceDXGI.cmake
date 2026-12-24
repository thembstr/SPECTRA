# JUCE 7.0.12 assumes DXGI can create a factory and enumerate outputs even
# when the platform has no display adapter. The timer-driven software panels
# can operate without vblank notifications. Edit only the private build copy.
set(windowing "${JUCE_ROOT}/modules/juce_gui_basics/native/juce_Windowing_windows.cpp")
file(READ "${windowing}" contents)
string(REPLACE "\r\n" "\n" contents "${contents}")
function(replace_checked before after)
    string(FIND "${contents}" "${before}" where)
    if(where EQUAL -1)
        message(FATAL_ERROR "Unknown JUCE Windows display code. Use the pinned JUCE 7.0.12 source.")
    endif()
    string(REPLACE "${before}" "${after}" updated "${contents}")
    set(contents "${updated}" PARENT_SCOPE)
endfunction()
if(NOT contents MATCHES "SPECTRA_DXGI_GUARD")
    replace_checked(
        "CreateDXGIFactory (__uuidof (IDXGIFactory), (void**)factory.resetAndGetPointerAddress());"
        "const HRESULT result = CreateDXGIFactory (__uuidof (IDXGIFactory), (void**)factory.resetAndGetPointerAddress()); // SPECTRA_DXGI_GUARD")
    replace_checked(
        "while (factory->EnumAdapters (i, adapter.resetAndGetPointerAddress()) != DXGI_ERROR_NOT_FOUND)"
        "while (SUCCEEDED (result) && factory != nullptr && factory->EnumAdapters (i, adapter.resetAndGetPointerAddress()) == S_OK && adapter != nullptr)")
    replace_checked(
        "while (adapter->EnumOutputs (i, output.resetAndGetPointerAddress()) != DXGI_ERROR_NOT_FOUND)"
        "while (adapter->EnumOutputs (i, output.resetAndGetPointerAddress()) == S_OK && output != nullptr)")
    replace_checked(
        "    void reconfigureDisplays()"
        "    bool hasVBlankSource (const VBlankListener& listener) const
        {
            return std::any_of (threads.begin(), threads.end(), [&listener] (const auto& thread) { return thread->hasListener (listener); });
        }

        void reconfigureDisplays()")
    replace_checked(
        "        deferredRepaints.add ((area.toDouble() * getPlatformScaleFactor()).getSmallestIntegerContainer());"
        "        deferredRepaints.add ((area.toDouble() * getPlatformScaleFactor()).getSmallestIntegerContainer());
            if (hwnd != nullptr && ! VBlankDispatcher::getInstance()->hasVBlankSource (*this))
                dispatchDeferredRepaints();")
    replace_checked(
        "if (output->WaitForVBlank() == S_OK)
                triggerAsyncUpdate();
            else
                Thread::sleep (1);"
        "if (output->WaitForVBlank() != S_OK)
                Thread::sleep (16);
            triggerAsyncUpdate();")
    file(WRITE "${windowing}" "${contents}")
endif()

# A failed WGL context still installs JUCE's cached image. Its initial viewport
# callback runs before SPECTRA's message-thread timer can switch to software.
set(gl_context "${JUCE_ROOT}/modules/juce_opengl/opengl/juce_OpenGLContext.cpp")
file(READ "${gl_context}" contents)
string(REPLACE "\r\n" "\n" contents "${contents}")
if(NOT contents MATCHES "SPECTRA_WGL_GUARD")
    replace_checked(
        "    void updateViewportSize()\n    {\n        JUCE_ASSERT_MESSAGE_THREAD"
        "    void updateViewportSize()\n    {\n        JUCE_ASSERT_MESSAGE_THREAD\n\n        if (nativeContext == nullptr || component.getLocalBounds().isEmpty()) // SPECTRA_WGL_GUARD\n            return;")
    file(WRITE "${gl_context}" "${contents}")
endif()
