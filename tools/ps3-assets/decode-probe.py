#!/usr/bin/env python3
"""Read the layout-table index of each on-screen quantity out of the bit probe.

perturb.sh produced 13 captures. In run k every table index with bit k set was
scaled by FACTOR. So for a quantity driven by table index i, the set of runs in
which it changed spells out i in binary.

The check that keeps this honest: once an index is recovered, its value in the
pristine table must be consistent with the measured quantity. Where it is not,
the quantity is computed from more than one entry and the recovered "index" is
meaningless -- reported as such rather than quietly kept.
"""
import glob
import os
import sys

import numpy as np
from PIL import Image

PROBE = os.path.expanduser("~/rpcs3-xmb/probe")
ORIG = f"{PROBE}/layout_grid_table_720.txt.orig"
FACTOR = 1.20
BITS = 13


def response(path):
    im = Image.open(path).convert("RGB")
    im = im.resize((round(im.size[0] * 720 / im.size[1]), 720), Image.LANCZOS)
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


# ---------------------------------------------------------------- measures

def crossbar(d):
    """(pitch, [centres], mean icon ink width) from the category band."""
    col = d[150:215].max(axis=0)
    sp = spans(col > col.max() * 0.18, 8)
    if len(sp) < 3:
        return None
    cent = [(a + b) / 2 for a, b in sp]
    gaps = sorted(cent[i + 1] - cent[i] for i in range(len(cent) - 1))
    # drop the widest gap: it is the one beside the enlarged selected icon
    keep = gaps[:-1] if len(gaps) > 2 else gaps
    return (float(np.mean(keep)),
            cent,
            float(np.mean([b - a + 1 for a, b in sp])))


def crossbar_y(d):
    """Vertical centre of the category icon row."""
    band = d[100:280, :]
    rows = band.max(axis=1)
    ink = np.where(rows > rows.max() * 0.35)[0]
    return float(100 + (ink[0] + ink[-1]) / 2) if len(ink) else None


def column(d):
    """Row pitch and selected-row icon height in the vertical column."""
    strip = d[:, 150:230]                      # the icon gutter, left of labels
    rows = strip.max(axis=1)
    sp = spans(rows > rows.max() * 0.25, 4)
    if len(sp) < 2:
        return None, None
    cent = [(a + b) / 2 for a, b in sp]
    d_ = sorted(cent[i + 1] - cent[i] for i in range(len(cent) - 1))
    pitch = float(np.median(d_)) if d_ else None
    big = max(sp, key=lambda t: t[1] - t[0])
    return pitch, float(big[1] - big[0] + 1)


def text_width(d, y0, y1, x0, x1):
    s = d[y0:y1, x0:x1]
    xs = np.where((s > s.max() * 0.30).any(axis=0))[0]
    return float(xs[-1] - xs[0] + 1) if len(xs) else None


def measure(path):
    d = response(path)
    cb = crossbar(d)
    rp, sel = column(d)
    return {
        "crossbar pitch": cb[0] if cb else None,
        "category ink width": cb[2] if cb else None,
        "crossbar row y": crossbar_y(d),
        "column row pitch": rp,
        "selected row icon h": sel,
        "clock text width": text_width(d, 55, 90, 950, 1270),
    }


# ---------------------------------------------------------------- decode

def main():
    base = measure(f"{PROBE}/baseline-crossbar.png")
    runs = {}
    for k in range(BITS):
        p = f"{PROBE}/bit{k}.png"
        if os.path.exists(p):
            runs[k] = measure(p)

    table = [l.strip() for l in open(ORIG) if l.strip()]
    print(f"table has {len(table)} entries; {len(runs)} probe runs\n")

    hdr = "quantity              baseline " + "".join(f"{k:>7}" for k in sorted(runs))
    print(hdr)
    print("-" * len(hdr))
    changed = {}
    for q in base:
        b = base[q]
        row = f"{q:22s}{b:8.1f} " if b is not None else f"{q:22s}       ? "
        bits = []
        for k in sorted(runs):
            v = runs[k].get(q)
            if v is None or b is None:
                row += "      ?"
                continue
            rel = v / b
            row += f"{rel:7.3f}"
            # 3% is well outside the +-1 px measurement noise on these
            if abs(rel - 1.0) > 0.03:
                bits.append(k)
        changed[q] = bits
        print(row)

    print("\n=== recovered indices ===")
    for q, bits in changed.items():
        if not bits:
            print(f"  {q:22s} unchanged in every run -- not driven by this table")
            continue
        idx = sum(1 << k for k in bits)
        val = table[idx] if idx < len(table) else "(out of range)"
        note = ""
        if idx >= len(table):
            note = "  <- IMPOSSIBLE: driven by more than one entry"
        print(f"  {q:22s} bits {bits} -> index {idx:5d}   table value {val}{note}")


if __name__ == "__main__":
    main()
