#!/usr/bin/env python3
"""Draw the release icon PNGs for the HeartGold and SoulSilver .3dsx SMDHs.

smdhtool takes a 48x48 icon and a 24x24 small icon and writes the RGB565
pairs into the SMDH that 3dsxtool appends to the .3dsx. The images are
checked in so packaging needs no image library; this script only documents
and reproduces them (Pillow required to regenerate).

The mark is a Johto gold/silver disc with a dark "k" for kohjoh: two arcs,
matching the palette of the repository's kohjoh wordmark, and flat strokes
that survive the 24x24 downsample.
"""

from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent.parent
ASSETS = ROOT / "assets"

EDITIONS = {
    "gold": {"top": (244, 209, 122, 255), "bottom": (214, 170, 74, 255)},
    "silver": {"top": (226, 233, 243, 255), "bottom": (172, 184, 204, 255)},
}
BACKGROUND = (18, 26, 48, 255)
INK = (18, 26, 48, 255)


def draw_icon(size: int, edition: str) -> Image.Image:
    scale = 4
    s = size * scale
    # SMDH icons are RGB565 with no alpha channel, so the whole square is
    # opaque: transparent corners would turn into arbitrary Hardware Menu
    # background pixels.
    image = Image.new("RGBA", (s, s), BACKGROUND)
    d = ImageDraw.Draw(image)

    pad = s // 8
    box = (pad, pad, s - pad - 1, s - pad - 1)
    colors = EDITIONS[edition]
    d.pieslice(box, 180, 360, fill=colors["top"])
    d.pieslice(box, 0, 180, fill=colors["bottom"])
    d.ellipse(box, outline=INK, width=max(2, s // 48))

    # A geometric "k": stem, upper arm, lower arm.
    stem_x = s * 31 // 100
    d.rectangle((stem_x, s * 24 // 100, stem_x + s * 8 // 100, s * 76 // 100), fill=INK)
    mid_x, mid_y = s * 46 // 100, s * 50 // 100
    d.polygon(((mid_x, mid_y), (s * 68 // 100, s * 24 // 100),
               (s * 78 // 100, s * 24 // 100), (mid_x + s * 8 // 100, mid_y)), fill=INK)
    d.polygon(((mid_x, mid_y), (s * 78 // 100, s * 76 // 100),
               (s * 68 // 100, s * 76 // 100), (mid_x + s * 8 // 100, mid_y)), fill=INK)

    return image.resize((size, size), Image.Resampling.LANCZOS)


def main() -> None:
    ASSETS.mkdir(parents=True, exist_ok=True)
    for edition in EDITIONS:
        for size, suffix in ((48, "icon"), (24, "icon-small")):
            draw_icon(size, edition).save(ASSETS / f"{edition}-{suffix}.png")


if __name__ == "__main__":
    main()
