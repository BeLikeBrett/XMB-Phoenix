#!/usr/bin/env python3
"""Photo, Music and Video, off-screen, on files made here with known colours.

Each case drives the shell with key presses and looks at the last frame it drew,
or at what the player logged. Nothing is heard and nothing outside a temporary
folder is touched. Needs ffmpeg and python-pillow. Takes about a minute.
"""
import json, os, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
BUILD = Path(os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev"))
KEYS = {"down": "81 1073741905", "right": "79 1073741903", "left": "80 1073741904", "ok": "40 13", "back": "41 27",
        "up": "82 1073741906", "options": "43 9", "r2": "59 1073741883", "start": "61 1073741885", "r1": "8 101"}
RED, GREEN, BLUE = (255, 0, 0), (0, 255, 0), (0, 0, 255)
failed = []


def ffmpeg(*args):
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-y", *map(str, args)], check=True)


def make_media(top):
    for d in ("Videos/Trip", "Music", "Pictures", "Phone", "Empty"):
        (top / d).mkdir(parents=True)
    ffmpeg("-f", "lavfi", "-i", "color=red:s=640x360:r=30:d=30", "-pix_fmt", "yuv420p", top / "Videos/a red.MP4")
    ffmpeg("-f", "lavfi", "-i", "color=red:s=640x360:r=30:d=1", "-pix_fmt", "yuv420p", top / "Videos/Trip/short.mkv")
    (top / "Videos/b broken.mp4").write_bytes(b"\x00not a film" * 400)
    ffmpeg("-f", "lavfi", "-i", "sine=440:d=1", top / "Music/01.mp3")
    ffmpeg("-f", "lavfi", "-i", "sine=660:d=30", top / "Music/02.flac")
    # Too big for the engine's upload buffer, and twice as wide as it is tall.
    Image.new("RGB", (6000, 3000), GREEN).save(top / "Pictures/a huge.JPG")
    Image.new("RGB", (400, 400), BLUE).save(top / "Pictures/b blue.png")
    # As a phone held upright saves it: lying on its side, with a note to turn it.
    # Stood up it is red above green.
    side = Image.new("RGB", (800, 400), RED)
    side.paste(GREEN, (400, 0, 800, 400))
    exif = Image.Exif()
    exif[0x0112] = 6
    side.save(top / "Phone/a phone.jpg", exif=exif, quality=95)
    Image.new("RGB", (400, 400), BLUE).save(top / "Phone/b blue.png")
    (top / "Texts").mkdir()
    (top / "Texts/a.txt").touch()
    (top / "Texts/b.txt").write_text("secret")
    (top / "Texts/b.txt").chmod(0)
    (top / "Album/Pictures/Inside").mkdir(parents=True)
    Image.new("RGB", (400, 300), RED).save(top / "Album/Pictures/Inside/x.png")
    Image.new("RGB", (400, 300), GREEN).save(top / "Album/Pictures/shot 10.png")
    Image.new("RGB", (400, 300), BLUE).save(top / "Album/Pictures/shot 2.png")
    (top / "Album/Music").mkdir()
    Image.new("RGB", (300, 300), GREEN).save(top / "cover.png")
    ffmpeg("-f", "lavfi", "-i", "sine=440:d=1", "-i", top / "cover.png", "-map", "0", "-map", "1",
           "-disposition:v", "attached_pic", top / "Album/Music/song.mp3")
    # Twenty seconds each of black, red and green, so a picture tells the time.
    (top / "Marks").mkdir()
    colours = ("black", "red", "green")
    ffmpeg(*[a for c in colours for a in ("-f", "lavfi", "-i", f"color={c}:s=320x180:r=10:d=20")],
           "-filter_complex", "[0][1][2]concat=n=3", "-pix_fmt", "yuv420p", top / "Marks/a marks.mp4")
    ffmpeg("-f", "lavfi", "-i", "color=blue:s=320x180:r=10:d=30", "-pix_fmt", "yuv420p", top / "Marks/b blue.mp4")


def run(tmp, name, folder, *steps, size=(640, 360)):
    """Presses `steps` (a number is a wait) and returns (exit code, log, last frame)."""
    work = tmp / name
    (work / "cfg/xmb-phoenix").mkdir(parents=True)
    conf = json.loads((ROOT / "docs/config.example.json").read_text())
    conf.setdefault("shell", {})["media-sort"] = {"photo": "name", "video": "name", "music": "name"}
    conf["friends"] = {"provider": "stub", "auto-signin": False, "socket": ""}
    (work / "cfg/xmb-phoenix/config.json").write_text(json.dumps(conf))
    (work / "layout.json").write_text(json.dumps(
        {"columns": [{"id": "video", "type": "files", "path": str(tmp / "media" / folder)}]}))
    env = os.environ | {
        # A `gio` that only writes down what it was asked, so nothing is ever deleted.
        "PATH": f"{tmp / 'bin'}:{os.environ['PATH']}", "GIO_LOG": str(work / "gio"),
        "XDG_CONFIG_HOME": str(work / "cfg"), "XDG_CACHE_HOME": str(work / "cache"),
        "XDG_DATA_HOME": str(work / "data"),
        "PHOENIX_LAYOUT": str(work / "layout.json"), "SDL_AUDIODRIVER": "dummy",
        "PHOENIX_ASSET_DIR": str(BUILD / "share/xmb-phoenix"), "PHOENIX_LOCALE_DIR": str(BUILD / "locales"),
        "DREAMRENDER_HEADLESS": "1", "DREAMRENDER_HEADLESS_OUTPUT_DIR": str(work / "frames")}
    log = work / "log"
    with open(log, "w") as out:
        p = subprocess.Popen([str(BUILD / "xmb-phoenix.bin"), "--width", str(size[0]), "--height", str(size[1])], cwd=BUILD, env=env,
                             stdin=subprocess.PIPE, stdout=out, stderr=subprocess.STDOUT, text=True)
        try:
            time.sleep(4)
            for step in steps:
                if isinstance(step, (int, float)):
                    time.sleep(step)
                    continue
                p.stdin.write(f"{step}\n" if step.startswith("axis") else f"keyboard down {KEYS[step]} 0\nkeyboard up {KEYS[step]} 0\n")
                p.stdin.flush()
                time.sleep(0.4)
            time.sleep(1.2)
            p.stdin.write("quit\n")
            p.stdin.close()
            code = p.wait(15)
        except (BrokenPipeError, subprocess.TimeoutExpired):
            p.kill()
            code = p.wait() or "hung"
    frames = sorted((work / "frames").glob("*.jpg"))
    last = Image.open(frames[-1]).convert("RGB") if frames else Image.new("RGB", (640, 360))
    last.load()
    shutil.rmtree(work / "frames", ignore_errors=True)
    return code, log.read_text(), last


def near(pixel, colour):
    return all(abs(a - b) < 40 for a, b in zip(pixel, colour))


def check(name, ok, detail=""):
    print(f"  {'ok  ' if ok else 'FAIL'}  {name}  {'' if ok else detail}")
    if not ok:
        failed.append(name)


def main():
    tmp = Path(tempfile.mkdtemp(prefix="oxmb-media-", dir=os.environ.get("TMPDIR")))
    try:
        make_media(tmp / "media")
        (tmp / "bin").mkdir()
        (tmp / "bin/gio").write_text('#!/bin/sh\nprintf "%s\\n" "$@" > "$GIO_LOG"\n')
        (tmp / "bin/gio").chmod(0o755)
        delete = ("ok", 1, "options", 0.4, "up", "up", "right", "ok", 1)
        cases = {
            "film": ("Videos", "down", "ok", 1.5),
            "ended": ("Videos", "ok", "ok", 2.5),
            "broken": ("Videos", "down", "down", "ok", 1),
            "up": ("Videos", "ok", 0.5, "back", 0.5, "down", "ok", 1),
            "music": ("Music", "ok", 3),
            "huge": ("Pictures", "ok", 1.5),
            "next": ("Pictures", "ok", 1.5, "right", 1),
            "empty": ("Empty", "ok", 0.5),
            "nothing in it": ("Texts", "ok", 1),
            "not ours": ("Texts", "down", "ok", 1),
            "phone": ("Phone", "ok", 1.5),
            "turned": ("Phone", "ok", 1, "r2", "r2", 1),
            "slides": ("Phone", "ok", 1, "start", 7),
            "wallpaper": ("Phone", "ok", 1, "options", 0.4, "up", "up", "ok", 1, "ok", 1),
            "keep": ("Phone", *delete, "ok", 1),
            "delete": ("Phone", *delete, "left", "ok", 1),
            # Thumbnails: what a row shows of the file or folder under the cursor
            "folder face": ("Videos", 2),
            "film face": ("Videos", "down", 2),
            "turned face": ("Phone", 2),
            "photo folder": ("Album/Pictures", 2),
            "song cover": ("Album/Music", 2),
            # 2 comes before 10, and the viewer goes through them in that order
            "numbers": ("Album/Pictures", "down", "ok", 1, "right", 1),
            "strip": ("Album/Pictures", "down", "ok", 1, "down", 0.5, "right", 1),
            "closer": ("Phone", "ok", 1, "ok", 0.3, "down", "down", "down", "down", 1),
            "follow": ("Album/Pictures", "down", "ok", 1, "right", 1, "back", 1, "ok", 1),
            "list slides": ("Phone", 1, "start", 7),
            "stick": ("Marks", "ok", 1, "axis 2 32767", 2.8, "axis 2 0", 1),
            "resume": ("Marks", "ok", 1, "right", "right", 0.6, "back", 1, "ok", 1),
            "beyond": ("Marks", "ok", 1, "r1", 1.2),
        }
        with ThreadPoolExecutor(6) as pool:
            jobs = {name: pool.submit(run, tmp, name, *case) for name, case in cases.items()}
            got = {name: job.result() for name, job in jobs.items()}

        for name, (code, log, _) in got.items():
            check(f"{name}: the shell exits cleanly", code == 0, f"{code}\n{log[-1200:]}")
        mid = lambda name, x=320, y=60: got[name][2].getpixel((x, y))
        check("a film fills the screen with its picture", near(mid("film", 320, 180), RED) and near(mid("film", 4, 180), RED), mid("film", 320, 180))
        check("a film that ends goes back to the list",
              "playing" in got["ended"][1] and not near(mid("ended"), RED), mid("ended"))
        check("a broken film says so and nothing worse", "[error] Player:" in got["broken"][1])
        check("Back leaves a folder for the one above", "a red.MP4" in got["up"][1].split("Player: playing")[-1][:200])
        check("the next song follows by itself", "01.mp3" in got["music"][1] and "playing" in got["music"][1]
              and "02.flac" in got["music"][1].split("Player: playing")[-1])
        check("a huge photo is shown", near(mid("huge", 320, 180), GREEN), mid("huge", 320, 180))
        check("and keeps its 2:1 shape", near(mid("huge", 4, 180), GREEN) and near(mid("huge", 320, 8), (0, 0, 0)),
              (mid("huge", 4, 180), mid("huge", 320, 8)))
        check("right goes to the next photo", near(mid("next", 320, 180), BLUE), mid("next", 320, 180))
        halves = lambda name: (mid(name, 320, 90), mid(name, 320, 270))
        check("a phone photo stands the right way up", near(halves("phone")[0], RED) and near(halves("phone")[1], GREEN)
              and near(mid("phone", 200, 180), (0, 0, 0)), halves("phone"))
        check("R2 twice turns it upside down", near(halves("turned")[0], GREEN) and near(halves("turned")[1], RED),
              halves("turned"))
        check("a slideshow moves on by itself", near(mid("slides", 320, 180), BLUE), mid("slides", 320, 180))
        # The row's picture is about a tenth of the screen wide, left of the name.
        row = lambda name: mid(name, 190, 168)
        check("a folder of videos shows one of them", near(row("folder face"), RED), row("folder face"))
        check("a video shows a frame of itself", near(row("film face"), RED), row("film face"))
        check("a phone photo is upright in the list too", near(mid("turned face", 190, 156), RED)
              and near(mid("turned face", 190, 180), GREEN), (mid("turned face", 190, 156), mid("turned face", 190, 180)))
        check("a photo folder shows a photo in it", near(mid("photo folder", 188, 170), RED), mid("photo folder", 188, 170))
        check("a song shows its cover", near(row("song cover"), GREEN), row("song cover"))
        check("2 comes before 10", near(mid("numbers", 320, 180), GREEN), mid("numbers", 320, 180))
        check("the strip leafs through the photos", near(mid("strip", 320, 180), GREEN), mid("strip", 320, 180))
        check("a closer look moves around in the photo", near(mid("closer", 320, 90), GREEN) and near(mid("closer", 130, 180), GREEN),
              (mid("closer", 320, 90), mid("closer", 130, 180)))
        check("the list is on the photo one left", near(mid("follow", 320, 180), GREEN), mid("follow", 320, 180))
        check("START plays the photos from the list", near(mid("list slides", 320, 180), BLUE), mid("list slides", 320, 180))
        check("the right stick moves along in a video", near(mid("stick", 320, 180), RED), mid("stick", 320, 180))
        check("a video goes on where it was left", near(mid("resume", 320, 180), RED)
              and "Resuming" in got["resume"][1], mid("resume", 320, 180))
        check("R1 goes to the next video", near(mid("beyond", 320, 180), BLUE), mid("beyond", 320, 180))
        conf = json.loads((tmp / "wallpaper/cfg/xmb-phoenix/config.json").read_text())
        check("Set as Wallpaper is remembered", "a phone.jpg" in json.dumps(conf), conf)
        check("Delete starts on No", not (tmp / "keep/gio").exists() and near(halves("keep")[0], RED), halves("keep"))
        asked = (tmp / "delete/gio").read_text().split("\n") if (tmp / "delete/gio").exists() else []
        check("Delete puts that one photo in the trash", asked[:1] == ["trash"] and asked[-2:-1] ==
              [str(tmp / "media/Phone/a phone.jpg")], asked)
        check("and goes on to the next", near(mid("delete", 320, 180), BLUE), mid("delete", 320, 180))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f"\n{len(failed)} failure(s)" if failed else "\nall good")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
