#!/usr/bin/env python3
"""Albums in the Game column, off-screen, on made-up Steam titles.

Files are what is checked: whose album was changed, and that the shell outlived
it. Emptying the name from inside the folder used to change another title and
crash the shell a second later. About 25 seconds; nothing outside a temporary
folder is touched.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = pathlib.Path(os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev"))
KEYS = {"down": "81 1073741905", "ok": "40 13", "back": "41 27", "options": "43 9", "group": "57 1073741881",
        "enter": "61 1073741885", "erase": "42 8"}
# Newest first is the column's order, so A to D. Folders sort by name: Mine, steam.
TITLES = {"101": "A", "102": "B", "103": "C", "104": "D"}


def run(box, albums, *steps):
    home = pathlib.Path(tempfile.mkdtemp(dir=box))
    apps = home / ".steam/steam/steamapps"
    for d in (apps, home / "cfg/xmb-phoenix"):
        d.mkdir(parents=True)
    listed = "".join(f'"{i}" "1000"\n' for i in TITLES)
    (apps / "libraryfolders.vdf").write_text(
        f'"libraryfolders"\n{{\n"0"\n{{\n"path" "{apps.parent}"\n"apps"\n{{\n{listed}}}\n}}\n}}\n')
    for n, (i, t) in enumerate(TITLES.items()):
        (apps / "common" / t).mkdir(parents=True)
        (apps / f"appmanifest_{i}.acf").write_text(
            f'"AppState"\n{{\n"appid" "{i}"\n"name" "{t}"\n"installdir" "{t}"\n"StateFlags" "4"\n"LastPlayed" "{1000000 - n}"\n}}\n')
    info = lambda i: home / f"cfg/xmb-phoenix/games/steam_{i}/info.json"
    for i, name in albums.items():
        info(i).parent.mkdir(parents=True)
        info(i).write_text(json.dumps({"album": name}))
    conf = json.loads((ROOT / "docs/config.example.json").read_text())
    conf["friends"] = {"provider": "stub", "auto-signin": False, "socket": ""}
    conf["shell"]["game-discs"] = False
    (home / "cfg/xmb-phoenix/config.json").write_text(json.dumps(conf))
    (home / "layout.json").write_text('{"columns":[{"id":"game","type":"games"}]}')
    # A Steam that does nothing: a stray press on a title must not start the real one.
    (home / "bin").mkdir()
    (home / "bin/steam").write_text('#!/bin/sh\necho "$*" >> "$HOME/started"\n')
    (home / "bin/steam").chmod(0o755)
    env = {k: v for k, v in os.environ.items() if k != "NIRI_SOCKET"} | {
        "PATH": f"{home / 'bin'}:/usr/bin:/bin",
        "HOME": str(home), "XDG_CONFIG_HOME": str(home / "cfg"), "XDG_CACHE_HOME": str(home / "cache"),
        "XDG_DATA_HOME": str(home / "data"), "PHOENIX_LAYOUT": str(home / "layout.json"),
        "PHOENIX_ASSET_DIR": str(BUILD / "share/xmb-phoenix"), "PHOENIX_LOCALE_DIR": str(BUILD / "locales"),
        "DREAMRENDER_HEADLESS": "1", "PHOENIX_NO_ART_DOWNLOAD": "1", "SDL_AUDIODRIVER": "dummy"}
    with open(home / "log", "wb") as log:
        p = subprocess.Popen(["./xmb-phoenix.bin", "--width", "640", "--height", "360"], cwd=BUILD, env=env,
                             stdin=subprocess.PIPE, stdout=log, stderr=log, text=True)
        try:
            time.sleep(6)
            for step in steps:
                if isinstance(step, (int, float)):
                    time.sleep(step)
                    continue
                p.stdin.write(f"keyboard down {KEYS[step]} 0\nkeyboard up {KEYS[step]} 0\n")
                p.stdin.flush()
                time.sleep(0.4)
            time.sleep(2)               # the old crash came a second later
            p.stdin.write("quit\n")
            p.stdin.close()
            code = p.wait(15)
        except (BrokenPipeError, subprocess.TimeoutExpired):
            p.kill()
            code = p.wait() or "hung"
    after = {TITLES[i]: json.loads(info(i).read_text()).get("album") for i in TITLES if info(i).exists()}
    return code, {t: a for t, a in after.items() if a}, (home / "log").read_text(errors="replace")


def main():
    failed = 0
    box = tempfile.mkdtemp(prefix="oxmb-album-", dir=os.environ.get("TMPDIR"))
    clear = ("options", 0.3, "ok", 0.4, "ok", 0.6, *["erase"]*4, "enter", 0.5)
    both = {"102": "Mine", "104": "Mine"}
    cases = {
        # B and D are filed. Folders on, into Mine, down to D, empty its name.
        "one of two, from inside the folder": (both, ("group", "ok", 0.5, "down", *clear), {"B": "Mine"}),
        "both, so the album goes too": (both, ("group", "ok", 0.5, "down", *clear, *clear), {}),
        "and the column still works after that": (both, ("group", "ok", 0.5, *clear, *clear, "ok", 0.5, "down", "back", 0.3, "group", "down"), {}),
        "from the plain list": (both, ("down", *clear), {"D": "Mine"}),
        "a folder is not a title": (both, ("group", *clear), {"B": "Mine", "D": "Mine"}),
    }
    try:
        with ThreadPoolExecutor(len(cases)) as pool:
            jobs = {name: pool.submit(run, box, albums, *steps) for name, (albums, steps, _) in cases.items()}
        for name, (_, _, want) in cases.items():
            code, got, log = jobs[name].result()
            ok = code == 0 and got == want
            failed += not ok
            print(f"  {'ok  ' if ok else 'FAIL'}  {name}" + ("" if ok else f": exit {code}, albums {got}, wanted {want}\n{log[-600:]}"))
    finally:
        shutil.rmtree(box, ignore_errors=True)
    print(f"\n{failed} failure(s)" if failed else "\nall good")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
