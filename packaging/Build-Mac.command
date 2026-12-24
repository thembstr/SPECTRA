#!/bin/bash
# Build SPECTRA on an Apple Silicon Mac. This script does not install anything.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ "$(uname -s)" != Darwin ] || [ "$(uname -m)" != arm64 ]; then
  echo "Run this script natively on an Apple Silicon Mac." >&2
  exit 2
fi
if ! xcrun --sdk macosx --find clang++ >/dev/null 2>&1; then
  echo "A current Apple Silicon Xcode or Command Line Tools installation is required." >&2
  echo "Install from Apple (xcode-select --install), then rerun this script." >&2
  exit 2
fi
if ! command -v cmake >/dev/null 2>&1 && [ -x /Applications/CMake.app/Contents/bin/cmake ]; then
  export PATH="/Applications/CMake.app/Contents/bin:$PATH"
fi
if ! command -v cmake >/dev/null 2>&1; then
  echo "CMake 3.22 or newer must be available on PATH or in /Applications/CMake.app." >&2
  exit 2
fi
cmake --preset macos-arm64
cmake --build --preset macos-release --parallel "${SPECTRA_JOBS:-4}"
ctest --preset macos-release
build="$PWD/build/macos-arm64"
app="$build/SpectraDesktop_artefacts/Release/SPECTRA Desktop.app"
plugin="$build/SpectraPlugin_artefacts/Release/VST3/SPECTRA.vst3"
test "$(lipo -archs "$app/Contents/MacOS/SPECTRA Desktop")" = arm64
test "$(lipo -archs "$plugin/Contents/MacOS/SPECTRA")" = arm64
mkdir -p dist
stage=$(mktemp -d "$PWD/dist/.macos-stage.XXXXXX")
trap 'rm -rf "$stage"' EXIT
ditto "$app" "$stage/SPECTRA Desktop.app"
ditto "$plugin" "$stage/SPECTRA.vst3"
# Ad-hoc signatures are for local testing, not Developer ID or notarization.
codesign --force --sign - "$stage/SPECTRA Desktop.app"
codesign --force --sign - "$stage/SPECTRA.vst3"
codesign --verify --strict "$stage/SPECTRA Desktop.app"
codesign --verify --strict "$stage/SPECTRA.vst3"
cp "$build/spectra_orbit_render" "$stage/"
codesign --force --sign - "$stage/spectra_orbit_render"
cp README.md LICENSE "$stage/"
ditto Samples "$stage/Samples"
ditto docs "$stage/docs"
mkdir -p "$stage/third_party"
cp third_party/JUCE-LICENSE.md third_party/VST3-LICENSE.txt third_party/NOTICES.md third_party/Chakra-Petch-OFL.txt "$stage/third_party/"
archive="$PWD/dist/SPECTRA-0.7.1-macOS-arm64.zip"
ditto -c -k --sequesterRsrc "$stage" "$archive"
unzip -tq "$archive"
printf '%s\n' "$archive"
