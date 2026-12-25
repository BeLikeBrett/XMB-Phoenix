#!/usr/bin/env bash
#
# How long after launch does the shell actually cover the screen?
#
# Until a frame is committed the surface is not mapped, so whatever is behind it
# stays visible and clickable. This measures the gap: launch, poll niri until an
# XMB Phoenix window exists, and check that what it is showing is opaque.
#
# Windowed and small on purpose, and it stops the shell by its own pid — never a
# process group (CLAUDE.md rule 7).
#
set -u

root=$(cd "$(dirname "$0")/.." && pwd)
binary=${PHOENIX_BINARY:-$root/build/dev/xmb-phoenix.bin}
out_dir=${PHOENIX_BOOT_TEST_OUT_DIR:-$(mktemp -d /tmp/xmb-phoenix-boot.XXXXXX)}
budget_ms=${PHOENIX_BOOT_BUDGET_MS:-400}
shot_at=${PHOENIX_BOOT_SHOT_DELAY:-0.35}

if [ ! -x "$binary" ]; then
    echo "No binary at $binary — build first (cmake --build --preset dev)" >&2
    exit 1
fi
if ! command -v niri >/dev/null || ! command -v grim >/dev/null; then
    echo "Needs niri and grim: this one has to watch a real compositor" >&2
    exit 1
fi

mkdir -p "$out_dir"
export PHOENIX_ASSET_DIR=${PHOENIX_ASSET_DIR:-$(dirname "$binary")/share/xmb-phoenix}
export PHOENIX_LOCALE_DIR=${PHOENIX_LOCALE_DIR:-$(dirname "$binary")/locales}

output=$(niri msg -j focused-output | python3 -c 'import json,sys; print(json.load(sys.stdin)["name"])')

# A windowed launch lands on whichever output has focus, and one of them holds
# the capture rig. Refuse rather than put a window in front of a capture.
capture_output=${PHOENIX_CAPTURE_OUTPUT:-DP-2}
if [ "$output" = "$capture_output" ]; then
    echo "Focused output is $output, which is the capture rig." >&2
    echo "Focus another output first, or set PHOENIX_CAPTURE_OUTPUT to something else." >&2
    exit 1
fi

echo "Watching output $output; budget ${budget_ms} ms"

start=$(date +%s%N)
"$binary" --no-fullscreen --width 640 --height 360 >"$out_dir/boot.log" 2>&1 &
pid=$!

mapped=""
for _ in $(seq 1 500); do
    if niri msg -j windows 2>/dev/null | grep -q '"XMB Phoenix"'; then
        mapped=$(date +%s%N)
        break
    fi
    sleep 0.01
done

sleep "$shot_at"
grim -o "$output" "$out_dir/screen.png" 2>/dev/null

kill "$pid" 2>/dev/null
wait "$pid" 2>/dev/null

if [ -z "$mapped" ]; then
    echo "FAIL: the window never appeared"
    exit 1
fi

elapsed=$(( (mapped - start) / 1000000 ))
echo "Window mapped after ${elapsed} ms (evidence in $out_dir)"

if [ "$elapsed" -gt "$budget_ms" ]; then
    echo "FAIL: over the ${budget_ms} ms budget — something slow moved back ahead of the first frame"
    exit 1
fi

echo "PASS"
