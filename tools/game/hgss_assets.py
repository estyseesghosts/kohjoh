"""Builds the embedded blobs: PICA shaders and WideArt pictures."""

from __future__ import annotations

import os
from pathlib import Path
import sys

import hgss_toolchain


# The PICA vertex programs port_gx3d_pica.c expects, in DVLE order: the
# polygons, the sun shadows' map, the sun shadows' scene. They are Platinum's
# (3ds_port/ is byte-identical), assembled by picasso and embedded by bin2s.
def shader_sources() -> list[Path]:
    shaders = hgss_toolchain.ENGINE / "graphics" / "pica" / "shaders"
    return sorted(shaders.glob("*.v.pica"))


def shader_objects(out: Path) -> list[Path]:
    """One object per .v.pica: picasso -> .shbin -> bin2s -> as. Each blob is
    exported as <stem>_shbin / <stem>_shbin_size (stem with dots -> '_')."""
    objs = []
    for src in shader_sources():
        objs.append(_one_shader_object(out, src))
    return objs


def wideart_object(out: Path) -> Path:
    """The WideArt pictures (issue #14): wideart/*.png packed by
    engine/tools/wideart/pack_wideart.py into one blob (bands already RGBA5551 in
    the PICA's tile order), embedded by bin2s as wideart_bin /
    wideart_bin_size. No pictures: a valid blob with none, and the renderer
    keeps its edge fills."""
    wdir = out / "wideart"
    wdir.mkdir(parents=True, exist_ok=True)
    blob = wdir / "wideart.bin"
    asm = wdir / "wideart_bin.s"
    obj = wdir / "wideart_bin.o"
    packer = (hgss_toolchain.REPO / "engine" / "tools" / "wideart"
              / "pack_wideart.py")
    proc = hgss_toolchain.run(
        [sys.executable, str(packer),
         "--source", str(hgss_toolchain.REPO / "wideart"),
         "--output", str(blob)])
    if proc.returncode != 0:
        raise RuntimeError(f"pack_wideart: {(proc.stderr or proc.stdout).strip()}")
    print("  " + proc.stdout.strip())
    bin2s = hgss_toolchain.devkit_tool("tools", "bin", "bin2s")
    assembler = hgss_toolchain.devkitarm_bin() / "arm-none-eabi-as"
    if os.name == "nt" and assembler.with_suffix(".exe").is_file():
        assembler = assembler.with_suffix(".exe")
    proc = hgss_toolchain.run([str(bin2s), str(blob)])
    if proc.returncode != 0:
        raise RuntimeError(f"bin2s failed: {(proc.stderr or proc.stdout).strip()}")
    asm.write_text(proc.stdout, encoding="utf-8")
    proc = hgss_toolchain.run([str(assembler), "-o", str(obj), str(asm)])
    if proc.returncode != 0:
        raise RuntimeError(f"as failed: {(proc.stderr or proc.stdout).strip()}")
    return obj


def _one_shader_object(out: Path, src: Path) -> Path:
    shdir = out / "shaders"
    shdir.mkdir(parents=True, exist_ok=True)
    stem = src.name.replace(".v.pica", "")
    shbin = shdir / f"{stem}.shbin"
    asm = shdir / f"{stem}_shbin.s"
    obj = shdir / f"{stem}_shbin.o"
    picasso = hgss_toolchain.devkit_tool("tools", "bin", "picasso")
    bin2s = hgss_toolchain.devkit_tool("tools", "bin", "bin2s")
    assembler = hgss_toolchain.devkitarm_bin() / "arm-none-eabi-as"
    if os.name == "nt" and assembler.with_suffix(".exe").is_file():
        assembler = assembler.with_suffix(".exe")
    proc = hgss_toolchain.run([str(picasso), "-o", str(shbin), str(src)])
    if proc.returncode != 0:
        raise RuntimeError(f"picasso {src.name}: {(proc.stderr or proc.stdout).strip()}")
    proc = hgss_toolchain.run([str(bin2s), str(shbin)])
    if proc.returncode != 0:
        raise RuntimeError(f"bin2s failed: {(proc.stderr or proc.stdout).strip()}")
    asm.write_text(proc.stdout, encoding="utf-8")
    proc = hgss_toolchain.run([str(assembler), "-o", str(obj), str(asm)])
    if proc.returncode != 0:
        raise RuntimeError(f"as failed: {(proc.stderr or proc.stdout).strip()}")
    return obj
