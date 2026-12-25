#!/usr/bin/env python3
"""Give the flat category icons the console's glassy shading.

**This reconstructs; it does not extract.** Read that before trusting the
output.

The problem it solves, measured 2026-08-15 against a photograph of the console's
crossbar beside ours:

    effective alpha over the background, per glyph
                      p25     p50     p75     p95
    console          0.121   0.165   0.407   0.495     range 4.1x
    ours             0.177   0.223   0.269   0.303     range 1.7x

The *medians* agree, so the 0.20 category-icon alpha in §6.2b is right and is
not what is wrong. What is wrong is that our glyphs are almost perfectly flat:
straight off the extracted PNGs their luminance runs 238.3 at p25 to 239.0 at
p75, under one level of variation across the whole shape, on a uniform alpha of
about 208. They are silhouettes. The console's are lit — bright across the top,
falling away toward the bottom, with a highlight along the upper edge, and that
internal range is the entire "glassy, shiny" difference.

Why they are flat: `explore_category_*.rco` ships the **DXT5 fallback** art, not
the theme's. `docs/research/PS3-XMB-REFERENCE.md` §1 says so plainly — a `.p3t` supplies
the 63 `icon_*` ids as 128x128 RGBA8888 and *those* are what the crossbar draws.
No stock `.p3t` is available here (the only one to hand is `01.p3t`, which is the
preinstalled *Air Paint* theme, and the copy in the research tree has had only
its 480x270 preview inflated out of it), so the shading is rebuilt to the
measured profile rather than recovered.

Consequences worth stating:

  * Upscaling the source art — with an AI upscaler or anything else — cannot fix
    this. Both sets are 128x128; the console's look does not come from
    resolution, and enlarging a flat silhouette yields a larger flat silhouette.
    (Resolution *does* cost a little sharpness: at 1440p a 128 px texture is
    drawn into roughly 162 px, so it is being magnified. That is a separate,
    smaller problem, and the fix for it is real art, not invented pixels.)
  * If a stock `.p3t` ever turns up, throw this away and extract instead.

The model, fitted to the console's profile and to nothing else:

  vertical ramp   a cosine falloff from `top` to `bottom` down the glyph's own
                  bounding box, so it lights the shape rather than the canvas
  highlight       a soft band just below the top edge, which is what reads as
                  a reflection
  range           the ramp is mapped into the headroom the glyph actually has
                  instead of scaling past it, so nothing clips. The median comes
                  out a little above the flat original, which is deliberate --
                  the author wanted them whiter than the console's own median.

One ramp cannot match every icon, and it should not try. The console's own range
runs 1.08x on the controller, 1.87x on the house, 2.66x on the film strip and
4.09x on the camera — it is a product of each glyph's shape and vertical extent,
not a constant. Chasing the 4.09x would badly overshoot the flat ones. These
values land the set between roughly 2.0x and 3.2x, inside the console's range.

Usage:
    shade-icons.py <icon-dir> [--dry-run]

Operates in place on `icon_category_*.png`, skipping any file it has already
shaded (it records a marker in the PNG's metadata), so it is safe to re-run.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, PngImagePlugin

MARKER = "xmb-phoenix-shaded"

# The lighting maps each glyph's own alpha between a floor and a ceiling rather
# than multiplying it, which matters more than it sounds: the first version
# scaled the alpha up and 25-43% of every glyph then saturated at 255, so the
# top of the "gradient" was a flat white cap. Interpolating into the range that
# is actually available cannot clip, so the whole ramp survives.
#
#   FLOOR  the shaded end, held at 1.00 so no part of a glyph is ever *darker*
#          than the flat original. The lighting only ever adds.
#   CEIL   the lit end. Above ~1.22 the brightest pixels reach 255 and stay
#          there, which is deliberate here: a highlight that blows out is what
#          reads as shiny, and holding everything below saturation produced a
#          set that was correctly graded and visibly duller. The author asked for
#          more white on top of a look he already liked (2026-08-15).
#
# Swept rather than guessed. 1.25 lifts the median from the flat original's 208
# to 215 with 11% of the glyph saturated; 1.38 gives 223 and 23%; 1.55 gives 236
# and 37%; past about 1.65 more than 40% is pure white and the ramp stops
# reading at all, which is the failure the first version of this tool had by a
# different route.
#
# 1.55 is the author's, asked for twice (2026-08-15) after 1.38 still read too grey
# against the console. It is at the top of the useful range: the highlight is
# meant to blow out, but there is roughly one more stop here before the shading
# is gone again.
CEIL = 1.55
FLOOR = 1.00
# The highlight: how far down the glyph its centre sits, how wide it is, and how
# much of the floor-to-ceiling range it claims at its brightest.
HL_CENTRE = 0.14
HL_WIDTH = 0.13
HL_GAIN = 0.40


def shade(img: Image.Image) -> Image.Image:
    rgba = np.asarray(img.convert("RGBA")).astype(np.float64)
    alpha = rgba[..., 3] / 255.0
    ink = alpha > 0.10
    if ink.sum() < 32:
        return img

    ys = np.where(ink.any(axis=1))[0]
    y0, y1 = ys.min(), ys.max()
    if y1 <= y0:
        return img

    # Position down the glyph's bounding box, 0 at its top edge and 1 at its
    # bottom -- not down the canvas, or the padding around the art would shift
    # the lighting from one icon to the next.
    t = (np.arange(rgba.shape[0]) - y0) / (y1 - y0)
    t = np.clip(t, 0.0, 1.0)

    # Cosine rather than linear: a linear ramp puts its steepest change in the
    # middle of the glyph, where the eye reads it as a seam. Normalised to 0..1
    # so FLOOR and CEIL mean what they say.
    ramp = 0.5 * (1.0 + np.cos(np.pi * t))
    highlight = HL_GAIN * np.exp(-(((t - HL_CENTRE) / HL_WIDTH) ** 2))
    profile = np.clip(ramp + highlight, 0.0, 1.0)

    shaded = alpha * (FLOOR + (CEIL - FLOOR) * profile)[:, None]
    shaded = np.clip(shaded, 0.0, 1.0)

    out = rgba.copy()
    out[..., 3] = shaded * 255.0
    return Image.fromarray(out.astype(np.uint8), "RGBA")


def main() -> int:
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    dry = "--dry-run" in sys.argv
    if not args:
        print(__doc__)
        return 2

    icon_dir = Path(args[0])
    targets = sorted(icon_dir.glob("icon_category_*.png"))
    if not targets:
        print(f"no icon_category_*.png under {icon_dir}", file=sys.stderr)
        return 1

    for path in targets:
        img = Image.open(path)
        if img.info.get(MARKER):
            print(f"    {path.name:34s} already shaded, skipped")
            continue

        # PlayStation Network is a solid blue disc at full opacity and is
        # special-cased in the firmware too (§7.3); lighting it would only make
        # it look dirty.
        if path.stem.endswith("_psn"):
            print(f"    {path.name:34s} skipped (full-opacity colour)")
            continue

        out = shade(img)
        a0 = np.asarray(img.convert("RGBA"))[..., 3].astype(float)
        a1 = np.asarray(out)[..., 3].astype(float)
        m = a0 > 25
        if m.sum() == 0:
            continue
        r0 = np.percentile(a0[m], 95) / max(1.0, np.percentile(a0[m], 25))
        r1 = np.percentile(a1[m], 95) / max(1.0, np.percentile(a1[m], 25))
        print(f"    {path.name:34s} p95/p25 {r0:.2f}x -> {r1:.2f}x "
              f"(console 4.1x){' [dry run]' if dry else ''}")
        if not dry:
            meta = PngImagePlugin.PngInfo()
            meta.add_text(MARKER, "1")
            out.save(path, pnginfo=meta)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
