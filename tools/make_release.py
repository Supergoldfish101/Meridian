#!/usr/bin/env python3
"""Collect ready-to-flash firmware in dist/. Run after tools/preflight.py succeeds.

    *-full.bin    first install over USB, written at offset 0x0
    *-update.bin  later updates of the garage controller from the dashboard
    *-reset-settings-<offset>.bin  clears the garage settings (forgotten PIN), written at <offset>
"""
import hashlib
import json
import re
import struct
import subprocess
import sys
from pathlib import Path

_cwd = Path.cwd()
# Same reason as preflight.py: keep a mapped-drive path instead of a UNC path.
ROOT = _cwd if (_cwd / "tools" / "embed_web.py").exists() else Path(__file__).parent.parent
DIST = ROOT / "dist"
TARGETS = {
    "garage": (ROOT, "waveshare-relay6ch"),
    "translator": (ROOT / "translator", "shack-head"),
}


def version(project: Path) -> str:
    source = (project / "src" / "main.cpp").read_text(encoding="utf-8")
    return re.search(r'#define FW_VERSION\s+"([^"]+)"', source).group(1)


def flash_layout(project: Path, env: str) -> list[tuple[int, Path]]:
    result = subprocess.run(
        [sys.executable, "-m", "platformio", "project", "metadata", "-e", env, "--json-output"],
        cwd=project, check=True, capture_output=True, text=True, encoding="utf-8")
    extra = json.loads(result.stdout)[env]["extra"]
    parts = [(int(item["offset"], 16), Path(item["path"])) for item in extra["flash_images"]]
    parts.append((int(extra["application_offset"], 16), project / ".pio" / "build" / env / "firmware.bin"))
    return sorted(parts)


def settings_offset(project: Path, env: str) -> int:
    """Start of the LittleFS partition, which Arduino's partition tables label "spiffs"."""
    table = (project / ".pio" / "build" / env / "partitions.bin").read_bytes()
    for at in range(0, len(table), 32):
        magic, _type, _subtype, offset, _size, label = struct.unpack("<HBBII16s", table[at:at + 28])
        if magic == 0x50AA and label.rstrip(b"\0") == b"spiffs":
            return offset
    raise RuntimeError("no settings partition found")


def merge(parts: list[tuple[int, Path]]) -> bytes:
    image = bytearray()
    for offset, path in parts:
        if offset < len(image):
            raise RuntimeError(f"{path.name} overlaps the image before it")
        image += b"\xff" * (offset - len(image))  # erased flash reads as 0xFF
        image += path.read_bytes()
    return bytes(image)


def main() -> int:
    files: dict[str, bytes] = {}
    for label, (project, env) in TARGETS.items():
        ver = version(project)
        firmware = (project / ".pio" / "build" / env / "firmware.bin").read_bytes()
        if ver.encode() + b"\0" not in firmware:
            raise RuntimeError(f"the built {label} firmware is not v{ver}; run tools/preflight.py first")
        files[f"meridian-{label}-v{ver}-full.bin"] = merge(flash_layout(project, env))
        if label == "garage":  # the translator has no over-the-air update
            files[f"meridian-{label}-v{ver}-update.bin"] = firmware
            # Blanking both superblocks makes LittleFS format itself on the next start.
            # Unlike erase-flash, this works with esptool's --no-stub option.
            files[f"meridian-{label}-reset-settings-{settings_offset(project, env):#x}.bin"] = b"\xff" * 8192
    DIST.mkdir(exist_ok=True)
    for old in DIST.glob("meridian-*.bin"):
        old.unlink()
    for name, data in files.items():
        (DIST / name).write_bytes(data)
        print(f"{name}: {len(data):,} bytes")
    sums = "".join(f"{hashlib.sha256(data).hexdigest()}  {name}\n" for name, data in files.items())
    (DIST / "SHA256SUMS.txt").write_text(sums, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
