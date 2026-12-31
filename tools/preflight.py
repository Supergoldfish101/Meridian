#!/usr/bin/env python3
"""Release preflight for both MERIDIAN firmware targets (never flashes hardware)."""

from __future__ import annotations

import gzip
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from embed_web import ASSETS, asset_bytes
from export_diagrams import stale_diagrams
from host_compiler import host_compiler


_cwd = Path.cwd()
# Keep a mapped-drive path on Windows: several ESP32 toolchain helpers invoke
# cmd.exe, which cannot use a UNC current directory.
ROOT = _cwd if (_cwd / "tools" / "embed_web.py").exists() else Path(__file__).parent.parent


def run(args: list[str], cwd: Path = ROOT) -> None:
    print("+", " ".join(args))
    subprocess.run(args, cwd=cwd, check=True)


def check_versions() -> None:
    """The firmware, demo, README badge and changelog must name the same release."""
    def find(path: str, pattern: str) -> str:
        match = re.search(pattern, (ROOT / path).read_text(encoding="utf-8"))
        if not match:
            raise RuntimeError(f"no version found in {path}")
        return match.group(1)

    versions = {
        "src/main.cpp": find("src/main.cpp", r'#define FW_VERSION\s+"([^"]+)"'),
        "web/index.html": find("web/index.html", r'const DEMO_VER="([^"]+)"'),
        "README.md": find("README.md", r"badge/firmware-v([0-9.]+)-"),
        "CHANGELOG.md": find("CHANGELOG.md", r"(?m)^## ([0-9.]+)"),
    }
    if len(set(versions.values())) != 1:
        raise RuntimeError(f"version mismatch: {versions}")


def check_dashboard() -> None:
    html_path = ROOT / "web" / "index.html"
    header_path = ROOT / "src" / "webui.h"
    html = asset_bytes(html_path)
    header = header_path.read_text(encoding="utf-8")
    def embedded_array(name: str) -> bytes:
        match = re.search(rf"const uint8_t {name}\[\] PROGMEM = \{{(.*?)\n\}};", header, flags=re.S)
        if not match:
            raise RuntimeError(f"{name} is missing from src/webui.h")
        return bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", match.group(1)))

    embedded = embedded_array("WEBUI_GZ")
    expected = gzip.compress(html, compresslevel=9, mtime=0)
    if embedded != expected:
        raise RuntimeError("src/webui.h is not the current web/index.html")
    if gzip.decompress(embedded) != html:
        raise RuntimeError("embedded dashboard failed gzip round-trip")

    for name, path in ASSETS.items():
        if embedded_array(name) != asset_bytes(path):
            raise RuntimeError(f"{name} is not current in src/webui.h")
    manifest = json.loads(ASSETS["PWA_MANIFEST"].read_text(encoding="utf-8"))
    if manifest.get("display") != "standalone" or not manifest.get("icons"):
        raise RuntimeError("PWA manifest is missing standalone display or icons")

    scripts = re.findall(rb"<script[^>]*>(.*?)</script>", html, flags=re.I | re.S)
    node = shutil.which("node")
    if node and scripts:
        with tempfile.NamedTemporaryFile("wb", suffix=".js", delete=False) as tmp:
            tmp.write(b"\n".join(scripts))
            tmp_path = Path(tmp.name)
        try:
            run([node, "--check", str(tmp_path)])
            run([node, str(ROOT / "tools" / "test_calibration_ui.cjs")])
        finally:
            tmp_path.unlink(missing_ok=True)
    else:
        print("! Node.js unavailable; skipped JavaScript parser check")


def check_math() -> None:
    def travel(raw_fraction: float, k: float = 0.94) -> float:
        return k * raw_fraction / (k + 1.0 - raw_fraction)

    for raw, want in ((0.0, 0.0), (97.0 / 144.0, 0.5), (1.0, 1.0)):
        got = travel(raw)
        if abs(got - want) > 1e-6:
            raise RuntimeError(f"feedback correction invariant failed: {raw=} {got=} {want=}")

    # Physical heading measurements: a tuned ratio should match both observations.
    for adc, expected in ((1097, 180.0), (1716, 360.0)):
        actual = 450.0 * travel((adc - 7) / (1933 - 7), 1.04)
        if abs(actual - expected) > 0.5:
            raise RuntimeError(f"tuned feedback error: {adc=} {actual=} {expected=}")
    for k in (0.1, 0.94, 1.0, 1.04, 10.0):
        assert abs(travel(0.0, k)) < 1e-6
        assert abs(travel(1.0, k) - 1.0) < 1e-6


def read_artifact(path: Path) -> bytes:
    # Windows network shares can briefly refuse to read a file that was just linked.
    for attempt in range(5):
        try:
            return path.read_bytes()
        except OSError:
            if attempt == 4:
                raise
            time.sleep(1)
    raise AssertionError("unreachable")


def artifact(label: str, path: Path, maximum: int) -> None:
    data = read_artifact(path)
    size = len(data)
    digest = hashlib.sha256(data).hexdigest().upper()
    if size >= maximum:
        raise RuntimeError(f"{label} image is too large: {size} >= {maximum}")
    print(f"{label}: {size:,} bytes, SHA-256 {digest}")


def main() -> int:
    run([sys.executable, str(ROOT / "tools" / "embed_web.py")])
    check_versions()
    check_dashboard()
    if stale := stale_diagrams():
        raise RuntimeError(f"run tools/export_diagrams.py; out of date: {', '.join(stale)}")
    check_math()
    if host_compiler():
        run([sys.executable, str(ROOT / "tools" / "test_antenna_state.py")])
    else:
        print("! No C++ compiler found: skipped the antenna test. Set MERIDIAN_TEST_CXX before a release.")
    run([sys.executable, "-m", "platformio", "run"])
    run([sys.executable, "-m", "platformio", "run"], ROOT / "translator")
    artifact("garage", ROOT / ".pio/build/waveshare-relay6ch/firmware.bin", 3_342_336)
    artifact("translator", ROOT / "translator/.pio/build/shack-head/firmware.bin", 1_310_720)
    print("PREFLIGHT OK — no device was flashed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
