# Dependency notices

CMake downloads the original JUCE 7.0.12 release archive when it is absent. Build-time patches apply only to private extracted/copied source: Windows display-driver guards and, for macOS SDK 15 or newer, an AppKit content-view fallback for JUCE’s removed native snapshot API. SPECTRA’s own renderer, OS recording and ScreenCaptureKit audio capture do not use that helper. The offline ZIP includes it. CMake verifies SHA-256 `94e3b35e1990cd67f59736bb5e1eff1cfd9590b16fea82696f309a8f59452434`. Its modules include Steinberg’s VST3 SDK and retain the upstream source notices. The original JUCE and VST3 license texts accompany the Windows package. The corresponding SPECTRA source and bundled JUCE source are in the matching source ZIP.

The GitHub Windows build uses Visual Studio 2022. The 0.6.0 and 0.7.0 Windows cross-builds use LLVM-MinGW with Clang 21.1.0-rc2. LLVM and MinGW runtime notices are included. The earlier 0.3.1 Windows build used GCC 14 with Debian MinGW-w64. GCC runtime, MinGW-w64 and libwinpthread notices are included. The LLVM runtime notice is retained for the historical 0.3.0 build. Wine, QEMU, FFmpeg and pluginval are validation tools and are not included in the application.

- [JUCE 7.0.12](https://github.com/juce-framework/JUCE/releases/tag/7.0.12)
- [LLVM-MinGW release](https://github.com/mstorsjo/llvm-mingw/releases/tag/20250730)
- [MinGW-w64](https://www.mingw-w64.org/)


The HUD uses Chakra Petch Regular and SemiBold, copyright 2018 The Chakra Petch Project Authors, distributed unmodified under SIL Open Font License 1.1. Font files and the full copyright/license are included. Upstream: [Google Fonts snapshot](https://github.com/google/fonts/tree/4febb7aee8aa924ee197e5d6e47365ea4bbb1426/ofl/chakrapetch); see [Chakra-Petch-OFL.txt](Chakra-Petch-OFL.txt).
