#!/usr/bin/env python3
"""Checks that the shipped linker order keeps the startup code first.

Run from the repository root: python tests/native/test_hot_order.py
The tool that writes the order is tested with the engine.
"""

import pathlib

ORDER = pathlib.Path(__file__).resolve().parents[2] / "tools/game/hot_order.ld"


def main():
    text = ORDER.read_text(encoding="utf-8")
    assert text.index("*(.crt0)") < text.index("(.text")
    print("PASS shipped hot order: startup code first")


if __name__ == "__main__":
    main()
