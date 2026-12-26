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
# Record the runner and the actual SDK selected by xcrun. Keep juceaide's nested
# build within a standard arm64 runner's memory budget as well.
sw_vers
uname -m
xcrun --sdk macosx --show-sdk-version
xcrun --sdk macosx clang++ --version
cmake --version
export CMAKE_BUILD_PARALLEL_LEVEL="${SPECTRA_JOBS:-2}"
cmake --preset macos-arm64 -DCMAKE_OSX_SYSROOT="$(xcrun --sdk macosx --show-sdk-path)"
cmake --build --preset macos-release --parallel "$CMAKE_BUILD_PARALLEL_LEVEL"
ctest --preset macos-release --no-tests=error --timeout 90 --output-junit "$PWD/build/macos-arm64/ctest.xml"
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
ditto "$build/hud-preview" "$stage/Previews"
if [ -n "${GITHUB_SHA:-}" ]; then
  printf '%s\n' "$GITHUB_SHA" > "$stage/REVISION.txt"
fi
ditto Samples "$stage/Samples"
ditto docs "$stage/docs"
mkdir -p "$stage/third_party"
cp third_party/JUCE-LICENSE.md third_party/VST3-LICENSE.txt third_party/NOTICES.md third_party/Chakra-Petch-OFL.txt "$stage/third_party/"
version=$(awk '/^CMAKE_PROJECT_VERSION:STATIC=/{split($0, a, "=");print a[2]}' "$build/CMakeCache.txt")
test -n "$version"
archive="$PWD/dist/SPECTRA-$version-macOS-arm64.zip"
# Verify what a recipient extracts. Keep the previous archive until all checks pass.
work=$(mktemp -d "$PWD/dist/.verify.XXXXXX")
trap 'rm -rf "$stage" "$work"' EXIT
ditto -c -k --sequesterRsrc "$stage" "$work/candidate.zip"
unzip -tq "$work/candidate.zip"
ditto -x -k "$work/candidate.zip" "$work/install"
cd "$work/install"
for binary in "SPECTRA Desktop.app/Contents/MacOS/SPECTRA Desktop" \
              "SPECTRA.vst3/Contents/MacOS/SPECTRA" spectra_orbit_render; do
  file "$binary"
  test "$(lipo -archs "$binary")" = arm64
  test -x "$binary"
  if otool -L "$binary" | grep -E '(/usr/local/|/opt/homebrew/|/Users/)'; then
    echo "Non-portable dependency in $binary" >&2
    exit 1
  fi
done
for item in "SPECTRA Desktop.app" "SPECTRA.vst3" spectra_orbit_render; do
  codesign --verify --strict --verbose "$item"
done
for bundle in "SPECTRA Desktop.app" "SPECTRA.vst3"; do
  plutil -lint "$bundle/Contents/Info.plist"
done
test -s SPECTRA.vst3/Contents/Resources/moduleinfo.json
test -s Previews/03-Phone.png
"./SPECTRA Desktop.app/Contents/MacOS/SPECTRA Desktop" --check-desktop
"./SPECTRA Desktop.app/Contents/MacOS/SPECTRA Desktop" --check-desktop --scale-125
"$build/spectra_vst_host" "$PWD/SPECTRA.vst3"
mv "$work/candidate.zip" "$archive"
shasum -a 256 "$archive"
