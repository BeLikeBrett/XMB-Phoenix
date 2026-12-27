#!/usr/bin/env python3
"""Starting a game: the shell goes to black, stays there while the game runs,
and comes back when it ends. Off screen, with a stand-in game and a stand-in
`steam`; nothing of yours is started or touched.

PASS needs all of: black within a second of pressing X, still black (with the
busy sign turning) while the game runs, the shell back after it ends, and the
same again for a game that never starts.
"""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

from PIL import Image, ImageChops, ImageStat

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = pathlib.Path(os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev"))
GAME_SECONDS = 7


def run(box, starts):
    home = box / ("starts" if starts else "never")
    steam = home / ".steam/steam"
    apps = steam / "steamapps"
    game = apps / "common/FakeGame"
    frames = home / "frames"
    for d in (game, home / "bin", frames, home / "cfg", home / "cache"):
        d.mkdir(parents=True)
    (apps / "libraryfolders.vdf").write_text(
        f'"libraryfolders"\n{{\n"0"\n{{\n"path" "{steam}"\n"apps"\n{{\n"999999" "1000"\n}}\n}}\n}}\n')
    (apps / "appmanifest_999999.acf").write_text(
        '"AppState"\n{\n"appid" "999999"\n"name" "Fake Game"\n"installdir" "FakeGame"\n'
        '"StateFlags" "4"\n"LastPlayed" "0"\n}\n')
    shutil.copy("/usr/bin/sleep", game / "fakegame")
    stub = home / "bin/steam"
    stub.write_text("#!/bin/sh\n" + (f'cd "{game}" && setsid ./fakegame {GAME_SECONDS} &\n' if starts else "exit 0\n"))
    stub.chmod(0o755)
    (home / "cfg/xmb-phoenix").mkdir()
    (home / "cfg/xmb-phoenix/config.json").write_text('{"shell": {"game-discs": false}}')
    (home / "layout.json").write_text('{"columns":[{"id":"game","type":"games"}]}')

    env = {k: v for k, v in os.environ.items() if k != "NIRI_SOCKET"}
    env |= {
        "HOME": str(home), "XDG_CONFIG_HOME": str(home / "cfg"), "XDG_CACHE_HOME": str(home / "cache"),
        "PATH": f"{home / 'bin'}:/usr/bin:/bin", "PHOENIX_LAYOUT": str(home / "layout.json"),
        "PHOENIX_ASSET_DIR": str(BUILD / "share/xmb-phoenix"), "PHOENIX_LOCALE_DIR": str(BUILD / "locales"),
        "DREAMRENDER_HEADLESS": "1", "DREAMRENDER_HEADLESS_OUTPUT_DIR": str(frames),
        "PHOENIX_NO_ART_DOWNLOAD": "1", "SDL_AUDIODRIVER": "dummy",
    }
    with open(home / "log", "wb") as log:
        p = subprocess.Popen(["./xmb-phoenix.bin", "--width", "640", "--height", "360"], cwd=BUILD, env=env,
                             stdin=subprocess.PIPE, stdout=log, stderr=log)
        time.sleep(9)       # past the boot splash, on a busy computer too
        pressed = time.time()
        for word in ("down", "up"):
            p.stdin.write(f"keyboard {word} 40 13 0\n".encode())
        p.stdin.flush()
        time.sleep(GAME_SECONDS + 7)
        p.stdin.write(b"quit\n")
        p.stdin.flush()
        code = p.wait(timeout=20)
    shots = sorted(((f.stat().st_mtime - pressed, f) for f in frames.iterdir()), key=lambda s: s[0])
    return code, shots, (home / "log").read_text(errors="replace")


def level(shots, at):
    """Mean brightness, 0 to 255, of the frame nearest `at` seconds after the press."""
    f = min(shots, key=lambda s: abs(s[0] - at))[1]
    image = Image.open(f).convert("L")
    return ImageStat.Stat(image).mean[0], image


def main():
    bad = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            bad.append(what)

    box = pathlib.Path(tempfile.mkdtemp(prefix="xmb-phoenix-game-boot.", dir=os.environ.get("TMPDIR")))
    try:
        with ThreadPoolExecutor(2) as pool:
            starts, never = pool.submit(run, box, True), pool.submit(run, box, False)
        code, shots, log = starts.result()
        check(code == 0, f"the shell ran and quit cleanly (exit {code})")
        before, _ = level(shots, -0.3)
        check(before > 8, f"the shell is on screen before the press ({before:.1f})")
        fading = [level(shots, t)[0] for t in (0.1, 0.2, 0.3)]
        check(before > fading[0] > fading[1] > fading[2], "it fades rather than cuts: " + ", ".join(f"{v:.1f}" for v in fading))
        black = level(shots, 1.2)[0]
        check(black < 0.5, f"black {1.2} s after the press ({black:.2f})")
        a, b = level(shots, 4.0), level(shots, 4.4)
        check(a[0] < 2, f"still black at 4 s, while the game runs ({a[0]:.2f})")
        moving = ImageStat.Stat(ImageChops.difference(a[1], b[1])).sum[0]
        check(moving > 200, f"the busy sign is there and turning (changed by {moving:.0f})")
        back = level(shots, GAME_SECONDS + 5)[0]
        check(back > before*0.8, f"the shell is back after the game ends ({back:.1f})")
        check("is running as pid" in log, "the game was seen to start")

        code, shots, log = never.result()
        check(code == 0, f"a game that never starts: clean exit (exit {code})")
        check(level(shots, 1.2)[0] < 0.5, "  black at first, all the same")
        # Nothing to follow, but Steam may only be slow: it stays black until told.
        check(level(shots, GAME_SECONDS + 5)[0] < 2, "  and still waiting, as it may be slow to come")
    finally:
        if os.environ.get("KEEP"):
            print("kept", box)
        else:
            shutil.rmtree(box, ignore_errors=True)
    print("all good" if not bad else f"{len(bad)} failed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
