#!/usr/bin/env python3
"""Steam behind the shell, end to end, with a pretend Steam in a private sway.

The pretend one keeps a client running, writes down what it is asked, and puts up
windows named like the real one's: Big Picture, the ordinary window it leaves
behind, "Launching...", a question, a game. The shell runs for real, starts its own
overlay, and is worked with a made-up controller. What the controller types into
Steam goes to a file (PHOENIX_KEYS_LOG), never to the real desktop.

What only the real Steam can show, this cannot: docs/STEAM.md lists it.
Needs what overlay-test.py needs, and wtype. About 40 seconds.
"""
import importlib.util, json, os, shutil, subprocess, sys, tempfile, threading, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from evdev import InputDevice, ecodes as e

ROOT = Path(__file__).resolve().parent.parent
BUILD = Path(os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev")).resolve()
spec = importlib.util.spec_from_file_location("overlay_test", ROOT / "tests/overlay-test.py")
common = importlib.util.module_from_spec(spec)
spec.loader.exec_module(common)
wait = common.wait

WINDOW = '''
import ctypes, os, signal, sys
app, title, full = sys.argv[1:4]
os.environ["SDL_VIDEO_WAYLAND_WMCLASS"] = os.environ["SDL_APP_ID"] = app
os.environ["SDL_VIDEODRIVER"] = "wayland"
sdl = ctypes.CDLL("libSDL2-2.0.so.0")
sdl.SDL_CreateWindow.restype = sdl.SDL_GetWindowSurface.restype = ctypes.c_void_p
sdl.SDL_Init(0x20)
w = ctypes.c_void_p(sdl.SDL_CreateWindow(title.encode(), 0, 0, 640, 360, 0x1001 if full == "full" else 0))
s = sdl.SDL_GetWindowSurface(w)
event = (ctypes.c_uint32*32)()
while True:
    sdl.SDL_UpdateWindowSurface(w)
    while sdl.SDL_WaitEventTimeout(event, 50):
        if event[0] == 0x100: sys.exit()
'''

STEAM = '''#!/usr/bin/python3
import ctypes, os, subprocess, sys, time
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
def window(name, app, title, full="", cwd=None):
    with open(home / "opened", "a") as f: print(title, file=f)
    open_[name] = subprocess.Popen([sys.executable, str(home / "window.py"), app, title, full], cwd=cwd)
def shut(name):
    p = open_.pop(name, None)
    if p: p.terminate(); p.wait()
later = []
def do(asks):
    if "steam://open/bigpicture" in asks:
        later.append((time.time() + 0.6, lambda: window("bpm", "steam", "Steam Big Picture Mode", "full")))
    if "steam://close/bigpicture" in asks:
        shut("bpm"); later.append((time.time() + 0.5, lambda: window("client", "steam", "Steam")))
    if "-applaunch" in asks:
        kind = (home / "kind").read_text()
        window("launching", "steam", "Launching...")
        def game():
            shut("launching")
            window("game", "steam_app_999999", "Fake Game", "full", home / ".steam/steam/steamapps/common/FakeGame")
        later.append((time.time() + (9 if kind == "question" else 2), game))
do(asks)
while True:
    for r in sorted((home / "requests").iterdir()):
        if r.suffix != ".new": do(r.read_text().split("\\n")); r.unlink()
    for when, what in list(later):
        if time.time() > when: later.remove((when, what)); what()
    for p in open_.values(): p.poll()
    time.sleep(0.05)
'''

makes_pads = threading.Lock()


class Rig:
    def __init__(self, box, kind, column):
        self.kind, self.said, self.failed = kind, [], 0
        self.home = home = box / kind
        self.run = Path(tempfile.mkdtemp(prefix="xf-", dir=os.environ.get("XDG_RUNTIME_DIR", "/tmp")))
        apps = home / ".steam/steam/steamapps"
        for d in (apps / "common/FakeGame", home / "cfg/xmb-phoenix", home / "bin", home / "requests"):
            d.mkdir(parents=True)
        (apps / "libraryfolders.vdf").write_text(
            f'"libraryfolders"\n{{\n"0"\n{{\n"path" "{apps.parent}"\n"apps"\n{{\n"999999" "1000"\n}}\n}}\n}}\n')
        (apps / "appmanifest_999999.acf").write_text(
            '"AppState"\n{\n"appid" "999999"\n"name" "Fake Game"\n"installdir" "FakeGame"\n"StateFlags" "4"\n}\n')
        (home / "cfg/xmb-phoenix/config.json").write_text(json.dumps({
            "friends": {"provider": "stub", "auto-signin": False, "socket": ""}, "sound": {"background-music": False},
            "shell": {"background-type": "classic", "game-discs": False}}))
        (home / "layout.json").write_text(json.dumps({"columns": [{"id": column, "type": column}]}))
        (home / "kind").write_text(kind)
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
            "XDG_DATA_HOME": str(home / "data"), "SDL_VIDEODRIVER": "wayland", "SDL_AUDIODRIVER": "dummy",
            "PHOENIX_NO_ART_DOWNLOAD": "1", "PHOENIX_PAD_FILTER": self.name, "PHOENIX_KEYS_LOG": str(home / "keys"),
            "PHOENIX_LAYOUT": str(home / "layout.json"), "PHOENIX_ASSET_DIR": str(BUILD / "share/xmb-phoenix"),
            "PHOENIX_LOCALE_DIR": str(BUILD / "locales")}
        self.sway = subprocess.Popen(["sway", "-c", str(home / "sway.conf")], env=self.env,
                                     stdout=open(home / "sway.log", "w"), stderr=subprocess.STDOUT)
        wait(lambda: list(self.run.glob("wayland-*")) and list(self.run.glob("sway-ipc.*")), 10)
        self.env |= {"WAYLAND_DISPLAY": next(p.name for p in self.run.glob("wayland-*") if p.is_socket()),
                     "SWAYSOCK": str(next(self.run.glob("sway-ipc.*")))}
        # Without a keyboard no window ever has the focus, and wtype's goes when it does.
        self.keyboard = subprocess.Popen(["wtype", "-s", "120000"], env=self.env)
        self.shell = subprocess.Popen([str(BUILD / "xmb-phoenix.bin"), "--no-fullscreen"], cwd=BUILD, env=self.env,
                                      stdout=open(home / "log", "w"), stderr=subprocess.STDOUT)

    def check(self, what, good, detail=""):
        self.said.append(f"  {'ok  ' if good else 'FAIL'}  {self.kind}: {what}{'' if good else '  ' + str(detail)}")
        self.failed += not good

    def log(self):
        return (self.home / "log").read_text(errors="replace")

    def asked(self):
        f = self.home / "asked"
        return f.read_text().splitlines() if f.exists() else []

    def windows(self):
        out = []

        def walk(n):
            if n.get("pid"):
                out.append((n.get("app_id"), n.get("name"), n.get("focused")))
            for c in n.get("nodes", []) + n.get("floating_nodes", []):
                walk(c)
        walk(json.loads(subprocess.run(["swaymsg", "-t", "get_tree"], env=self.env, capture_output=True, text=True, timeout=5).stdout))
        return out

    def front(self):
        return next((t for a, t, f in self.windows() if f), None)

    def has(self, title):
        return any(t == title for a, t, f in self.windows())

    def key(self, *names):
        for n in names:
            subprocess.run(["wtype", "-k", n], env=self.env, check=True, timeout=5)
            time.sleep(0.5)

    def shot(self, name):
        if os.environ.get("PHOENIX_TEST_OUT_DIR"):
            subprocess.run(["grim", str(self.home / f"{name}.png")], env=self.env, timeout=10)

    def tap(self, code):
        for v in (1, 0):
            self.pad.write(e.EV_KEY, code, v)
            self.pad.syn()
            time.sleep(0.07)

    def stick(self, code, value):
        self.pad.write(e.EV_ABS, code, value)
        self.pad.syn()

    def typed(self):
        f = self.home / "keys"
        return [tuple(map(int, l.split())) for l in f.read_text().splitlines()] if f.exists() else []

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
        self.check("the shell starts its overlay and Steam", wait(lambda: self.overlay() == "closed" and self.asked(), 25), self.log()[-900:])
        self.check("Steam without a window and without the controller", self.asked()[:1] == ["-silent -nofriendsui -nojoy"], self.asked())
        wait(lambda: self.name in self.log(), 5)
        time.sleep(1.5)

    def close(self):
        pids = [self.shell, self.sway]
        client = self.home / ".steam/steam.pid"
        for p in pids[:1]:
            p.terminate()
            try:
                p.wait(8)
            except subprocess.TimeoutExpired:
                p.kill()
        self.check("the overlay ends with the shell", wait(lambda: self.overlay() == "", 6))
        if client.exists():
            os.kill(int(client.read_text()), 15)
        self.keyboard.terminate()
        self.keyboard.wait(5)
        self.sway.terminate()
        self.sway.wait(8)
        self.game.close()
        self.pad.close()
        shutil.rmtree(self.run, ignore_errors=True)


def store(r):
    r.up()
    r.tap(e.BTN_MODE)
    time.sleep(0.4)
    r.check("the PS button does not put an XMB over the XMB", r.overlay() == "closed")
    r.key("Down")
    r.shot("store-row")
    r.key("Return")
    r.check("Steam Store brings up Big Picture", wait(lambda: r.front() == "Steam Big Picture Mode", 10), r.windows())
    r.check("on the shop", wait(lambda: r.asked()[-1:] == ["steam://openurl/https://store.steampowered.com/"], 6), r.asked())
    time.sleep(0.6)
    r.heard()
    for code in (e.BTN_SOUTH, e.BTN_EAST, e.BTN_WEST, e.BTN_NORTH, e.BTN_TL):
        r.tap(code)
    r.stick(e.ABS_X, 255); time.sleep(0.1); r.stick(e.ABS_X, 128)
    r.stick(e.ABS_RZ, 255); time.sleep(0.1); r.stick(e.ABS_RZ, 0)
    time.sleep(0.2)
    pressed = [c for t, c, v in r.typed() if t == e.EV_KEY and v == 1]
    wanted = [e.KEY_ENTER, e.KEY_ESC, e.KEY_F3, e.KEY_F4, e.KEY_F6, e.KEY_RIGHT, e.KEY_LEFTSHIFT, e.KEY_F7]
    r.check("the controller works it", pressed == wanted, pressed)
    r.check("and nothing else hears the controller", r.heard() == [])
    r.tap(e.BTN_MODE)
    r.check("the PS button leaves the shop", wait(lambda: not r.has("Steam Big Picture Mode"), 6), r.asked()[-2:])
    r.check("Steam's ordinary window is put away", wait(lambda: "Steam\n" in (r.home / "opened").read_text(), 4)
            and time.sleep(1) is None and not r.has("Steam"), r.windows())
    r.check("and the shell is in front", wait(lambda: r.front() == "XMB Phoenix", 5), r.windows())
    time.sleep(1.2)
    r.heard()
    r.tap(e.BTN_SOUTH)
    r.check("the controller is let go of", (e.EV_KEY, e.BTN_SOUTH, 1) in r.heard())
    held = {}
    for t, c, v in r.typed():
        if t == e.EV_KEY:
            held[c] = v
    r.check("no key is left pressed", not any(held.values()), held)


def game(r):
    r.up()
    env = (r.home / "env").read_text()
    r.check("games are told to leave the raw controller alone", "SDL_JOYSTICK_HIDAPI=0" in env and "PROTON_DISABLE_HIDRAW=1" in env)
    r.key("Return")
    r.check("the running Steam starts the game", wait(lambda: r.asked()[-1:] == ["-applaunch 999999"], 4), r.asked())
    wait(lambda: r.has("Launching..."), 4)
    time.sleep(0.7)
    r.check("its Launching window stays behind", r.front() == "XMB Phoenix", r.windows())
    r.check("the game comes to the front", wait(lambda: r.front() == "Fake Game", 8), r.windows())
    time.sleep(2)
    r.heard()
    r.tap(e.BTN_SOUTH)
    r.check("and has the controller to itself", (e.EV_KEY, e.BTN_SOUTH, 1) in r.heard() and not r.typed(), r.typed())
    r.tap(e.BTN_MODE)
    r.check("the PS button brings the XMB up over it", wait(lambda: r.overlay() == "open", 4))
    time.sleep(1.2)
    r.shot("over-game")
    r.tap(e.BTN_NORTH)      # triangle, then the only thing in its list
    time.sleep(0.8)
    r.shot("mouse")
    r.tap(e.BTN_SOUTH)
    r.check("choosing the mouse goes back to the game", wait(lambda: r.overlay() == "closed", 4))
    time.sleep(1)
    r.heard()
    r.tap(e.BTN_SOUTH)
    r.check("where the controller now is one", (e.EV_KEY, e.BTN_LEFT, 1) in r.typed() and not r.heard(), r.typed())
    r.tap(e.BTN_MODE)
    wait(lambda: r.overlay() == "open", 4)
    time.sleep(1.5)
    r.tap(e.BTN_SOUTH)
    r.check("on the row that quits it", wait(lambda: not r.has("Fake Game"), 6), r.log()[-900:])
    r.tap(e.BTN_MODE)
    r.check("and the shell is there again", wait(lambda: r.overlay() == "closed" and r.front() == "XMB Phoenix", 5), r.windows())


def question(r):
    r.up()
    r.key("Return")
    r.check("a question of Steam's comes to the front", wait(lambda: r.front() == "Launching...", 9), r.windows())
    time.sleep(0.6)
    r.stick(e.ABS_X, 255); time.sleep(0.4); r.stick(e.ABS_X, 128)
    r.tap(e.BTN_SOUTH)
    typed = r.typed()
    r.check("the controller is a mouse on it", sum(v for t, c, v in typed if (t, c) == (e.EV_REL, e.REL_X)) > 100
            and (e.EV_KEY, e.BTN_LEFT, 1) in typed, typed[-5:])
    r.check("and the game follows", wait(lambda: r.front() == "Fake Game", 12), r.windows())


def main():
    box = Path(tempfile.mkdtemp(prefix="xf-steam-", dir=os.environ.get("TMPDIR")))
    failed = 0

    def one(what, column):
        r = Rig(box, what.__name__, column)
        try:
            what(r)
            bad = [l for l in r.log().splitlines() if "[error]" in l or "[critical]" in l]
            r.check("no errors logged", not bad, bad[:4])
        except Exception as x:      # noqa: BLE001 -- the rig has to come down either way
            r.check("ran through", False, repr(x))
        finally:
            r.close()
        return r
    try:
        with ThreadPoolExecutor(3) as pool:
            for job in [pool.submit(one, w, c) for w, c in ((store, "psn"), (game, "games"), (question, "games"))]:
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
    sys.exit(main())
