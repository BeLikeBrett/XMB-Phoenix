#!/bin/bash
#
# Regression test for the "Quit game logs you out" bug (2026-08-11).
#
# The bug: session::quit_current() used to kill the game's *process group*.
# Under a systemd user session the compositor, the bar, the terminals and any
# Steam-launched game all share one process group, so quitting a game sent
# SIGTERM to the whole desktop. The author's niri session died exactly this way while
# testing M3 against Overwatch 2.
#
# This test recreates that shape without endangering the real session:
#
#   a process group containing
#     - a BYSTANDER whose cwd is outside the install dir  (stands in for niri)
#     - the GAME whose cwd is inside the install dir
#
# The game is started *before* the shell runs and the stub `steam` merely exits,
# which is precisely how real Steam behaves: `steam -applaunch` hands off to the
# already-running client and the game is found by scanning /proc.
#
# PASS  = game killed, bystander still alive.
# FAIL  = bystander died -> the group kill is back, and so is the logout bug.
#
set -uo pipefail

ROOT_DIR=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
BUILD_DIR=${PHOENIX_BUILD_DIR:-$ROOT_DIR/build/dev}
BIN="$BUILD_DIR/xmb-phoenix.bin"

if [ ! -x "$BIN" ]; then
    echo "no xmb-phoenix.bin at $BIN — build the dev preset first" >&2
    exit 1
fi

SANDBOX=$(mktemp -d "${TMPDIR:-/tmp}/xmb-phoenix-quit-safety.XXXXXX")
GROUP_PID=""

cleanup() {
    # Kill our own scaffolding by group; safe because we created that group.
    [ -n "$GROUP_PID" ] && kill -TERM -- "-$GROUP_PID" 2>/dev/null
    [ -n "${TERMINAL_PID:-}" ] && kill "$TERMINAL_PID" 2>/dev/null
    [ -n "${SCRIPT_PID:-}" ] && kill "$SCRIPT_PID" 2>/dev/null
    rm -rf "$SANDBOX"
}
trap cleanup EXIT

STEAM_ROOT="$SANDBOX/.steam/steam"
APPS="$STEAM_ROOT/steamapps"
INSTALL_DIR="$APPS/common/FakeGame"
mkdir -p "$INSTALL_DIR" "$SANDBOX/bin" "$SANDBOX/outside"

cat > "$APPS/libraryfolders.vdf" <<EOF
"libraryfolders"
{
	"0"
	{
		"path"		"$STEAM_ROOT"
		"apps"
		{
			"999999"		"1000"
		}
	}
}
EOF

cat > "$APPS/appmanifest_999999.acf" <<'EOF'
"AppState"
{
	"appid"		"999999"
	"name"		"Fake Game"
	"installdir"		"FakeGame"
	"StateFlags"		"4"
	"LastPlayed"		"0"
}
EOF

# Stub steam: hands off and exits immediately, exactly like the real client.
cat > "$SANDBOX/bin/steam" <<'EOF'
#!/bin/sh
echo "stub steam invoked: $*" >> "$XDG_RUNTIME_SANDBOX/steam-invocations.log"
exit 0
EOF
chmod +x "$SANDBOX/bin/steam"

# --- Build the dangerous process group -------------------------------------
#
# setsid gives the shell its own session and process group. Job control is off
# in a non-interactive shell, so both background children inherit that single
# pgid -- the same trap the real session falls into.
#
setsid bash -c "
    cd '$SANDBOX/outside' && exec sleep 900 &
    echo \$! > '$SANDBOX/bystander.pid'
    cd '$INSTALL_DIR' && exec sleep 900 &
    echo \$! > '$SANDBOX/game.pid'
    echo \$\$ > '$SANDBOX/group.pid'
    wait
" >/dev/null 2>&1 &

# Wait for the scaffolding to report its pids.
for _ in $(seq 1 50); do
    [ -s "$SANDBOX/game.pid" ] && [ -s "$SANDBOX/bystander.pid" ] && [ -s "$SANDBOX/group.pid" ] && break
    sleep 0.1
done

GAME_PID=$(cat "$SANDBOX/game.pid" 2>/dev/null)
BYSTANDER_PID=$(cat "$SANDBOX/bystander.pid" 2>/dev/null)
GROUP_PID=$(cat "$SANDBOX/group.pid" 2>/dev/null)

if [ -z "$GAME_PID" ] || [ -z "$BYSTANDER_PID" ]; then
    echo "FAIL: could not start the scaffolding" >&2
    exit 1
fi

echo "scaffolding: game=$GAME_PID bystander=$BYSTANDER_PID group=$GROUP_PID"
echo "  game pgid=$(ps -o pgid= -p "$GAME_PID" | tr -d ' ')"
echo "  bystander pgid=$(ps -o pgid= -p "$BYSTANDER_PID" | tr -d ' ')"

# The whole point: these must be equal, or the test is not testing anything.
if [ "$(ps -o pgid= -p "$GAME_PID" | tr -d ' ')" != "$(ps -o pgid= -p "$BYSTANDER_PID" | tr -d ' ')" ]; then
    echo "FAIL: scaffolding is wrong — game and bystander are not in one process group" >&2
    exit 1
fi

# A terminal left sitting in the game's folder. It matches on working directory
# just as the game does, and quitting the game must not close it.
script -qfc "cd '$INSTALL_DIR' && echo \$\$ > '$SANDBOX/terminal.pid' && exec sleep 900" /dev/null \
    </dev/null >/dev/null 2>&1 &
SCRIPT_PID=$!
for _ in $(seq 1 50); do [ -s "$SANDBOX/terminal.pid" ] && break; sleep 0.1; done
TERMINAL_PID=$(cat "$SANDBOX/terminal.pid" 2>/dev/null)

# --- Drive the shell --------------------------------------------------------
#
# The layout holds the Game column and nothing else, so no keypress is spent
# finding it: RETURN launches, and UP from there is the Quit Game row that has
# come in above it.
#
echo '{"columns":[{"id":"game","type":"games"}]}' > "$SANDBOX/layout.json"
mkdir -p "$SANDBOX/.config/xmb-phoenix"
echo '{"shell": {"game-discs": false}}' > "$SANDBOX/.config/xmb-phoenix/config.json"
key() {  # key <scancode> <keysym>
    echo "keyboard down $1 $2 0"
    echo "keyboard up $1 $2 0"
}

RETURN="40 13"
ESCAPE="41 27"
UP="82 1073741906"

LOG="$SANDBOX/xms.log"

{
    sleep 6                       # library scan + first frames
    key $RETURN; sleep 4          # launch -> /proc scan finds the game
    key $ESCAPE; sleep 2          # the screen is black while a game starts; bring the shell back
    key $UP; sleep 0.5
    key $RETURN; sleep 4          # quit
    echo quit
} | env \
        HOME="$SANDBOX" \
        XDG_DATA_HOME="$SANDBOX/.local/share" \
        XDG_CONFIG_HOME="$SANDBOX/.config" \
        PATH="$SANDBOX/bin:$PATH" \
        XDG_RUNTIME_SANDBOX="$SANDBOX" \
        PHOENIX_ASSET_DIR="$BUILD_DIR/share/xmb-phoenix" \
        PHOENIX_LOCALE_DIR="$BUILD_DIR/locales" \
        PHOENIX_LAYOUT="$SANDBOX/layout.json" \
        DREAMRENDER_HEADLESS=1 \
        DREAMRENDER_HEADLESS_OUTPUT_DIR="$SANDBOX/frames" \
        SPDLOG_LEVEL=debug \
        "$BIN" > "$LOG" 2>&1

# --- Verdict ----------------------------------------------------------------
game_alive=no;      kill -0 "$GAME_PID" 2>/dev/null && game_alive=yes
bystander_alive=no; kill -0 "$BYSTANDER_PID" 2>/dev/null && bystander_alive=yes

echo
echo "--- session log ---"
grep -E "Library:|Games:|Session:" "$LOG" || echo "(no supervisor output — check $LOG)"
echo "-------------------"
echo "game still alive:      $game_alive  (want: no)"
echo "bystander still alive: $bystander_alive  (want: yes)"
terminal_alive=no;  [ -n "$TERMINAL_PID" ] && kill -0 "$TERMINAL_PID" 2>/dev/null && terminal_alive=yes
echo "terminal still alive:  $terminal_alive  (want: yes)"
echo

status=0
if [ "$bystander_alive" != "yes" ]; then
    echo "FAIL: the bystander was killed — quit_current is signalling the process"
    echo "      group again. This is the bug that logs the user out."
    status=1
fi
if [ "$terminal_alive" != "yes" ]; then
    echo "FAIL: a terminal in the game's folder was closed along with the game."
    status=1
fi
if [ "$game_alive" != "no" ]; then
    echo "FAIL: the game survived — quit_current did not reach it."
    status=1
fi
[ $status -eq 0 ] && echo "PASS: the game died and nothing else did."

# Keep the log around when something went wrong.
if [ $status -ne 0 ]; then
    cp "$LOG" "${TMPDIR:-/tmp}/xmb-phoenix-quit-safety-fail.log" 2>/dev/null &&
        echo "log copied to ${TMPDIR:-/tmp}/xmb-phoenix-quit-safety-fail.log"
fi

exit $status
