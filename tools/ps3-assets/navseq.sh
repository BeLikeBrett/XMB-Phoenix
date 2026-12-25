#!/usr/bin/env bash
# Pin the crossbar at the far left, then capture a frame after each RIGHT.
set -eu
OUTDIR=$1; N=${2:-5}
RPCS3=${XMB_RIG:-$HOME/rpcs3-xmb}/rpcs3.AppImage
VSH=$HOME/.config/rpcs3/dev_flash/vsh/module/vsh.self
export YDOTOOL_SOCKET=/run/ydotoold/socket
mkdir -p "$OUTDIR"
stop(){ local p=$1; [ -z "${p:-}" ]&&return 0; [ "$p" -le 1 ]&&return 0; [ "$p" = "$$" ]&&return 0
  kill -TERM "$p" 2>/dev/null||true; for _ in $(seq 30); do kill -0 "$p" 2>/dev/null||return 0; sleep .25; done
  kill -KILL "$p" 2>/dev/null||true; }
"$RPCS3" --no-gui "$VSH" >${XMB_RIG:-$HOME/rpcs3-xmb}/navseq.log 2>&1 & PID=$!
trap 'stop "$PID"' EXIT INT TERM
for _ in $(seq 90); do sleep 1
  WID=$(niri msg --json windows | python3 -c 'import json,sys
for w in json.load(sys.stdin):
    if w["app_id"]=="rpcs3" and "vsh.self" in (w["title"] or ""): print(w["id"]); break' 2>/dev/null||true)
  [ -n "${WID:-}" ] && break; done
niri msg action focus-window --id "$WID" >/dev/null 2>&1||true
sleep 25; ydotool key 14:1 14:0||true; sleep 2; ydotool key 45:1 45:0||true; sleep 8
niri msg action focus-window --id "$WID" >/dev/null 2>&1||true
for _ in $(seq 12); do ydotool key 105:1 105:0; sleep 0.5; done   # pin left
sleep 2.5; grim -o DP-1 "$OUTDIR/col00.png"
for i in $(seq 1 "$N"); do
  ydotool key 106:1 106:0; sleep 2.0
  grim -o DP-1 "$(printf '%s/col%02d.png' "$OUTDIR" "$i")"
done
echo "captured $((N+1)) columns into $OUTDIR"
