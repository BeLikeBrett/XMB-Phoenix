#!/usr/bin/env python3
"""Takes the README's pictures, off-screen, with a made-up home folder.

    scripts/take-screenshots.py OUT [--build DIR] [--only NAME,...]

Friends are the built-in stand-ins and no account is touched. The Game column
shows a fixed list of titles, with the artwork this machine's Steam already has.
"""
import argparse, json, os, pathlib, shutil, subprocess, tempfile, time
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
STEAM = pathlib.Path.home() / ".steam/steam"
GAMES = [("1245620", "ELDEN RING"), ("220", "Half-Life 2"), ("489830", "The Elder Scrolls V: Skyrim Special Edition"),
         ("782330", "DOOM Eternal"), ("374320", "DARK SOULS III"), ("427520", "Factorio"), ("892970", "Valheim"),
         ("22380", "Fallout: New Vegas"), ("1086940", "Baldur's Gate 3")]
KEYS = {"left": "80 1073741904", "right": "79 1073741903", "down": "81 1073741905", "up": "82 1073741906",
        "ok": "40 13", "back": "41 27", "options": "43 9"}
# The columns in order, starting on the first
SETTINGS, NETWORK, GAME, FRIENDS = 1, 6, 5, 8
# "month day hour seconds" for the background, where it is not the usual one
WAVE = {"friends": "7 10 13 200", "keyboard": "6 20 12 120", "message": "11 20 11 60"}
# name: (arguments, steps); a number waits that many seconds
SHOTS = {
    "game": ([], ["right"] * GAME + [2, "down", 0.6, "down", 4]),
    "wave": (["--background-only"], [2]),
    "game-first": ([], ["right"] * GAME + [4]),
    "game-options": ([], ["right"] * GAME + [2, "down", 0.6, "down", 3, "options", 2]),
    "settings": ([], ["right"] * SETTINGS + [1, "down", "down", "down", 2]),
    "settings-open": ([], ["right"] * SETTINGS + [1, "down", "down", "down", 1, "ok", 2]),
    "friends": ([], ["right"] * (FRIENDS - 1) + [2, "ok", 3, "right", 2, "down", "down", "down", 3]),
    "browser": ([], ["right"] * NETWORK + [1, "ok", 12]),
    "profile": (["--profile-demo"], [3]),
    "message": (["--message-demo"], [3]),
    "keyboard": (["--osk-demo"], [3]),
}


def shoot(name, args, steps, build, out, box):
    home = box / name
    apps = home / ".steam/steam/steamapps"
    for d in (apps, home / "cfg/xmb-phoenix", home / "frames", home / "bin", home / "Pictures", home / "Music", home / "Videos"):
        d.mkdir(parents=True)
    listed = "".join(f'"{i}" "1000"\n' for i, _ in GAMES)
    (apps / "libraryfolders.vdf").write_text(
        f'"libraryfolders"\n{{\n"0"\n{{\n"path" "{apps.parent}"\n"apps"\n{{\n{listed}}}\n}}\n}}\n')
    for n, (i, title) in enumerate(GAMES):
        (apps / "common" / i).mkdir(parents=True)
        (apps / f"appmanifest_{i}.acf").write_text(
            f'"AppState"\n{{\n"appid" "{i}"\n"name" "{title}"\n"installdir" "{i}"\n"StateFlags" "4"\n'
            f'"LastPlayed" "{1790000000 - n * 90000}"\n"SizeOnDisk" "{(n + 7) * 3100000000}"\n}}\n')
        art = STEAM / "appcache/librarycache" / i
        if art.exists():
            shutil.copytree(art, apps.parent / "appcache/librarycache" / i)
    (home / "bin/steam").write_text("#!/bin/sh\n")      # a stray press must not start the real one
    (home / "bin/steam").chmod(0o755)
    (home / "cfg/xmb-phoenix/config.json").write_text(json.dumps({
        "friends": ([], ["right"] * (FRIENDS - 1) + [2, "ok", 3, "right", 2, "down", "down", "down", 3]),
        "shell": {"profile-name": "Phoenix", "date-time-format": "%m/%d %I:%M %p", "pictures-path": str(home / "Pictures"),
                  "music-path": str(home / "Music"), "videos-path": str(home / "Videos")}}))
    browser = home / "data/xmb-phoenix/browser"
    browser.mkdir(parents=True)
    (browser / "browser.json").write_text(json.dumps({"home": "https://en.wikipedia.org/wiki/XrossMediaBar"}))
    share = build / "share/xmb-phoenix"
    env = {k: v for k, v in os.environ.items() if k != "NIRI_SOCKET"} | {
        "PATH": f"{home / 'bin'}:/usr/bin:/bin", "HOME": str(home), "XDG_CONFIG_HOME": str(home / "cfg"),
        "XDG_CACHE_HOME": str(home / "cache"), "XDG_DATA_HOME": str(home / "data"),
        "PHOENIX_ASSET_DIR": str(share), "PHOENIX_LOCALE_DIR": str(build / "locales"),
        "PHOENIX_NO_ART_DOWNLOAD": "1", "PHOENIX_WAVE_TIME": WAVE.get(name, "8 15 16.5 90"), "SDL_AUDIODRIVER": "dummy", "DREAMRENDER_HEADLESS": "1",
        "DREAMRENDER_HEADLESS_OUTPUT_DIR": str(home / "frames"), "DREAMRENDER_HEADLESS_OUTPUT_QUALITY": "95"}
    with open(home / "log", "wb") as log:
        p = subprocess.Popen([str(build / "xmb-phoenix.bin"), "--width", "1920", "--height", "1080", *args], cwd=build,
                             env=env, stdin=subprocess.PIPE, stdout=log, stderr=log, text=True)
        frames = lambda: sorted((home / "frames").iterdir())

        def rest(seconds):                      # frames pile up quickly at this size
            end = time.time() + seconds
            while time.time() < end:
                time.sleep(0.2)
                for f in frames()[:-4]:
                    f.unlink()
        try:
            rest(9)
            for step in steps:
                if isinstance(step, (int, float)):
                    rest(step)
                    continue
                p.stdin.write(f"keyboard down {KEYS[step]} 0\nkeyboard up {KEYS[step]} 0\n")
                p.stdin.flush()
                rest(0.45)
            shutil.copy(frames()[-2], out / f"{name}.jpg")
            p.stdin.write("quit\n")
            p.stdin.close()
            p.wait(15)
        finally:
            if p.poll() is None:
                p.kill()
    return f"{name}: exit {p.returncode}"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", type=pathlib.Path)
    ap.add_argument("--build", type=pathlib.Path, default=ROOT / "build/dev")
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    wanted = a.only.split(",") if a.only else list(SHOTS)
    box = pathlib.Path(tempfile.mkdtemp(prefix="xmb-shots-"))
    try:
        with ThreadPoolExecutor(3) as pool:
            for line in pool.map(lambda n: shoot(n, *SHOTS[n], a.build.resolve(), a.out, box), wanted):
                print(line)
    finally:
        shutil.rmtree(box, ignore_errors=True)


if __name__ == "__main__":
    main()
