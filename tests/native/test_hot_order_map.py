#!/usr/bin/env python3
"""Regression test for tools/game/check_hot_order.py (A3#12 guard for the guard).

Run from the repository root: python3 tests/native/test_hot_order_map.py
"""

import pathlib
import sys
import tempfile

REPO = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "game"))
import check_hot_order as checker  # noqa: E402

ORDER = """
/* Comment */
.text : {
  *(.crt0)
  *(.text.kj_ctr_publish_frame)
  *(.text.draw_span)
}
"""

MAP = """
.text           0x00100000      0x100
                0x00100000      0x40 .crt0
                0x00100040      0x60 /out/app/renderer.o
 .text.kj_ctr_publish_frame
                0x00100040      0x30 /out/app/renderer.o
 .text.draw_span
                0x00100070      0x30 /out/app/g2d.o
"""


def main():
    with tempfile.TemporaryDirectory(prefix="kohjoh-order-") as tmp:
        order = pathlib.Path(tmp, "hot_order.ld")
        map_path = pathlib.Path(tmp, "game.map")
        order.write_text(ORDER, encoding="utf-8")
        map_path.write_text(MAP, encoding="utf-8")
        assert checker.check(order, map_path) == [], "valid order rejected"

        # A renamed hot function leaves the old name in the order: the stale
        # section must fail the check even though the link itself succeeds.
        renamed = MAP.replace(".text.draw_span", ".text.draw_span_v2")
        map_path.write_text(renamed, encoding="utf-8")
        problems = checker.check(order, map_path)
        assert any("absent from the map" in p for p in problems), problems

        # The reverse: a hot function in the map but dropped from the order.
        map_path.write_text(MAP, encoding="utf-8")
        order.write_text(ORDER.replace("  *(.text.draw_span)\n", ""), encoding="utf-8")
        problems = checker.check(order, map_path)
        assert any("not in the order" in p for p in problems), problems
    print("PASS hot order check: stale and missing hot functions both fail")


if __name__ == "__main__":
    main()
