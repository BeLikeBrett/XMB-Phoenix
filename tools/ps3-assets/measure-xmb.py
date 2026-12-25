#!/usr/bin/env python3
"""Measure XMB geometry and type sizes from a capture of the real console.

Produces the numbers in `docs/research/PS3-XMB-REFERENCE.md` §5.4 and §6.2. Written so
they can be re-derived rather than trusted, and so a second capture can check
the first.

Two techniques, both chosen because the naive ones fail here:

  * **Subtract each row's median** before doing anything. XMB elements are
    translucent over a strong vertical gradient, so a fixed brightness
    threshold finds nothing; the row median cancels the gradient.

  * **Template-match against the real source art** to size an icon, instead of
    measuring its ink extent. Glyphs fill very different fractions of their
    quads (0.42 for game, 0.70 for application), so ink extents are not
    comparable between icons -- the trap recorded in `docs/PROGRESS.md`. Correlating
    the actual 128x128 firmware texture at a range of scales has no such
    problem.

Type sizes come from advance width, not glyph height: rendering a whole string
in the real Rodin face and finding the pixel size that reproduces the measured
ink width is far more robust than measuring a cap height through antialiasing.

Usage:
    measure-xmb.py <capture.png> <internal-height> [--icons <dir>] [--fonts <dir>]

<internal-height> is the height RPCS3 actually rendered at (720 for its default
1280x720 output), not the height of the capture; every result is reported at
that scale and as a fraction of screen height, which is resolution independent.
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image, ImageFont

FONT_DIR = os.path.expanduser("~/.config/rpcs3/dev_flash/data/font")
RODIN = "SCE-PS3-RD-R-LATIN2.TTF"   # Sony's "Regular"; usWeightClass 600
CAP_EM = 0.780                       # 'H' bbox / unitsPerEm, measured from the TTF


def response(path, internal_h):
    """Gradient-cancelled response image, resampled to the internal resolution."""
    img = Image.open(path).convert("RGB")
    scale = internal_h / img.size[1]
    img = img.resize((round(img.size[0] * scale), internal_h), Image.LANCZOS)
    a = np.asarray(img).astype(float)
    return np.abs(a - np.median(a, axis=1, keepdims=True)).mean(axis=2)


def spans(mask, minlen):
    out, start = [], None
    for i, v in enumerate(mask):
        if v and start is None:
            start = i
        elif not v and start is not None:
            if i - start >= minlen:
                out.append((start, i - 1))
            start = None
    if start is not None and len(mask) - start >= minlen:
        out.append((start, len(mask) - 1))
    return out


def crossbar_pitch(d, y0, y1, minwidth=10):
    """Centres of the category icons in a horizontal band, and the pitch."""
    col = d[y0:y1].max(axis=0)
    found = [(a, b) for a, b in spans(col > col.max() * 0.18, 4)
             if b - a >= minwidth]
    cent = [(a + b) / 2 for a, b in found]
    gaps = [cent[i + 1] - cent[i] for i in range(len(cent) - 1)]
    return cent, gaps


def icon_quad(d, art_png, cx, cy, half=70, lo=50, hi=130):
    """Best-fitting drawn quad size, in px, for one icon.

    Correlates the source art's alpha channel, rescaled, against the response
    image. Returns (size, correlation, top-left).

    **Proper zero-mean normalised cross-correlation: each candidate patch is
    normalised by its OWN mean and energy.** An earlier version subtracted the
    whole window's mean once and reused it for every patch, which is not NCC
    and biases the recovered size *low* — it cost two headline numbers in
    docs/research/PS3-XMB-REFERENCE.md before it was caught (see §6.2c). The bias only
    bites where the correlation peak is shallow, which is exactly where you are
    least likely to notice it, so do not reintroduce the shortcut for speed.

    Per-patch sums come from integral images, so this is no slower than the
    broken version.
    """
    alpha = np.asarray(Image.open(art_png).convert("RGBA"))[:, :, 3]
    y0, y1 = max(0, cy - half), min(d.shape[0], cy + half)
    x0, x1 = max(0, cx - half), min(d.shape[1], cx + half)
    win = d[y0:y1, x0:x1]

    ii = np.pad(np.cumsum(np.cumsum(win, 0), 1), ((1, 0), (1, 0)))
    ii2 = np.pad(np.cumsum(np.cumsum(win ** 2, 0), 1), ((1, 0), (1, 0)))

    def box(integral, oy, ox, s):
        return (integral[oy + s, ox + s] - integral[oy, ox + s]
                - integral[oy + s, ox] + integral[oy, ox])

    best = (-1.0, None, None)
    for size in range(lo, hi + 1):
        if size >= win.shape[0] or size >= win.shape[1]:
            break
        t = np.asarray(Image.fromarray(alpha).resize((size, size),
                                                     Image.LANCZOS)).astype(float)
        t = t - t.mean()                      # zero-mean template
        tn = np.sqrt((t * t).sum())
        if tn <= 0:
            continue
        n = size * size
        for oy in range(0, win.shape[0] - size + 1):
            for ox in range(0, win.shape[1] - size + 1):
                s_ = box(ii, oy, ox, size)
                var = box(ii2, oy, ox, size) - s_ * s_ / n
                if var <= 1e-6:
                    continue
                # t is zero-mean, so the patch's own mean cancels in the product
                p = win[oy:oy + size, ox:ox + size]
                r = float((p * t).sum() / (np.sqrt(var) * tn))
                if r > best[0]:
                    best = (r, size, (x0 + ox, y0 + oy))
    return best[1], best[0], best[2]


def ink_width(d, box, frac=0.30):
    """Ink width of a text run, in px, within (x0, y0, x1, y1)."""
    x0, y0, x1, y1 = box
    sub = d[y0:y1, x0:x1]
    xs = np.where((sub > sub.max() * frac).any(axis=0))[0]
    return xs[-1] - xs[0] + 1


def font_size_for(text, width, font_dir, face=RODIN):
    """The pixel size at which `face` renders `text` to `width` px of ink."""
    best = (1e9, None, None)
    for size in range(6, 80):
        f = ImageFont.truetype(os.path.join(font_dir, face), size)
        bb = f.getbbox(text)
        err = abs((bb[2] - bb[0]) - width)
        if err < best[0]:
            best = (err, size, bb[2] - bb[0])
    return best[1], best[0], best[2]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("capture")
    ap.add_argument("internal_height", type=int)
    ap.add_argument("--icons", default=None,
                    help="dir of decoded xmb_ingame.rco PNGs (tex_user.png ...)")
    ap.add_argument("--fonts", default=FONT_DIR)
    ap.add_argument("--band", default="140,190",
                    help="y0,y1 of the crossbar band, at internal scale")
    args = ap.parse_args()

    H = args.internal_height
    d = response(args.capture, H)
    print(f"{args.capture}: response at {d.shape[1]}x{d.shape[0]} "
          f"(internal render height {H})\n")

    y0, y1 = (int(v) for v in args.band.split(","))
    cent, gaps = crossbar_pitch(d, y0, y1)
    print("=== crossbar ===")
    print(f"  {len(cent)} icons, centres " + ", ".join(f"{c:.1f}" for c in cent))
    if len(gaps) > 1:
        # The gap beside the selected item is wider; report it separately.
        rest = gaps[1:]
        print(f"  gaps " + ", ".join(f"{g:.1f}" for g in gaps))
        print(f"  pitch {np.mean(rest):.2f} px  = {np.mean(rest)/H:.4f} of screen height")
        print(f"  gap beside the selected item {gaps[0]:.1f} px "
              f"({gaps[0]/np.mean(rest):.3f}x the rest)")

    if args.icons:
        print("\n=== category icon quads (template-matched against firmware art) ===")
        names = ["user", "sysconf", "photo", "music", "video", "game", "network"]
        cy = (y0 + y1) // 2
        for name, cx in zip(names, (round(c) for c in cent)):
            art = os.path.join(args.icons, f"tex_{name}.png")
            if not os.path.exists(art):
                continue
            size, corr, _ = icon_quad(d, art, cx, cy)
            print(f"  tex_{name:9s} {size:4d} px  corr {corr:.3f}  "
                  f"= {size/H:.4f} of screen height")
        print("  (low correlation means the window caught the wave or a "
              "neighbour -- discard those)")

    print("\n=== type sizes ===")
    print("  Pass text boxes on stdin as 'x0,y0,x1,y1  the exact string',")
    print("  at internal scale; each is solved against Rodin's advance width.")
    for line in sys.stdin:
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        box, _, text = line.partition("  ")
        try:
            b = tuple(int(v) for v in box.split(","))
        except ValueError:
            continue
        w = ink_width(d, b)
        size, err, rendered = font_size_for(text.strip(), w, args.fonts)
        print(f"  {text.strip()!r:34s} ink {w:4d} px -> {size:3d} px "
              f"(rendered {rendered}, err {err})   cap {size*CAP_EM:.1f} px")


if __name__ == "__main__":
    main()
