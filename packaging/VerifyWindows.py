"""Verify a trusted local Windows build ZIP, then execute its shipped diagnostics."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
from struct import pack, unpack_from
import subprocess
import tempfile
from zipfile import ZipFile

import MakeRelease as release

PLUGIN = "SPECTRA.vst3/Contents/x86_64-win/SPECTRA.vst3"
METADATA = "SPECTRA.vst3/Contents/Resources/moduleinfo.json"
HASHES = "BINARY-SHA256.txt"
BINARIES = {"SPECTRA Desktop.exe", PLUGIN, "spectra_orbit_render.exe"}
BINARIES.update(f"checks/{name}.exe" for name in release.CHECKS)
PREVIEWS = {"Previews/01-Studio.png": (1440, 620), "Previews/02-Desktop-strip.png": (1588, 191),
            "Previews/03-Phone.png": (540, 960), "Previews/04-Orbit.png": (1280, 720)}
COMMANDS = {"Check-SPECTRA.cmd", "Open-Orbit.cmd", "Render-Orbit.cmd"}


def inspect_pe(name, data):
    """Check the PE32+ header and normal imports without loading the image."""
    def require(ok, message):
        if not ok:
            raise ValueError(f"{name}: {message}")

    require(len(data) >= 64 and data[:2] == b"MZ", "missing DOS header")
    pe, = unpack_from("<I", data, 60)
    require(data[pe:pe + 4] == b"PE\0\0" and pe + 24 <= len(data), "missing PE header")
    machine, count, size, flags = unpack_from("<HH12xHH", data, pe + 4)
    opt = pe + 24
    sections = opt + size
    require(machine == 0x8664 and data[opt:opt + 2] == b"\x0b\x02", "expected x64 PE32+")
    require(flags & 2 and bool(flags & 0x2000) == (name == PLUGIN), "incorrect EXE/DLL flags")
    require(size >= 128 and 0 < count <= 96 and sections + 40 * count <= len(data), "invalid sections")

    def offset(rva):
        for pos in range(sections, sections + 40 * count, 40):
            base, length, start = unpack_from("<III", data, pos + 12)
            if base <= rva < base + length and start + length <= len(data):
                return start + rva - base
        raise ValueError(f"{name}: invalid import address")

    # PE32+ data directory 1 points to a table of 20-byte IMAGE_IMPORT_DESCRIPTORs.
    table, length = unpack_from("<II", data, opt + 120)
    start = offset(table)
    require(40 <= length <= len(data) - start, "invalid import table")
    for pos in range(start, start + length - 19, 20):
        if data[pos:pos + 20] == bytes(20):
            require(pos > start, "empty imports")
            return
        addr, = unpack_from("<I", data, pos + 12)
        begin = offset(addr)
        end = data.find(b"\0", begin, begin + 256)
        require(end > begin, "invalid dependency name")
        dll = data[begin:end].decode("ascii").lower()
        require(re.fullmatch(r"[\w+.\-]+\.dll", dll), "invalid dependency path")
        require(not re.match(r"(vcruntime|msvcp\d|msvcr\d|concrt\d|libgcc|libstdc\+\+|libwinpthread)", dll),
                f"requires dynamic compiler runtime {dll}")
        if os.name == "nt" and not dll.startswith(("api-ms-", "ext-ms-")):
            require((Path(os.environ["SystemRoot"]) / "System32" / dll).is_file(), f"missing {dll}")
    raise ValueError(f"{name}: unterminated import table")


def verify(archive):
    # Permit only known package paths. In particular, never extract unlisted DLLs or scripts.
    root = release.ROOT
    assets = {p.relative_to(root).as_posix() for d in ("docs", "Samples", "third_party")
              for p in (root / d).rglob("*") if p.is_file() and
              (d != "third_party" or p.suffix in (".txt", ".md"))}
    expected = assets | BINARIES | COMMANDS | set(PREVIEWS) | {METADATA, HASHES, "README.md", "LICENSE"}
    names = archive.namelist()
    if len(names) != len(set(names)) or set(names) != expected:
        raise ValueError(f"Duplicate, missing or unexpected ZIP entries: {sorted(expected ^ set(names))}")
    if sum(info.file_size for info in archive.infolist()) > 512 * 1024**2:
        raise ValueError("Unexpectedly large Windows package")
    for name in COMMANDS:
        source = (root / "packaging" / name).read_bytes().replace(b"\r\n", b"\n")
        if archive.read(name) != source.replace(b"\n", b"\r\n"):
            raise ValueError(f"Unexpected script contents: {name}")

    hashes = []
    for name in sorted(BINARIES):
        data = archive.read(name)
        inspect_pe(name, data)
        hashes.append(f"{hashlib.sha256(data).hexdigest()}  {name}\n")
    if archive.read(HASHES) != "".join(hashes).encode():
        raise ValueError(f"{HASHES} must match every packaged binary exactly")

    # The pinned VST3 SDK writes JSON5 with trailing commas on array/object members.
    info = json.loads(re.sub(r",(?=\s*[]}])", "", archive.read(METADATA).decode()))
    project = (root / "CMakeLists.txt").read_text(encoding="utf-8")
    version = re.search(r"project\(Spectra VERSION ([\d.]+)", project).group(1)
    if (info.get("Version") != version or info.get("Factory Info", {}).get("Vendor") != "Spectra Audio"
            or not any(c.get("Name") == "SPECTRA" and c.get("Category") == "Audio Module Class"
                       and re.fullmatch("[0-9a-fA-F]{32}", c.get("CID", "")) for c in info.get("Classes", []))):
        raise ValueError(f"Expected SPECTRA {version} audio class in {METADATA}")

    for name, size in PREVIEWS.items():
        png = archive.read(name)
        if not (png.startswith(b"\x89PNG\r\n\x1a\n" + pack(">I4sII", 13, b"IHDR", *size))
                and png.endswith(b"IEND\xaeB\x60\x82")):
            raise ValueError(f"Expected {size[0]}x{size[1]} PNG: {name}")


def smoke_test(path):
    if os.name != "nt":
        raise SystemExit("Run Windows package diagnostics natively on Windows.")
    with ZipFile(path) as archive, tempfile.TemporaryDirectory(prefix="SPECTRA smoke ") as stage:
        verify(archive)
        archive.extractall(stage)  # Includes CRC verification of every extracted resource.
        cmd = Path(os.environ["SystemRoot"]) / "System32" / "cmd.exe"
        subprocess.run([str(cmd), "/d", "/c", "Check-SPECTRA.cmd"], cwd=stage, timeout=180, check=True)
    print(f"PASS packaged checks, {len(BINARIES)} x64 binaries, VST3 metadata and {len(PREVIEWS)} previews")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    smoke_test(parser.parse_args().archive)
