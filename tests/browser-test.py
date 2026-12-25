#!/usr/bin/env python3
"""Drives the built-in web browser through a page of our own, off-screen.

The proof is the web server's own list of what was asked for: the home page
opening, an address typed on the on-screen keyboard, ○/L1's way back, a link
pressed with the pointer, a page opening a new window, and a search box filled
in through the keyboard. Then the shell has to leave, and take the browser's
processes with it.

    tests/browser-test.py [build/dev] [--shots DIR]
"""
import argparse, http.server, json, os, shutil, subprocess, sys, tempfile, threading, time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ap = argparse.ArgumentParser()
ap.add_argument("build", nargs="?", default=str(ROOT/"build/dev"))
ap.add_argument("--shots", type=Path, help="keep a picture of every step here")
args = ap.parse_args()
BUILD = Path(args.build).resolve()
W, H = 1920, 1080

# The pointer starts in the middle of the page, so what it should press covers it.
FULL = "position:fixed;inset:0;display:flex;align-items:center;justify-content:center;font:40px sans-serif"
PAGES = {
    "/": f"<title>Home of the test</title><a href='/link' style='{FULL}'>A link as big as the page</a>",
    "/typed": f"<title>Typed</title><div style='{FULL}'>Reached by typing</div>",
    "/link": f"<title>Link</title><a href='/window' target=_blank style='{FULL}'>Opens a window</a>",
    "/window": f"<title>Window</title><form action='/found' style='{FULL}'>"
               "<input name=q type=search placeholder='Search' style='width:80%;height:80%;font:40px sans-serif'></form>",
    "/found": f"<title>Found</title><div style='{FULL}'>Found it</div>",
}
asked = []


class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        path = self.path.split("?")[0]
        if path != "/favicon.ico":
            asked.append(self.path)
        body = PAGES.get(path)
        data = ("<!doctype html><body style='background:#fff'>" + (body or "nothing here")).encode()
        self.send_response(200 if body else 404)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *a):
        pass


NAMED = {"right": (79, 1073741903), "left": (80, 1073741904), "down": (81, 1073741905), "up": (82, 1073741906),
    "enter": (40, 13), "esc": (41, 27), "tab": (43, 9), "ctrl": (224, 1073742048), "alt": (226, 1073742050),
    "shift": (225, 1073742049), "/": (56, 47), ".": (55, 46), ";": (51, 59), "0": (39, 48), " ": (44, 32), "l": (15, 108)}


def key(c):
    if c in NAMED:
        return NAMED[c]
    return (30 + ord(c) - 49, ord(c)) if c.isdigit() else (4 + ord(c) - 97, ord(c))


failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print(("  ok    " if ok else "  FAIL  ") + what)


def children(pid):
    """Every process below this one."""
    found = []
    for t in Path(f"/proc/{pid}/task").glob("*/children"):
        try:
            for c in t.read_text().split():
                found += [int(c)] + children(int(c))
        except OSError:
            pass
    return found


def main():
    if not (BUILD/"xmb-phoenix-browser").exists():
        print("this build has no browser (ENABLE_BROWSER)")
        return 0
    site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    host = f"127.0.0.1:{site.server_port}"
    tmp = Path(tempfile.mkdtemp(prefix="xmb-phoenix-browser-test-"))
    if args.shots:
        args.shots.mkdir(parents=True, exist_ok=True)
    try:
        frames, data = tmp/"frames", tmp/"data/xmb-phoenix/browser"
        for d in (tmp/"cfg/xmb-phoenix", frames, data):
            d.mkdir(parents=True)
        (tmp/"layout.json").write_text(json.dumps({"columns": [{"id": "network", "type": "placeholder"}]}))
        # Never the real friends helper: connecting signs in to a real account.
        (tmp/"cfg/xmb-phoenix/config.json").write_text(json.dumps(
            {"friends": {"provider": "stub", "auto-signin": False, "socket": ""}}))
        (data/"browser.json").write_text(json.dumps({"home": f"http://{host}/"}))
        env = dict(os.environ, XDG_CONFIG_HOME=str(tmp/"cfg"), XDG_DATA_HOME=str(tmp/"data"),
            PHOENIX_LAYOUT=str(tmp/"layout.json"), PHOENIX_ASSET_DIR=str(BUILD/"share/xmb-phoenix"),
            PHOENIX_LOCALE_DIR=str(BUILD/"locales"), DREAMRENDER_HEADLESS="1",
            DREAMRENDER_HEADLESS_OUTPUT_DIR=str(frames))
        log = open(tmp/"log", "w")
        p = subprocess.Popen([str(BUILD/"xmb-phoenix.bin"), "--width", str(W), "--height", str(H)], cwd=BUILD, env=env,
            stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT, text=True)

        def send(line):
            p.stdin.write(line + "\n")
            p.stdin.flush()

        def tap(*names, hold=None):
            if hold:
                send("keyboard down {} {} 0".format(*key(hold)))
            for n in names:
                send("keyboard down {} {} 0".format(*key(n)))
                time.sleep(0.04)
                send("keyboard up {} {} 0".format(*key(n)))
                time.sleep(0.12)
            if hold:
                send("keyboard up {} {} 0".format(*key(hold)))

        def shot(name):
            # And keep the folder small: thousands of frames would pile up.
            done = sorted(frames.iterdir())
            if args.shots and len(done) > 2:
                shutil.copy(done[-2], args.shots/f"{name}.jpg")
            for f in done[:-3]:
                f.unlink()

        def reached(path, seconds, count=1):
            end = time.time() + seconds
            while time.time() < end and p.poll() is None:
                if asked.count(path) >= count:
                    time.sleep(1.0)     # let it draw
                    return True
                shot_only_clean()
                time.sleep(0.1)
            return False

        def shot_only_clean():
            for f in sorted(frames.iterdir())[:-3]:
                f.unlink(missing_ok=True)

        try:
            time.sleep(4)
            tap("enter")
            check(reached("/", 25), "Internet Browser opens the home page")
            shot("1-home")
            tap("tab"); time.sleep(0.8); shot("2-menu")
            tap(*["up"]*6); tap("enter"); time.sleep(0.6); shot("3-tools")
            tap("esc", "esc"); time.sleep(0.5)
            check(asked == ["/"], "and the menu alone goes nowhere")

            tap("l", hold="ctrl"); time.sleep(0.8); shot("4-address")
            for c in f"{host}/typed":
                if c == ":":
                    tap(";", hold="shift")
                else:
                    tap(c)
            time.sleep(0.4); shot("5-address-typed")
            tap("enter")
            check(reached("/typed", 8), "an address typed on the keyboard is opened")
            shot("6-typed")
            tap("left", hold="alt")
            check(reached("/", 8, 2), "and the way back leads home")

            tap("enter")
            check(reached("/link", 8), "the pointer presses a link")
            tap("enter")
            check(reached("/window", 8), "a link that wants a new window gets one")
            shot("7-window")
            tap("enter"); time.sleep(1.2); shot("8-search")
            tap(*"hello")
            tap("enter"); time.sleep(0.8)
            if "/found?q=hello" not in asked:
                tap("enter")            # the box is filled in; this one sends it
            check(reached("/found?q=hello", 8), "a search box is filled in with the keyboard")
            shot("9-found")
            check(p.poll() is None, "still running")
            before = [c for c in children(p.pid) if "xmb-phoenix-browser" in Path(f"/proc/{c}/cmdline").read_text()]
            check(len(before) > 0, f"the browser is {len(before)} processes")
            send("quit")
            p.wait(20)
            check(p.returncode == 0, f"leaves cleanly ({p.returncode})")
            end = time.time() + 6
            left = lambda: [c for c in before if Path(f"/proc/{c}/exe").exists()]
            while left() and time.time() < end:
                time.sleep(0.2)
            check(not left(), f"and leaves none of them behind ({len(left())})")
        finally:
            if p.poll() is None:
                p.kill()
            log.close()
        text = (tmp/"log").read_text()
        bad = [l for l in text.splitlines() if "[error]" in l or "[critical]" in l or "terminate called" in l]
        check(not bad, "no errors logged" + "".join("\n          " + l[:200] for l in bad[:5]))
        if failed:
            print("  asked for:", asked)
    finally:
        site.shutdown()
        shutil.rmtree(tmp, ignore_errors=True)
    print(f"\n{failed} failure(s)" if failed else "\nall good")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
