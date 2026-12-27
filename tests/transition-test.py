#!/usr/bin/env python3
"""Measures how the shell moves when something opens and closes, off-screen.

The figures are the console's, read frame by frame (docs/ANIMATIONS.md):

  * the category slides left on one exponential, time constant 60.4 ms, both ways
  * a level that is left fades out where it stood instead of vanishing
  * the background goes soft while a level is open, and stays soft when a list
    inside it closes
  * going a second level deep moves too

    tests/transition-test.py [build/dev]
"""
import json, os, shutil, subprocess, sys, tempfile, time
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
BUILD = Path(sys.argv[1] if len(sys.argv) > 1 else ROOT/"build/dev").resolve()
TAU = 0.0604
SHIFT = 0.2453              # of the screen's height, for every column but Game
KEYS = {"D": (81, 1073741905), "E": (40, 13), "B": (41, 27)}
W, H = 1280, 720


def run(tmp, name, layout, script, plain=False):
    """Runs the shell with timed key presses; returns [(seconds, frame path)], press times."""
    out = tmp/name
    (out/"cfg/xmb-phoenix").mkdir(parents=True)
    (out/"frames").mkdir()
    (out/"layout.json").write_text(json.dumps(layout))
    # Never the real friends helper: connecting signs in to a real account.
    config = {"friends": {"provider": "stub", "auto-signin": False, "socket": ""}, "render": {"background-blur": False}}
    config["shell"] = {"background-type": "classic"}
    if plain:
        config["shell"] = {"background-type": "color", "theme-colour-mode": "custom", "theme-custom-color": "#202840"}
    (out/"cfg/xmb-phoenix/config.json").write_text(json.dumps(config))
    env = dict(os.environ, XDG_CONFIG_HOME=str(out/"cfg"), PHOENIX_LAYOUT=str(out/"layout.json"), PHOENIX_WAVE_TIME="8 15 12 60",
        PHOENIX_ASSET_DIR=str(BUILD/"share/xmb-phoenix"), PHOENIX_LOCALE_DIR=str(BUILD/"locales"),
        DREAMRENDER_HEADLESS="1", DREAMRENDER_HEADLESS_OUTPUT_DIR=str(out/"frames"))
    with open(out/"log", "w") as log:
        p = subprocess.Popen([str(BUILD/"xmb-phoenix.bin"), "--width", str(W), "--height", str(H)], cwd=BUILD,
            env=env, stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT, text=True)
        presses = []
        try:
            for step in script:
                if isinstance(step, (int, float)):
                    time.sleep(step)
                    continue
                code, sym = KEYS[step]
                presses.append(time.time())
                p.stdin.write(f"keyboard down {code} {sym} 0\nkeyboard up {code} {sym} 0\n")
                p.stdin.flush()
            p.stdin.write("quit\n")
            p.stdin.flush()
            p.wait(30)
        finally:
            if p.poll() is None:
                p.kill()
    if p.returncode != 0:
        print((out/"log").read_text()[-2000:])
        raise SystemExit(f"{name}: the shell exited with {p.returncode}")
    frames = sorted((out/"frames").iterdir())
    return [(f.stat().st_mtime, f) for f in frames], presses


def grey(path):
    return np.asarray(Image.open(path).convert("L")).astype(np.float32)


def find_x(frame, template, y, xs):
    """Where the template sits along a row, by normalised correlation."""
    h, w = template.shape
    t = template - template.mean()
    best = (-1.0, 0)
    for x in xs:
        p = frame[y:y + h, x:x + w]
        q = p - p.mean()
        best = max(best, (float((q*t).sum()/np.sqrt((q*q).sum()*(t*t).sum() + 1e-6)), x))
    return best[1]


def near(frames, when):
    return min(frames, key=lambda f: abs(f[0] - when))


def sharpness(path):
    """How hard the wave's edges are, away from anything drawn over it."""
    band = grey(path)[280:560, 860:1270]
    return float(np.percentile(np.abs(np.diff(band, axis=0)), 99))


failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print(("  ok    " if ok else "  FAIL  ") + what)


def slide(frames, press, start_x, travel, what):
    """Fits the category icon's path to the console's curve."""
    rest = grey(near(frames, press - 0.05)[1])
    y0, y1 = int(0.215*H), int(0.315*H)
    icon = rest[y0:y1, start_x:start_x + int(0.12*H)]
    lo, hi = sorted((start_x, start_x + travel))
    path = []
    for t, f in frames:
        if press - 0.02 <= t <= press + 0.5:
            path.append((t - press, find_x(grey(f), icon, y0, range(max(0, lo - 8), hi + 8))))
    t = np.array([p[0] for p in path])
    gone = (np.array([p[1] for p in path]) - start_x)/travel
    # When it began is the press plus however long the frame took, so fit that.
    best = min((float(np.sqrt(np.mean((gone - np.where(t > d, 1 - np.exp(-(t - d)/tau), 0))**2))), tau, d)
        for tau in np.arange(0.02, 0.2, 0.002) for d in np.arange(-0.01, 0.06, 0.002))
    check(abs(best[1] - TAU) < 0.008 and best[0] < 0.03,
        f"{what}: time constant {best[1]*1000:.0f} ms (console 60), off the curve by {best[0]*100:.1f} %")
    check(abs(gone[-1] - 1) < 0.02, f"{what}: ends {gone[-1]*travel:.0f} px away (console {travel})")


def main():
    tmp = Path(tempfile.mkdtemp(prefix="xmb-phoenix-transition-"))
    try:
        travel = -round(SHIFT*H)
        icon_x = int(0.5215*H - 0.06*H)
        frames, at = run(tmp, "settings", {"columns": [{"id": "settings", "type": "settings"}]},
            [4, "D", 0.5, "D", 0.8, "E", 1.0, "E", 1.0, "B", 0.8, "B", 0.9])
        opened, listed, unlisted, closed = at[2:]
        slide(frames, opened, icon_x, travel, "opening")
        slide(frames, closed, icon_x + travel, -travel, "closing")

        sharp, soft = sharpness(near(frames, opened - 0.05)[1]), sharpness(near(frames, opened + 0.6)[1])
        still = sharpness(near(frames, unlisted + 0.6)[1])
        check(soft < 0.7*sharp, f"the background goes soft: {sharp:.1f} to {soft:.1f}")
        check(still < 0.7*sharp, f"and stays soft after a list closes: {still:.1f}")

        # On a still, plain background, where only the menu itself can change.
        frames, at = run(tmp, "messages", {"columns": [{"id": "friends", "type": "friends"}]},
            [4, "E", 1.0, "E", 1.0, "B", 1.0], plain=True)
        parked = np.s_[int(0.42*H):int(0.52*H), :int(0.20*H)]       # where the first level's icon stood
        row = lambda when: grey(near(frames, when)[1])[parked]
        before, during, after = row(at[1] - 0.05), row(at[1] + 0.07), row(at[1] + 0.7)
        a, b = np.abs(during - before).mean(), np.abs(during - after).mean()
        check(a > 2 and b > 2, f"a second level slides in too: {a:.1f} from the start, {b:.1f} from the end")

        # The fourth message, one more than the level below it has rows: a line that nothing else draws on.
        box = np.s_[int(0.75*H):int(0.80*H), int(0.33*W):int(0.47*W)]
        ink = lambda when: float(np.ptp(grey(near(frames, when)[1])[box]))
        left = [ink(at[2] + d) for d in (-0.05, 0.05, 0.09, 0.13, 0.4)]
        check(left[0] > left[1] > left[2] > left[3] > left[4] + 2,
            "the level that is left fades out: " + ", ".join(f"{v:.0f}" for v in left))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f"\n{failed} failure(s)" if failed else "\nall good")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
