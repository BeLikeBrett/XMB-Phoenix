#!/usr/bin/env python3
"""Draw `indi_do_not_disturb.png` — the Do Not Disturb status badge.

**This badge is ours, not Sony's.** The PS3 has no Do Not Disturb state: the only
status strings in `explore_category_friend` and `profile_plugin` are `msg_online`
and `msg_afk`, and there is no `tex_indi_*` for a third one. Discord has the
state, the Friends column is backed by Discord, and folding DND into Not
Available threw away a distinction the account really makes — so XMB Phoenix adds it
as a **deliberate divergence** (docs/FRIENDS.md §1.4c, docs/DISCORD-CLIENT.md §5).

Because it cannot be extracted, it is generated, and this file is the recipe —
the same arrangement as the Discord sphere. `scripts/fetch-ps3-assets.sh` calls
it, so `assets/ps3/icons/friend/` is reproducible from firmware plus this script
and nothing has to be committed.

## How it is drawn, and why it is not a guess

The console's three status badges — `indi_online`, `indi_not_available` and
`indi_offline` — were measured (docs/research/UI-REPLICATION.md's rule: measure, do not
eyeball). They are **the same disc three times**:

    canvas          28 x 28
    ink box         x1..26, y1..26  -> a 26 px disc with 1 px of margin
    alpha mask      byte-for-byte identical across all three
    opaque pixels   500, of which ~492 at alpha 255 and a soft ~1 px rim
    fill            online (0,132,195) / not_available (195,140,0) / offline (165,0,0)
    glyph           knocked in at RGB (203,204,203) on all three

So this script does not *approximate* the badge — it **takes the console's own
alpha mask verbatim** from `indi_online.png` and repaints it. Size, edge
softness, antialiasing and visual weight are therefore identical to the shipped
badges by construction rather than by eye, which is the only way to satisfy
"same visual weight" without inventing a number.

Two colours are ours:

* the fill, **Discord's DND red `#ED4245`** — the mark this badge is standing in
  for is Discord's, so its colour is Discord's. It also has to be tellable apart
  from `indi_offline`'s much darker (165,0,0) at 26 px.
* the bar, in **the console's own glyph grey (203,204,203)** rather than Discord's
  white, so the symbol sits in the badge the way the other three symbols do.

The bar's geometry is calibrated against the glyph the console already draws on
`indi_offline` (see `calibrate()`), so the mark reads at the same weight as its
neighbours instead of at Discord's proportions, which are tuned for a much
smaller dot.
"""

from __future__ import annotations

import os
import sys

try:
    from PIL import Image, ImageDraw
except ImportError:
    sys.exit("make-dnd-badge.py needs Pillow (pip install pillow)")

HERE = os.path.dirname(os.path.abspath(__file__))          # tools/ps3-assets
ROOT = os.path.dirname(os.path.dirname(HERE))              # the repository root
BADGE_DIR = os.path.join(ROOT, "assets", "ps3", "icons", "friend")

SOURCE_MASK = "indi_online.png"        # any of the three; they share the mask
CALIBRATE_FROM = "indi_offline.png"    # its glyph is a horizontal bar too

DND_RED = (237, 66, 69)                # Discord #ED4245
GLYPH_GREY = (203, 204, 203)           # measured off all three console badges

SS = 8                                 # supersampling for the bar only


# The bar, in badge pixels on the 26 px disc.
#
# **Width comes from the console, thickness from Discord.** The two shipped
# symbols were dumped (see the module docstring's method): `indi_not_available`
# is a clock drawn in 2 px strokes and `indi_offline` is an X whose ink box is
# exactly **12 x 12**, centred. That 12 px is the console's own idea of how big a
# symbol sits on this disc, so the bar is 12 wide and no wider — a mark that
# overhung it would read as a different family.
#
# Thickness is Discord's: its DND bar is very close to 20% of the circle's
# diameter, which on 26 px is 5.2. Five pixels is also heavier than the console's
# 2 px clock hands, and deliberately so — a single horizontal stroke needs more
# mass to read at this size than a two-stroke symbol does, which is exactly why
# Discord draws its own bar thicker than a hairline.
# **Both are even**, which is what keeps the bar's edges sharp. The disc's ink is
# x1..26 of a 28 px canvas, so in continuous coordinates it occupies [1, 27) and
# its centre is exactly **14.0** — a pixel boundary. A bar of even width and even
# height centred there therefore starts and ends on pixel boundaries too, and its
# long edges come out hard rather than antialiased across two rows. An odd
# thickness would straddle half-pixels and render as a soft grey smear, which is
# what the first attempt at this did.
BAR_W = 12.0
BAR_H = 6.0
CONSOLE_GLYPH_BOX = 12                 # measured; the bar must not exceed it


def calibrate(path: str) -> tuple[int, int]:
    """The console's own glyph ink box, as a check on BAR_W/BAR_H.

    This does not *choose* the geometry — the constants above do, and they are
    reasoned rather than derived. It re-measures the shipped badge every run so
    that if the asset set ever changes underneath us, the mismatch is printed
    instead of silently drawing a mark of the wrong weight.
    """
    im = Image.open(path).convert("RGBA")
    px = im.load()
    w, h = im.size
    xs, ys = [], []
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            # The glyph is the light grey; the disc is a saturated fill. A
            # threshold on "much brighter than the fill" finds it either way.
            if a > 200 and r > 150 and g > 150 and b > 150:
                xs.append(x)
                ys.append(y)
    if not xs:
        print(f"  calibrate: {os.path.basename(path)} carries no glyph to check against")
        return 0, 0
    bw = max(xs) - min(xs) + 1
    bh = max(ys) - min(ys) + 1
    print(f"  calibrate: {os.path.basename(path)} glyph ink "
          f"x{min(xs)}..{max(xs)} y{min(ys)}..{max(ys)} ({bw}x{bh})")
    if bw != CONSOLE_GLYPH_BOX:
        print(f"  calibrate: WARNING glyph box is {bw}, expected {CONSOLE_GLYPH_BOX} — "
              f"BAR_W was chosen against {CONSOLE_GLYPH_BOX} and may no longer match")
    return bw, bh


def draw_badge(mask_path: str) -> "Image.Image":
    """Repaint one console disc as the Do Not Disturb badge.

    The alpha channel is carried across untouched, which is what guarantees the
    result is the same size, the same shape and the same edge softness as the
    badge it was taken from.
    """
    disc = Image.open(mask_path).convert("RGBA")
    w, h = disc.size
    alpha = disc.getchannel("A")

    # The disc's ink box is x1..26 of a 28 px canvas, so in continuous
    # coordinates it is [1, 27) and its centre is 14.0 — the canvas midpoint.
    cx, cy = w / 2.0, h / 2.0

    # The bar, supersampled and downsampled so its rounded caps are antialiased
    # to the same degree the disc's rim is. The long edges land on pixel
    # boundaries (see BAR_W/BAR_H) and so stay hard.
    big = Image.new("L", (w * SS, h * SS), 0)
    draw = ImageDraw.Draw(big)
    x0 = (cx - BAR_W / 2.0) * SS
    x1 = (cx + BAR_W / 2.0) * SS - 1     # inclusive coordinates in PIL
    y0 = (cy - BAR_H / 2.0) * SS
    y1 = (cy + BAR_H / 2.0) * SS - 1
    # Rounded caps, as Discord draws them: a semicircle at each end.
    draw.rounded_rectangle([x0, y0, x1, y1], radius=(y1 - y0 + 1) / 2.0, fill=255)
    # BOX rather than LANCZOS: a box filter is an exact area average, so a run of
    # fully-covered supersamples downsamples to exactly 255 and the bar's hard
    # edges stay hard. LANCZOS rings, and put a lighter halo just outside the
    # bar and a darker line just inside it.
    bar = big.resize((w, h), Image.BOX)

    out = Image.new("RGBA", (w, h))
    op = out.load()
    ap = alpha.load()
    bp = bar.load()
    for y in range(h):
        for x in range(w):
            t = bp[x, y] / 255.0
            r = round(DND_RED[0] * (1 - t) + GLYPH_GREY[0] * t)
            g = round(DND_RED[1] * (1 - t) + GLYPH_GREY[1] * t)
            b = round(DND_RED[2] * (1 - t) + GLYPH_GREY[2] * t)
            # The disc's alpha, untouched — this is the whole point.
            op[x, y] = (r, g, b, ap[x, y])
    return out


# Where the badge is needed, and which console disc to take the mask from.
#
# Two, because the status disc appears in two places and they are loaded through
# different paths: the Friends column reads `icons/friend/` by file name, and the
# profile card reads `prof/` by *firmware texture name* (`xmb->prof_texture`).
# Both sets carry the identical 28x28 / 26 px disc, so the same recipe serves
# both and the two stay in step by construction.
OUTPUTS = [
    ("icons/friend", "indi_online.png",      "indi_do_not_disturb.png"),
    ("prof",         "tex_indi_Sign_in.png", "tex_indi_DND.png"),
]


def main() -> int:
    root_assets = os.path.join(ROOT, "assets", "ps3")

    cal_path = os.path.join(BADGE_DIR, CALIBRATE_FROM)
    if os.path.exists(cal_path):
        calibrate(cal_path)

    written = 0
    for subdir, source, dest_name in OUTPUTS:
        mask_path = os.path.join(root_assets, subdir, source)
        if not os.path.exists(mask_path):
            # No firmware tree staged for this set. The other badges are absent
            # too, so a DND badge on its own would be the odd one out; absent is
            # the honest state and both screens already draw no badge rather
            # than a stand-in.
            print(f"    {subdir}/{dest_name} skipped (no {source} to take the disc from)")
            continue
        badge = draw_badge(mask_path)
        dest = os.path.join(root_assets, subdir, dest_name)
        badge.save(dest)
        written += 1
        print(f"    {subdir}/{dest_name} <- generated ({badge.width}x{badge.height}, "
              f"bar {BAR_W:g}x{BAR_H:g}, fill "
              f"#{DND_RED[0]:02X}{DND_RED[1]:02X}{DND_RED[2]:02X})")

    if not written:
        print("make-dnd-badge: nothing to do (run scripts/fetch-ps3-assets.sh first)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
