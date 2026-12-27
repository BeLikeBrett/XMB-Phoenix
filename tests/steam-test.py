#!/usr/bin/env python3
"""The one screen: Steam, its store and a game inside the shell's own window.

Starts the real launcher in a private sway, so gamescope with the shell in it, next
to a pretend Steam that keeps a client running, writes down what it is asked and
puts up windows named like the real one's. Worked with a made-up controller. The
pretend windows write down every key and click that reaches them, so what is checked
is what Steam would get. Nothing touches the real desktop.

What only the real Steam can show, this cannot: docs/STAGE.md lists it.
Needs what overlay-test.py needs, and gamescope, wtype and python-xlib. ~50 seconds.
"""
import importlib.util, json, os, re, shutil, socket, subprocess, sys, tempfile, threading, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from evdev import InputDevice, ecodes as e
from PIL import Image, ImageStat
from Xlib import X, display
from Xlib.ext import xtest

ROOT = Path(__file__).resolve().parent.parent
BUILD = Path(os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev")).resolve()
spec = importlib.util.spec_from_file_location("overlay_test", ROOT / "tests/overlay-test.py")
common = importlib.util.module_from_spec(spec)
spec.loader.exec_module(common)
wait = common.wait

WINDOW = '''
import os, sys
from Xlib import X, Xatom, display
app, title, colour, notes = sys.argv[1:5]
d = display.Display(); s = d.screen(); quit_ = d.intern_atom("WM_DELETE_WINDOW")
w = s.root.create_window(0, 0, s.width_in_pixels, s.height_in_pixels, 0, s.root_depth, X.InputOutput, X.CopyFromParent,
    background_pixel=int(colour, 16), event_mask=X.KeyPressMask | X.KeyReleaseMask | X.ButtonPressMask | X.PointerMotionMask)
w.set_wm_class(app, app); w.set_wm_name(title); w.set_wm_protocols([quit_]); w.map(); d.sync()
while True:
    e = d.next_event()
    if e.type == X.ClientMessage and e.data[1][0] == quit_: sys.exit()
    kind = {X.KeyPress: "down", X.KeyRelease: "up", X.ButtonPress: "click", X.MotionNotify: "move"}.get(e.type)
    if kind:
        with open(notes, "a") as f: print(title, kind, e.detail - 8 if "Key" in type(e).__name__ else e.detail, file=f)
        if kind == "down" and e.detail - 8 == 28 and "Big Picture" in title: open(os.environ["HOME"] + "/requests/1", "w").write("-applaunch\\n999999")
'''

STEAM = '''#!/usr/bin/python3
import ctypes, os, shlex, subprocess, sys, time
from pathlib import Path
home, asks = Path(os.environ["HOME"]), sys.argv[1:]
with open(home / "asked", "a") as f: f.write(" ".join(asks) + "\\n")
pid = home / ".steam/steam.pid"
if pid.exists():
    n = home / "requests" / str(time.time_ns()); n.with_suffix(".new").write_text("\\n".join(asks)); n.with_suffix(".new").rename(n)
    sys.exit()
ctypes.CDLL(None).prctl(15, b"steam", 0, 0, 0)
pid.write_text(str(os.getpid()))
(home / "env").write_text("\\n".join(f"{k}={v}" for k, v in os.environ.items()))
open_ = {}
def window(name, app, title, colour, cwd=None):
    with open(home / "opened", "a") as f: print(title, file=f)
    args = [sys.executable, str(home / "window.py"), app, title, colour, str(home / "keys")]
    if name == "game" and (home / "flags").exists():       # its Launch Options, which Steam gives to a shell
        args = ["sh", "-c", (home / "flags").read_text().replace("%command%", shlex.join(args))]
    open_[name] = subprocess.Popen(args, cwd=cwd)
def shut(name):
    p = open_.pop(name, None)
    if p: p.terminate(); p.wait()
later = []
def do(asks):
    if "steam://open/bigpicture" in asks:
        later.append((time.time() + 1.5, lambda: window("bpm", "steam", "Steam Big Picture Mode", "2050a0")))
    if "steam://close/bigpicture" in asks:
        shut("bpm"); later.append((time.time() + 0.5, lambda: window("client", "steam", "Steam", "ff00ff")))
    if "-shutdown" in asks:
        for n in list(open_): shut(n)
        pid.unlink(); sys.exit()
    if "-applaunch" in asks:
        window("launching", "steam", "Launching...", "ffff00")
        other = "888888" in asks
        def game():
            shut("launching")
            if other: window("other", "steam_app_888888", "Other Game", "803010", home / ".steam/steam/steamapps/common/OtherGame")
            else: window("game", "steam_app_999999", "Fake Game", "108030", home / ".steam/steam/steamapps/common/FakeGame")
        later.append((time.time() + (9 if (home / "kind").read_text() == "question" else 2), game))
do(asks)
while True:
    for r in sorted((home / "requests").iterdir()):
        if r.suffix != ".new": q = r.read_text().split("\\n"); r.unlink(); do(q)
    for when, what in list(later):
        if time.time() > when: later.remove((when, what)); what()
    for p in open_.values(): p.poll()
    time.sleep(0.05)
'''

# Launch options people have for a desktop, where a game brings a gamescope of its own.
FLAGS = {
    "gamescope": 'LD_PRELOAD="" gamescope -W 1280 -H 720 -r 60 -f --rt --immediate-flips --force-grab-cursor -- env KEPT=yes %command%',
    "scopebuddy": 'KEPT=yes scb -W 1280 -H 720 -r 60 -f --force-grab-cursor -- %command%',
}

makes_pads = threading.Lock()


class Rig:
    def __init__(self, box, kind, column, files=None):
        """`files` fills a folder, and the column shows that."""
        self.kind, self.said, self.failed = kind, [], 0
        self.home = home = box / kind
        self.run = Path(tempfile.mkdtemp(prefix="xf-", dir=os.environ.get("XDG_RUNTIME_DIR", "/tmp")))
        apps = home / ".steam/steam/steamapps"
        for d in (apps / "common/FakeGame", apps / "common/OtherGame", home / "cfg/xmb-phoenix", home / "bin", home / "requests"):
            d.mkdir(parents=True)
        (apps / "libraryfolders.vdf").write_text(
            f'"libraryfolders"\n{{\n"0"\n{{\n"path" "{apps.parent}"\n"apps"\n{{\n"999999" "1000"\n"888888" "1000"\n}}\n}}\n}}\n')
        (apps / "appmanifest_999999.acf").write_text(
            '"AppState"\n{\n"appid" "999999"\n"name" "Fake Game"\n"installdir" "FakeGame"\n"StateFlags" "4"\n}\n')
        if kind == "another":
            (apps / "appmanifest_888888.acf").write_text(
                '"AppState"\n{\n"appid" "888888"\n"name" "Other Game"\n"installdir" "OtherGame"\n"StateFlags" "4"\n}\n')
        (home / "cfg/xmb-phoenix/config.json").write_text(json.dumps({
            "friends": {"provider": "sidecar", "auto-signin": False, "socket": str(self.run / "friends")}, "sound": {"background-music": False},
            "shell": {"background-type": "classic", "game-discs": False}}))
        (home / "layout.json").write_text(json.dumps({"columns": [
            {"id": column, "type": "files", "path": str(home / "media")} if files else {"id": column, "type": column}]}))
        if files:
            (home / "media").mkdir()
            files(home / "media")
        (home / "kind").write_text(kind)
        if kind in FLAGS:
            (home / "flags").write_text(FLAGS[kind])
        (home / "window.py").write_text(WINDOW)
        (home / "bin/steam").write_text(STEAM)
        (home / "bin/steam").chmod(0o755)
        (home / "sway.conf").write_text("output HEADLESS-1 resolution 1280x720\nxwayland disable\ndefault_border none\n")
        with makes_pads:
            common.NAME = f"XMB Phoenix test pad {os.getpid()} {kind}"
            self.name = common.NAME
            self.pad, self.node = common.make_pad()
        self.game = InputDevice(self.node)
        self.env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY", "SWAYSOCK", "NIRI_SOCKET")} | {
            "XDG_RUNTIME_DIR": str(self.run), "WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1", "HOME": str(home),
            "PATH": f"{home / 'bin'}:/usr/bin:/bin", "XDG_CONFIG_HOME": str(home / "cfg"), "XDG_CACHE_HOME": str(home / "cache"),
            "XDG_DATA_HOME": str(home / "data"), "XDG_STATE_HOME": str(home / "state"), "SDL_AUDIODRIVER": "dummy",
            "PHOENIX_NO_ART_DOWNLOAD": "1", "PHOENIX_PAD_FILTER": self.name, "PHOENIX_ROOT": str(ROOT),
            "PHOENIX_LAYOUT": str(home / "layout.json")}
        for k in ("PHOENIX_STAGE", "GAMESCOPE_WAYLAND_DISPLAY"):
            self.env.pop(k, None)
        # Friends that never say a word: connecting to them is what a real start does too.
        self.friends = socket.socket(socket.AF_UNIX)
        self.friends.bind(str(self.run / "friends"))
        self.friends.listen()
        self.sway = subprocess.Popen(["sway", "-c", str(home / "sway.conf")], env=self.env,
                                     stdout=open(home / "sway.log", "w"), stderr=subprocess.STDOUT)
        wait(lambda: list(self.run.glob("wayland-*")) and list(self.run.glob("sway-ipc.*")), 10)
        self.env |= {"WAYLAND_DISPLAY": next(p.name for p in self.run.glob("wayland-*") if p.is_socket()),
                     "SWAYSOCK": str(next(self.run.glob("sway-ipc.*")))}
        # Without a keyboard no window ever has the focus, and wtype's goes when it does.
        self.keyboard = subprocess.Popen(["wtype", "-s", "120000"], env=self.env)
        if kind == "outside":
            self.old = subprocess.Popen([str(home / "bin/steam")], env=self.env)
            wait((home / "env").exists, 5)
            time.sleep(0.2)
            (home / "asked").write_text("")
        if kind == "refused":
            (home / "bin/gamescope").write_text("#!/bin/sh\nexit 1\n")
            (home / "bin/gamescope").chmod(0o755)
        self.shell = subprocess.Popen([str(ROOT / "scripts/xmb-phoenix")], env=self.env,
                                      stdout=open(home / "log", "w"), stderr=subprocess.STDOUT)
        self.most = 0
        self.x = None
        wait(self.connect, 15)

    def connect(self):
        """To the X display inside, which the shell's process knows the name of."""
        for p in Path("/proc").glob("[0-9]*"):
            try:
                if (p / "comm").read_text().strip() != "xmb-phoenix.bin":
                    continue
                env = dict(l.split("=", 1) for l in (p / "environ").read_text().split("\0") if "=" in l)
                if env.get("HOME") == str(self.home) and self.kind == "refused" and b"--screen" not in (p / "cmdline").read_bytes():
                    self.pid = int(p.name)
                    return True
                if env.get("HOME") == str(self.home) and env.get("PHOENIX_STAGE"):
                    self.pid = int(p.name)
                    self.x = display.Display(env["DISPLAY"])
                    return True
            except (OSError, ValueError):
                pass
        return False

    def check(self, what, good, detail=""):
        self.said.append(f"  {'ok  ' if good else 'FAIL'}  {self.kind}: {what}{'' if good else '  ' + str(detail)}")
        self.failed += not good

    def log(self):
        f = self.home / "state/xmb-phoenix/shell.log"       # where a start from an app menu leaves it
        return f.read_text(errors="replace") if f.exists() else ""

    def asked(self):
        f = self.home / "asked"
        return f.read_text().splitlines() if f.exists() else []

    def on_desktop(self):
        def count(n):
            return bool(n.get("pid")) + sum(map(count, n.get("nodes", []) + n.get("floating_nodes", [])))
        return count(json.loads(subprocess.run(["swaymsg", "-t", "get_tree"], env=self.env, capture_output=True, text=True, timeout=5).stdout))

    def windows(self):
        """What is inside, and what the desktop has: that has to stay one window."""
        self.most = max(self.most, self.on_desktop())
        root, out = self.x.screen().root, []
        front = root.get_full_property(self.x.intern_atom("GAMESCOPE_FOCUSED_WINDOW"), 0)
        for w in root.query_tree().children:
            try:
                if w.get_attributes().map_state == X.IsViewable and w.get_wm_class():
                    name = w.get_wm_name() or w.get_full_property(self.x.intern_atom("_NET_WM_NAME"), 0).value
                    out.append((name if isinstance(name, str) else name.decode(), bool(front and w.id in front.value)))
            except Exception:      # noqa: BLE001 -- gone while we looked
                pass
        return out

    def front(self):
        return next((t for t, f in self.windows() if f), None)

    def has(self, title):
        return any(t == title for t, f in self.windows())

    def colour(self):
        """Of the whole screen, as the desktop shows it."""
        self.shot("now")
        return [round(v) for v in ImageStat.Stat(Image.open(self.home / "now.png").convert("RGB")).mean]

    def key(self, *names):
        for n in names:
            # Not wtype: gamescope takes the key numbers, and wtype makes up its own.
            code = {"Up": e.KEY_UP, "Down": e.KEY_DOWN, "Return": e.KEY_ENTER}[n] + 8
            for kind in (X.KeyPress, X.KeyRelease):
                xtest.fake_input(self.x, kind, code)
                self.x.sync()
                time.sleep(0.05)
            time.sleep(0.45)

    def shot(self, name):
        subprocess.run(["grim", str(self.home / f"{name}.png")], env=self.env, timeout=10)

    def tap(self, code):
        for v in (1, 0):
            self.pad.write(e.EV_KEY, code, v)
            self.pad.syn()
            time.sleep(0.07)

    def down(self):
        for v in (1, 0):
            self.stick(e.ABS_HAT0Y, v)
            time.sleep(0.07)

    def stick(self, code, value):
        self.pad.write(e.EV_ABS, code, value)
        self.pad.syn()

    def typed(self):
        """What reached the pretend windows, as (title, what, code)."""
        f = self.home / "keys"
        return [(a, b, int(c)) for a, b, c in (l.rsplit(" ", 2) for l in f.read_text().splitlines())] if f.exists() else []

    def heard(self):
        time.sleep(0.1)
        out = []
        try:
            while True:
                out += [(x.type, x.code, x.value) for x in self.game.read() if x.type != e.EV_SYN]
        except BlockingIOError:
            pass
        return out

    def overlay(self):
        return subprocess.run([str(BUILD / "xmb-phoenix.bin"), "ctl", "status"], env=self.env, capture_output=True,
                              text=True, timeout=5).stdout.strip()

    def up(self):
        self.check("the shell starts its overlay", wait(lambda: self.overlay() == "closed", 25), self.log()[-900:])
        wait(lambda: self.name in self.log(), 5)
        time.sleep(1.5)
        self.check("and leaves Steam alone", self.kind == "outside" or not self.asked(), self.asked())

    def close(self):
        try:
            os.kill(self.pid, 15)
        except ProcessLookupError:
            self.check("it was still there", self.kind == "shut")
        try:
            self.shell.wait(15)
        except subprocess.TimeoutExpired:
            self.shell.kill()
            self.check("it ends when asked", False)
        self.check("the overlay ends with the shell", wait(lambda: self.overlay() == "", 6))
        self.check("Steam is closed properly, not cut off", not any(self.asked()) or "-shutdown" in self.asked()
                   and wait(lambda: not (self.home / ".steam/steam.pid").exists(), 5), self.asked()[-2:])
        self.check("the desktop only ever saw one window", self.most == 1, self.most)
        try:
            os.kill(int((self.home / ".steam/steam.pid").read_text()), 15)
        except (OSError, ValueError):
            pass
        self.keyboard.terminate()
        self.keyboard.wait(5)
        self.sway.terminate()
        self.sway.wait(8)
        self.friends.close()
        self.game.close()
        self.pad.close()
        shutil.rmtree(self.run, ignore_errors=True)


BPM, SHELL, GAME, OTHER = "Steam Big Picture Mode", "XMB Phoenix", "Fake Game", "Other Game"


def store(r):
    r.up()
    r.tap(e.BTN_MODE)
    time.sleep(0.4)
    r.check("the PS button does not put an XMB over the XMB", r.overlay() == "closed")
    r.shot("column")
    r.key("Up")
    r.shot("store-row")
    r.key("Return")
    time.sleep(0.7)
    r.check("the screen goes black first", max(r.colour()) < 12, r.colour())
    r.check("then the store is on it", wait(lambda: r.front() == BPM, 10), r.windows())
    time.sleep(0.5)
    r.check("and can be seen", r.colour()[2] > 120, r.colour())
    r.check("Steam starts for it, without a window of its own and without the controller",
            r.asked()[:1] == ["-silent -nofriendsui -nojoy steam://open/bigpicture"], r.asked())
    r.check("on the shop", wait(lambda: r.asked()[-1:] == ["steam://openurl/https://store.steampowered.com/"], 6), r.asked())
    time.sleep(0.6)
    r.heard()
    for code in (e.BTN_EAST, e.BTN_WEST, e.BTN_NORTH, e.BTN_TL):
        r.tap(code)
    r.stick(e.ABS_X, 255); time.sleep(0.1); r.stick(e.ABS_X, 128)
    r.stick(e.ABS_RZ, 255); time.sleep(0.1); r.stick(e.ABS_RZ, 0)
    time.sleep(0.3)
    pressed = [c for t, what, c in r.typed() if what == "down"]
    wanted = [e.KEY_ESC, e.KEY_F3, e.KEY_F4, e.KEY_F6, e.KEY_RIGHT, e.KEY_LEFTSHIFT, e.KEY_F7]
    r.check("the controller works it", pressed == wanted, pressed)
    r.check("and nothing else hears the controller", r.heard() == [])
    r.tap(e.BTN_MODE)
    r.check("the PS button brings the XMB up over the store", wait(lambda: r.overlay() == "open", 4))
    time.sleep(1.2)
    r.shot("over-store")
    dim = r.colour()
    r.check("which is still there under it", r.front() == BPM and 8 < dim[2] < 120 and dim[2] > 1.5*dim[0], dim)
    before = len(r.typed())
    r.down()
    r.check("and hears nothing meanwhile", len(r.typed()) == before, r.typed()[before:])
    r.tap(e.BTN_MODE)
    r.check("the PS button goes back to it", wait(lambda: r.overlay() == "closed", 4) and r.front() == BPM)
    time.sleep(1.2)
    r.check("as it was", r.colour()[2] > 120, r.colour())
    # A game bought there and started there
    r.tap(e.BTN_SOUTH)
    r.check("a game started in the store takes its place", wait(lambda: r.front() == GAME, 8), r.windows())
    time.sleep(1)
    r.heard()
    r.tap(e.BTN_SOUTH)
    r.check("and has the controller to itself", (e.EV_KEY, e.BTN_SOUTH, 1) in r.heard())
    r.tap(e.BTN_MODE)
    wait(lambda: r.overlay() == "open", 4)
    time.sleep(1.5)
    r.shot("over-its-game")
    r.tap(e.BTN_SOUTH)
    r.check("quit, it leaves the store", wait(lambda: not r.has(GAME) and r.front() == BPM, 6), r.windows())
    r.check("and the XMB goes by itself", wait(lambda: r.overlay() == "closed", 6))
    time.sleep(1)
    r.tap(e.BTN_MODE)
    wait(lambda: r.overlay() == "open", 4)
    time.sleep(1.5)
    r.shot("quit-store")
    r.tap(e.BTN_SOUTH)
    r.check("which is quit the same way", wait(lambda: not r.has(BPM), 6), r.asked()[-2:])
    r.check("Steam's ordinary window is never seen", wait(lambda: "Steam" in (r.home / "opened").read_text().splitlines(), 4)
            and r.front() == SHELL and wait(lambda: not r.has("Steam"), 4), r.windows())
    r.check("nor the XMB that was over it", wait(lambda: r.overlay() == "closed", 6))
    time.sleep(2)
    r.shot("after")
    r.check("and the shell is back out of black", r.front() == SHELL and max(r.colour()) > 25, r.colour())
    r.heard()
    r.tap(e.BTN_SOUTH)
    r.check("the controller is let go of", (e.EV_KEY, e.BTN_SOUTH, 1) in r.heard())
    held = {}
    for t, what, c in r.typed():
        if what in ("down", "up"):
            held[c] = what
    r.check("no key is left pressed", "down" not in held.values(), held)


def game(r):
    said = subprocess.run([str(BUILD / "xmb-phoenix.bin"), "--screen"], env=r.env, capture_output=True, text=True, timeout=10).stdout
    r.check("asked for the screen's size, it says that and nothing else", re.fullmatch(r"1280 720 \d+\n", said), said)
    r.up()
    r.key("Return")
    r.check("Steam starts, with the game", wait(lambda: r.asked()[-1:] == ["-silent -nofriendsui -nojoy -applaunch 999999"], 4), r.asked())
    wait((r.home / "env").exists, 4)
    time.sleep(0.2)
    env = (r.home / "env").read_text()
    r.check("games are told to leave the raw controller alone", "SDL_JOYSTICK_HIDAPI=0" in env and "PROTON_DISABLE_HIDRAW=1" in env)
    wait(lambda: r.has("Launching..."), 4)
    r.check("its Launching window stays out of sight", r.front() == SHELL, r.windows())
    r.check("the game comes up", wait(lambda: r.front() == GAME, 8), r.windows())
    time.sleep(1.5)
    r.check("and fills the screen", r.colour() == [16, 128, 48], r.colour())
    r.heard()
    r.tap(e.BTN_SOUTH)
    r.check("with the controller to itself", (e.EV_KEY, e.BTN_SOUTH, 1) in r.heard()
            and not any(what != "move" for t, what, c in r.typed()), r.typed())
    r.tap(e.BTN_MODE)
    r.check("the PS button brings the XMB up over it", wait(lambda: r.overlay() == "open", 4))
    time.sleep(2)
    r.shot("over-game")
    r.tap(e.BTN_NORTH)      # triangle, then the only thing in its list
    time.sleep(0.8)
    r.shot("mouse")
    r.tap(e.BTN_SOUTH)
    r.check("choosing the mouse goes back to the game", wait(lambda: r.overlay() == "closed", 4))
    time.sleep(1)
    r.heard()
    r.stick(e.ABS_X, 255); time.sleep(0.2); r.stick(e.ABS_X, 128)
    r.tap(e.BTN_SOUTH)
    time.sleep(0.2)
    r.check("where the controller now is one", (GAME, "click", 1) in r.typed() and (GAME, "move", 0) in r.typed()
            and not any(t == e.EV_KEY for t, c, v in r.heard()), r.typed()[-4:])
    r.tap(e.BTN_MODE)
    wait(lambda: r.overlay() == "open", 4)
    time.sleep(1.5)
    r.tap(e.BTN_SOUTH)
    time.sleep(0.7)
    r.check("quitting goes to black", max(r.colour()) < 12, r.colour())
    r.check("on the row that quits it", wait(lambda: not r.has(GAME), 6), r.log()[-900:])
    wait(lambda: r.overlay() == "closed", 6)
    time.sleep(1.5)
    r.shot("quit")
    r.check("and the shell is there again", r.overlay() == "closed" and r.front() == SHELL and max(r.colour()) > 25, r.windows())


def another(r):
    """One game at a time: choosing a second asks, quits the first and starts it."""
    r.up()
    r.key("Return")
    wait(lambda: r.front() == GAME, 9)
    time.sleep(1)
    r.tap(e.BTN_MODE)
    wait(lambda: r.overlay() == "open", 4)
    time.sleep(1)
    r.down()
    time.sleep(0.4)
    r.tap(e.BTN_SOUTH)
    r.check("the running game's own row goes back to it", wait(lambda: r.overlay() == "closed", 4) and r.has(GAME), r.windows())
    time.sleep(0.6)
    r.tap(e.BTN_MODE)
    wait(lambda: r.overlay() == "open", 4)
    time.sleep(1)
    for _ in range(2):
        r.down()
        time.sleep(0.4)
    r.shot("row")
    r.tap(e.BTN_SOUTH)
    time.sleep(1)
    r.shot("asks")
    r.check("another one asks first", r.has(GAME) and not r.has(OTHER), r.windows())
    r.tap(e.BTN_SOUTH)
    r.check("then the first is quit", wait(lambda: not r.has(GAME), 6), r.windows())
    r.check("and the second comes up", wait(lambda: r.front() == OTHER and r.overlay() == "closed", 12), r.windows())
    time.sleep(1)
    r.check("on the whole screen", r.colour() == [128, 48, 16], r.colour())


def no_proton(r):
    """Set to a Proton that has been deleted, a game is not started without one."""
    r.up()
    config = r.home / ".steam/steam/config"
    config.mkdir()
    tool = r.home / ".steam/steam/compatibilitytools.d/There"
    tool.mkdir(parents=True)
    (tool / "compatibilitytool.vdf").write_text('"compatibilitytools"\n{\n"compat_tools"\n{\n"Proton-There"\n{\n}\n}\n}\n')
    mapping = '"a"\n{\n"CompatToolMapping"\n{\n"0"\n{\n"name" "Proton-There"\n}\n"999999"\n{\n"name" "%s"\n"config" ""\n}\n}\n}\n'
    (config / "config.vdf").write_text(mapping % "Proton-Gone")
    r.key("Return")
    time.sleep(1)
    r.shot("says")
    r.check("it says which one is missing", not r.asked() and "set to Proton-Gone, which is not installed" in r.log(), r.asked())
    r.key("Return")
    time.sleep(0.5)
    (config / "config.vdf").write_text(mapping % "Proton-There")
    r.key("Return")
    r.check("and with one that is there it starts", wait(lambda: r.front() == GAME, 9), r.asked())


def shut(r):
    """The window is closed from outside, as a desktop's own shortcut does."""
    r.up()
    r.windows()
    subprocess.run(["swaymsg", "[title=.*]", "kill"], env=r.env, capture_output=True, timeout=5)
    r.check("that ends it", wait(lambda: r.shell.poll() is not None, 8))
    r.check("without falling over", "terminat" not in r.log() and "Fatal" not in r.log(), r.log()[-500:])


def flags(r):
    """Its own gamescope is left out, the rest of its launch options stays."""
    r.up()
    r.key("Return")
    r.check("the game comes up", wait(lambda: r.front() == GAME, 9), r.windows())
    time.sleep(1)
    r.shot("up")
    r.check("on the whole screen", r.colour() == [16, 128, 48], r.colour())
    pid = next((p for p in Path("/proc").glob("[0-9]*") if (p / "cmdline").exists()
                and f"{r.home}/window.py\0steam_app".encode() in (p / "cmdline").read_bytes()
                and b"python" in (p / "cmdline").read_bytes().split(b"\0")[0]), None)
    r.check("with the rest of its launch options", pid and b"KEPT=yes" in (pid / "environ").read_bytes().split(b"\0"))


def question(r):
    r.up()
    r.key("Return")
    r.check("a question of Steam's is shown", wait(lambda: r.front() == "Launching...", 9), r.windows())
    time.sleep(0.6)
    r.stick(e.ABS_X, 255); time.sleep(0.4); r.stick(e.ABS_X, 128)
    r.tap(e.BTN_SOUTH)
    time.sleep(0.2)
    typed = r.typed()
    r.check("the controller is a mouse on it", ("Launching...", "move", 0) in typed and ("Launching...", "click", 1) in typed, typed[-5:])
    r.check("and the game follows", wait(lambda: r.front() == GAME, 12), r.windows())


def outside(r):
    """Steam was open on the desktop before the shell was."""
    wait(lambda: r.overlay() == "closed", 25)
    time.sleep(1.5)
    r.check("a Steam on the desktop is left alone", r.asked() == [""] or not r.asked(), r.asked())
    r.key("Return")
    time.sleep(0.6)
    r.shot("asks")
    r.check("a game asks before touching it", "-shutdown" not in r.asked() and r.old.poll() is None, r.asked())
    r.key("Up", "Return")
    r.check("then it is closed and opened again in here", wait(lambda: r.old.poll() is not None and r.asked()[-1:] == ["-silent -nofriendsui -nojoy -applaunch 999999"], 8), r.asked())
    r.old.wait(5)
    r.check("with the game", wait(lambda: r.front() == GAME, 8), r.windows())


def refused(r):
    """gamescope is there and will not start: better a shell without it than none."""
    r.check("the shell comes up all the same", wait(lambda: r.on_desktop() == 1, 15), r.log()[-900:])
    r.most = r.on_desktop()
    wait(lambda: "Library:" in r.log(), 8)
    r.check("and the log says why", "gamescope did not start (1)" in r.log(), r.log()[:400])


def main(parts):
    """Each part is (what it does, the column it is on, the files in it), all at the same time."""
    box = Path(tempfile.mkdtemp(prefix="xf-stage-", dir=os.environ.get("TMPDIR")))
    failed = 0

    def one(what, column, files=None, kind=None):
        r = Rig(box, kind or what.__name__, column, files)
        try:
            what(r)
            bad = [l for l in r.log().splitlines() if "[error]" in l or "[critical]" in l]
            r.check("no errors logged", not bad, bad[:4])
        except Exception as x:      # noqa: BLE001 -- the rig has to come down either way
            r.check("ran through", False, repr(x))
        finally:
            r.close()
            r.check("no crash", "critical" not in r.log(), r.log()[-600:])
        return r
    try:
        with ThreadPoolExecutor(6) as pool:
            for job in [pool.submit(one, *p) for p in parts]:
                r = job.result()
                print("\n".join(r.said), flush=True)
                failed += r.failed
    finally:
        if keep := os.environ.get("PHOENIX_TEST_OUT_DIR"):
            shutil.copytree(box, keep, dirs_exist_ok=True, symlinks=True)
        shutil.rmtree(box, ignore_errors=True)
    print(f"\n{failed} failure(s)" if failed else "\nall good")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main([(store, "games"), (game, "games"), (question, "games"), (outside, "games"), (refused, "games"),
                   (another, "games"), (shut, "games"), (no_proton, "games"),
                   *([(flags, "games", None, "gamescope")] + [(flags, "games", None, "scopebuddy")] * bool(shutil.which("scb")))]))
