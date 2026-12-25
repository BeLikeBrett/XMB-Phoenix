#!/usr/bin/env python3
"""The settings that change the computer, against pretend system tools.

pactl, nmcli, bluetoothctl and timedatectl are small scripts in a temporary
folder, of nothing but bash itself, that write down what they were asked, so nothing on this machine changes.
PATH holds only those: if one were missing, the shell would find nothing, not the
real one.

    tests/settings-test.py [build folder] [--pictures DIR]
"""
import argparse, json, os, pathlib, re, shutil, socket, subprocess, sys, tempfile, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
options = argparse.ArgumentParser()
options.add_argument("build", nargs="?", default=os.environ.get("PHOENIX_BUILD_DIR", ROOT / "build/dev"))
options.add_argument("--pictures", type=pathlib.Path)
options = options.parse_args()
PICTURES, BUILD = options.pictures, pathlib.Path(options.build).resolve()
KEYS = {"left": "80 1073741904", "right": "79 1073741903", "down": "81 1073741905", "up": "82 1073741906",
        "ok": "40 13", "back": "41 27", "done": "61 1073741885"}
# Rows of the Settings column, and of each menu in it
SOUND, CLOCK, NETWORK, ACCESSORY = ["down"]*5, ["down"]*6, ["down"]*7, ["down"]*3

TOOLS = {
"pactl": '''
sink() { echo "{\\"name\\":\\"$1\\",\\"description\\":\\"$2\\",\\"mute\\":false,\\"volume\\":{\\"front-left\\":{\\"value_percent\\":\\"$3%\\"}}}"; }
case "$*" in
  "-f json info") echo '{"default_sink_name":"tv","default_source_name":"mic"}' ;;
  "-f json list sinks") echo "[$(sink tv Television 40),$(sink head Headphones 70)]" ;;
  "-f json list sources") echo "[$(sink tv.monitor "Monitor of Television" 1),$(sink mic Microphone 50)]" ;;
esac''',
"nmcli": '''
case "$*" in
  "-t -f TYPE,STATE,CONNECTION,DEVICE device") echo 'wifi:connected:Home\\: Upstairs:wlan0'; echo 'loopback:connected:lo:lo' ;;
  "-t -f WIFI radio") echo enabled ;;
  *GENERAL.STATE*) echo GENERAL.TYPE:wifi; echo 'GENERAL.STATE:60 (connecting (need authentication))' ;;
  *"device show wlan0") echo 'GENERAL.HWADDR:02:00:00:00:00:07'; echo GENERAL.CON-UUID:u-home; echo 'CAPABILITIES.SPEED:734 Mb/s'; echo 'IP4.ADDRESS[1]:192.0.2.7/24'; echo 'IP4.GATEWAY:192.0.2.1'; echo 'IP4.DNS[1]:192.0.2.1' ;;
  "-t -f UUID,TYPE connection show") echo u-home:802-11-wireless; echo u-cable:802-3-ethernet; [ -s "$HOME/made" ] && echo u-new:802-11-wireless ;;
  *"connection.uuid,802-11-wireless.ssid connection show"*) printf '%s\\n' connection.uuid:u-home '802-11-wireless.ssid:Home: Upstairs'
     [ -s "$HOME/made" ] && printf '%s\\n' '' connection.uuid:u-new "802-11-wireless.ssid:$(<"$HOME/made")" ;;
  *"connection show uuid u-home") printf '%s\\n' connection.type:802-11-wireless connection.autoconnect:yes ipv4.method:auto ipv4.addresses: ipv4.gateway: ipv4.dns: ipv4.ignore-auto-dns:no 802-11-wireless.mtu:auto ;;
  *"delete uuid u-new") : > "$HOME/made" ;;
  *"connection add"*) echo "$6" > "$HOME/made" ;;
  *"wifi list"*) printf '%s\\n' '*:80:WPA2:Home\\: Upstairs' ' :60:WPA2:Neighbours' ' :70:WPA2 WPA3:Neighbours' ' :50::Cafe' ' :40:WPA2 802.1X:Office' ' :90:WPA2:' ;;
  "--ask device wifi connect"*|"--ask connection up"*) read -r secret; echo "typed $secret" >> "$HOME/calls"; sleep 0.5
     [ -s "$HOME/made" ] || echo "$5" > "$HOME/made"
     [ "$secret" = qwq ] || { echo 'Error: Connection activation failed: Secrets were required, but not provided.' >&2; exit 4; } ;;
  "networking connectivity check") echo full ;;
esac''',
"bluetoothctl": '''
case "$*" in
  show) echo 'Controller 00:00:00:00:00:01 pretend [default]'; echo '	Powered: yes' ;;
  devices) echo 'Device 00:00:00:00:00:02 Gamepad'; echo 'Device 00:00:00:00:00:03 00-00-00-00-00-03'; echo 'Device 00:00:00:00:00:04 Headset' ;;
  "info 00:00:00:00:00:02") echo '	Paired: yes'; echo '	Connected: yes'; echo '	Battery Percentage: 0x50 (80)' ;;
  *" pair "*) echo 'Pairing successful' ;;
  *" connect "*) echo 'Connection successful' ;;
  "disconnect "*) echo 'Successful disconnected' ;;
esac''',
"timedatectl": '''
case "$*" in
  show*) echo Timezone=Europe/Amsterdam; echo NTP=yes ;;
  list-timezones) printf '%s\\n' Africa/Cairo CET Europe/Amsterdam Europe/London UTC ;;
  *"America"*) exit 1 ;;
esac''',
}
FORMAT = "%m/%d/%Y %I:%M %p"
READS = ("-f json", "-t -f", "show", "devices", "info ", "list-timezones")


# Everything here answers the way the real ones do; check that against the real one
# before changing it. Lists are escaped, "show" is not.
DOWN, UP = 40e6/8, 20e6/8       # bytes a second, over all connections together


class Meter:
    """Lets through so many bytes a second, whoever asks."""
    def __init__(self, rate):
        self.rate, self.free, self.lock = rate, 0.0, threading.Lock()

    def wait(self, size):
        with self.lock:
            self.free = max(self.free, time.monotonic()) + size / self.rate
            until = self.free
        time.sleep(max(0.0, until - time.monotonic()))


class SpeedServer(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *_):
        pass

    def answer(self, size):
        self.send_response(200)
        self.send_header("Content-Length", str(size))
        self.end_headers()

    def do_GET(self):
        if self.path == "/list":
            body = json.dumps(self.listed).encode()
            self.answer(len(body))
            self.wfile.write(body)
            return
        what = self.path.partition("?")[2]
        size = int(what[6:]) if what.startswith("bytes=") else 100 << 20 if what.startswith("ckSize=") else 0
        if size and self.path.startswith("/busy"):          # answers a ping, and that is all
            self.send_response(429)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        self.answer(size)
        try:
            while size > 0:
                self.down.wait(min(size, 16384))
                self.wfile.write(bytes(min(size, 16384)))
                size -= 16384
        except OSError:
            self.close_connection = True

    def do_POST(self):
        self.connection.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 65536)
        size = int(self.headers["Content-Length"])
        while size > 0:
            self.up.wait(16384)
            got = len(self.rfile.read(min(size, 16384)))
            if got == 0:
                self.close_connection = True
                return
            size -= got
        self.answer(0)


def udp_server(answer):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))

    def serve():
        while True:
            data, sender = s.recvfrom(2048)
            s.sendto(answer(data, sender), sender)
    threading.Thread(target=serve, daemon=True).start()
    return f"127.0.0.1:{s.getsockname()[1]}"


def stun(port):
    """Says it saw 192.0.2.9 with that port, the way STUN does."""
    cookie = bytes.fromhex("2112a442")
    seen = bytes(a ^ b for a, b in zip(port.to_bytes(2, "big"), cookie)) + bytes(a ^ b for a, b in zip(bytes([192, 0, 2, 9]), cookie))
    return lambda data, _: b"\x01\x01\x00\x0c" + data[4:20] + b"\x00\x20\x00\x08\x00\x01" + seen


def speed_server(listed, other):
    """One with a list of LibreSpeed servers, and the one to fall back on."""
    kind = type("Server", (SpeedServer,), {"down": Meter(DOWN), "up": Meter(UP)})
    http = ThreadingHTTPServer(("127.0.0.1", 0), kind)
    http.daemon_threads = True
    here = f"http://127.0.0.1:{http.server_port}"
    kind.listed = [{"name": "Pretend", "server": f"{here}{listed}", "dlURL": "garbage.php", "ulURL": "empty.php", "pingURL": "empty.php"},
                   {"name": "Gone", "server": "http://127.0.0.1:9/", "dlURL": "a", "ulURL": "b", "pingURL": "c"}, {"name": 5}, "junk"]
    threading.Thread(target=http.serve_forever, daemon=True).start()
    return {"PHOENIX_SPEED_LIST": f"{here}/list", "PHOENIX_SPEED_SERVER": here + other}


def pretend_internet():
    first, same, other = udp_server(stun(5000)), udp_server(stun(5000)), udp_server(stun(6000))
    router = udp_server(lambda *_: b"HTTP/1.1 200 OK\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n")
    here = {"PHOENIX_UPNP_ADDRESS": router, "PHOENIX_STUN_SERVERS": f"{first},{same}"}
    return here | speed_server("/good", "/busy"), here | speed_server("/busy/", ""), here | {
        "PHOENIX_SPEED_LIST": "http://127.0.0.1:9", "PHOENIX_SPEED_SERVER": "http://127.0.0.1:9", "PHOENIX_STUN_SERVERS": f"{first},{other}",
                         "PHOENIX_UPNP_ADDRESS": "127.0.0.1:9"}


INTERNET, REFUSING, NO_INTERNET = pretend_internet()


def run(box, name, steps, internet=NO_INTERNET):
    home = pathlib.Path(tempfile.mkdtemp(dir=box))
    for d in ("cfg/xmb-phoenix", "bin", "frames"):
        (home / d).mkdir(parents=True)
    for tool, body in TOOLS.items():
        (home / "bin" / tool).write_text(f'#!/bin/bash\necho "{tool} $*" >> "$HOME/calls"{body}\n')
        (home / "bin" / tool).chmod(0o755)
    (home / "cfg/xmb-phoenix/config.json").write_text(json.dumps({
        "friends": {"provider": "stub", "auto-signin": False, "socket": ""},
        "shell": {"background-type": "classic", "date-time-format": FORMAT}, "sound": {"background-music": False}}))
    (home / "layout.json").write_text('{"columns":[{"id":"settings","type":"settings"}]}')
    env = {k: v for k, v in os.environ.items() if k != "NIRI_SOCKET"} | {"PATH": str(home / "bin"), "LANG": "C.UTF-8", "HOME": str(home), "XDG_CONFIG_HOME": str(home / "cfg"),
           "XDG_CACHE_HOME": str(home / "cache"), "XDG_DATA_HOME": str(home / "data"),
           "PHOENIX_LAYOUT": str(home / "layout.json"), "PHOENIX_ASSET_DIR": str(BUILD / "share/xmb-phoenix"),
           "PHOENIX_LOCALE_DIR": str(BUILD / "locales"), "PHOENIX_NO_ART_DOWNLOAD": "1", "SDL_AUDIODRIVER": "dummy",
           "DREAMRENDER_HEADLESS": "1", "PHOENIX_WAVE_TIME": "8 15 12 60"} | internet
    if PICTURES:
        env |= {"DREAMRENDER_HEADLESS_OUTPUT_DIR": str(home / "frames"), "DREAMRENDER_HEADLESS_OUTPUT_QUALITY": "95"}
    size = ("1600", "900") if PICTURES else ("640", "360")
    with open(home / "log", "wb") as log:
        p = subprocess.Popen([str(BUILD / "xmb-phoenix.bin"), "--width", size[0], "--height", size[1]], cwd=BUILD, env=env,
                             stdin=subprocess.PIPE, stdout=log, stderr=log, text=True)
        try:
            time.sleep(2.5)
            for step in steps:
                if isinstance(step, (int, float)):
                    time.sleep(step)
                    continue
                p.stdin.write(f"keyboard down {KEYS[step]} 0\nkeyboard up {KEYS[step]} 0\n")
                p.stdin.flush()
                time.sleep(0.3)
            time.sleep(1)
            if PICTURES:
                shutil.copy(sorted((home / "frames").iterdir())[-2], PICTURES / f"{name.replace(' ', '-')}.jpg")
            p.stdin.write("quit\n")
            p.stdin.close()
            code = p.wait(15)
        except (BrokenPipeError, subprocess.TimeoutExpired):
            p.kill()
            code = p.wait() or "hung"
    calls = (home / "calls").read_text().splitlines() if (home / "calls").exists() else []
    now = json.loads((home / "cfg/xmb-phoenix/config.json").read_text())["shell"].get("date-time-format", FORMAT)
    calls += [] if now == FORMAT else [f"format {now}"]
    changed = [c for c in calls if not any(r in c for r in READS)]
    return code, changed, (home / "log").read_text(errors="replace").replace(str(home), "")


JOIN = "nmcli --ask device wifi connect"
WIFI = [*NETWORK, "ok", 1, "down", "down", "ok", 1.5]
FORGET = "nmcli connection delete uuid u-new"
KEY = ["ok", 0.5, "ok", 1]                      # Connect, and the keyboard opens
DNS = "ipv4.dns 192.0.2.1 ipv4.ignore-auto-dns yes ipv6.ignore-auto-dns yes"
EDIT = [*WIFI, "ok", 0.5, "down", "ok", 1]
MODIFY, AGAIN = "nmcli connection modify uuid u-home", "nmcli connection up uuid u-home"
LOOK = "bluetoothctl --timeout 8 scan on"
CASES = {
    # Each: what to press, and what the tools must have been asked, exactly
    "output device": ([*SOUND, "ok", 1, "ok", 0.5, "down", "ok"], ["pactl set-default-sink head"]),
    "volume": ([*SOUND, "ok", 1, "down", "ok", 0.5, "down", "down", "ok"],
               ["pactl set-sink-mute @DEFAULT_SINK@ 0", "pactl set-sink-volume @DEFAULT_SINK@ 50%"]),
    "status": ([*NETWORK, "ok", 1, "ok", 1], []),
    "wifi off": ([*NETWORK, "ok", 1, "down", "ok", 0.5, "up", "ok"], ["nmcli radio wifi off"]),
    "networks": (WIFI, []),
    "what can be done": ([*WIFI, "ok", 0.5], []),
    # The caret starts on q, with w to its right
    "wrong key": ([*WIFI, "down", *KEY, "ok", "right", "ok", "done", 1.5], [f"{JOIN} Neighbours", "typed qw", FORGET]),
    "try again": ([*WIFI, "down", *KEY, "ok", "right", "ok", "done", 1.5, "ok", 1, "ok", "done", 1.5],
                  [f"{JOIN} Neighbours", "typed qw", FORGET, f"{JOIN} Neighbours", "typed qwq"]),
    "hidden network": ([*WIFI, "down", "down", "down", "down", "ok", 1, "ok", "done", 1, "ok", 0.5, "ok", 1, "ok", "done", 1.5],
                       [f"{JOIN} q hidden yes", "typed q", FORGET]),
    "open network": ([*WIFI, "down", "down", *KEY], ["nmcli device wifi connect Cafe"]),
    "work network": ([*WIFI, "down", "down", "down", "ok", 1], []),
    "forget needs a yes": ([*WIFI, "ok", 0.5, "down", "down", "ok", 0.8, "ok"], []),
    "edit dns": ([*EDIT, "down", "ok", 0.5, "down", "ok", 0.5, *["down"]*5, "ok", 1.5], [f"{MODIFY} {DNS}", AGAIN]),
    "edit address": ([*EDIT, "ok", 0.5, "down", "ok", 0.5, *["down"]*9, "ok", 1.5],
                     [f"{MODIFY} ipv4.addresses 192.0.2.7/24 ipv4.gateway 192.0.2.1 ipv4.method manual {DNS}", AGAIN]),
    "edit page": ([*EDIT, "ok", 0.5, "down", "ok", 1], []),
    "edit nothing": ([*EDIT, *["down"]*4, "ok", 1.5], []),
    "join with manual": ([*WIFI, "down", "ok", 0.5, "down", "ok", 1, "down", "ok", 0.5, "down", "ok", 0.5, *["down"]*5, "ok", 1,
                          "ok", "right", "ok", "left", "ok", "done", 2],
                         ["nmcli connection add type wifi con-name Neighbours ssid Neighbours connection.autoconnect no"
                          f" 802-11-wireless-security.key-mgmt wpa-psk {DNS}",
                          "nmcli --ask connection up uuid u-new", "typed qwq", "nmcli connection modify uuid u-new connection.autoconnect yes"]),
    "time format": ([*CLOCK, "ok", 1, "down", "down", "down", "ok", 0.5, "down", "ok"], ["format %m/%d/%Y %H:%M"]),
    "date format": ([*CLOCK, "ok", 1, "down", "down", "ok", 0.8], []),
    "connection test": ([*NETWORK, "ok", 1, "down", "down", "down", "ok", 15.5], []),
    "server refuses": ([*NETWORK, "ok", 1, "down", "down", "down", "ok", 15.5], []),
    "no internet": ([*NETWORK, "ok", 1, "down", "down", "down", "ok", 5], ["nmcli networking connectivity check"]),
    "bluetooth list": ([*ACCESSORY, "ok", 1, "ok", 1.5], [LOOK]),
    "bluetooth register": ([*ACCESSORY, "ok", 1, "ok", 1.5, "down", "ok", 0.5, "ok", 1.5],
                       [LOOK, "bluetoothctl --agent NoInputNoOutput --timeout 20 pair 00:00:00:00:00:04",
                        "bluetoothctl trust 00:00:00:00:00:04", "bluetoothctl --timeout 15 connect 00:00:00:00:00:04"]),
    "time zone": ([*CLOCK, "ok", 1, "ok", 1, "ok", 0.5, "down", "ok", 1], ["timedatectl set-timezone Europe/London"]),
}


def tested(name, log):
    """What the connection test found, against what the pretend Internet is."""
    found = re.search(r"Connection test: Internet (\w+), \d+ ms, down ([\d.]+) Mbps, up ([\d.]+) Mbps, NAT type (\d), UPnP (\w+)", log)
    if name not in ("connection test", "server refuses", "no internet"):
        return True
    if not found:
        return False
    reached, down, up, nat, upnp = found.groups()
    print(f"      Internet {reached}, down {down} of 40, up {up} of 20, NAT type {nat}, UPnP {upnp}")
    if name == "no internet":
        return (reached, nat, upnp) == ("false", "3", "false")
    return (reached, nat, upnp) == ("true", "2", "true") and abs(float(down) - 40) < 4 and abs(float(up) - 20) < 2


def main():
    box = tempfile.mkdtemp(prefix="phoenix-settings-", dir=os.environ.get("TMPDIR"))
    if PICTURES:
        PICTURES.mkdir(parents=True, exist_ok=True)
    failed = 0
    with ThreadPoolExecutor(6) as pool:
        for name, (code, changed, log) in zip(CASES, pool.map(lambda c: run(box, c[0], c[1][0], {"connection test": INTERNET, "server refuses": REFUSING}.get(c[0], NO_INTERNET)), CASES.items())):
            good = tested(name, log) and code == 0 and changed == CASES[name][1]
            print(("ok    " if good else "FAIL  ") + name)
            if not good:
                failed += 1
                print(f"      exit {code} {log[-250:] if code else ''}\n      asked  {changed}\n      wanted {CASES[name][1]}")
            if re.search(r"\bqwq?\b", log):
                failed += 1
                print("FAIL  the password is in the log")
    shutil.rmtree(box)
    sys.exit(1 if failed else 0)


main()
