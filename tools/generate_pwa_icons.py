#!/usr/bin/env python3
"""Generate MERIDIAN PWA icons without external image dependencies."""

from __future__ import annotations

import struct
import zlib
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WEB = ROOT / "web"
COLORS = {
    "bg": (13, 15, 18),
    "panel": (21, 24, 29),
    "amber": (240, 166, 60),
    "grey": (95, 106, 121),
}


def png_chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


def icon_png(size: int) -> bytes:
    samples = 3
    denominator = 2 * samples * size
    rows = bytearray()
    palette = [COLORS["bg"], COLORS["panel"], COLORS["amber"], COLORS["grey"]]
    for py in range(size):
        rows.append(0)
        for px in range(size):
            counts = [0, 0, 0, 0]
            for sy in range(samples):
                for sx in range(samples):
                    x = (2 * px * samples + 2 * sx + 1) * 512 - 256 * denominator
                    y = (2 * py * samples + 2 * sy + 1) * 512 - 256 * denominator
                    radius2 = x * x + y * y
                    color = 0
                    if radius2 <= (183 * denominator) ** 2:
                        color = 2 if radius2 >= (165 * denominator) ** 2 else 1
                    if abs(x) * 168 + abs(y) * 30 <= 30 * 168 * denominator:
                        color = 2
                    if abs(x) * 30 + abs(y) * 168 <= 168 * 30 * denominator:
                        color = 3
                    if radius2 <= (31 * denominator) ** 2:
                        color = 0
                    counts[color] += 1
            total = samples * samples
            rgb = tuple(sum(palette[i][channel] * counts[i] for i in range(4)) // total for channel in range(3))
            rows.extend(rgb)
    ihdr = struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", ihdr) + png_chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + png_chunk(b"IEND", b"")


def main() -> None:
    for size in (192, 512):
        path = WEB / f"icon-{size}.png"
        data = icon_png(size)
        path.write_bytes(data)
        print(f"{path.name}: {len(data)} bytes")


if __name__ == "__main__":
    main()
