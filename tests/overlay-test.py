#!/usr/bin/env python3
"""The in-game overlay, end to end, without touching the real desktop.

Runs the shell with --overlay inside a private headless sway, drives it with a
made-up gamepad, and reads that same gamepad the way a game would.

Two things keep it off the live session. The shell is told to read only the
made-up pad (PHOENIX_PAD_FILTER), so a real controller is never taken. And the
pad carries enough keyboard keys that udev does not call it a joystick, so Steam
and running games ignore it: without that, its PS button would open Big Picture.
The script checks the tag and stops before pressing anything if it is wrong.

Needs: sway, grim, python-evdev, python-pillow, write access to /dev/uinput.
"""
import json, os, shutil, subprocess, sys, tempfile, time
from pathlib import Path

from evdev import AbsInfo, InputDevice, UInput, ecodes as e
from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parent.parent
BUILD = Path(os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev"))
KEEP = os.environ.get("PHOENIX_TEST_OUT_DIR")
NAME = f"XMB Phoenix test pad {os.getpid()}"
failed = []


def check(what, good, detail=""):
    print(f"  {'ok  ' if good else 'FAIL'}  {what}{'' if good else '  ' + str(detail)}", flush=True)
    if not good:
        failed.append(what)


def wait(cond, limit=5.0):
    end = time.monotonic() + limit
    while time.monotonic() < end:
        if cond():
            return True
        time.sleep(0.03)
    return False


def make_pad():
    stick, trig, hat = AbsInfo(128, 0, 255, 0, 0, 0), AbsInfo(0, 0, 255, 0, 0, 0), AbsInfo(0, -1, 1, 0, 0, 0)
    not_a_joystick = [e.KEY_LEFTCTRL, e.KEY_CAPSLOCK, e.KEY_NUMLOCK, e.KEY_INSERT, e.KEY_MUTE,
                      e.KEY_CALC, e.KEY_FILE, e.KEY_MAIL, e.KEY_PLAYPAUSE, e.KEY_BRIGHTNESSDOWN]
    pad = UInput({
        e.EV_KEY: [e.BTN_SOUTH, e.BTN_EAST, e.BTN_NORTH, e.BTN_WEST, e.BTN_TL, e.BTN_TR,
                   e.BTN_SELECT, e.BTN_START, e.BTN_MODE] + not_a_joystick,
        e.EV_ABS: [(e.ABS_X, stick), (e.ABS_Y, stick), (e.ABS_RX, stick), (e.ABS_RY, stick),
                   (e.ABS_Z, trig), (e.ABS_RZ, trig), (e.ABS_HAT0X, hat), (e.ABS_HAT0Y, hat)],
    }, name=NAME, vendor=0x054C, product=0x0001)
    node = None
    for _ in range(50):
        node = next((f"/dev/input/{p.parent.parent.name}" for p in Path("/sys/class/input").glob("event*/device/name")
                     if p.read_text().strip() == NAME), None)
        if node and os.access(node, os.R_OK | os.W_OK):
            break
        time.sleep(0.05)
    subprocess.run(["udevadm", "settle", "-t", "3"], check=False)
    props = subprocess.run(["udevadm", "info", "-q", "property", node], capture_output=True, text=True).stdout
    if "ID_INPUT_JOYSTICK=1" in props:
        pad.close()
        sys.exit("the made-up pad was tagged as a joystick; stopping before Steam or a game can hear it")
    return pad, node


def main():
    tmp = Path(tempfile.mkdtemp(prefix="oxmb-m5-", dir=os.environ.get("TMPDIR")))
    # Sockets live here, and a socket path has to stay under 108 characters.
    run = Path(tempfile.mkdtemp(prefix="oxmb-", dir=os.environ.get("XDG_RUNTIME_DIR", "/tmp")))
    cfg = tmp / "cfg/xmb-phoenix"
    cfg.mkdir(parents=True)
    conf = json.loads((ROOT / "docs/config.example.json").read_text())
    conf["friends"] = {"provider": "stub", "auto-signin": False, "socket": ""}
    (cfg / "config.json").write_text(json.dumps(conf))
    (tmp / "sway.conf").write_text("output HEADLESS-1 resolution 1280x720\nxwayland disable\n")

    env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY", "SWAYSOCK", "NIRI_SOCKET")}
    env |= {"XDG_RUNTIME_DIR": str(run), "XDG_CONFIG_HOME": str(tmp / "cfg"), "XDG_CACHE_HOME": str(tmp / "cache"),
            "WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1", "SDL_AUDIODRIVER": "dummy",
            "PHOENIX_PAD_FILTER": NAME, "PHOENIX_ASSET_DIR": str(BUILD / "share/xmb-phoenix"), "PHOENIX_LOCALE_DIR": str(BUILD / "locales")}
    # A library with one pretend game in it, for the Quit row.
    apps = tmp / "home/.steam/steam/steamapps"
    install = apps / "common/FakeGame"
    install.mkdir(parents=True)
    (apps / "libraryfolders.vdf").write_text(
        f'"libraryfolders"\n{{\n\t"0"\n\t{{\n\t\t"path"\t\t"{apps.parent}"\n\t\t"apps"\n\t\t{{\n\t\t\t"999999"\t\t"1000"\n\t\t}}\n\t}}\n}}\n')
    (apps / "appmanifest_999999.acf").write_text(
        '"AppState"\n{\n\t"appid"\t\t"999999"\n\t"name"\t\t"Fake Game"\n\t"installdir"\t\t"FakeGame"\n\t"StateFlags"\t\t"4"\n}\n')
    pad = game = sway = shell = fake = None
    try:
        sway = subprocess.Popen(["sway", "-c", str(tmp / "sway.conf")], env=env,
                                stdout=open(tmp / "sway.log", "w"), stderr=subprocess.STDOUT)
        if not wait(lambda: any(p.is_socket() for p in run.glob("wayland-*")), 10):
            sys.exit("sway did not start:\n" + (tmp / "sway.log").read_text()[-1500:])
        env["WAYLAND_DISPLAY"] = next(p.name for p in run.glob("wayland-*") if p.is_socket())
        pad, node = make_pad()
        game = InputDevice(node)          # what the game under the overlay hears
        logf = open(tmp / "shell.log", "w")
        shell_env = env | {"HOME": str(tmp / "home"), "XDG_DATA_HOME": str(tmp / "home/.local/share")}
        shell = subprocess.Popen([str(BUILD / "xmb-phoenix.bin"), "--overlay"], cwd=BUILD, env=shell_env,
                                 stdout=logf, stderr=subprocess.STDOUT)

        def ctl(word):
            r = subprocess.run([str(BUILD / "xmb-phoenix.bin"), "ctl", word], env=env, capture_output=True, text=True, timeout=5)
            return r.stdout.strip()

        def send(*events):
            for kind, code, value in events:
                pad.write(kind, code, value)
            pad.syn()

        def tap(code, hold=0.06):
            send((e.EV_KEY, code, 1)); time.sleep(hold); send((e.EV_KEY, code, 0)); time.sleep(0.05)

        def heard():
            time.sleep(0.1)
            out = []
            try:
                while True:
                    out += [(x.type, x.code, x.value) for x in game.read() if x.type != e.EV_SYN]
            except BlockingIOError:
                pass
            return out

        def shot(name):
            path = tmp / f"{name}.png"
            subprocess.run(["grim", str(path)], env=env, check=True, timeout=10)
            return Image.open(path).convert("RGB")

        def differs(a, b):
            box = ImageChops.difference(a, b).point(lambda v: 255 if v > 12 else 0).getbbox()
            return box is not None

        log = lambda: (tmp / "shell.log").read_text()
        check("the overlay starts and answers", wait(lambda: ctl("status") == "closed", 15), log()[-1500:])
        check("it found the pad", wait(lambda: NAME in log()), log()[-800:])
        time.sleep(1.0)
        before = shot("1-closed")

        print("closed: the pad belongs to the game")
        heard(); tap(e.BTN_SOUTH)
        check("the game hears the pad", (e.EV_KEY, e.BTN_SOUTH, 1) in heard())
        ticks = lambda: sum(int(x) for x in Path(f"/proc/{shell.pid}/stat").read_text().rsplit(")", 1)[1].split()[11:13])
        t0 = ticks(); time.sleep(3); used = (ticks() - t0) / os.sysconf("SC_CLK_TCK") / 3 * 100
        check(f"hidden, it is idle ({used:.1f}% of one core)", used < 3, f"{used:.1f}%")

        print("PS button, with the stick held forward")
        send((e.EV_ABS, e.ABS_Y, 0)); heard()
        tap(e.BTN_MODE)
        check("it opens", wait(lambda: ctl("status") == "open"))
        got = heard()
        check("the game saw the PS button come back up", (e.EV_KEY, e.BTN_MODE, 0) in got, got)
        check("the game saw the stick return to centre", (e.EV_ABS, e.ABS_Y, 128) in got, got)
        send((e.EV_ABS, e.ABS_Y, 128)); time.sleep(1.2)
        opened = shot("2-open")
        check("the XMB is on screen", differs(before, opened))

        print("open: the pad belongs to the XMB")
        heard()
        send((e.EV_ABS, e.ABS_HAT0X, 1)); time.sleep(0.06); send((e.EV_ABS, e.ABS_HAT0X, 0)); time.sleep(0.8)
        moved = shot("3-moved")
        check("the d-pad moves the XMB", differs(opened, moved))
        tap(e.BTN_SOUTH); tap(e.BTN_EAST)
        check("the game hears none of it", heard() == [], "it heard something")

        print("closing")
        if ctl("status") != "open":
            ctl("show"); wait(lambda: ctl("status") == "open")
        tap(e.BTN_MODE)
        check("the PS button closes it", wait(lambda: ctl("status") == "closed"))
        time.sleep(0.6)
        check("the screen is the game's again", not differs(before, shot("4-closed")))
        heard(); tap(e.BTN_SOUTH)
        check("the game hears the pad again", (e.EV_KEY, e.BTN_SOUTH, 1) in heard())

        ctl("show"); wait(lambda: ctl("status") == "open"); time.sleep(0.5); heard()
        check("it stays open after being closed with circle or PS", ctl("status") == "open")
        tap(e.BTN_EAST)
        check("circle at the top level goes back to the game", wait(lambda: ctl("status") == "closed"))
        got = heard()
        check("and that press does not reach the game", (e.EV_KEY, e.BTN_EAST, 1) not in got, got)

        send((e.EV_KEY, e.BTN_MODE, 1)); time.sleep(0.9); send((e.EV_KEY, e.BTN_MODE, 0)); time.sleep(0.3)
        check("a long hold does not open it", ctl("status") == "closed")

        print("a game started outside the XMB")
        fake = subprocess.Popen(["sleep", "300"], cwd=install, stdin=subprocess.DEVNULL,
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        tap(e.BTN_MODE); wait(lambda: ctl("status") == "open"); time.sleep(1.0)
        running = shot("5-game-running")
        check("opening leaves the game running", fake.poll() is None)
        tap(e.BTN_SOUTH)
        check("cross quits it: the overlay opened on its Quit row", wait(lambda: fake.poll() is not None, 8), log()[-1500:])
        gone = wait(lambda: "Fake Game exited" in log(), 4); time.sleep(0.6)
        check("and the Quit row goes with it", gone and differs(running, shot("6-game-quit")))
        if ctl("status") == "open":
            tap(e.BTN_MODE); wait(lambda: ctl("status") == "closed")

        print("wear")
        for _ in range(12):
            ctl("show"); time.sleep(0.15); ctl("hide"); time.sleep(0.15)
        check("still alive after 12 quick opens", shell.poll() is None and ctl("status") == "closed", log()[-1500:])
        ctl("quit")
        try:
            code = shell.wait(10)
        except subprocess.TimeoutExpired:
            code = "did not exit"
        check("quits cleanly", code == 0, code)
        errors = [x for x in log().splitlines() if "[error]" in x or "[critical]" in x]
        check("no errors logged", not errors, "\n".join(errors[:6]))
    finally:
        for p in (shell, sway, fake):
            if p and p.poll() is None:
                p.terminate()
                try:
                    p.wait(5)
                except subprocess.TimeoutExpired:
                    p.kill()
        if game: game.close()
        if pad: pad.close()
        if KEEP:
            shutil.copytree(tmp, KEEP, dirs_exist_ok=True)
        shutil.rmtree(run, ignore_errors=True)
        shutil.rmtree(tmp, ignore_errors=True)
    print(f"\n{len(failed)} failure(s)" if failed else "\nall good")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
