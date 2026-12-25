#!/usr/bin/env python3
"""The art of the console's photo viewer. (The browser's is in build-asset-set.py.)

    plugin-icons.py <folder of RCO dumps> <icons folder>

A `_shadow` texture there is solid, with the shadow's *strength* as its
brightness -- the console subtracts it. It is turned into black that is as clear
as the original is dark, a little stronger because the shell blends in light.
"""
import importlib.util
import sys
from pathlib import Path

from PIL import Image

spec = importlib.util.spec_from_file_location("gim2png", Path(__file__).with_name("gim2png.py"))
gim2png = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gim2png)

PANEL = """viewmode effect_change wpaper delete showinfo zoom_in zoom_out rotate_left rotate_right cursor_up
    cursor_down cursor_left cursor_right prev next play pause stop repeat slide_speed""".split()
KEYS = "l1 r1 l2 r2 start select".split()
SHADOW = 1.8


def shadow(im):
    strength = im.convert("L").point(lambda v: min(255, int(v*SHADOW)))
    out = Image.new("RGBA", im.size, (0, 0, 0, 0))
    out.putalpha(strength)
    return out


def main():
    dump, icons = Path(sys.argv[1]), Path(sys.argv[2])
    found = {}
    for name in ("vsh__resource__photoviewer_plugin", "photoviewer_plugin"):
        for f in (dump/name).glob("*.gim"):
            found.setdefault(f.stem, f)
    wanted = [(f"tex_cp_{n}{k}", f"photo/{n}{k}") for n in PANEL for k in ("", "_focus", "_shadow")]
    wanted += [(f"tex_dki_{n}", f"photo/key_{n}") for n in KEYS]
    done, missing = 0, []
    for tex, out in wanted:
        if tex not in found:
            missing.append(tex)
            continue
        im, _, _ = gim2png.decode(found[tex])
        path = icons/f"{out}.png"
        path.parent.mkdir(parents=True, exist_ok=True)
        (shadow(im) if tex.endswith("_shadow") else im).save(path)
        done += 1
    print(f"    icons/photo ({done} textures)" + (f", not found: {' '.join(missing)}" if missing else ""))


if __name__ == "__main__":
    main()
