"""Builds libnitro.a and libnitrosystem.a and tracks their mode markers."""

from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys

import hgss_target
import hgss_toolchain


def palette_sdk_mode_matches(out: Path) -> bool:
    marker = out / "sdk" / ".palette-hash-mode"
    wanted = "1" if os.environ.get("HGSS_PALETTE_HASH") == "1" else "0"
    return marker.is_file() and marker.read_text().strip() == wanted


def gx3d_sdk_mode() -> str:
    """Combined toggle state for the geometry flags compiled into libnitro.a
    (port_gx3d.c). Make does not track environment flags; the marker below
    invalidates the affected object whenever any of them toggles."""
    return ",".join("1" if os.environ.get(v) == "1" else "0" for v in
                    ("HGSS_GX3D_HOTLOOP", "HGSS_GX3D_LISTCACHE", "HGSS_GX3D_STATEDEDUP",
                     "HGSS_GX3D_FUSEHASH", "HGSS_GX3D_LAZYINSERT"))


def profile_mode_matches(out: Path) -> bool:
    marker = out / "sdk" / ".profile-mode"
    return (marker.is_file()
            and marker.read_text().strip() == hgss_target.profile_mode())


def bench_mode() -> str:
    """The automated-benchmark mode compiled into the 3DS shell.

    HGSS_BENCH=1 builds a test artifact with the hb:ldr chainload path
    (docs/autobench.md). Anything else builds the normal shell with no
    chainloading code at all."""
    return "bench" if os.environ.get("HGSS_BENCH") == "1" else "normal"


def bench_mode_matches(out: Path) -> bool:
    marker = out / ".bench-mode"
    return marker.is_file() and marker.read_text().strip() == bench_mode()


def build_libraries(root: Path, target: str, out: Path, jobs: int) -> tuple[bool, list[Path]]:
    """libnitro.a and libnitrosystem.a through tools/game/hgss_nitro.py.

    Returns whether both built and the archives that exist. The caller must
    treat a false first result as a hard error: linking stale prebuilt
    archives after a failed library build produces a binary whose headers,
    modes and symbols disagree with the current sources without any link
    error to announce it.
    """
    sdk_out = out / "sdk"
    # Make does not track changed environment flags. Invalidate the one
    # affected generated object whenever this experiment is toggled, including
    # an existing output that predates the marker, so the sidecar is truthful.
    palette_mode = "1" if os.environ.get("HGSS_PALETTE_HASH") == "1" else "0"
    palette_marker = sdk_out / ".palette-hash-mode"
    if not palette_marker.exists() or palette_marker.read_text().strip() != palette_mode:
        (sdk_out / "port" / "port_gx3d_texture.o").unlink(missing_ok=True)
    gx3d_mode = gx3d_sdk_mode()
    gx3d_marker = sdk_out / ".gx3d-mode"
    if not gx3d_marker.exists() or gx3d_marker.read_text().strip() != gx3d_mode:
        (sdk_out / "port" / "port_gx3d.o").unlink(missing_ok=True)
    bg3slot_mode = "1" if os.environ.get("HGSS_GX3D_BG3SLOT") == "1" else "0"
    bg3slot_marker = sdk_out / ".bg3slot-mode"
    if not bg3slot_marker.exists() or bg3slot_marker.read_text().strip() != bg3slot_mode:
        # NITRO_GPU_BG_SLOTS lives in the render2d header: a toggle
        # rebuilds the 2D engine (gx3d.o rides the gx3d-mode marker).
        (sdk_out / "port" / "port_render2d.o").unlink(missing_ok=True)
    sndadpcm_mode = "1" if os.environ.get("HGSS_SND_ADPCM") == "1" else "0"
    sndadpcm_marker = sdk_out / ".sndadpcm-mode"
    if not sndadpcm_marker.exists() or sndadpcm_marker.read_text().strip() != sndadpcm_mode:
        # Branchless ADPCM decode lives in the sound chip object only.
        (sdk_out / "port" / "port_sound_chip.o").unlink(missing_ok=True)
    sndverify_mode = "1" if os.environ.get("HGSS_SND_VERIFY") == "1" else "0"
    sndverify_marker = sdk_out / ".sndverify-mode"
    if not sndverify_marker.exists() or sndverify_marker.read_text().strip() != sndverify_mode:
        (sdk_out / "port" / "port_sound_chip.o").unlink(missing_ok=True)
    a0_mode = "1" if os.environ.get("HGSS_A0_DIAG") == "1" else "0"
    a0_marker = sdk_out / ".a0-mode"
    if not a0_marker.exists() or a0_marker.read_text().strip() != a0_mode:
        (sdk_out / "port" / "port_gx3d.o").unlink(missing_ok=True)
        (sdk_out / "port" / "port_render2d.o").unlink(missing_ok=True)
    prof_mode = hgss_target.profile_mode()
    prof_marker = sdk_out / ".profile-mode"
    if not prof_marker.exists() or prof_marker.read_text().strip() != prof_mode:
        # Make does not track changed command-line defines. Rebuild every
        # port object that uses this switch when an output tree is reused.
        for name in ("port_gx3d", "port_render2d", "port_os", "port_timer",
                     "port_snd", "port_sound_chip"):
            (sdk_out / "port" / f"{name}.o").unlink(missing_ok=True)
    # The vendored Makefiles select separate release/profile output trees with
    # PROFILE (BUILD_SUFFIX=-prof). Their default is 0, which must not become
    # -DHGSS_PROFILE_OFF: that define is injected once by hgss_nitro.py's
    # profile_defines() and once here for app objects, both driven by
    # HGSS_PROFILE. Passing PROFILE from the same switch keeps the tree suffix
    # consistent without doubling or contradicting the define. --out already
    # isolates the two harness builds, so this only matters for direct make
    # calls and the recursive libnitro build from nitrosystem.
    profile_make = "PROFILE=1" if prof_mode == "profile" else "PROFILE=0"
    nitro_cmd = [sys.executable,
                 str(hgss_toolchain.TOOLS / "hgss_nitro.py"), "make",
                 "--target", target, "--out", str(sdk_out), "--subproject", "nitro",
                 "lib", profile_make, "-k", "-j", str(jobs)]
    nns_cmd = [sys.executable,
               str(hgss_toolchain.TOOLS / "hgss_nitro.py"), "make",
               "--target", target, "--out", str(sdk_out), "--subproject", "nitrosystem",
               "lib", profile_make, "-k", "-j", str(jobs)]
    ok = True
    for index, cmd in enumerate((nitro_cmd, nns_cmd)):
        print("+ " + " ".join(cmd), flush=True)
        proc = subprocess.run(cmd)
        if index == 0 and proc.returncode == 0:
            palette_marker.parent.mkdir(parents=True, exist_ok=True)
            palette_marker.write_text(palette_mode + "\n")
            gx3d_marker.write_text(gx3d_mode + "\n")
            bg3slot_marker.write_text(bg3slot_mode + "\n")
            sndadpcm_marker.write_text(sndadpcm_mode + "\n")
            sndverify_marker.write_text(sndverify_mode + "\n")
            a0_marker.write_text(a0_mode + "\n")
            prof_marker.write_text(prof_mode + "\n")
        ok = ok and proc.returncode == 0
    libs = [p for p in (sdk_out / "libnitrosystem.a", sdk_out / "libnitro.a")
            if p.is_file()]
    if not ok:
        print("   error: the vendored library build failed; refusing to link "
              f"stale archives ({', '.join(p.name for p in libs) or 'none'})",
              file=sys.stderr, flush=True)
    return ok and len(libs) == 2, libs
