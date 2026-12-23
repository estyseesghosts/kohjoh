"""Command lines for the source generators the build runs."""

from __future__ import annotations

from pathlib import Path
import sys

import hgss_toolchain


def overlay_command(root: Path, out: Path, objcopy: str) -> list[str]:
    """tools/game/game_overlays.py: group each overlay's data sections and write
    its table and the overlay-ID ld script."""
    gen = out / "gen"
    return [sys.executable, str(hgss_toolchain.TOOLS / "game_overlays.py"),
            "--lsf", str(root / "main.lsf"), "--upstream", str(root),
            "--objdir", str(out / "obj"), "--objcopy", objcopy,
            "--output", str(gen / "overlay_table.c"),
            "--ids-output", str(gen / "overlay_ids.ld"),
            "--header", str(gen / "overlay_ids.h")]


def prepare_command(root: Path, out: Path) -> list[str]:
    """tools/prepare_game_headers.py into the checkout, with the overlay ids
    in the build's gen/ (the checkout itself must stay build-generated)."""
    gen = out / "gen"
    return [sys.executable,
            str(hgss_toolchain.TOOLS / "prepare_game_headers.py"),
            "--root", str(root),
            "--ids-output", str(gen / "overlay_ids.ld"),
            "--header", str(gen / "overlay_ids.h")]


def wifi_stub_command(nm: str, root: Path, objects: list[Path],
                      output: Path) -> list[str]:
    """tools/make_game_wifi_stubs.py over the objects that were compiled.

    The object list (~1,300 absolute paths) travels in a response file:
    on the command line it would pass Windows' 32 KB limit.
    """
    headers = [root / "lib" / "NitroDWC" / "include",
               root / "lib" / "NitroWiFi" / "include",
               root / "lib" / "libVCT" / "include",
               root / "lib" / "libCPS" / "include",
               root / "lib" / "include", root / "include"]
    sources = [root / "lib" / "NitroDWC", root / "lib" / "NitroWiFi",
               root / "lib" / "libCPS", root / "lib" / "libVCT",
               root / "lib" / "dsprot"]
    objects_from = output.parent / "wifi_stubs_objects.txt"
    objects_from.write_text("\n".join(str(p) for p in objects) + "\n",
                            encoding="utf-8")
    cmd = [sys.executable,
           str(hgss_toolchain.TOOLS / "make_game_wifi_stubs.py"),
           "--nm", nm, "--headers"]
    cmd += [str(p) for p in headers if p.is_dir()]
    cmd += ["--sources"] + [str(p) for p in sources if p.is_dir()]
    cmd += ["--output", str(output), "--objects-from", str(objects_from)]
    return cmd
