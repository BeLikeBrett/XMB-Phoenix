#!/usr/bin/env python3
"""Game discs, off-screen, on made-up Steam titles: choosing a game puts its disc
in and lands on it, the disc is what starts the game, and △ takes it out again.

Reads back what a do-nothing `steam` was asked for, the saved settings, and what
is on the screen: a disc that stays one, and its title's backdrop. About 20 seconds, four at a time.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

from PIL import Image, ImageChops, ImageStat

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = pathlib.Path(os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev")).resolve()
KEYS = {"down": "81 1073741905", "up": "82 1073741906", "ok": "40 13", "back": "41 27", "options": "43 9", "group": "57 1073741881"}
TITLES = {"101": "A", "102": "B", "103": "C"}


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
    hero = home / ".steam/steam/appcache/librarycache/102"
    hero.mkdir(parents=True)
    Image.new("RGB", (1920, 620), (200, 60, 30)).save(hero / "library_hero.jpg")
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
        "in": ({}, "down", "ok", 0.3, "shot", 0.4, "shot", 3, "shot"),
        "start": ({}, "down", "ok", 0.5, "ok", 1),
        "from a folder": ({}, "group", 0.3, "ok", 0.8, "down", "ok", 2, "ok", 1),
        "remembered": ({"disc": "steam:102"}, "ok", 1),
        "no twin": ({"disc": "steam:102"}, "down", "down", "ok", 1),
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
        # The disc is 33 across around (187, 169); a title's tile would be 105 wide there.
        ground = lambda s: bright(s, 146, 169) - bright(s, 120, 169)
        for when, s in (("at once", late),):
            check(f"a disc is there, {when}", bright(s, 187, 157) > bright(s, 146, 169) + 15 and bright(s, 187, 181) > bright(s, 146, 169) + 15
                  and abs(ground(s)) < 8, [bright(s, *at) for at in ((187, 157), (187, 181), (146, 169), (120, 169))])
        still = ImageStat.Stat(ImageChops.difference(early, late).crop((176, 158, 198, 180))).mean[0]
        check("lying still", still < 1, still)
        behind = ImageStat.Stat(ImageChops.difference(late, after).crop((420, 60, 600, 300))).mean
        check("rested on, its title's backdrop comes up", max(behind) > 20, behind)
        check("and the disc becomes its tile", bright(after, 187, 145) < bright(after, 120, 145) - 20 and abs(bright(late, 187, 145) - bright(late, 120, 145)) < 8,
              [bright(s, x, 145) for s in (late, after) for x in (187, 120)])      # its picture has bars above and below
        check("the game in the drive is not in the list as well", got["no twin"]["disc"] == "steam:103", got["no twin"]["disc"])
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
