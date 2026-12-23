#!/usr/bin/env python3
"""Run the host tests of kohjoh's own code.

No game data is needed. Run from the repository root:

    python tests/native/run_host.py [--cc gcc]

The engine under engine/ is tested in its own repository, pndse.
"""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
SCRIPTS = ("test_hot_order.py", "test_lotus_buttons.py", "test_touch_tp.py",
           "visibility_test.py")


def run(args, **kwargs):
    """Runs one command from the repository root and fails with it."""
    print("+", " ".join(str(a) for a in args), flush=True)
    subprocess.run([str(a) for a in args], cwd=ROOT, check=True, **kwargs)


def layout_test(cc):
    """Checks the game's wide-screen tables with the engine's layout code."""
    with tempfile.TemporaryDirectory(prefix="kohjoh-native-") as tmp:
        exe = Path(tmp) / "layout_test"
        run([cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-I", "engine/src",
             "-I", "engine/src/runtime", "-o", exe, "tests/native/layout_test.c",
             "engine/src/graphics/layout/layout.c", "src/game/kj_layouts.c"])
        run([exe])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default=os.environ.get("CC", "gcc"))
    args = parser.parse_args()

    layout_test(args.cc)
    for script in SCRIPTS:
        run([sys.executable, ROOT / "tests/native" / script], env={**os.environ, "CC": args.cc})


if __name__ == "__main__":
    main()
