#!/usr/bin/env python3
"""Rebuild icon_category_psn.png as the Discord-branded network sphere.

`assets/ps3` is gitignored -- it holds extracted firmware art -- so this icon
cannot live in the repository. The recipe does, and re-running this after
`scripts/fetch-ps3-assets.sh` puts the icon back.

What it does, and why it is not a redraw:

  The sphere is Sony's own texture. Its gradient, rim and top gloss are kept
  exactly; only the PS mark is removed. The mark is isolated by *saturation*,
  not brightness: the sphere is strongly blue (B-R around 190) while the mark
  is near-white (B-R below 120). A brightness mask was tried first and had to
  be abandoned because it also caught the gloss crescent near the rim, and
  removing that flattens the sphere. The hole is then closed by diffusion
  inpainting, which reconstructs the shading underneath from its own
  neighbourhood.

  The Discord mark is lifted from the installed client's icon rather than
  drawn, and scaled to sit inside the sphere the way Sony's mark did.

Output is 256x256. The sphere upscales for free because it is a smooth
gradient, and it lets the mark come off its 256 px source near-native instead
of being crushed into ~52 px. Category icons are drawn at a computed icon_size
rather than at native pixels, so the larger asset only buys sharpness.

    make-discord-sphere.py [assets/ps3/icons] [discord.png]
"""
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ICONS = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("assets/ps3/icons")
DISCORD = Path(sys.argv[2]) if len(sys.argv) > 2 else None

# The PS3 sphere, measured from its own alpha.
CENTRE = (67.0, 64.8)
RADIUS = 42.7
SCALE = 2                       # output is 2x the 128 px source
MARK_FRACTION = 0.69            # of the sphere's diameter


def find_discord_icon() -> Path:
    if DISCORD:
        return DISCORD
    for p in sorted(Path.home().glob(".config/discord/app-*/discord.png"), reverse=True):
        return p
    raise SystemExit("no discord.png found; pass one as the second argument")


def strip_ps_mark(src: Image.Image) -> Image.Image:
    a = np.asarray(src, dtype=np.float64).copy()
    rgb, alpha = a[:, :, :3], a[:, :, 3]
    h, w, _ = a.shape
    yy, xx = np.mgrid[0:h, 0:w]
    rad = np.hypot(xx - CENTRE[0], yy - CENTRE[1])

    # Saturation, not luma: the gloss is bright too and has to survive.
    blue_minus_red = rgb[:, :, 2] - rgb[:, :, 0]
    mark = (alpha > 200) & (rad < 0.72 * RADIUS) & (blue_minus_red < 120)
    for _ in range(2):                      # cover the antialiased edge
        grown = mark.copy()
        grown[1:, :] |= mark[:-1, :]; grown[:-1, :] |= mark[1:, :]
        grown[:, 1:] |= mark[:, :-1]; grown[:, :-1] |= mark[:, 1:]
        mark = grown

    work = rgb.copy()
    work[mark] = np.nan
    for _ in range(900):
        prev = work.copy()
        acc = np.zeros_like(work)
        cnt = np.zeros(work.shape[:2])
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            s = np.roll(np.roll(prev, dy, 0), dx, 1)
            known = ~np.isnan(s[:, :, 0])
            acc[known] += s[known]
            cnt[known] += 1
        fill = mark & (cnt > 0)
        work[fill] = acc[fill] / cnt[fill][:, None]
    rgb[mark] = work[mark]
    return Image.fromarray(np.dstack([rgb, alpha]).clip(0, 255).astype(np.uint8))


def discord_mark(path: Path) -> Image.Image:
    d = np.asarray(Image.open(path).convert("RGBA"), dtype=np.float64)
    white = (d[:, :, 3] > 40) & (d[:, :, :3].min(axis=2) > 150)
    ys, xs = np.nonzero(white)
    return Image.fromarray((white * 255).astype(np.uint8)).crop(
        (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))


def main() -> None:
    src = Image.open(ICONS / "icon_category_psn.png").convert("RGBA")
    if src.size != (128, 128):
        raise SystemExit(f"expected the 128x128 console icon, got {src.size}")

    sphere = strip_ps_mark(src).resize((128 * SCALE, 128 * SCALE), Image.LANCZOS)
    cx, cy = CENTRE[0] * SCALE, CENTRE[1] * SCALE

    mark = discord_mark(find_discord_icon())
    target_w = round(RADIUS * 2 * SCALE * MARK_FRACTION)
    mark = mark.resize((target_w, round(mark.height * target_w / mark.width)), Image.LANCZOS)
    ox, oy = int(cx - mark.width / 2), int(cy - mark.height / 2) - 2

    overlay = Image.new("RGBA", sphere.size, (0, 0, 0, 0))
    overlay.paste(Image.new("RGBA", mark.size, (255, 255, 255, 255)), (ox, oy),
                  mark.point(lambda v: int(v * 0.96)))
    out = Image.alpha_composite(sphere, overlay)

    font_file = subprocess.run(["fc-match", "-f", "%{file}", "DejaVu Sans:style=Bold"],
                               capture_output=True, text=True).stdout.strip()
    tm = Image.new("RGBA", out.size, (0, 0, 0, 0))
    ImageDraw.Draw(tm).text((ox + mark.width + 1, oy + mark.height - 14),
                            "™", font=ImageFont.truetype(font_file, 24),
                            fill=(255, 255, 255, 240))
    out = Image.alpha_composite(out, tm)

    dst = ICONS / "icon_category_psn.png"
    out.save(dst)
    print(f"wrote {dst} ({out.size[0]}x{out.size[1]}), mark {mark.size[0]} px wide")


if __name__ == "__main__":
    main()
