#!/usr/bin/env python3
"""Re-pads an icon so its art fills a chosen fraction of a square canvas.

The firmware authors its `icon_*` art on one canvas size but not at one *scale*:
`icon_psn_signin` puts 88% of ink on its canvas while `icon_psn_account` puts
62% on its own. A row's icon quad letterboxes the whole canvas, transparent
margin and all, so the second is drawn two-thirds the size of the first sitting
in the same column and reads as a mistake.

Rather than resample the art, this **changes the canvas**: it crops or pads to
whatever square makes the ink the requested fraction of it. The pixels are never
touched, so nothing softens.

Centring has four modes, because a bounding box is not where the eye puts the
middle of a lopsided shape. The account icon is a heavy face square with a thin
magnifier handle trailing off one corner: the box is stretched by the handle, so
box-centring leaves the *face* — all the weight — sitting left of the column
line, which is exactly what it looked like under the category icon above it.

    box     the ink's bounding box (what letterboxing already does)
    visual  midpoint of the box and the alpha-weighted centroid
    mass    the alpha-weighted centroid: where the ink actually is
    head    horizontally, the centre of the ink's *top* band only, so a limb
            hanging off the bottom does not drag the subject sideways;
            vertically the same as `visual`

`head` is the one the account icon wants. Its subject is the face square and its
limb is the magnifier handle, and the test that settled it is concrete: the
face's eyes should sit under the Discord mark's eyes in the category icon above.
Box-centring put them 26 screen pixels left of it at 1440p, because the handle
was pulling the box right and the letterboxing was dutifully centring the pair.

    fit-icon.py --fill 0.68 --centre head assets/ps3/icons/icon_psn_account.png

`--supersample` is the answer to the other complaint these icons draw: the
firmware's message art is a 3D render squeezed into a 128 px texture, and a row
quad is about 250 px, so the GPU was bilinear-upscaling soft art 2x and the
result was mush. Enlarging the canvas with Lanczos and unsharping it there means
the GPU *downsamples* a sharp texture instead. It invents no detail — it stops
the sampler destroying what is there.

    fit-icon.py --fill 0.57 --supersample 4 --sharpen 0.8,150 \
        assets/ps3/icons/icon_category_messages.png
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

# How much of the ink's height counts as its "head" for --centre head.
HEAD_BAND = 0.40


def unsharp(im: Image.Image, radius: float, percent: int) -> Image.Image:
    """Crisp an icon's edges without touching its silhouette.

    The firmware's `icon_message_*` art is soft: it is a 3D render squeezed into
    a 128 px DXT texture, and the ink inside that is smaller still, so a row
    quad draws it upscaled and mushy. There is no more detail to recover — this
    only puts the edge contrast back that the compression rounded off.

    Two details matter. The colour is sharpened **premultiplied**, so the black
    of fully-transparent pixels cannot bleed a dark halo in along the outline.
    And the alpha is sharpened too, but far more gently, because that is the
    silhouette: pushed hard it turns antialiased edges into jaggies, which is
    the opposite of the point.
    """
    rgba = np.array(im.convert("RGBA"), dtype=float) / 255.0
    a = rgba[..., 3:4]
    premultiplied = Image.fromarray(
        np.clip(rgba[..., :3] * a * 255.0, 0, 255).astype(np.uint8), "RGB")
    sharp = np.array(premultiplied.filter(
        ImageFilter.UnsharpMask(radius=radius, percent=percent, threshold=0)),
        dtype=float) / 255.0
    alpha = np.array(Image.fromarray((a[..., 0] * 255).astype(np.uint8), "L").filter(
        ImageFilter.UnsharpMask(radius=radius, percent=percent // 3, threshold=0)),
        dtype=float)[..., None] / 255.0

    # Un-premultiply. Fully transparent pixels have no colour to recover, so
    # they are left black rather than divided by nothing.
    colour = np.zeros_like(sharp)
    np.divide(sharp, alpha, out=colour, where=alpha > 1e-4)
    out = np.concatenate([np.clip(colour, 0, 1), np.clip(alpha, 0, 1)], axis=-1)
    return Image.fromarray((out * 255).astype(np.uint8), "RGBA")


def fit(path: Path, fill: float, threshold: int, centre: str,
        sharpen: tuple[float, int] | None = None, supersample: int = 1) -> bool:
    im = Image.open(path).convert("RGBA")
    alpha = np.array(im.getchannel("A"), dtype=float)
    ink = alpha > threshold
    if not ink.any():
        return False

    ys, xs = np.nonzero(ink)
    x0, x1 = int(xs.min()), int(xs.max()) + 1
    y0, y1 = int(ys.min()), int(ys.max()) + 1

    weights = alpha[ys, xs]
    mass_x = (xs * weights).sum() / weights.sum()
    mass_y = (ys * weights).sum() / weights.sum()
    box_x, box_y = (x0 + x1 - 1) / 2.0, (y0 + y1 - 1) / 2.0

    visual_x = (mass_x + box_x) / 2.0
    visual_y = (mass_y + box_y) / 2.0

    if centre == "box":
        cx, cy = box_x, box_y
    elif centre == "mass":
        cx, cy = mass_x, mass_y
    elif centre == "head":
        top = ys < y0 + HEAD_BAND * (y1 - y0)
        cx = (int(xs[top].min()) + int(xs[top].max())) / 2.0
        cy = visual_y
    else:
        cx, cy = visual_x, visual_y

    side = int(round(max(x1 - x0, y1 - y0) / fill))
    # Never crop the art away to honour the centring: if the chosen centre is
    # off to one side, the canvas grows until every pixel of ink still fits.
    reach = max(cx - x0, x1 - 1 - cx, cy - y0, y1 - 1 - cy)
    side = max(side, int(np.ceil(2 * reach)) + 2)
    left = int(round(cx - side / 2.0))
    top = int(round(cy - side / 2.0))

    out = im.crop((left, top, left + side, top + side))
    if supersample > 1:
        out = out.resize((side*supersample, side*supersample), Image.LANCZOS)
    if sharpen:
        radius, percent = sharpen
        out = unsharp(out, radius*supersample, percent)
    out.save(path)
    print(f"{path.name}: {im.size[0]}x{im.size[1]} -> {out.size[0]}x{out.size[1]}"
          f"{f' ({side} x{supersample})' if supersample > 1 else ''}, "
          f"ink {x1-x0}x{y1-y0} = {(x1-x0)/side:.0%} of the canvas")
    return True


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fill", type=float, default=0.68,
                    help="fraction of the canvas the ink should span (default 0.68)")
    ap.add_argument("--threshold", type=int, default=8,
                    help="alpha above which a pixel counts as ink")
    ap.add_argument("--centre", choices=("box", "visual", "mass", "head"), default="visual",
                    help="what to centre the canvas on (default visual)")
    ap.add_argument("--sharpen", metavar="RADIUS,PERCENT", default="",
                    help="unsharp the art after refitting, e.g. 1.2,120")
    ap.add_argument("--supersample", type=int, default=1, metavar="N",
                    help="Lanczos-enlarge the fitted canvas N times, so the GPU "
                         "downsamples a sharp texture instead of upscaling a soft one")
    ap.add_argument("icons", nargs="+", type=Path)
    args = ap.parse_args()

    if not 0.05 < args.fill <= 1.0:
        print("--fill must be in (0.05, 1]", file=sys.stderr)
        return 2

    sharpen = None
    if args.sharpen:
        radius, _, percent = args.sharpen.partition(",")
        sharpen = (float(radius), int(percent))

    done = 0
    for path in args.icons:
        if not path.is_file():
            print(f"{path}: not a file", file=sys.stderr)
            continue
        done += fit(path, args.fill, args.threshold, args.centre, sharpen, args.supersample)
    return 0 if done else 1


if __name__ == "__main__":
    raise SystemExit(main())
