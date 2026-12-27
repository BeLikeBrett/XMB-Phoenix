#!/usr/bin/env python3
"""The film and song player: is the line where the film is, and does it go where it is put?

The film is a grey that gets lighter by the second, so every picture tells its own
time, and a key frame comes only every ten seconds, so a jump that lands on the
nearest one shows. The knob on the line is found in the same screen shot. Worked
with keys and a mouse in the launcher's own screen inside a private sway, as
steam-test.py does and with its rig. The rig's made-up controller is one no program
takes for a controller, so that Steam never does; the stick is in media-columns-test.py.
~35 seconds.
"""
import importlib.util, subprocess, sys, time
from pathlib import Path

from evdev import ecodes as e
from PIL import Image
from Xlib import X
from Xlib.ext import xtest

spec = importlib.util.spec_from_file_location("stage_rig", Path(__file__).with_name("steam-test.py"))
rig = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rig)
wait = rig.wait

LENGTH = 120
W, H, X0, X1, Y = 1280, 720, 0.12, 0.88, 0.8615      # the bar, as media_player.cppm has it


def ffmpeg(*args):
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-y", *map(str, args)], check=True)


def films(to):
    for name in ("a film.mp4", "b other.mp4"):
        ffmpeg("-f", "lavfi", "-i", f"color=black:s=64x36:r=30:d={LENGTH},geq=lum='16+T*1.8':cb=128:cr=128,scale=640:360:flags=neighbor",
               "-f", "lavfi", "-i", f"sine=440:d={LENGTH}", "-pix_fmt", "yuv420p", "-g", "300", "-preset", "ultrafast", "-qp", "4", to / name)


def songs(to):
    Image.new("RGB", (300, 300), (30, 120, 200)).save(to.parent / "cover.png")
    for n, name in enumerate(("01 First.mp3", "02 Second.mp3", "03 Third.mp3")):
        ffmpeg("-f", "lavfi", "-i", f"sine={440 + 110*n}:d=60", "-i", to.parent / "cover.png", "-map", "0", "-map", "1", "-disposition:v", "attached_pic",
               "-metadata", f"title={name[3:-4]} Song", "-metadata", "artist=An Artist", "-metadata", "album=An Album", to / name)


def look(r, name="now", length=LENGTH):
    """(the time the picture is of, the time the knob stands at), or None for what is not there."""
    r.shot(name)
    im = Image.open(r.home / f"{name}.png").convert("RGB")
    grey = im.getpixel((W//2, H*2//5))[0]
    row = [x for x in range(int(X0*W) - 10, int(X1*W) + 10) if min(im.getpixel((x, round(Y*H) - 6))) > 250]
    knob = (row[0] + row[-1])/2 if row else None
    return grey*219/255/1.8, None if knob is None else (knob/W - X0)/(X1 - X0)*length


def near(a, b, by=1.6):
    return a is not None and b is not None and abs(a - b) <= by


def mouse(r, x, y, button=None):
    xtest.fake_input(r.x, X.MotionNotify, x=round(x*W), y=round(y*H))
    if button is not None:
        xtest.fake_input(r.x, X.ButtonPress if button else X.ButtonRelease, 1)
    r.x.sync()


# The keyboard's names for the controller's buttons (docs/MEDIA.md)
CROSS, CIRCLE, TRIANGLE, R1 = e.KEY_ENTER, e.KEY_ESC, e.KEY_TAB, e.KEY_E
LEFT, RIGHT, UP, DOWN = e.KEY_LEFT, e.KEY_RIGHT, e.KEY_UP, e.KEY_DOWN


def hold(r, code, down):
    xtest.fake_input(r.x, X.KeyPress if down else X.KeyRelease, code + 8)
    r.x.sync()


def tap(r, code):
    for down in (True, False):
        hold(r, code, down)
        time.sleep(0.07)


def film(r):
    r.up()
    r.windows()
    tap(r, CROSS)
    r.check("a film plays", wait(lambda: "Player: playing" in r.log(), 5), r.log()[-500:])
    time.sleep(1.2)
    seen, line = look(r, "plays")
    r.check("the line is where the film is", near(seen, line), (seen, line))
    tap(r, CROSS)
    time.sleep(0.4)
    a = look(r)[0]
    time.sleep(1)
    b = look(r, "paused")[0]
    r.check("cross holds it", near(a, b, 0.6), (a, b))

    # Four presses, faster than the film can follow
    start = look(r)[1]
    for _ in range(4):
        tap(r, RIGHT)
    line = look(r, "jumped")[1]
    r.check("four presses are forty seconds, on the line at once", near(line, start + 40), (start, line))
    lines = [look(r)[1] for _ in range(5)]
    r.check("and it stays there", all(near(x, start + 40) for x in lines), lines)
    seen, line = look(r)
    r.check("with the film at that very place", near(seen, line), (seen, line))
    tap(r, LEFT)
    time.sleep(0.6)
    seen, line = look(r)
    r.check("left is ten back", near(line, start + 30) and near(seen, line), (seen, line))

    # Held: it runs, never backwards, and stops where it is let go
    before = line
    hold(r, RIGHT, True)
    time.sleep(0.35)
    first = look(r)[1]
    r.check("a button held a moment longer is still one press", near(first, before + 10, 2), (before, first))
    time.sleep(0.3)
    lines = [look(r, f"held{n}")[1] for n in range(9)]
    hold(r, RIGHT, False)
    after = look(r)[1]
    r.check("held, the line runs on without a step back", None not in lines and all(b >= a - 0.4 for a, b in zip(lines, lines[1:]))
            and lines[-1] - lines[0] > 3, lines)
    r.check("and stops when let go", after - lines[-1] < 4, (lines[-1], after))
    time.sleep(1)
    seen, line = look(r)
    r.check("exactly there", near(line, after, 0.8) and near(seen, line), (after, seen, line))

    mouse(r, X0 + 0.25*(X1 - X0), Y, True)
    time.sleep(0.3)
    r.check("the mouse puts it where it presses", near(look(r)[1], 30), look(r)[1])
    for step in range(1, 11):
        mouse(r, X0 + (0.25 + 0.05*step)*(X1 - X0), Y)
        time.sleep(0.04)
    time.sleep(0.1)
    line = look(r, "dragged")[1]
    r.check("and drags it", near(line, 90), line)
    mouse(r, X0 + 0.75*(X1 - X0), Y, False)
    time.sleep(0.9)
    seen, line = look(r)
    r.check("to exactly there", near(line, 90) and near(seen, line), (seen, line))
    r.check("still on hold, as it was", near(look(r)[0], seen, 0.6))

    tap(r, TRIANGLE)
    time.sleep(0.8)
    r.shot("options")
    for _ in range(3):
        tap(r, DOWN)
    tap(r, CROSS)
    time.sleep(0.6)
    r.shot("speeds")
    for _ in range(3):
        tap(r, DOWN)
    tap(r, CROSS)
    time.sleep(0.6)
    tap(r, LEFT)
    time.sleep(0.6)
    tap(r, CROSS)
    t, a = time.time(), look(r)[0]
    time.sleep(3)
    b, t = look(r)[0], time.time() - t
    r.check("at twice the speed it goes twice as fast", near(b - a, 2*t, 1.8), (b - a, t))
    tap(r, UP)
    tap(r, DOWN)
    r.shot("volume")
    time.sleep(3.2)
    seen, line = look(r, "bare")
    r.check("left alone, the line goes away", line is None, line)

    tap(r, CIRCLE)
    time.sleep(1)
    r.shot("list")
    tap(r, CROSS)
    time.sleep(1.2)
    again, line = look(r, "again")
    r.check("opened again it goes on where it was", again > seen - 2 and near(again, line), (seen, again, line))
    tap(r, R1)
    r.check("R1 is the next film", wait(lambda: "b other.mp4" in r.log(), 4))
    time.sleep(0.6)
    seen, line = look(r)
    r.check("from its beginning", seen < 4 and near(seen, line), (seen, line))


def music(r):
    r.up()
    r.windows()
    tap(r, CROSS)
    r.check("a song plays", wait(lambda: "01 First" in r.log(), 5), r.log()[-500:])
    time.sleep(1)
    line = look(r, "song", 60)[1]
    r.check("with its line", line is not None and line < 5, line)
    for _ in range(3):
        tap(r, RIGHT)
    to = look(r, "song-jump", 60)[1]
    r.check("which jumps the same", near(to, line + 30, 2.5), (line, to))
    mouse(r, X0 + 0.5*(X1 - X0), Y, True)
    time.sleep(0.2)
    mouse(r, X0 + 0.5*(X1 - X0), Y, False)
    time.sleep(0.4)
    r.check("and is dragged the same", near(look(r, length=60)[1], 30, 2), look(r, length=60)[1])
    tap(r, R1)
    r.check("R1 is the next song", wait(lambda: "02 Second" in r.log(), 4))
    time.sleep(0.8)
    tap(r, TRIANGLE)
    time.sleep(0.8)
    r.shot("song-options")
    tap(r, CIRCLE)
    time.sleep(0.5)
    mouse(r, X0 + 0.985*(X1 - X0), Y, True)
    time.sleep(0.2)
    mouse(r, X0 + 0.985*(X1 - X0), Y, False)
    r.check("at its end the next follows", wait(lambda: "03 Third" in r.log(), 6))


if __name__ == "__main__":
    sys.exit(rig.main([(film, "video", films), (music, "music", songs)]))
