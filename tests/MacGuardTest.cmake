# Exercise the SDK compatibility patch from pristine, pinned source on any native runner.
file(SHA256 "${SOURCE}/juce_Windowing_mac.mm" original)
set(JUCE_ROOT "${CMAKE_CURRENT_BINARY_DIR}/guard-test")
set(native "${JUCE_ROOT}/modules/juce_gui_basics/native")
file(MAKE_DIRECTORY "${native}")
configure_file("${SOURCE}/juce_Windowing_mac.mm" "${native}/juce_Windowing_mac.mm" COPYONLY)
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/GuardJuceMacSnapshot.cmake")
file(SHA256 "${windowing}" first)
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/GuardJuceMacSnapshot.cmake")
file(SHA256 "${windowing}" second)
file(SHA256 "${SOURCE}/juce_Windowing_mac.mm" unchanged)
if(NOT original STREQUAL unchanged OR NOT first STREQUAL second OR
   NOT contents MATCHES "SPECTRA_MAC_SNAPSHOT_GUARD" OR
   NOT contents MATCHES "bitmapImageRepForCachingDisplayInRect")
    message(FATAL_ERROR "macOS snapshot patch must be local, present and idempotent")
endif()
