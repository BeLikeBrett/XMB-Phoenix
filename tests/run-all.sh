#!/bin/bash
# Runs every test that needs no real desktop, account or game, six at a time.
#   tests/run-all.sh [build folder]        default: build/dev
# Left out: layer-shell-test.sh and boot-latency-test.sh open a window on the
# live desktop, and real-steam-test.sh starts a real game.
set -uo pipefail
cd "$(dirname "$0")/.."
export PHOENIX_BUILD_DIR=$(realpath "${1:-build/dev}")
logs=$(mktemp -d "${TMPDIR:-/tmp}/xmb-phoenix-tests.XXXXXX")
run() {
    local name=$1 start=$SECONDS; shift
    if "$@" >"$logs/$name.log" 2>&1; then echo "pass  $name  $((SECONDS-start)) s"
    else echo "FAIL  $name  $logs/$name.log"; return 1; fi
}
jobs=(                          # the longest first
    "settings python3 tests/settings-test.py $PHOENIX_BUILD_DIR"
    "osk-layout python3 tests/osk-layout-test.py"
    "album python3 tests/album-test.py"
    "disc python3 tests/disc-test.py"
    "game-boot python3 tests/game-boot-test.py"
    "media-columns python3 tests/media-columns-test.py"
    "overlay python3 tests/overlay-test.py"
    "steam python3 tests/steam-test.py"
    "player python3 tests/player-test.py"
    "pointer python3 tests/pointer-test.py $PHOENIX_BUILD_DIR"
    "startup python3 tests/startup-test.py $PHOENIX_BUILD_DIR"
    "wave python3 tests/wave-test.py $PHOENIX_BUILD_DIR"
    "browser python3 tests/browser-test.py $PHOENIX_BUILD_DIR"
    "transition python3 tests/transition-test.py $PHOENIX_BUILD_DIR"
    "files-shrink bash tests/files-menu-shrink-test.sh"
    "friends python3 tools/discord-friends/selftest.py"
    "quit-safety bash tests/session-quit-safety-test.sh"
)
export -f run; export logs
printf '%s\n' "${jobs[@]}" | xargs -P 6 -I{} bash -c 'set -- {}; run "$@"' && echo "all passed" && rm -rf "$logs"
