"""Package an existing Windows Release build, including diagnostics and their hashes."""
import argparse
import hashlib
import os
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
CHECKS = ("spectra_tests", "spectra_vst_host", "spectra_link_test", "spectra_workspace_test",
          "spectra_loopback_probe", "spectra_phosphor_test", "spectra_orbit_test",
          "spectra_live_test", "spectra_clock_test")


def collect(build):
    desktop = build / "SpectraDesktop_artefacts/Release/SPECTRA Desktop.exe"
    vst3 = build / "SpectraPlugin_artefacts/Release/VST3/SPECTRA.vst3"
    module = vst3 / "Contents/x86_64-win/SPECTRA.vst3"
    files = {desktop.name: desktop, "README.md": ROOT / "README.md", "LICENSE": ROOT / "LICENSE",
             "Check-SPECTRA.cmd": ROOT / "packaging/Check-SPECTRA.cmd"}
    for name in ("Open-Orbit.cmd", "Render-Orbit.cmd"):
        files[name] = ROOT / "packaging" / name
    renderer = "spectra_orbit_render.exe"
    path = build / "Release" / renderer
    files[renderer] = path if path.is_file() else build / renderer
    if not module.is_file():
        raise FileNotFoundError(module)
    for directory in (vst3, ROOT / "Samples", ROOT / "docs"):
        for path in sorted(directory.rglob("*")):
            if path.is_file():
                files[path.relative_to(directory.parent).as_posix()] = path
    # These screenshots are from the actual software HUD with labelled illustrative
    # telemetry, not a mock-up or a physical GPU/DAW capture.
    for path in sorted((build / "hud-preview").glob("*.png")):
        files["Previews/" + path.name] = path
    for path in sorted((ROOT / "third_party").iterdir()):
        if path.is_file() and path.suffix in (".md", ".txt"):
            files["third_party/" + path.name] = path
    for name in CHECKS:
        filename = name + ".exe"
        path = build / "Release" / filename
        files["checks/" + filename] = path if path.is_file() else build / filename
    for path in files.values():
        if not path.is_file():
            raise FileNotFoundError(path)
    return files


def package(build, output):
    files = collect(build)
    output.parent.mkdir(parents=True, exist_ok=True)
    # Close and test the temporary ZIP before publishing the finished archive.
    temp = output.with_suffix(output.suffix + ".tmp")
    hashes = []
    try:
        with ZipFile(temp, "w", ZIP_DEFLATED, compresslevel=8) as archive:
            for name, src in sorted(files.items()):
                data = src.read_bytes()
                if name.endswith(".cmd"):
                    data = data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
                archive.writestr(name, data)
                if name.endswith((".exe", ".vst3")):
                    hashes.append(f"{hashlib.sha256(data).hexdigest()}  {name}")
            archive.writestr("BINARY-SHA256.txt", "\n".join(hashes) + "\n")
        with ZipFile(temp) as archive:
            bad = archive.testzip()
            if bad:
                raise ValueError(f"Invalid ZIP member {bad}")
        temp.replace(output)
    finally:
        temp.unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="configured CMake build directory")
    parser.add_argument("output", type=Path, help="destination .zip")
    opts = parser.parse_args()
    package(opts.build.resolve(), opts.output.resolve())
    if os.name == "nt":
        # Run from the extracted package, including paths containing spaces.
        from VerifyWindows import smoke_test
        smoke_test(opts.output.resolve())
