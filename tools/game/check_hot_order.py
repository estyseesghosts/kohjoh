#!/usr/bin/env python3
"""Check that the trained link order still matches the current 3DS link map.

GNU ld silently ignores --section-ordering-file entries whose sections no longer
exist. A renamed hot function therefore drops out of the order without a word,
and the picture tests still pass (pndse docs/link-order.md). This check compares
tools/game/hot_order.ld with the map of the linked 3DS ELF and fails on either:

*   a section named in the order that the map no longer has (a renamed or
    inlined-away hot function), or
*   a hot engine function that the map has but the order omits.

Run directly against a map:

    python3 tools/game/check_hot_order.py build/kj-gold/pokeheartgold-3ds.map

The 3DS build in tools/game/hgss_game.py runs it on its own link map.
"""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys

REPO = Path(__file__).resolve().parent.parent.parent
DEFAULT_ORDER = REPO / "tools" / "game" / "hot_order.ld"
_SECTION = re.compile(r"\(\s*(\.\S+)\s*\)")

# Engine hot functions the order must carry when they appear in the map. The
# first four are the ones the Dec 25 retrain missed (AUDIT R22); the rest are
# the core frame/replay/draw path whose placement the order exists to control.
HOT_FUNCTIONS = (
    "dl_replay_impl",
    "dl_append_run_block",
    "text_bg_retained",
    "upload_palette",
    "kj_ctr_publish_frame",
    "draw_span",
    "kj_g2d_bg_cache_matches",
    "kj_bytes_same",
    "kj_palette_check",
    "kj_g3d_set_frame",
    "kj_atlas_touch",
    "kj_gpu_quads_reset",
    "kj_tex_begin_frame",
    "kj_screen_draw",
    "execute",
    "fifo_words_impl",
    "fast_vertex",
    "submit_vertex",
)


def read_order(path: Path) -> list[str]:
    """Returns the ordered .text.<name> entries, excluding fixed sections."""
    names: list[str] = []
    for line in path.read_text(encoding="utf-8").splitlines():
        for match in _SECTION.finditer(line):
            name = match.group(1)
            if name.startswith(".text.") and name != ".text":
                names.append(name)
    return names


def read_map_sections(path: Path) -> set[str]:
    """Returns the .text input section names of a GNU ld map."""
    sections: set[str] = set()
    inside = False
    pending = None
    entry = re.compile(
        r"^ (\.\S+)?\s+0x[0-9a-f]+\s+0x([0-9a-f]+)\s+\S.*$")
    name_only = re.compile(r"^ (\.\S+)$")
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.rstrip()
        if not inside:
            inside = line.startswith(".text ")
            continue
        if line.startswith(".rodata"):
            break
        only = name_only.match(line)
        if only:
            pending = only.group(1)
            continue
        match = entry.match(line)
        name = match.group(1) or pending if match else None
        pending = None
        if name and int(match.group(2), 16) > 0:
            sections.add(name)
    return sections


def check(order_path: Path, map_path: Path) -> list[str]:
    """Returns the problems found; an empty list means the order is current."""
    order = read_order(order_path)
    sections = read_map_sections(map_path)
    ordered = set(order)
    problems: list[str] = []
    stale = sorted(name for name in ordered if name not in sections)
    if stale:
        problems.append(
            f"{len(stale)} ordered section(s) are absent from the map "
            f"(renamed or inlined): {', '.join(stale[:20])}")
    missing = sorted(
        ".text." + name for name in HOT_FUNCTIONS
        if ".text." + name in sections and ".text." + name not in ordered
    )
    if missing:
        problems.append(
            f"{len(missing)} hot function(s) in the map are not in the order: "
            f"{', '.join(missing)}")
    return problems


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("map", type=Path,
                        help="link map of the 3DS ELF (pokeheartgold-3ds.map)")
    parser.add_argument("--order", type=Path, default=DEFAULT_ORDER)
    args = parser.parse_args(argv)
    problems = check(args.order, args.map)
    if problems:
        for line in problems:
            print(f"FAIL hot order: {line}", file=sys.stderr)
        return 1
    print(f"PASS hot order: {len(read_order(args.order))} sections match "
          f"{args.map.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
