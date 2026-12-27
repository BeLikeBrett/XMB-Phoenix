#!/usr/bin/env python3
"""The mouse pointer: hidden to start with, there while the mouse moves, gone again.

In a private headless sway with a made-up mouse, never on the live desktop. What
counts is what the shell tells sway to draw as its pointer.

    tests/pointer-test.py [build folder]

Needs: sway.
"""
import json, os, pathlib, re, shutil, socket, struct, subprocess, sys, tempfile, time

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev")).resolve()

if shutil.which("sway") is None:
    sys.exit("sway is not installed")
box = pathlib.Path(tempfile.mkdtemp(prefix="phoenix-pointer-", dir=os.environ.get("TMPDIR")))
run = pathlib.Path(tempfile.mkdtemp(prefix="xp-"))      # sockets want a short path
run.chmod(0o700)
(box / "cfg/xmb-phoenix").mkdir(parents=True)
(box / "cfg/xmb-phoenix/config.json").write_text(json.dumps({
    "friends": {"provider": "stub", "auto-signin": False, "socket": ""}, "render": {"max-fps": 60},
    "shell": {"background-type": "classic", "ingame-xmb": False, "steam-in-background": False}}))
(box / "sway.conf").write_text("output HEADLESS-1 resolution 1280x720\nxwayland disable\ndefault_border none\n")
env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY", "NIRI_SOCKET", "SWAYSOCK")} | {
    "XDG_RUNTIME_DIR": str(run), "WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1", "HOME": str(box),
    "XDG_CONFIG_HOME": str(box / "cfg"), "XDG_CACHE_HOME": str(box / "cache"), "XDG_DATA_HOME": str(box / "data"),
    "SDL_VIDEODRIVER": "wayland", "SDL_AUDIODRIVER": "dummy", "PHOENIX_NO_ART_DOWNLOAD": "1",
    "PHOENIX_ASSET_DIR": str(BUILD / "share/xmb-phoenix"), "WAYLAND_DISPLAY": "wayland-1"}


def showing():
    """What the shell last told the desktop about its pointer: a shape, or none at all."""
    said = re.findall(r"set_shape\(|set_cursor\(\d+, (nil|wl_surface)", (box / "log").read_text(errors="replace"))
    return bool(said) and said[-1] != "nil"


class Mouse:
    """A made-up mouse, in that sway only: wlr-virtual-pointer, spoken by hand."""
    def __init__(self):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.connect(str(run / "wayland-1"))
        self.send(1, 1, struct.pack("<I", 2))               # wl_display.get_registry
        self.send(1, 0, struct.pack("<I", 3))               # wl_display.sync
        data, name = b"", None
        while True:
            data += self.s.recv(65536)
            while len(data) >= 8 and len(data) >= (size := struct.unpack_from("<H", data, 6)[0]):
                sender, opcode = struct.unpack_from("<IH", data)
                if sender == 3:                             # that was all of them
                    self.send(2, 0, struct.pack("<II", name, len(KIND) + 1) + KIND.ljust(len(KIND)//4*4 + 4, b"\0") + struct.pack("<II", 1, 4))
                    self.send(4, 0, struct.pack("<II", 0, 5))
                    return
                if sender == 2 and opcode == 0 and KIND + b"\0" in data[:size]:
                    name = struct.unpack_from("<I", data, 8)[0]
                data = data[size:]

    def send(self, to, opcode, body):
        self.s.sendall(struct.pack("<IHH", to, opcode, 8 + len(body)) + body)

    def move(self, x, y):
        self.send(5, 1, struct.pack("<IIIII", int(time.monotonic()*1000) & 0xFFFFFFFF, x, y, 1280, 720))
        self.send(5, 4, b"")


KIND = b"zwlr_virtual_pointer_manager_v1"
sway = shell = None
failed = 0
try:
    with open(box / "sway.log", "w") as log:
        sway = subprocess.Popen(["sway", "-c", str(box / "sway.conf")], env=env, stdout=log, stderr=log)
    for _ in range(50):
        if (run / "wayland-1").exists():
            break
        time.sleep(0.1)
    mouse = Mouse()
    mouse.move(300, 300)
    with open(box / "log", "w") as log:
        shell = subprocess.Popen([str(BUILD / "xmb-phoenix.bin"), "--no-fullscreen"], cwd=BUILD, env=env | {"WAYLAND_DEBUG": "client"}, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
    time.sleep(8)                   # past the start-up screen
    assert shell.poll() is None, (box / "log").read_text()[-800:]
    for what, before, wanted in [("hidden to start with", None, False), ("there when the mouse moves", (500, 400), True),
                                 ("gone when it is left alone", 2.6, False), ("back when it moves again", (620, 420), True)]:
        if isinstance(before, tuple):
            mouse.move(*before)
            time.sleep(0.3)
        elif before:
            time.sleep(before)
        good = showing() == wanted
        print(("ok    " if good else "FAIL  ") + what)
        failed += not good
finally:
    for p in (shell, sway):         # these two, by their own numbers
        if p is not None and p.poll() is None:
            p.terminate()
            try:
                p.wait(5)
            except subprocess.TimeoutExpired:
                p.kill()
    shutil.rmtree(run, ignore_errors=True)
    if not failed:
        shutil.rmtree(box, ignore_errors=True)
sys.exit(1 if failed else 0)
