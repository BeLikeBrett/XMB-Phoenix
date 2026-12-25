#!/usr/bin/env bash
# Boot vsh.self in RPCS3, wait for the crossbar, grab a frame, stop the emulator.
#
#   probe.sh <output.png> [settle-seconds]
#
# Safety, per CLAUDE.md rule 7: the emulator is stopped by *pid*, never by
# process group and never with `pkill -f rpcs3` — under a systemd user session
# the compositor, the bar and every terminal share one process group, and
# `pkill -f rpcs3` also matches the shell running it.
set -eu

OUT=$1
SETTLE=${2:-75}
RPCS3=${XMB_RIG:-$HOME/rpcs3-xmb}/rpcs3.AppImage
VSH=$HOME/.config/rpcs3/dev_flash/vsh/module/vsh.self
LOG=${XMB_RIG:-$HOME/rpcs3-xmb}/probe-last.log

stop_emulator() {
    local pid=$1
    [ -n "$pid" ] || return 0
    # Refuse pid 1, ourselves, and any ancestor of ourselves.
    [ "$pid" -le 1 ] && return 0
    [ "$pid" = "$$" ] && return 0
    local p=$$
    while [ "$p" -gt 1 ]; do
        [ "$p" = "$pid" ] && { echo "refusing to kill an ancestor" >&2; return 0; }
        p=$(ps -o ppid= -p "$p" 2>/dev/null | tr -d ' ') || break
        [ -z "$p" ] && break
    done
    kill -TERM "$pid" 2>/dev/null || true
    for _ in $(seq 40); do kill -0 "$pid" 2>/dev/null || return 0; sleep 0.25; done
    kill -KILL "$pid" 2>/dev/null || true
}

"$RPCS3" --no-gui "$VSH" > "$LOG" 2>&1 &
PID=$!
trap 'stop_emulator "$PID"' EXIT INT TERM

# Wait for the emulation window, then for the crossbar to actually be drawn.
WID=""
for _ in $(seq "$SETTLE"); do
    sleep 1
    WID=$(niri msg --json windows | python3 -c '
import json,sys
for w in json.load(sys.stdin):
    if w["app_id"]=="rpcs3" and "vsh.self" in (w["title"] or ""):
        print(w["id"]); break
' 2>/dev/null || true)
    [ -n "$WID" ] && break
done
if [ -z "$WID" ]; then
    echo "no vsh.self emulation window after ${SETTLE}s" >&2
    tail -5 "$LOG" >&2
    exit 1
fi

niri msg action focus-window --id "$WID" >/dev/null 2>&1 || true

# Killing the emulator to end a run leaves the console believing its database
# needs rebuilding, so every subsequent boot stops on a modal:
#   "The database on the system storage will be rebuilt."  [OK]   X Enter
# Dismiss it. Enter is harmless if no dialog is up -- it opens the selected
# column, which is the state the reference capture was taken in anyway.
# RPCS3's default keyboard->pad map (Input/keyboard_pad_handler.cpp) is
#   Cross = X (45)   Circle = C (46)   PS = Backspace (14)
#   Start = Return   Select = Space    D-pad = arrows
# Not Enter -- Enter is Start. Press PS first, because the XMB asks for it
# before it will accept anything else from a pad it has not seen.
export YDOTOOL_SOCKET=/run/ydotoold/socket
sleep 25
niri msg action focus-window --id "$WID" >/dev/null 2>&1 || true
ydotool key 14:1 14:0 2>/dev/null || true      # PS button
sleep 2
ydotool key 45:1 45:0 2>/dev/null || true      # Cross -> dismiss the dialog
sleep 3

# Boot runs: black -> PHOTOSENSITIVE EPILEPSY notice -> "PS3" splash -> XMB.
# A non-black frame is therefore NOT enough; the splash passes a luma test and
# looks nothing like the crossbar. Wait until several icon-shaped blobs appear
# in the crossbar band, which only the XMB produces.
for _ in $(seq 90); do
    sleep 1
    grim -o DP-1 "$OUT" 2>/dev/null || continue
    if python3 -c "
import sys
import numpy as np
from PIL import Image
im = Image.open('$OUT').convert('RGB')
im = im.resize((round(im.size[0]*720/im.size[1]), 720), Image.LANCZOS)
a = np.asarray(im).astype(float)
d = np.abs(a - np.median(a, axis=1, keepdims=True)).mean(axis=2)
col = d[140:190].max(axis=0)
if col.max() <= 0: sys.exit(1)
m = col > col.max()*0.18
runs, s, n = 0, None, 0
for i, v in enumerate(m):
    if v and s is None: s = i
    elif not v and s is not None:
        if i - s >= 10: n += 1
        s = None
sys.exit(0 if n >= 5 else 1)" 2>/dev/null; then
        echo "captured $OUT (window $WID)"
        exit 0
    fi
done
echo "crossbar never appeared" >&2
exit 1
