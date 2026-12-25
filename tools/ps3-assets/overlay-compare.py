#!/usr/bin/env python3
"""Overlay a capture of XMB Phoenix on a capture of the real PS3 XMB and report the gap.

Measuring quantities one at a time cannot catch "there is empty space where
there should not be" — an offset nobody thought to measure stays invisible.
Blending the two frames does catch it, and the difference image says *where*.

Outputs, next to the candidate unless --out is given:
    *-blend.png     50/50 alpha blend — the eyeball check
    *-anaglyph.png  reference in red, candidate in cyan; anything aligned goes
                    grey, anything misplaced fringes red/cyan and the fringe
                    width is the error
    *-diff.png      absolute difference, amplified — bright means wrong
    *-sbs.png       side by side, reference on top

and a numeric report: crossbar pitch and icon centres in both, the offset
between them, and the same for the row band. Those numbers are the ones to
act on; the images say which way to move.

Both frames are normalised to the reference's size first, so a 2560x1440 grab
of a 1080p console output and a 1920x1080 XMB Phoenix frame compare directly.

    overlay-compare.py <reference.png> <candidate.png> [--out DIR] [--band y0,y1]
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image


def load(path, size=None):
    im = Image.open(path).convert("RGB")
    if size and im.size != size:
        im = im.resize(size, Image.LANCZOS)
    return im


def response(im):
    """Gradient-cancelled response: each pixel against its own row's median.

    XMB elements are translucent over a strong vertical gradient, so a fixed
    threshold finds nothing; subtracting the row median cancels the gradient
    and leaves the UI.
    """
    a = np.asarray(im).astype(float)
    return np.abs(a - np.median(a, axis=1, keepdims=True)).mean(axis=2)


def spans(mask, minlen):
    out, s = [], None
    for i, v in enumerate(mask):
        if v and s is None:
            s = i
        elif not v and s is not None:
            if i - s >= minlen:
                out.append((s, i - 1))
            s = None
    if s is not None and len(mask) - s >= minlen:
        out.append((s, len(mask) - 1))
    return out


def crossbar(d, y0, y1, minw):
    col = d[y0:y1].max(axis=0)
    if col.max() <= 0:
        return [], None
    sp = [t for t in spans(col > col.max() * 0.18, 4) if t[1] - t[0] >= minw]
    cent = [(a + b) / 2 for a, b in sp]
    if len(cent) < 3:
        return cent, None
    gaps = sorted(cent[i + 1] - cent[i] for i in range(len(cent) - 1))
    keep = gaps[:-1] if len(gaps) > 2 else gaps    # drop the selected-item gap
    return cent, float(np.mean(keep))


def row_band(d, x0, x1):
    """Vertical positions of the column's rows, from the icon gutter."""
    strip = d[:, x0:x1]
    prof = strip.max(axis=1)
    if prof.max() <= 0:
        return []
    return [(a + b) / 2 for a, b in spans(prof > prof.max() * 0.30, 4)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("reference")
    ap.add_argument("candidate")
    ap.add_argument("--out", default=None)
    ap.add_argument("--band", default=None,
                    help="y0,y1 of the crossbar band in reference pixels; "
                         "default is a sweep for the densest row of icons")
    args = ap.parse_args()

    ref = load(args.reference)
    cand = load(args.candidate, ref.size)
    W, H = ref.size
    out = args.out or os.path.dirname(os.path.abspath(args.candidate))
    os.makedirs(out, exist_ok=True)
    stem = os.path.join(out, os.path.splitext(os.path.basename(args.candidate))[0])

    ra, ca = np.asarray(ref).astype(float), np.asarray(cand).astype(float)

    # --- images
    Image.fromarray(((ra + ca) / 2).astype(np.uint8)).save(f"{stem}-blend.png")

    rg, cg = ra.mean(axis=2), ca.mean(axis=2)
    ana = np.zeros((H, W, 3), float)
    ana[:, :, 0] = rg            # reference -> red
    ana[:, :, 1] = cg            # candidate -> cyan
    ana[:, :, 2] = cg
    Image.fromarray(ana.astype(np.uint8)).save(f"{stem}-anaglyph.png")

    diff = np.abs(ra - ca).mean(axis=2)
    amp = np.clip(diff * 3, 0, 255)
    Image.fromarray(np.stack([amp, amp * 0.4, amp * 0.2], -1).astype(np.uint8)
                    ).save(f"{stem}-diff.png")

    sbs = Image.new("RGB", (W, H * 2))
    sbs.paste(ref, (0, 0)); sbs.paste(cand, (0, H))
    sbs.save(f"{stem}-sbs.png")

    # --- numbers
    dr, dc = response(ref), response(cand)
    # Category icons are wide (~0.025 H of ink at minimum) and EVENLY spaced.
    # Text rows produce many narrow, irregular spans, so a "most spans wins"
    # sweep picks a line of text every time. Score on regularity instead.
    minw = max(6, int(H * 0.025))

    if args.band:
        y0, y1 = (int(v) for v in args.band.split(","))
    else:
        best = (-1.0, (int(H * 0.18), int(H * 0.32)))
        step = max(6, H // 120)
        for y in range(0, int(H * 0.6), step):
            b = (y, y + step * 4)
            c, p = crossbar(dr, b[0], b[1], minw)
            if len(c) < 4 or not p:
                continue
            gaps = [c[i + 1] - c[i] for i in range(len(c) - 1)]
            spread = np.std(gaps) / max(np.mean(gaps), 1e-6)
            score = len(c) / (1.0 + 6.0 * spread)     # many icons, evenly spaced
            if score > best[0]:
                best = (score, b)
        y0, y1 = best[1]
    rc, rp = crossbar(dr, y0, y1, minw)
    cc, cp = crossbar(dc, y0, y1, minw)

    print(f"reference : {args.reference}  {W}x{H}")
    print(f"candidate : {args.candidate}")
    print(f"crossbar band searched: y {y0}..{y1}\n")
    print(f"  {'':22s} {'reference':>12s} {'candidate':>12s} {'delta':>10s}")
    print(f"  {'icons found':22s} {len(rc):12d} {len(cc):12d}")
    if rp and cp:
        print(f"  {'pitch (px)':22s} {rp:12.1f} {cp:12.1f} {cp-rp:+10.1f}")
        print(f"  {'pitch (fraction of H)':22s} {rp/H:12.4f} {cp/H:12.4f} "
              f"{(cp-rp)/H:+10.4f}")
        print(f"  {'pitch ratio cand/ref':22s} {'':12s} {cp/rp:12.3f}")
    if rc and cc:
        print(f"  {'first icon centre x':22s} {rc[0]:12.1f} {cc[0]:12.1f} "
              f"{cc[0]-rc[0]:+10.1f}")
        n = min(len(rc), len(cc))
        if n:
            off = np.mean([cc[i] - rc[i] for i in range(n)])
            print(f"  {'mean x offset':22s} {'':12s} {'':12s} {off:+10.1f}"
                  f"   ({off/W:+.4f} W)")

    # crossbar vertical centre
    for name, d_ in (("reference", dr), ("candidate", dc)):
        band = d_[y0:y1]
        rows = band.max(axis=1)
        ink = np.where(rows > rows.max() * 0.35)[0] if rows.max() > 0 else []
        if len(ink):
            print(f"  {'crossbar y centre':22s} {name:>12s} "
                  f"{y0 + (ink[0]+ink[-1])/2:.1f}")

    print(f"\n  mean absolute difference: {diff.mean():.2f} / 255"
          f"   ({100*diff.mean()/255:.1f}%)")
    print(f"  worst 1% of pixels differ by {np.percentile(diff, 99):.0f} / 255")
    print(f"\nwrote {stem}-{{blend,anaglyph,diff,sbs}}.png")


if __name__ == "__main__":
    main()
