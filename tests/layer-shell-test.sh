#!/bin/sh
# Proves the wlr-layer-shell surface backend on the live Niri session.
#
# The shell takes over an entire output for the duration, so the run is
# bounded, the surface never asks for keyboard focus unless told to, and the
# app is stopped by its own pid — never by process group (CLAUDE.md rule 7).
# --dry-run prints exactly what would happen and touches nothing.
set -eu

ROOT_DIR=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)

PRESET=${PHOENIX_CMAKE_PRESET:-dev}
BUILD_DIR=${PHOENIX_BUILD_DIR:-"$ROOT_DIR/build/$PRESET"}
SECONDS_TO_RUN=8
LAYER=overlay
OUTPUT=
INGAME=0
KEYBOARD=none
DRY_RUN=0

usage() {
    cat <<EOF
Usage: $0 [options]
  --output NAME     wl_output to appear on (e.g. DP-1). Default: compositor's choice
  --layer NAME      background | bottom | top | overlay (default: overlay)
  --keyboard MODE   none | on-demand | exclusive (default: none)
  --ingame          in-game overlay mode: transparent dimmed clear, no wave
  --seconds N       how long to hold the surface up (default: $SECONDS_TO_RUN)
  --dry-run         print the plan and exit
EOF
}

while [ $# -gt 0 ]; do
    case $1 in
        --output) OUTPUT=$2; shift 2 ;;
        --layer) LAYER=$2; shift 2 ;;
        --keyboard) KEYBOARD=$2; shift 2 ;;
        --seconds) SECONDS_TO_RUN=$2; shift 2 ;;
        --ingame) INGAME=1; shift ;;
        --dry-run) DRY_RUN=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

APP=${PHOENIX_LAYER_TEST_APP:-"$BUILD_DIR/xmb-phoenix.bin"}
OUT_DIR=${PHOENIX_LAYER_TEST_OUT_DIR:-$(mktemp -d "${TMPDIR:-/tmp}/xmb-phoenix-layer-shell.XXXXXX")}
mkdir -p "$OUT_DIR"
LOG="$OUT_DIR/xmb-phoenix.log"
SHOT="$OUT_DIR/screen.png"

set -- --layer-shell --layer "$LAYER" --layer-keyboard "$KEYBOARD"
[ -n "$OUTPUT" ] && set -- "$@" --layer-output "$OUTPUT"
[ "$INGAME" -eq 1 ] && set -- "$@" --ingame

echo "Plan:"
echo "  binary:      $APP"
echo "  arguments:   $*"
echo "  duration:    ${SECONDS_TO_RUN}s, then SIGTERM to that pid only"
echo "  covers:      ${OUTPUT:-the focused output} entirely, above every window"
echo "  keyboard:    $KEYBOARD"
echo "  evidence:    $OUT_DIR"
if [ "$DRY_RUN" -eq 1 ]; then
    echo "Dry run: nothing was started."
    exit 0
fi

for tool in niri grim python3; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing required tool: $tool" >&2; exit 1; }
done
[ -x "$APP" ] || { echo "No executable at $APP; build the $PRESET preset first." >&2; exit 1; }
[ -n "${WAYLAND_DISPLAY:-}" ] || { echo "WAYLAND_DISPLAY is not set." >&2; exit 1; }

export PHOENIX_ASSET_DIR=${PHOENIX_ASSET_DIR:-"$BUILD_DIR/share/xmb-phoenix"}
export PHOENIX_LOCALE_DIR=${PHOENIX_LOCALE_DIR:-"$BUILD_DIR/locales"}

NIRI_PID=$(pgrep -x niri | head -n 1 || true)

APP_PID=
cleanup() {
    if [ -n "$APP_PID" ] && kill -0 "$APP_PID" 2>/dev/null; then
        kill -TERM "$APP_PID" 2>/dev/null || true
        wait "$APP_PID" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

"$APP" "$@" >"$LOG" 2>&1 &
APP_PID=$!
echo "Started XMB Phoenix as pid $APP_PID"

FOUND=0
i=0
while [ "$i" -lt 20 ]; do
    if ! kill -0 "$APP_PID" 2>/dev/null; then
        echo "XMB Phoenix exited before its surface appeared:" >&2
        tail -n 30 "$LOG" >&2
        exit 1
    fi
    if niri msg -j layers | python3 -c '
import json, sys
want_layer = sys.argv[1].capitalize()
want_output = sys.argv[2]
for surface in json.load(sys.stdin):
    if surface["namespace"] != "xmb-phoenix":
        continue
    if surface["layer"] != want_layer:
        continue
    if want_output and surface["output"] != want_output:
        continue
    print("Surface on the {} layer of {} (keyboard: {})".format(
        surface["layer"], surface["output"], surface["keyboard_interactivity"]))
    sys.exit(0)
sys.exit(1)
' "$LAYER" "$OUTPUT"; then
        FOUND=1
        break
    fi
    i=$((i + 1))
    sleep 1
done

if [ "$FOUND" -ne 1 ]; then
    echo "No xmb-phoenix layer surface on the $LAYER layer after ${i}s." >&2
    tail -n 30 "$LOG" >&2
    exit 1
fi

sleep "$SECONDS_TO_RUN"
if [ -n "$OUTPUT" ]; then
    grim -o "$OUTPUT" "$SHOT"
else
    grim "$SHOT"
fi
echo "Captured $SHOT"

kill -TERM "$APP_PID"
i=0
while kill -0 "$APP_PID" 2>/dev/null && [ "$i" -lt 10 ]; do
    i=$((i + 1))
    sleep 1
done
if kill -0 "$APP_PID" 2>/dev/null; then
    echo "XMB Phoenix ignored SIGTERM after ${i}s." >&2
    exit 1
fi
APP_PID=
echo "XMB Phoenix exited on SIGTERM"

if [ -n "$NIRI_PID" ] && ! kill -0 "$NIRI_PID" 2>/dev/null; then
    echo "niri (pid $NIRI_PID) is gone — the session did not survive." >&2
    exit 1
fi

grep -E "layer surface|Swapchain of format" "$LOG" || true
grep -E "FPS" "$LOG" | tail -n 1 || true
echo "Evidence in $OUT_DIR"
echo "M4 layer-shell test passed: surface on the $LAYER layer, clean exit, niri intact"
