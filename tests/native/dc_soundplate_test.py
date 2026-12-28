#!/usr/bin/env python3
"""Host regression for the dark-cave NULL soundplate crash (A3#12).

Compiles the REAL upstream lookup path (MapLoadManager_GetMapSlotAt,
MapLoadManager_GetSoundplates, FieldSystem_GetSoundplateAt,
GetLocalSoundplateID, FieldSystem_SoundplateIsActive and
FieldSystem_ProcessSoundplateAtCoords) twice from tests/native/dc_mutants/:
once from the pre-patch snapshot, and once after applying
patches/pokeheartgold/2024-guard-null-soundplate-*.patch to that same snapshot.
The same harness and the same crashing coordinates (x=58, z=-3) must fail
before the fix and pass after it. Scratch goes under ~/scratch.

Run from the repository root: python3 tests/native/dc_soundplate_test.py
"""

import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PATCH = next((ROOT / "patches/pokeheartgold").glob("2024-guard-null-soundplate-*.patch"))
BASE = ROOT / "tests/native/dc_mutants"
HARNESS = ROOT / "tests/native/dc_soundplate_test.c"
CHECKED = ["-O1", "-g", "-fsanitize=undefined", "-fsanitize-undefined-trap-on-error"]

# The .inc files are verbatim slices of the pinned pre-patch upstream
# map_load_manager.c (MapMatrixIndex_IsSameRow, TileIndex_GetQuadrant,
# MapLoadManager_GetMapSlotOfMatrixIndex, GetMapSlotAt, GetSoundplates) and
# field_terrain.c (FieldSystem_GetSoundplateAt). The patched field_control.c
# grows by 7 lines, so its slice is marker-based.
FIELD_CONTROL_START = "enum SoundplateSoundID {"
FIELD_CONTROL_END = "void FieldSystem_ProcessSoundplate(FieldSystem *fieldSystem, BOOL wipeEnvironmentSound) {"


def run(args, **kwargs):
    print("+", " ".join(str(a) for a in args), flush=True)
    cwd = kwargs.pop("cwd", ROOT)
    return subprocess.run([str(a) for a in args], cwd=cwd, **kwargs)


def excerpt(tree: Path) -> str:
    fc = (tree / "src/field/field_control.c").read_text().splitlines()
    a = fc.index(FIELD_CONTROL_START)
    b = fc.index(FIELD_CONTROL_END)
    return "\n\n".join((
        (BASE / "map_load_manager_excerpt.inc").read_text().rstrip(),
        (BASE / "field_terrain_excerpt.inc").read_text().rstrip(),
        "\n".join(fc[a:b]).rstrip(),
    )) + "\n"


def build(cc: str, tree: Path, exe: Path):
    src = tree / "dc_soundplate_test.c"
    src.write_text(HARNESS.read_text().replace("/* DC_EXCERPTS */", excerpt(tree)))
    cmd = [cc, "-std=gnu11", "-Wall", "-Wextra", *CHECKED,
           "-o", str(exe), str(src)]
    result = run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(result.stdout + result.stderr)
    if result.stderr.strip():
        print(result.stderr.strip())


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="gcc")
    args = parser.parse_args()

    scratch = Path.home() / "scratch"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="kohjoh-dc-", dir=scratch) as tmp:
        tmp = Path(tmp)
        pre, post = tmp / "pre", tmp / "post"
        for tree in (pre, post):
            (tree / "src/field").mkdir(parents=True)
            (tree / "src/field/field_control.c").write_bytes(
                (BASE / "field_control.c").read_bytes())

        applied = run(["git", "apply", str(PATCH)], cwd=post,
                      capture_output=True, text=True)
        if applied.returncode != 0:
            sys.exit("could not apply patch to pre-patch snapshot: " + applied.stderr)

        build(args.cc, pre, tmp / "dc_pre")
        build(args.cc, post, tmp / "dc_post")

        bad = run([tmp / "dc_pre"], cwd=tmp, capture_output=True, text=True)
        if bad.returncode == 0:
            sys.exit("FAIL reproduction: pre-patch soundplate path did not fault")
        detail = (bad.stdout + bad.stderr).strip().replace("\n", " | ")
        print(f"FAIL reproduction (expected): exit {bad.returncode}"
              + (f", {detail}" if detail else " (UBSan trap on NULL+2 read)"))

        good = run([tmp / "dc_post"], cwd=tmp, capture_output=True, text=True)
        print(good.stdout, end="")
        if good.returncode != 0:
            sys.exit(f"post-patch run failed (exit {good.returncode}):\n{good.stdout}{good.stderr}")
        for marker in ("PASS negative-coordinate case (x=58, z=-3)",
                       "PASS out-of-window case (x=58, z=128)",
                       "PASS loaded-soundplate case (x=37, z=70)",
                       "dc_soundplate_test: PASS"):
            assert marker in good.stdout, f"missing {marker}"
    print("dc_soundplate_test.py: PASS")


if __name__ == "__main__":
    main()
