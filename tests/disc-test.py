#!/usr/bin/env python3
"""Game discs, off-screen, on made-up Steam titles: choosing a game puts its disc
in and lands on it, the disc is what starts the game, and △ takes it out again.

Reads back what a do-nothing `steam` was asked for, the saved settings, and what
is on the screen while the disc turns. About 20 seconds, four at a time.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

from PIL import Image, ImageChops, ImageStat

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = pathlib.Path(os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev")).resolve()
KEYS = {"down": "81 1073741905", "up": "82 1073741906", "ok": "40 13", "back": "41 27", "options": "43 9", "group": "57 1073741881"}
TITLES = {"101": "A", "102": "B"}


def run(box, conf_shell, *steps):
    """Steps are keys, seconds to wait, or "shot"."""
    home = pathlib.Path(tempfile.mkdtemp(dir=box))
    apps = home / ".steam/steam/steamapps"
    for d in (apps, home / "cfg/xmb-phoenix", home / "bin", home / "frames"):
        d.mkdir(parents=True)
    listed = "".join(f'"{i}" "1000"\n' for i in TITLES)
    (apps / "libraryfolders.vdf").write_text(
        f'"libraryfolders"\n{{\n"0"\n{{\n"path" "{apps.parent}"\n"apps"\n{{\n{listed}}}\n}}\n}}\n')
    for n, (i, t) in enumerate(TITLES.items()):
        (apps / "common" / t).mkdir(parents=True)
        (apps / f"appmanifest_{i}.acf").write_text(
            f'"AppState"\n{{\n"appid" "{i}"\n"name" "{t}"\n"installdir" "{t}"\n"StateFlags" "4"\n"LastPlayed" "{1000000 - n}"\n}}\n')
    (home / "cfg/xmb-phoenix/config.json").write_text(json.dumps({
        "friends": {"provider": "stub", "auto-signin": False, "socket": ""}, "sound": {"background-music": False},
        "shell": {"background-type": "color", "theme-colour-mode": "custom", "theme-custom-color": "#202840"} | conf_shell}))
    (home / "layout.json").write_text('{"columns":[{"id":"game","type":"games"}]}')
    (home / "bin/steam").write_text('#!/bin/sh\necho "$*" >> "$HOME/started"\n')
    (home / "bin/steam").chmod(0o755)
    env = {k: v for k, v in os.environ.items() if k != "NIRI_SOCKET"} | {
        "PATH": f"{home / 'bin'}:/usr/bin:/bin",
        "HOME": str(home), "XDG_CONFIG_HOME": str(home / "cfg"), "XDG_CACHE_HOME": str(home / "cache"),
        "XDG_DATA_HOME": str(home / "data"), "PHOENIX_LAYOUT": str(home / "layout.json"),
        "PHOENIX_ASSET_DIR": str(BUILD / "share/xmb-phoenix"), "PHOENIX_LOCALE_DIR": str(BUILD / "locales"),
        "DREAMRENDER_HEADLESS": "1", "DREAMRENDER_HEADLESS_OUTPUT_DIR": str(home / "frames"),
        "PHOENIX_NO_ART_DOWNLOAD": "1", "SDL_AUDIODRIVER": "dummy"}
    shots = []
    with open(home / "log", "wb") as log:
        p = subprocess.Popen(["./xmb-phoenix.bin", "--width", "640", "--height", "360"], cwd=BUILD, env=env,
                             stdin=subprocess.PIPE, stdout=log, stderr=log, text=True)
        try:
            time.sleep(6)
            for step in steps:
                if isinstance(step, (int, float)):
                    time.sleep(step)
                elif step == "shot":
                    # The newest is still being written.
                    newest = sorted((home / "frames").iterdir(), key=lambda f: f.stat().st_mtime)[-3]
                    shots.append(Image.open(newest).convert("RGB"))
                else:
                    p.stdin.write(f"keyboard down {KEYS[step]} 0\nkeyboard up {KEYS[step]} 0\n")
                    p.stdin.flush()
                    time.sleep(0.4)
            p.stdin.write("quit\n")
            p.stdin.close()
            code = p.wait(15)
        except (BrokenPipeError, subprocess.TimeoutExpired):
            p.kill()
            code = p.wait() or "hung"
    started = (home / "started").read_text().split() if (home / "started").exists() else []
    saved = json.loads((home / "cfg/xmb-phoenix/config.json").read_text())["shell"].get("disc")
    shutil.rmtree(home / "frames")
    return {"code": code, "started": started[-1] if started else None, "disc": saved, "shots": shots,
            "log": (home / "log").read_text(errors="replace")[-1500:]}


def bright(image, x, y):
    return ImageStat.Stat(image.crop((x - 3, y - 3, x + 3, y + 3)).convert("L")).mean[0]


def main():
    failed = []

    def check(what, good, detail=""):
        print(f"  {'ok  ' if good else 'FAIL'}  {what}{'' if good else '  ' + str(detail)}")
        if not good:
            failed.append(what)

    box = tempfile.mkdtemp(prefix="xf-disc-", dir=os.environ.get("TMPDIR"))
    keep = os.environ.get("PHOENIX_TEST_OUT_DIR")
    cases = {
        "in": ({}, "down", "ok", 0.2, "shot", 0.4, "shot", 1.6, "shot"),
        "start": ({}, "down", "ok", 0.5, "ok", 1),
        "from a folder": ({}, "group", 0.3, "ok", 0.8, "down", "ok", 2, "ok", 1),
        "remembered": ({"disc": "steam:102"}, "ok", 1),
        "taken out": ({"disc": "steam:102"}, "options", 0.4, "ok", 1),
        "off": ({"game-discs": False, "disc": "steam:102"}, "ok", 1),
    }
    try:
        with ThreadPoolExecutor(4) as pool:
            got = dict(zip(cases, pool.map(lambda c: run(box, *c), cases.values())))
        for name, g in got.items():
            check(f"{name}: comes out alive", g["code"] == 0, g["log"])
            if keep:
                for n, s in enumerate(g["shots"]):
                    s.save(pathlib.Path(keep) / f"{name}-{n}.png")
        check("choosing a game puts its disc in and starts nothing",
              (got["in"]["disc"], got["in"]["started"]) == ("steam:102", None), got["in"]["disc"])
        early, late, after = got["in"]["shots"]
        # The tile is 105 wide around (187, 172); the disc only 58, in the middle of it.
        ground = bright(late, 400, 172)
        check("a disc is where the tile will be", bright(late, 187, 154) > ground + 15 and bright(late, 187, 190) > ground + 15
              and abs(bright(late, 146, 172) - ground) < 6, [bright(late, *at) for at in ((187, 154), (187, 190), (146, 172))])
        check("it turns", ImageStat.Stat(ImageChops.difference(early, late).crop((160, 145, 215, 200))).mean[0] > 3)
        check("then the game's tile is there", abs(bright(after, 146, 172) - ground) > 8, bright(after, 146, 172))
        check("the disc starts the game", got["start"]["started"] == "102", got["start"]["started"])
        check("from inside a folder too", got["from a folder"]["started"] == "102", got["from a folder"]["started"])
        check("the disc is still in next time", got["remembered"]["started"] == "102", got["remembered"]["started"])
        check("Remove Disc takes it out", got["taken out"]["disc"] == "", got["taken out"]["disc"])
        check("switched off, a game starts at once", got["off"]["started"] == "101", got["off"]["started"])
    finally:
        shutil.rmtree(box, ignore_errors=True)
    print(f"\n{len(failed)} failure(s)" if failed else "\nall good")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
