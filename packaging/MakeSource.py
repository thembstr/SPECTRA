"""Make a release source archive from HEAD, including the pinned JUCE sources."""
from hashlib import sha256
from pathlib import Path
from subprocess import check_output
from tempfile import TemporaryDirectory
from urllib.request import urlopen
from zipfile import ZipFile, ZIP_STORED
import argparse

ROOT = Path(__file__).resolve().parents[1]
JUCE = "third_party/JUCE-7.0.12.tar.gz"
HASH = "94e3b35e1990cd67f59736bb5e1eff1cfd9590b16fea82696f309a8f59452434"
URL = "https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/7.0.12"


def package(output):
    local = ROOT / JUCE
    if local.is_file():
        archive = local.read_bytes()
    else:
        with urlopen(URL, timeout=90) as response:
            archive = response.read()
    if sha256(archive).hexdigest() != HASH:
        raise ValueError("Unexpected JUCE source checksum")
    output = output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output.parent) as tmp:
        stage = Path(tmp) / "source.zip"
        check_output(["git", "-c", "core.autocrlf=false", "archive", "--format=zip", "--prefix=SPECTRA/",
                      "-o", str(stage), "HEAD"], cwd=ROOT)
        with ZipFile(stage, "a") as f:
            f.writestr("SPECTRA/" + JUCE, archive, compress_type=ZIP_STORED)
        with ZipFile(stage) as f:
            if f.testzip() or "SPECTRA/CMakeLists.txt" not in f.namelist():
                raise ValueError("Incomplete source package")
            if not f.read("SPECTRA/packaging/Build-Mac.command").startswith(b"#!/bin/bash\n"):
                raise ValueError("The macOS build script must use Unix newlines")
        stage.replace(output)
    print(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    package(parser.parse_args().output)
