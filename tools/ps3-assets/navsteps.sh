#!/usr/bin/env bash
# Boot, pin the crossbar left, then run a key list capturing a frame after each.
#   navsteps.sh <outdir> "<keycode> <keycode> ..."
set -eu
OUTDIR=$1; KEYS=$2
RPCS3=${XMB_RIG:-$HOME/rpcs3-xmb}/rpcs3.AppImage
VSH=$HOME/.config/rpcs3/dev_flash/vsh/module/vsh.self
export YDOTOOL_SOCKET=/run/ydotoold/socket
mkdir -p "$OUTDIR"
stop(){ local p=$1; [ -z "${p:-}" ]&&return 0; [ "$p" -le 1 ]&&return 0; [ "$p" = "$$" ]&&return 0
  kill -TERM "$p" 2>/dev/null||true; for _ in $(seq 30); do kill -0 "$p" 2>/dev/null||return 0; sleep .25; done
  kill -KILL "$p" 2>/dev/null||true; }
"$RPCS3" --no-gui "$VSH" >${XMB_RIG:-$HOME/rpcs3-xmb}/navsteps.log 2>&1 & PID=$!
trap 'stop "$PID"' EXIT INT TERM
for _ in $(seq 90); do sleep 1
  WID=$(niri msg --json windows | python3 -c 'import json,sys
for w in json.load(sys.stdin):
    if w["app_id"]=="rpcs3" and "vsh.self" in (w["title"] or ""): print(w["id"]); break' 2>/dev/null||true)
  [ -n "${WID:-}" ] && break; done
niri msg action focus-window --id "$WID" >/dev/null 2>&1||true
sleep 25; ydotool key 14:1 14:0||true; sleep 2; ydotool key 45:1 45:0||true; sleep 8
niri msg action focus-window --id "$WID" >/dev/null 2>&1||true
for _ in $(seq 12); do ydotool key 105:1 105:0; sleep 0.5; done
sleep 2.5
i=0; grim -o DP-1 "$(printf '%s/s%02d.png' "$OUTDIR" $i)"
for k in $KEYS; do
  i=$((i+1)); ydotool key "$k:1" "$k:0"; sleep 2.2
  grim -o DP-1 "$(printf '%s/s%02d.png' "$OUTDIR" $i)"
done
echo "captured $((i+1)) frames"
