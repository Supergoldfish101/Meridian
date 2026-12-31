#!/usr/bin/env python3
"""Copy the dashboard's wiring diagrams into docs/images as standalone SVG files.

web/index.html is the only source for these drawings. Run after changing one:
    python tools/export_diagrams.py
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
IMAGES = ROOT / "docs" / "images"
DIAGRAMS = {"dgBridge": "h-bridge.svg", "dgConn": "connection-diagram.svg"}


def standalone(html: str, svg_id: str) -> str:
    match = re.search(rf'<svg id="{svg_id}" viewBox="0 0 (\d+) (\d+)".*?</svg>', html, flags=re.S)
    if not match:
        raise RuntimeError(f"{svg_id} is missing from web/index.html")
    width, height = match.groups()
    # The page supplies the dark background, so a file on its own has to bring one.
    background = f'<rect width="{width}" height="{height}" rx="12" fill="#0d0f12"/>'
    return re.sub(r"(<svg[^>]*>)", lambda m: f"{m.group(1)}\n        {background}", match.group(0), count=1) + "\n"


def stale_diagrams(write: bool = False) -> list[str]:
    html = (ROOT / "web" / "index.html").read_text(encoding="utf-8")
    stale = []
    for svg_id, name in DIAGRAMS.items():
        path, want = IMAGES / name, standalone(html, svg_id)
        if not path.exists() or path.read_text(encoding="utf-8") != want:
            stale.append(name)
            if write:
                IMAGES.mkdir(parents=True, exist_ok=True)
                path.write_text(want, encoding="utf-8", newline="\n")
    return stale


if __name__ == "__main__":
    print("Updated:", ", ".join(stale_diagrams(write=True)) or "nothing, already current")
