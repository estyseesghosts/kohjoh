#!/usr/bin/env python3
"""Host regression for K2's default-on auto-backups and atomic config writes.

Compiles the real engine cheats loader and kohjoh's port-side defaults/writer
with small script-state stubs. Fault injection wraps fwrite and rename to
simulate a torn temporary and power loss before replacement. The same test
also runs against an in-place mutant writer, which must fail (A3#12).

Run from the repository root: python3 tests/native/k2_save_settings_test.py
"""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
INC = ("-I", "src/game", "-I", "engine/src", "-I", "engine/src/compat/nitro/include")
WRAPS = ("-Wl,--wrap=fwrite", "-Wl,--wrap=rename")
ENGINE = ("engine/src/app/cheats.c", "engine/src/app/keyvalue.c", "engine/src/cheats/settings.c")
HARNESS = "tests/native/k2_save_settings_test.c"


def run(cmd, **kwargs):
    print("+", " ".join(str(a) for a in cmd), flush=True)
    return subprocess.run([str(a) for a in cmd], cwd=ROOT, **kwargs)


def build(cc, writer, exe):
    cmd = [cc, "-std=gnu11", "-O1", "-g", "-fno-builtin", "-Wall", "-Wextra", *INC, *WRAPS,
           HARNESS, writer, *ENGINE, "-o", exe]
    result = run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(result.stdout + result.stderr)
    if result.stderr.strip():
        print(result.stderr.strip())
    return exe


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default=os.environ.get("CC", "gcc"))
    args = parser.parse_args()

    scratch = Path.home() / "scratch"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="kohjoh-k2-", dir=scratch) as tmp:
        tmp_path = Path(tmp)
        fixed = build(args.cc, "src/game/kj_settings_hgss.c", tmp_path / "k2_test_fixed")
        mutant = build(args.cc, "tests/native/k2_config_mutant.c", tmp_path / "k2_test_mutant")

        case = tmp_path / "case"
        case.mkdir()
        bad = run([mutant, case], capture_output=True, text=True)
        assert bad.returncode != 0, "the in-place mutant unexpectedly passed"
        assert "PASS atomic config" not in bad.stdout
        print("PASS mutant: a torn in-place write is observed at the old path")

        # Same reproduction directory and assertions, fixed code.
        good = run([fixed, case], capture_output=True, text=True)
        print(good.stdout, end="")
        if good.returncode != 0:
            sys.exit(good.stderr)
        assert "PASS heartgold" in good.stdout
        assert "PASS soulsilver" in good.stdout
        assert "PASS opt-out" in good.stdout
        assert "PASS atomic config" in good.stdout
    print("k2_save_settings_test.py: PASS")


if __name__ == "__main__":
    main()
