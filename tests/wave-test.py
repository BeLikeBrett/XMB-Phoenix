#!/usr/bin/env python3
"""The live wave against the real console.

Draws the background at eight hours of 15 August and compares the sky with
colours read from a recording of a PS3 on that day (tests/data/console-sky.json).
Also checks that Original has sparkles, that Classic does not, and that the wave
moves.

    tests/wave-test.py [build folder]
"""
import json
import os
import pathlib
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

root = pathlib.Path(__file__).resolve().parent.parent
build = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else os.environ.get("PHOENIX_BUILD_DIR", root / "build/dev")).resolve()
work = pathlib.Path(tempfile.mkdtemp(prefix="phoenix-wave."))
month = os.environ.get("WAVE_TEST_MONTH", "8")   # any other month must fail


def draw(name, theme, when, frames=8):
    home = work / name
    (home / "config/xmb-phoenix").mkdir(parents=True)
    (home / "frames").mkdir()
    (home / "config/xmb-phoenix/config.json").write_text(json.dumps({
        "shell": {"background-type": theme},
        "friends": {"provider": "stub", "auto-signin": False, "socket": ""}}))
    env = {k: v for k, v in os.environ.items() if k != "NIRI_SOCKET"} | {
        "HOME": str(home), "XDG_CONFIG_HOME": str(home / "config"), "XDG_CACHE_HOME": str(home / "cache"),
        "XDG_DATA_HOME": str(home / "data"), "PHOENIX_ASSET_DIR": str(build / "share/xmb-phoenix"),
        "PHOENIX_NO_ART_DOWNLOAD": "1", "PHOENIX_WAVE_TIME": when, "SDL_AUDIODRIVER": "dummy",
        "DREAMRENDER_HEADLESS": "1", "DREAMRENDER_HEADLESS_FRAMES": str(frames),
        "DREAMRENDER_HEADLESS_OUTPUT_DIR": str(home / "frames"), "DREAMRENDER_HEADLESS_OUTPUT_QUALITY": "100"}
    done = subprocess.run([str(build / "xmb-phoenix.bin"), "--background-only", "--width", "1280", "--height", "720"],
                          cwd=build, env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    pictures = sorted((home / "frames").iterdir())
    assert done.returncode == 0 and pictures, f"{name}: exit {done.returncode}\n{done.stdout[-800:]}{done.stderr[-800:]}"
    return np.asarray(Image.open(pictures[-1]).convert("RGB")).astype(float)


console = json.loads((root / "tests/data/console-sky.json").read_text())
hours = list(console["hours"])[::2] + ["4.533", "19.533"]


def sky_error(hour):
    picture = draw(f"h{hour}", "classic", f"{month} 15 {hour}")
    height, width = picture.shape[:2]
    ours = [picture[int(y*height)-12:int(y*height)+12, int(x*width)-12:int(x*width)+12].mean((0, 1))
            for y in console["rows"] for x in console["columns"]]
    return float(np.sqrt(((np.array(ours) - np.array(console["hours"][hour]))**2).mean()))


failed = []


def check(what, good):
    print(("ok    " if good else "FAIL  ") + what)
    if not good:
        failed.append(what)


with ThreadPoolExecutor(3) as pool:
    for hour, error in zip(hours, pool.map(sky_error, hours)):
        check(f"{float(hour):4.1f} h: {error:.1f} of 255 away from the console", error < 5)
    plain, sparkling, later = pool.map(lambda a: draw(*a), [
        ("classic", "classic", "8 15 12 30"), ("original", "original", "8 15 12 30"), ("later", "classic", "8 15 12 60")])


def specks(picture):
    """Pixels far brighter than those to the left and right: sparkles. Folds run
    across the screen, so their neighbours are as bright as they are."""
    grey = picture.mean(2)
    beside = np.maximum(np.roll(grey, 6, 1), np.roll(grey, -6, 1))
    return int(((grey - beside)[:, 6:-6] > 45).sum())


check(f"Original has sparkles ({specks(sparkling)} bright specks)", specks(sparkling) > 40)
check(f"Classic has none ({specks(plain)})", specks(plain) < 5)
check("the wave moves", np.abs(later - plain).max() > 40)
sys.exit(1 if failed else 0)
