#!/usr/bin/env python3
"""Host regression for D4's port-side simulation gate (A3#12).

Compiles the REAL engine/src/cheats/menu.c (which owns s_menu and
NitroPort_MenuIsOpen) together with the REAL decomp src/sys_task.c, once from
the pre-patch upstream snapshot in tests/native/d4_mutants/ (the reproduction
must fail) and once after applying patches/pokeheartgold/2023-* to that same
snapshot (the same reproduction must pass). Scratch goes under ~/scratch.

Run from the repository root: python3 tests/native/d4_menu_tick_test.py
"""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PATCH = next((ROOT / "patches/pokeheartgold").glob("2023-gate-field-simulation-*.patch"))
BASE = ROOT / "tests/native/d4_mutants"
HARNESS = "tests/native/d4_menu_tick_test.c"
CHEATS = [f"engine/src/cheats/{name}.c" for name in (
    "ask", "ask_data", "ask_kept", "battle_info", "events", "facts", "heap",
    "keep", "lua_unit", "name_find", "names", "personality", "repel",
    "scripts", "settings", "state", "text")]


def run(args, **kwargs):
    """Runs one command from the repository root (or an explicit cwd)."""
    print("+", " ".join(str(a) for a in args), flush=True)
    cwd = kwargs.pop("cwd", ROOT)
    return subprocess.run([str(a) for a in args], cwd=cwd, **kwargs)


def build(cc, tree: Path, exe: Path, patched: bool):
    inc = ("-I", str(tree / "include"), "-I", "tests/native/hgss_glue_stubs",
           "-I", "engine/src", "-I", "engine/src/compat/nitro/include")
    cmd = [cc, "-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-DSDK_PORT_3DS",
           "-DGF_ASSERT(x)=((void)0)", *inc]
    if patched:
        cmd.append("-DD4_HAS_MENU_UI_FLAG")
    cmd += [HARNESS, "tests/native/d4_cheats_game_stubs.c",
            str(tree / "src/sys_task.c"), "engine/src/cheats/menu.c", *CHEATS,
            "engine/src/app/cheats.c", "engine/src/app/keyvalue.c", "-lm", "-o", exe]
    result = run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(result.stdout + result.stderr)
    if result.stderr.strip():
        print(result.stderr.strip())


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default=os.environ.get("CC", "gcc"))
    args = parser.parse_args()

    scratch = Path.home() / "scratch"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="kohjoh-d4-", dir=scratch) as tmp:
        tmp_path = Path(tmp)
        pre = tmp_path / "pre"
        post = tmp_path / "post"
        for tree in (pre, post):
            (tree / "include").mkdir(parents=True)
            (tree / "src").mkdir(parents=True)
            shutil.copyfile(BASE / "sys_task.h", tree / "include/sys_task.h")
            shutil.copyfile(BASE / "sys_task.c", tree / "src/sys_task.c")

        # Apply only the sys_task hunks of our patch to the post tree. This
        # compiles the exact dispatch code that patched src/main.c calls.
        run(["git", "apply", "--include=include/sys_task.h", "--include=src/sys_task.c",
             str(PATCH)], cwd=post, check=True)

        build(args.cc, pre, tmp_path / "d4_pre", patched=False)
        build(args.cc, post, tmp_path / "d4_post", patched=True)

        bad = run([tmp_path / "d4_pre"], cwd=tmp_path, capture_output=True, text=True)
        if bad.returncode == 0:
            sys.exit("FAIL reproduction: the pre-patch dispatch held simulation ticks")
        print("PASS reproduction:", (bad.stdout + bad.stderr).strip().splitlines()[-1])
        assert "repro: menu open, 10 field ticks, 10 UI ticks" in bad.stdout, bad.stdout

        good = run([tmp_path / "d4_post"], cwd=tmp_path, capture_output=True, text=True)
        print(good.stdout, end="")
        if good.returncode != 0:
            sys.exit(good.stderr)
        for marker in ("repro: menu open, 0 field ticks, 10 UI ticks",
                       "PASS menu open:", "PASS menu closed:", "PASS second cycle:",
                       "d4_menu_tick_test: PASS"):
            assert marker in good.stdout, f"missing {marker}"
    print("d4_menu_tick_test.py: PASS")


if __name__ == "__main__":
    main()
