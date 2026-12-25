#!/usr/bin/env bash
# Record what the XMB actually plays for each UI event.
#
# Four sound ids in system_plugin.rco share one byte-identical waveform
# (snd_cursor / snd_decide / snd_category_decide / snd_option). Either the
# console really does make one noise for all four, or vsh varies pitch or gain
# at playback. The RCO format has no field for it, so the only cheap way to
# settle it is to listen: drive each event in turn and compare the recordings.
#
# Stops the emulator by pid, never by process group (CLAUDE.md rule 7).
set -eu

OUT=${1:-${XMB_RIG:-$HOME/rpcs3-xmb}/probe/sound}
RPCS3=${XMB_RIG:-$HOME/rpcs3-xmb}/rpcs3.AppImage
VSH=$HOME/.config/rpcs3/dev_flash/vsh/module/vsh.self
export YDOTOOL_SOCKET=/run/ydotoold/socket
mkdir -p "$OUT"

KEY_RIGHT=106 KEY_LEFT=105 KEY_UP=103 KEY_DOWN=108
KEY_X=45 KEY_C=46 KEY_V=47 KEY_BACKSPACE=14      # Cross, Circle, Square(V)
# Triangle is not bound by default in RPCS3's keyboard map; Options is reached
# with Triangle, so it is probed via the pad's default binding if present.

stop() {
    local pid=$1
    [ -z "${pid:-}" ] && return 0
    [ "$pid" -le 1 ] && return 0
    [ "$pid" = "$$" ] && return 0
    kill -TERM "$pid" 2>/dev/null || true
    for _ in $(seq 30); do kill -0 "$pid" 2>/dev/null || return 0; sleep 0.25; done
    kill -KILL "$pid" 2>/dev/null || true
}

"$RPCS3" --no-gui "$VSH" > ${XMB_RIG:-$HOME/rpcs3-xmb}/sound-probe.log 2>&1 &
PID=$!
REC=""
trap 'stop "${REC:-}"; stop "$PID"' EXIT INT TERM

for _ in $(seq 90); do
    sleep 1
    WID=$(niri msg --json windows | python3 -c '
import json,sys
for w in json.load(sys.stdin):
    if w["app_id"]=="rpcs3" and "vsh.self" in (w["title"] or ""):
        print(w["id"]); break' 2>/dev/null || true)
    [ -n "${WID:-}" ] && break
done
[ -z "${WID:-}" ] && { echo "no emulation window" >&2; exit 1; }
niri msg action focus-window --id "$WID" >/dev/null 2>&1 || true
sleep 30
ydotool key ${KEY_BACKSPACE}:1 ${KEY_BACKSPACE}:0 || true   # PS button
sleep 3

# Record the default sink's monitor: RPCS3 is the only thing making noise.
MON=$(pactl get-default-sink).monitor
parecord --device="$MON" --file-format=wav --rate=48000 --channels=2 \
         "$OUT/session.wav" &
REC=$!
sleep 2

mark() { echo "$(date +%s.%N) $1" >> "$OUT/marks.txt"; }
: > "$OUT/marks.txt"

tap() { ydotool key "$1:1" "$1:0"; }

# Silence, then each event with a wide gap so segments are unambiguous.
sleep 2
for i in 1 2 3; do mark "cursor_right"; tap $KEY_RIGHT; sleep 1.6; done
for i in 1 2 3; do mark "cursor_left";  tap $KEY_LEFT;  sleep 1.6; done
for i in 1 2;   do mark "cursor_down";  tap $KEY_DOWN;  sleep 1.6; done
for i in 1 2;   do mark "cursor_up";    tap $KEY_UP;    sleep 1.6; done
mark "decide_cross";  tap $KEY_X;  sleep 2.2
mark "cancel_circle"; tap $KEY_C;  sleep 2.2
mark "decide_cross2"; tap $KEY_X;  sleep 2.2
mark "cancel_circle2";tap $KEY_C;  sleep 2.2
sleep 1

stop "$REC"; REC=""
sleep 1
ls -la "$OUT"
