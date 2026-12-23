"""Repository paths, devkitPro tool locations and child processes."""

from __future__ import annotations

import os
from pathlib import Path
import subprocess

REPO = Path(__file__).resolve().parent.parent.parent

# The code this port shares with sinjoh; src/ holds only what is HGSS's own.
ENGINE = REPO / "engine" / "src"
PORT = REPO / "src"
TOOLS = REPO / "tools" / "game"


def devkitpro() -> Path:
    """devkitPro's root (DEVKITPRO, with the container default)."""
    return Path(os.environ.get("DEVKITPRO", "/opt/devkitpro"))


def devkitarm_bin() -> Path:
    """devkitARM's bin/ directory (DEVKITARM, with the container default)."""
    return Path(os.environ.get("DEVKITARM", "/opt/devkitpro/devkitARM")) / "bin"


def target_tools(target: str) -> dict[str, str]:
    """The compile/archive/inspection tools for one target."""
    if target == "host32":
        return {"cc": os.environ.get("HGSS_HOST_CC", "gcc-10"),
                "ar": "ar", "nm": "nm", "objcopy": "objcopy",
                "readelf": "readelf"}
    if target == "3ds":
        prefix = devkitarm_bin() / "arm-none-eabi-"
        return {"cc": str(prefix) + "gcc", "ar": str(prefix) + "gcc-ar",
                "nm": str(prefix) + "nm", "objcopy": str(prefix) + "objcopy",
                "readelf": str(prefix) + "readelf"}
    raise ValueError(f"unknown target {target!r}")


def devkit_tool(*parts: str) -> Path:
    """A devkitPro tool path, with .exe resolved on native Windows.

    The bare names (`picasso`, `3dsxtool`) never exist as files there, so the
    `is_file()` gates would misreport every tool as missing.
    """
    tool = devkitpro().joinpath(*parts)
    if os.name == "nt":
        exe = tool.with_suffix(".exe")
        if exe.is_file():
            return exe
    return tool


def run(cmd: list[str], cwd: Path | None = None,
        env: dict[str, str] | None = None) -> subprocess.CompletedProcess:
    """Run a child with captured output (tasks print their own summaries)."""
    return subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True)
