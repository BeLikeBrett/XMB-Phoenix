#!/usr/bin/env python3
"""The art of the console's photo viewer and video player. (The browser's is in build-asset-set.py.)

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
VIDEO = """scene_search audio subtitle volume screen_mode change_icon delete display prev next search_b search_f
    play pause stop flash_b flash_f slow_f step_b step repeat""".split()
SIGNS = "flash_b flash_f search_b search_f 15 10 30 120".split() + [f"f{n}" for n in range(15, 181, 15)]
VIDEO_KEYS = {"l1": "l1", "r1": "r1", "l2": "l2_left", "r2": "r2_right", "start": "start", "select": "select"}
BARS = {"progress_bar": "bar", "progress_bar_in": "bar_in", "i_under_bar": "under", "i_upper_bar": "upper"}
SHADOW = 1.8


def shadow(im):
    strength = im.convert("L").point(lambda v: min(255, int(v*SHADOW)))
    out = Image.new("RGBA", im.size, (0, 0, 0, 0))
    out.putalpha(strength)
    return out


def convert(dump, icons, plugin, folder, wanted):
    found = {}
    for name in (f"vsh__resource__{plugin}", plugin):
        for f in (dump/name).glob("*.gim"):
            found.setdefault(f.stem, f)
    if not found:
        return
    missing = [tex for tex, _ in wanted if tex not in found]
    (icons/folder).mkdir(parents=True, exist_ok=True)
    for tex, out in wanted:
        if tex in found:
            im, _, _ = gim2png.decode(found[tex])
            (shadow(im) if tex.endswith("_shadow") else im).save(icons/folder/f"{out}.png")
    print(f"    icons/{folder} ({len(wanted) - len(missing)} textures)"
          + (f", not found: {' '.join(missing)}" if missing else ""))


def main():
    dump, icons = Path(sys.argv[1]), Path(sys.argv[2])
    def panel(names):
        return [(f"tex_cp_{n}{k}", f"{n}{k}") for n in names for k in ("", "_focus", "_shadow")]
    convert(dump, icons, "photoviewer_plugin", "photo", panel(PANEL) + [(f"tex_dki_{n}", f"key_{n}") for n in KEYS])
    convert(dump, icons, "videoplayer_plugin", "video", panel(VIDEO) + [(f"tex_i_{n}", f"i_{n}") for n in SIGNS]
            + [(f"tex_cp_help_{tex}", f"key_{out}") for out, tex in VIDEO_KEYS.items()]
            + [(f"tex_{tex}", out) for tex, out in BARS.items()])


if __name__ == "__main__":
    main()
