#!/usr/bin/env python3
"""Starting up is a stage of its own.

Buttons pressed while the screen is black must do nothing: afterwards the shell
looks the same as when nobody touched it. The same buttons pressed once it is
there must work. The black must also lift gradually, not in a jump.

    tests/startup-test.py [build folder]
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev")).resolve()
RIGHT, OK = "79 1073741903", "40 13"


def run(box, early, late):
    home = pathlib.Path(tempfile.mkdtemp(dir=box))
    (home / "cfg/xmb-phoenix").mkdir(parents=True)
    (home / "frames").mkdir()
    (home / "cfg/xmb-phoenix/config.json").write_text(json.dumps({
        "friends": {"provider": "stub", "auto-signin": False, "socket": ""},
        "shell": {"background-type": "color", "background-color": "#405080", "date-time-format": "-"},
        "render": {"max-fps": 60}}))
    env = {k: v for k, v in os.environ.items() if k != "NIRI_SOCKET"} | {
        "PATH": str(home), "HOME": str(home), "XDG_CONFIG_HOME": str(home / "cfg"), "XDG_CACHE_HOME": str(home / "cache"),
        "XDG_DATA_HOME": str(home / "data"), "PHOENIX_ASSET_DIR": str(BUILD / "share/xmb-phoenix"),
        "PHOENIX_NO_ART_DOWNLOAD": "1", "SDL_AUDIODRIVER": "dummy", "PHOENIX_HEADLESS_SPLASH": "1",
        "DREAMRENDER_HEADLESS": "1", "DREAMRENDER_HEADLESS_OUTPUT_DIR": str(home / "frames")}
    with open(home / "log", "wb") as log:
        p = subprocess.Popen([str(BUILD / "xmb-phoenix.bin"), "--width", "640", "--height", "360"], cwd=BUILD, env=env,
                             stdin=subprocess.PIPE, stdout=log, stderr=log, text=True)

        def press(*keys):
            for k in keys:
                p.stdin.write(f"keyboard down {k} 0\nkeyboard up {k} 0\n")
                p.stdin.flush()
                time.sleep(0.1)
        try:
            # The sound decides how long it takes, so wait for the picture.
            start = time.time()
            while time.time() - start < 20:
                frames = sorted((home / "frames").iterdir())
                if len(frames) > 2 and np.asarray(Image.open(frames[-2]).convert("L")).mean() > 40:
                    break
                if early and len(frames) > 2:
                    press(RIGHT, OK)
                time.sleep(0.1)
            time.sleep(2)
            if late:
                press(RIGHT, RIGHT, OK)
                time.sleep(1)
            p.stdin.write("quit\n")
            p.stdin.close()
            code = p.wait(15)
        finally:
            if p.poll() is None:
                p.kill()
    assert code == 0, (home / "log").read_text(errors="replace")[-800:]
    # One at a time: there are many hundreds of them.
    light = []
    for f in sorted((home / "frames").iterdir()):
        last = np.asarray(Image.open(f).convert("L"))
        light.append(last.mean())
        f.unlink()
    return last.astype(float), np.array(light)


box = tempfile.mkdtemp(prefix="phoenix-startup-", dir=os.environ.get("TMPDIR"))
with ThreadPoolExecutor(3) as pool:
    (calm, light), (hammered, _), (used, _) = pool.map(lambda a: run(box, *a), [(False, False), (True, False), (False, True)])
shutil.rmtree(box)
failed = 0
for what, good in [
    ("buttons in the black do nothing", np.abs(calm - hammered).max() < 25),
    ("the same buttons work afterwards", np.abs(calm - used).max() > 60),
    ("it starts black", light[:10].max() < 12),
    (f"the black lifts gradually (largest step {np.diff(light).max()/light[-1]*100:.0f} %)", np.diff(light).max() < 0.15*light[-1]),
]:
    print(("ok    " if good else "FAIL  ") + what)
    failed += not good
sys.exit(1 if failed else 0)
