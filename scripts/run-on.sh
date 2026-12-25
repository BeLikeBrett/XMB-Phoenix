#!/usr/bin/env bash
# XMB Phoenix — launch the shell fullscreen on a chosen monitor.
#
# The catch this solves: under SDL's default X11/XWayland path every monitor is
# one X screen, so a fullscreen window grabs the *primary's* resolution and a
# 1080p second monitor shows a cropped 1440p frame. Forcing the native Wayland
# driver makes --display select the real output and fullscreen take that
# monitor's own mode.
#
# Usage:
#   scripts/run-on.sh            # DP-2 by default (the second monitor)
#   scripts/run-on.sh DP-1       # by connector name
#   scripts/run-on.sh 0          # by SDL display index
#
# Any further args pass straight through to xmb-phoenix.bin.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
bin="$here/build/dev/xmb-phoenix.bin"
[[ -x "$bin" ]] || { echo "build first: cmake --build --preset dev" >&2; exit 1; }

target="${1:-DP-2}"
shift || true

# Resolve a connector name (DP-2) to an SDL display index by asking the
# compositor for output order; a bare number is taken as the index as-is.
if [[ "$target" =~ ^[0-9]+$ ]]; then
    index="$target"
else
    index="$(niri msg -j outputs 2>/dev/null | python3 -c "
import json,sys
outs=json.load(sys.stdin)
# niri keys by connector; SDL orders displays the same way niri lists them.
names=sorted(outs.keys())
name='$target'
print(names.index(name) if name in names else 0)
" 2>/dev/null || echo 0)"
fi

export PHOENIX_ASSET_DIR="$here/build/dev/share/xmb-phoenix"
export PHOENIX_LOCALE_DIR="$here/build/dev/locales"
export PHOENIX_CONFIG="${PHOENIX_CONFIG:-$HOME/.config/xmb-phoenix/config.json}"
export SDL_VIDEODRIVER=wayland

echo "opening XMB Phoenix on $target (SDL display $index)"
exec "$bin" --display "$index" "$@"
