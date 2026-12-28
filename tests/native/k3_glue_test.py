#!/usr/bin/env python3
"""Host regression for K3's field glue (A3#12).

Compiles the REAL src/game/kj_cheats_hgss.c, kj_menu_hgss.c and kj_repel_hgss.c
against small decomp-API stand-ins, then runs the same harness against the
pre-fix mutants in tests/native/k3_glue_mutants/ (which must fail) and the
fixed production files (which must pass). Scratch goes under ~/scratch.

Run from the repository root: python3 tests/native/k3_glue_test.py
"""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
INC = ("-I", "tests/native/hgss_glue_stubs", "-I", "src/game", "-I", "engine/src",
       "-I", "engine/src/compat/nitro/include")
COMMON = ("tests/native/k3_glue_test.c", "tests/native/k3_glue_stubs.c")
FILES = ("kj_cheats_hgss.c", "kj_menu_hgss.c", "kj_repel_hgss.c")


def run(cmd, **kwargs):
    print("+", " ".join(str(a) for a in cmd), flush=True)
    return subprocess.run([str(a) for a in cmd], cwd=ROOT, **kwargs)


def build(cc, source_dir: Path, exe: Path):
    cmd = [cc, "-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-DSDK_PORT_3DS", *INC,
           *COMMON, *(str(source_dir / name) for name in FILES), "-o", exe]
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
    with tempfile.TemporaryDirectory(prefix="kohjoh-k3-", dir=scratch) as tmp:
        tmp_path = Path(tmp)
        mutant = tmp_path / "k3_glue_mutant"
        fixed = tmp_path / "k3_glue_fixed"
        build(args.cc, ROOT / "tests/native/k3_glue_mutants", mutant)
        build(args.cc, ROOT / "src/game", fixed)

        bad = run([mutant], capture_output=True, text=True)
        if bad.returncode == 0:
            sys.exit("FAIL mutant: the pre-fix glue unexpectedly passed")
        print("PASS mutant:", (bad.stdout + bad.stderr).strip().splitlines()[-1])

        good = run([fixed], capture_output=True, text=True)
        print(good.stdout, end="")
        if good.returncode != 0:
            sys.exit(good.stderr)
        for marker in ("PASS shaymin: full boxes", "PASS shaymin: deposited copy",
                       "PASS shaymin: warp/mail", "PASS menu: OOM", "PASS repel: OOM",
                       "PASS repel: normal completion", "PASS repel: task destruction",
                       "PASS menu: normal close", "PASS menu: task destruction",
                       "PASS menu: destruction in screen", "PASS menu: screen return"):
            assert marker in good.stdout, f"missing {marker}"
    print("k3_glue_test.py: PASS")


if __name__ == "__main__":
    main()
