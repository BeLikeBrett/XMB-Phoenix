#!/usr/bin/env python3
"""Trims an avatar's transparent margin and re-squares it, in place.

The console's account icons are authored on a 162x162 canvas with the picture
floating in the middle of it, and the margin is *not* the same for all of them:
the three families ship 96x96, 78x88 and 112x112 of ink on that one canvas. Drawn
into a row's icon quad as-is, every avatar comes out at 59-69% of the quad and
sits swimming inside its frame, where on the console the picture fills the frame
edge to edge.

So the margin is stripped and the result padded back to a square, centred. Square
because a Friend's avatar slot *is* square on the console -- one family's ink is
78x88, and letting that through would draw a portrait quad in a square row.

In place, because the numbering (icons/user/013.png) is how a row names the one
it wants and must not move.
"""
import sys
from pathlib import Path

from PIL import Image


def trim(path):
    im = Image.open(path).convert("RGBA")
    box = im.getchannel("A").point(lambda v: 255 if v > 8 else 0).getbbox()
    if box is None:
        return False
    crop = im.crop(box)
    side = max(crop.width, crop.height)
    if (side, side) == im.size:
        return False
    out = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    out.paste(crop, ((side - crop.width)//2, (side - crop.height)//2))
    out.save(path)
    return True


def main():
    if len(sys.argv) < 2:
        print("usage: trim-square.py <png>...", file=sys.stderr)
        return 2
    trimmed = 0
    for arg in sys.argv[1:]:
        path = Path(arg)
        if not path.is_file():
            continue
        try:
            trimmed += trim(path)
        except Exception as exc:                                # noqa: BLE001
            print(f"{path.name}: {exc}", file=sys.stderr)
    print(f"{trimmed} trimmed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
