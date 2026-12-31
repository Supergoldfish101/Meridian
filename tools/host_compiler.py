"""Find a C++ compiler on this PC for the host-side regression tests."""
from __future__ import annotations

import os
import shutil
from pathlib import Path


def host_compiler() -> list[str] | None:
    """Return the compiler command, or None. MERIDIAN_TEST_CXX overrides the search."""
    found = os.environ.get("MERIDIAN_TEST_CXX")
    if not found:
        found = next((path for path in map(shutil.which, ("g++", "clang++", "zig")) if path), None)
    if not found:
        msys = Path("C:/msys64/mingw64/bin/g++.exe")
        found = str(msys) if msys.exists() else None
    if not found:
        return None
    return [found, "c++"] if Path(found).stem == "zig" else [found]


def host_env(command: list[str]) -> dict[str, str]:
    """MinGW programs need the compiler's own folder on PATH to find their DLLs."""
    env = os.environ.copy()
    env["PATH"] = str(Path(command[0]).parent) + os.pathsep + env.get("PATH", "")
    return env
