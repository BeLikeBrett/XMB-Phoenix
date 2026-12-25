#!/usr/bin/env python3
"""Draws the four Messages icons as sharp shapes instead of enlarging Sony's.

The firmware's art for these (`item_tex_Messages`, `InBox`, `OutBox`,
`NewMessage`) is right but tiny: the drawing is about 80 px across and a selected
row shows it at 250. Enlarging and sharpening it, which is what stood here
before, gave jagged diagonals, hard white rims and a face at 190 brightness
beside neighbours at 238.

So the shapes are drawn again, from corners read off the originals to a third of
a pixel, and shaded the way the originals are:

  * a face of near-white at about 78 % alpha, like every other icon in the set
  * a rim about 2 px deep: a soft outer edge, then a line of light inside it that
    is bright along some sides and dies away along others
  * the tray's rim, front and side told apart by a few per cent, as in the
    originals but a little clearer, because at this size they read as one slab

Each new icon fills exactly the box the icon it replaces did, so size and
position on the menu do not change.

    draw-message-icons.py             draw them; the old ones are kept
    draw-message-icons.py --restore   put the old ones back
    draw-message-icons.py --out DIR   draw somewhere else, to look at them

The old art is kept in `assets/ps3/icons/before-redraw/`.
"""
import argparse
import shutil
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ICONS = Path(__file__).resolve().parents[2]/"assets/ps3/icons"
KEPT = "before-redraw"
SIZE = 768          # what is saved: three times the largest it is drawn
OVER = 2            # drawn this much larger, then averaged down

BODY = 239.0        # the originals' face, and that of the icons around them
FACE = 0.78         # its alpha


def shown(alpha):
    """The console laid its icons down in display values, and the shell does it in
    light, where the same alpha comes out paler and drowns the rim. This is the
    alpha that gives the console's grey over a dark wave (its luminance about 40)."""
    lin = lambda v: np.where(v <= 0.04045, v/12.92, ((v + 0.055)/1.055)**2.4)
    top, under = BODY/255.0, 40/255.0
    return np.clip((lin(under + (top - under)*alpha) - lin(under))/(lin(top) - lin(under)), 0, 1)


class Canvas:
    """Works in the originals' own 128-pixel coordinates over a window of them."""

    def __init__(self, window):
        n = SIZE*OVER
        self.x0, self.y0, self.side = window
        self.px = n/self.side
        axis = (np.arange(n) + 0.5)/self.px
        self.X, self.Y = np.meshgrid(self.x0 + axis, self.y0 + axis)
        self.alpha = np.zeros((n, n))
        self.light = np.full((n, n), BODY)

    def distance(self, points):
        """Signed distance to a polygon, positive inside."""
        d = np.full(self.X.shape, 1e9)
        inside = np.zeros(self.X.shape, bool)
        for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
            ex, ey = bx - ax, by - ay
            wx, wy = self.X - ax, self.Y - ay
            t = np.clip((wx*ex + wy*ey)/(ex*ex + ey*ey), 0, 1)
            d = np.minimum(d, np.hypot(wx - ex*t, wy - ey*t))
            if ay != by:
                inside ^= ((self.Y < ay) != (self.Y < by)) & (self.X < ax + (self.Y - ay)*ex/ey)
        return np.where(inside, d, -d)

    def rounded(self, points, r):
        """The same with its corners rounded: shrink by r, grow by r."""
        return self.distance(inset(points, r)) + r

    def cover(self, d):
        """1 inside, 0 outside, over one pixel of what is being drawn."""
        return np.clip(d*self.px + 0.5, 0, 1)

    def add_light(self, amount, colour=255.0):
        """Lets light fall on what is there: both whiter and more solid."""
        amount = np.clip(amount, 0, 1)
        self.light += (colour - self.light)*amount
        self.alpha += (1.0 - self.alpha)*amount

    def line(self, a, b, width, strength, fade=(1.0, 1.0), power=1.0):
        """A soft line of light from a to b, `fade` being its strength at each end."""
        ex, ey = b[0] - a[0], b[1] - a[1]
        t = np.clip(((self.X - a[0])*ex + (self.Y - a[1])*ey)/(ex*ex + ey*ey), 0, 1)
        d = np.hypot(self.X - a[0] - ex*t, self.Y - a[1] - ey*t)
        along = fade[0] + (fade[1] - fade[0])*t**power
        # Brightest along its middle and melting into the face, never an outline.
        self.add_light(strength*along*np.exp(-(d/(width*0.52))**2.4))

    def image(self):
        n = SIZE
        a = self.alpha.reshape(n, OVER, n, OVER)
        c = (self.light*self.alpha).reshape(n, OVER, n, OVER)
        alpha, colour = a.mean((1, 3)), c.mean((1, 3))
        # Clear pixels keep the body's colour, so filtering finds no dark to pull in.
        light = np.where(alpha > 1e-4, colour/np.maximum(alpha, 1e-4), BODY)
        blue = np.clip(light + 1.0, 0, 255)
        out = np.stack([light, light, blue, shown(alpha)*255.0], -1)
        return Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), "RGBA")


def inset(points, r):
    """A polygon with every side moved inwards by r. Points run clockwise on screen."""
    out = []
    n = len(points)
    for i in range(n):
        p, q, s = (np.array(points[k % n], float) for k in (i - 1, i, i + 1))
        u, v = (q - p)/np.linalg.norm(q - p), (s - q)/np.linalg.norm(s - q)
        nu, nv = np.array([-u[1], u[0]]), np.array([-v[1], v[0]])
        out.append(tuple(q + (nu + nv)*r/(1.0 + nu @ nv)))
    return out


def rim(c, d, soft=1.1, level=0.62):
    """The outer edge is thinner than the face, and the face starts a step in."""
    return level + (1.0 - level)*np.clip(d/soft, 0, 1)


def envelope(c, x0, y0, x1, y1, stamp):
    outer = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    d = c.rounded(outer, 0.7)
    hole = -c.rounded([(stamp[0], stamp[1]), (stamp[2], stamp[1]), (stamp[2], stamp[3]), (stamp[0], stamp[3])], 0.5)
    shape = np.minimum(d, hole)
    # A sheen from the bottom left, so that the face is not one flat grey.
    across = (c.X - x0)/(x1 - x0) - (c.Y - y0)/(y1 - y0)
    face = FACE + 0.05*np.clip(-across, 0, 1) - 0.03*np.clip(across, 0, 1)
    c.alpha = face*rim(c, d)
    e = 1.55
    w, h = x1 - x0, y1 - y0
    tl, tr, br, bl = (x0 + e, y0 + e), (x1 - e, y0 + e), (x1 - e, y1 - e), (x0 + e, y1 - e)
    # Light runs in from the top right and the bottom left, and dies away from both.
    c.line((x0 + 0.22*w, y0 + e), tr, 1.9, 0.92, (0.0, 1.0), 0.8)
    c.line(tr, (x1 - e, y0 + 0.75*h), 1.9, 0.92, (1.0, 0.0), 1.2)
    c.line((x0 + 0.78*w, y1 - e), bl, 1.9, 0.92, (0.0, 1.0), 0.8)
    c.line(bl, (x0 + e, y0 + 0.30*h), 1.9, 0.92, (1.0, 0.0), 1.2)
    # The cut edge of the stamp catches a little on the two sides that face the light.
    g = 0.7
    c.line((stamp[0] - g, stamp[3] + g), (stamp[2] + g, stamp[3] + g), 1.5, 0.26)
    c.line((stamp[2] + g, stamp[1] - g), (stamp[2] + g, stamp[3] + g), 1.5, 0.20)
    c.alpha *= c.cover(shape)


def tray(c, dy, arrow):
    p = lambda x, y: (x, y + dy)
    outer = [p(48.4, 36.5), p(103.9, 36.5), p(103.9, 67.4), p(80.4, 91.0), p(24.0, 91.0), p(24.0, 60.2)]
    mouth = [p(50.0, 43.4), p(92.9, 43.4), p(78.2, 58.1), p(35.4, 58.1)]
    d = c.rounded(outer, 2.2)
    hole = -c.rounded(mouth, 0.5)
    shape = np.minimum(d, hole)
    front = c.distance([p(20, 60.2), p(80.4, 60.2), p(80.4, 96), p(20, 96)])
    side = c.distance([p(80.4, 60.2), p(110, 30.6), p(110, 61.4), p(80.4, 96)])
    soft = lambda q: np.clip(q/0.9 + 0.5, 0, 1)
    down = np.clip((c.Y - dy - 60.2)/30.8, 0, 1)
    out = np.clip((c.X - 80.4)/23.5, 0, 1)
    face = np.full(c.X.shape, FACE + 0.04)                          # the rim, seen from above
    face += (FACE + 0.02 - 0.05*down - face)*soft(front)            # towards us
    face += (FACE - 0.13 + 0.07*out - face)*soft(side)              # away to the right
    c.alpha = face*rim(c, d)
    e = 1.5
    c.line(p(49.2, 36.5 + e), p(102.2, 36.5 + e), 2.3, 0.95)        # back edge
    c.line(p(25.4, 91.0 - e), p(79.8, 91.0 - e), 2.3, 0.95)         # foot
    c.line(p(50.4, 42.7), p(92.4, 42.7), 1.5, 0.70)                 # the mouth's back lip
    c.line(p(35.6, 58.9), p(78.2, 58.9), 1.7, 0.85)                 # and its front one
    c.line(p(78.9, 58.9), p(94.0, 43.8), 1.5, 0.50, (1.0, 0.2))     # right lip
    c.line(p(34.2, 58.4), p(49.0, 43.2), 1.4, 0.40, (0.6, 1.0))     # left lip
    c.line(p(80.4, 60.6), p(80.4, 88.6), 1.0, 0.30, (1.0, 0.25))    # the corner between two faces
    c.line(p(102.7, 38.6), p(102.7, 66.6), 1.4, 0.35, (1.0, 0.1))   # right edge
    if arrow == "down":
        cut = [(38.0, 68.6), (68.2, 68.6), (53.1, 84.0)]
        shape = np.minimum(shape, -c.rounded(cut, 0.5))
        c.line((38.6, 67.9), (67.6, 67.9), 1.4, 0.15)
        c.line((68.4, 69.6), (53.6, 84.9), 1.6, 0.34, (0.7, 1.0))
        c.line((37.8, 69.6), (52.6, 84.9), 1.6, 0.15, (0.4, 1.0))
    c.alpha *= c.cover(shape)
    if arrow == "up":
        part = Canvas((c.x0, c.y0, c.side))
        head = [(76.2, 23.8), (90.2, 38.3), (62.2, 38.3)]
        d = part.rounded(head, 0.7)
        part.alpha = (FACE + 0.03)*rim(part, d)
        part.line((76.2, 26.2), (87.0, 37.2), 1.8, 0.95, (1.0, 0.25))
        part.line((76.2, 26.2), (65.4, 37.2), 1.8, 0.95, (1.0, 0.25))
        part.line((65.6, 37.2), (86.8, 37.2), 1.2, 0.45)
        part.alpha *= part.cover(d)
        c.light = np.where(part.alpha > 0, part.light, c.light)
        c.alpha = np.maximum(c.alpha, part.alpha)


def plus(c, x0, y0, x1, y1, thick):
    cx, cy, h = (x0 + x1)/2, (y0 + y1)/2, thick/2
    part = Canvas((c.x0, c.y0, c.side))
    d = np.maximum(part.rounded([(x0, cy - h), (x1, cy - h), (x1, cy + h), (x0, cy + h)], 0.7),
        part.rounded([(cx - h, y0), (cx + h, y0), (cx + h, y1), (cx - h, y1)], 0.7))
    part.alpha = FACE*rim(part, d)
    e = 1.4
    part.line((x0 + e, cy - h + e), (cx - h, cy - h + e), 1.4, 0.55)
    part.line((cx + h, cy - h + e), (x1 - e, cy - h + e), 1.4, 0.55)
    part.line((cx - h + e, y0 + e), (cx + h - e, y0 + e), 1.4, 0.75)
    part.line((x0 + e, cy + h - e), (cx - h, cy + h - e), 1.4, 0.35)
    part.line((cx + h, cy + h - e), (x1 - e, cy + h - e), 1.4, 0.35)
    part.line((cx - h + e, y1 - e), (cx + h - e, y1 - e), 1.4, 0.45)
    part.alpha *= part.cover(d)
    c.light = np.where(part.alpha > 0, part.light, c.light)
    c.alpha = np.maximum(c.alpha, part.alpha)


def messages(c):
    envelope(c, 33.0, 42.0, 95.4, 85.0, (75.0, 50.9, 87.0, 62.8))


def create(c):
    envelope(c, 25.4, 55.4, 80.0, 93.1, (62.0, 63.0, 72.9, 73.9))
    plus(c, 79.7, 33.8, 103.1, 56.9, 6.7)


DRAWN = {   # name: (how, the box its art spans in the originals' pixels)
    "icon_category_messages": (messages, (33.0, 42.0, 95.4, 85.0)),
    "icon_message_received": (lambda c: tray(c, 0.0, "down"), (24.0, 36.5, 103.9, 91.0)),
    "icon_message_sent": (lambda c: tray(c, 13.5, "up"), (24.0, 23.8, 103.9, 104.5)),
    "icon_message_create": (create, (25.4, 33.8, 103.1, 93.1)),
}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--restore", action="store_true", help="put the old icons back")
    ap.add_argument("--out", type=Path, help="write here instead of over the icons in use")
    args = ap.parse_args()
    kept = ICONS/KEPT
    if args.restore:
        for name in DRAWN:
            shutil.copy2(kept/f"{name}.png", ICONS/f"{name}.png")
        print("the old Messages icons are back")
        return 0
    kept.mkdir(exist_ok=True)
    out = args.out or ICONS
    out.mkdir(parents=True, exist_ok=True)
    for name, (draw, box) in DRAWN.items():
        old = kept/f"{name}.png"
        if not old.exists():
            shutil.copy2(ICONS/f"{name}.png", old)
        # Same share of the canvas, same place on it, as the icon being replaced.
        a = np.asarray(Image.open(old).convert("RGBA"))[..., 3]
        ys, xs = np.nonzero(a > 60)
        side = a.shape[1]
        x0, x1, y0, y1 = xs.min()/side, (xs.max() + 1)/side, ys.min()/side, (ys.max() + 1)/side
        span = max((box[2] - box[0])/(x1 - x0), (box[3] - box[1])/(y1 - y0))
        c = Canvas(((box[0] + box[2])/2 - span*(x0 + x1)/2, (box[1] + box[3])/2 - span*(y0 + y1)/2, span))
        draw(c)
        c.image().save(out/f"{name}.png", optimize=True)
        print(f"{name}: {SIZE}x{SIZE}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
