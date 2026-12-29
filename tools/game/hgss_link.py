"""The link command and the reading of its output."""

from __future__ import annotations

from pathlib import Path
import re

import hgss_target
import hgss_toolchain

UNDEFINED_RE = re.compile(r"undefined reference to [`']([^']+)'")


def _tool_path(p) -> str:
    """A path a native-Windows tool reads from a file. MSYS converts
    command-line arguments, never response-file contents: /c/x -> C:/x."""
    q = Path(p).as_posix()
    if len(q) > 3 and q[0] == "/" and q[2] == "/" and q[1].isalpha():
        return q[1].upper() + ":" + q[2:]
    return q


HOT_ORDER = Path(__file__).resolve().parent / "hot_order.ld"


def link_order(out: Path) -> Path:
    """Keep the release layout. Profiling changes GCC's inlining choices."""
    if hgss_target.profile_mode() != "profile":
        return HOT_ORDER
    order = HOT_ORDER.read_text(encoding="utf-8")
    for section in ("sound_lock_as.isra.0", "box_visibility", "decode_words_impl"):
        order = order.replace(f"  *(.text.{section})\n", "")
    order = order.replace("  *(.text.dl_replay_tail_restore)",
                          "  *(.text.dl_replay_impl)\n  *(.text.dl_replay_tail_restore)")
    path = out / "hot_order_profile.ld"
    path.write_text(order, encoding="utf-8")
    return path


def link_command(options: hgss_target.BuildOptions, cc: str, target: str,
                 app_objects: list[Path],
                 game_objects: list[Path], stub_objects: list[Path],
                 overlay_table: Path, overlay_ids: Path,
                 libs: list[Path], binary: Path,
                 rsp_path: Path) -> list[str]:
    """The link. Game objects go through a response file (over a thousand
    paths); the overlay table is last among the game's objects so its 4-byte
    section tails land at the end (tools/game/game_overlays.py).

    Response-file entries use forward slashes: GNU ld processes backslashes
    as escapes inside @files, so native Windows spellings arrive mangled."""
    ordered = list(app_objects) + list(game_objects) + list(stub_objects)
    rsp_path.write_text("\n".join(_tool_path(p) for p in ordered) + "\n",
                        encoding="utf-8")
    if target == "host32":
        flags = [*hgss_target.HOST_FLAGS, "-no-pie", "-pthread"]
        # --trace-pxi/--trace-irq: the diagnostic wrappers in pc_trace.c (the
        # port layer itself stays byte-identical to platinum.lock).
        wraps = ["-Wl,--wrap=PXI_SendWordByFifo",
                 "-Wl,--wrap=NitroPort_Arm7Reply",
                 "-Wl,--wrap=NitroPort_RaiseIrq",
                 "-Wl,--wrap=OS_WaitIrq"]
        extra = ["-lm", "-pthread", *wraps]
        if options.sanitize:
            # ASan's runtime references the C++ allocation helpers through
            # the MSL new objects; the normal link deliberately has no
            # libstdc++.
            extra += hgss_target.SANITIZE_FLAGS + ["-lstdc++"]
    else:
        # devkitARM's crt0 (3dsx.specs) provides _start and calls main; the
        # program is a normal libctru/citro3d one.
        pro = hgss_toolchain.devkitpro()
        flags = [*hgss_target.ARM_FLAGS, "-specs=3dsx.specs",
                 f"-L{pro / 'libctru' / 'lib'}",
                 f"-L{pro / 'portlibs' / '3ds' / 'lib'}",
                 "-Wl,--undefined=kj_game_main", "-Wl,--undefined=NitroMain",
                 # the DS side is 4-byte enums by design; no enum crosses the bridge
                 "-Wl,--no-enum-size-warning",
                 # Short GPU commands and uniform uploads
                 # (engine/src/graphics/pica/gpu_commands.c, gpu_uniforms.c).
                 "-Wl,--wrap=GPUCMD_Add", "-Wl,--wrap=C3D_UpdateUniforms",
                 # Which hot functions share instruction cache sets
                 # (engine/tools/layout/hot_order.py, which reads the map).
                 f"-Wl,--section-ordering-file={link_order(binary.parent)}",
                 f"-Wl,-Map={binary.with_suffix('.map')}"]
        extra = ["-lcitro3d", "-lctru", "-lm"]
    cmd = [cc, *flags, "-Wl,--gc-sections",
           "-Wl,--wrap=ErrorHandling_AssertFail", f"@{rsp_path}",
           str(overlay_table), "-Wl,--start-group"]
    cmd += [str(p) for p in libs]
    cmd += ["-Wl,--end-group", str(overlay_ids), *extra, "-o", str(binary)]
    return cmd


def unresolved_symbols(text: str) -> list[str]:
    """Unique undefined symbols in a linker's output, in first-seen order."""
    seen: dict[str, None] = {}
    for name in UNDEFINED_RE.findall(text):
        seen.setdefault(name, None)
    return list(seen)
