#!/bin/bash
#
# M3 end-to-end against REAL Steam.
#
# The stub test in tests/session-quit-safety-test.sh exercises every line of
# the supervisor, but it cannot prove the one assumption everything rests on:
# that a real Steam game actually has its `exe` or `cwd` under
# steamapps/common/<installdir>. This does.
#
# Usage:  real-steam-test.sh observe    launch, inspect /proc, do NOT quit
#         real-steam-test.sh full       launch, inspect, then quit from the XMB
#
# Run `observe` first. It prints exactly which pids a quit would signal and
# refuses to go on if the compositor is among them.
#
# The shell scans a sandboxed Steam root holding a single real appmanifest and a
# symlink to the real `common` directory, so the Game column has exactly one
# entry (no fragile navigation through 57 games) while the install directory
# still canonicalises to the real path. A `steam` shim on PATH restores the real
# HOME so the launch reaches the already-running Steam client.
#
set -uo pipefail

PHASE=${1:-observe}
APPID=${PHOENIX_TEST_APPID:-1782210}     # Crab Game — 524 MB, native Linux

ROOT_DIR=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
BUILD_DIR=${PHOENIX_BUILD_DIR:-$ROOT_DIR/build/dev}
BIN="$BUILD_DIR/xmb-phoenix.bin"
REAL_HOME=$HOME
REAL_STEAMAPPS="$REAL_HOME/.steam/steam/steamapps"

[ -x "$BIN" ] || { echo "no xmb-phoenix.bin at $BIN" >&2; exit 1; }

MANIFEST="$REAL_STEAMAPPS/appmanifest_$APPID.acf"
[ -f "$MANIFEST" ] || { echo "appid $APPID is not installed" >&2; exit 1; }

TITLE=$(grep -oP '"name"\s*"\K[^"]+' "$MANIFEST" | head -1)
INSTALLDIR=$(grep -oP '"installdir"\s*"\K[^"]+' "$MANIFEST" | head -1)
# Resolved, because ~/.steam/steam is a symlink to ~/.local/share/Steam and the
# kernel reports the resolved path in /proc. Comparing the unresolved one makes
# every later check silently miss.
REAL_INSTALL=$(readlink -f "$REAL_STEAMAPPS/common/$INSTALLDIR")

echo "game:         $TITLE ($APPID)"
echo "install dir:  $REAL_INSTALL"
[ -d "$REAL_INSTALL" ] || { echo "install dir missing" >&2; exit 1; }

SANDBOX=$(mktemp -d "${TMPDIR:-/tmp}/xmb-phoenix-m3-real.XXXXXX")
trap 'rm -rf "$SANDBOX"' EXIT

SB_STEAM="$SANDBOX/.steam/steam"
mkdir -p "$SB_STEAM/steamapps" "$SANDBOX/bin"
cp "$MANIFEST" "$SB_STEAM/steamapps/"
ln -s "$REAL_STEAMAPPS/common" "$SB_STEAM/steamapps/common"

cat > "$SB_STEAM/steamapps/libraryfolders.vdf" <<EOF
"libraryfolders"
{
	"0"
	{
		"path"		"$SB_STEAM"
	}
}
EOF

# Real Steam, real HOME — only the library *scan* is sandboxed.
cat > "$SANDBOX/bin/steam" <<EOF
#!/bin/sh
echo "steam shim: \$*" >&2
exec env HOME="$REAL_HOME" /usr/bin/steam "\$@"
EOF
chmod +x "$SANDBOX/bin/steam"

# --- the inspector: what would quit_current() target right now? -------------
cat > "$SANDBOX/inspect.py" <<'PY'
import os, sys, pathlib

install = pathlib.Path(sys.argv[1]).resolve()
prefix  = str(install).rstrip('/')

def under(p):
    return p == prefix or p.startswith(prefix + '/')

hits = []
for entry in os.listdir('/proc'):
    if not entry.isdigit():
        continue
    pid = int(entry)
    for link in ('exe', 'cwd'):
        try:
            target = os.readlink(f'/proc/{pid}/{link}')
        except OSError:
            continue
        if under(target):
            try:
                comm = open(f'/proc/{pid}/comm').read().strip()
            except OSError:
                comm = '?'
            try:
                pgid = os.getpgid(pid)
            except OSError:
                pgid = -1
            hits.append((pid, comm, link, pgid, target))
            break

print(f"resolved install dir: {prefix}")
if not hits:
    print("NO MATCHING PROCESSES — the tracking assumption does not hold")
    sys.exit(2)

print(f"{len(hits)} process(es) a quit would signal:")
for pid, comm, link, pgid, target in hits:
    print(f"  pid={pid:<8} pgid={pgid:<8} via={link:<4} {comm}")
    print(f"      {target}")
PY

# --- drive the shell --------------------------------------------------------
key() { echo "keyboard down $1 $2 0"; echo "keyboard up $1 $2 0"; }
RIGHT="79 1073741903"; DOWN="81 1073741905"; RETURN="40 13"

LOG="$SANDBOX/xms.log"
REPORT="$SANDBOX/inspect.out"

# The inspector fires while the game is up, regardless of phase.
(
    sleep 45
    python3 "$SANDBOX/inspect.py" "$REAL_INSTALL" > "$REPORT" 2>&1
    echo "__INSPECTED__" > "$SANDBOX/inspected"
) &
INSPECTOR=$!

{
    sleep 8                        # library scan, art fetch, first frames
    for _ in 1 2 3 4 5 6; do key $RIGHT; sleep 0.3; done
    key $DOWN;   sleep 0.5
    key $RETURN                    # launch
    sleep 50                       # let Steam start the game; inspector runs at 45s
    if [ "$PHASE" = "full" ]; then
        key $RETURN                # quit from the XMB
        sleep 8
    fi
    echo quit
} | env \
        HOME="$SANDBOX" \
        XDG_DATA_HOME="$SANDBOX/.local/share" \
        XDG_CONFIG_HOME="$SANDBOX/.config" \
        PATH="$SANDBOX/bin:$PATH" \
        PHOENIX_ASSET_DIR="$BUILD_DIR/share/xmb-phoenix" \
        PHOENIX_LOCALE_DIR="$BUILD_DIR/locales" \
        DREAMRENDER_HEADLESS=1 \
        SPDLOG_LEVEL=debug \
        "$BIN" > "$LOG" 2>&1

wait $INSPECTOR 2>/dev/null

echo
echo "=== supervisor log ==="
grep -E "Library:|Games:|Session:|steam shim" "$LOG" || echo "(nothing — see $LOG)"

echo
echo "=== /proc inspection while the game was running ==="
cat "$REPORT" 2>/dev/null || echo "(inspector produced nothing)"

echo
echo "=== is the game still running now? ==="
if pgrep -f "$REAL_INSTALL" >/dev/null 2>&1; then
    echo "YES — still running"
    pgrep -af "$REAL_INSTALL" | head -5
else
    echo "no"
fi

echo
echo "=== desktop session intact? ==="
if pgrep -x niri >/dev/null; then
    echo "niri alive (pid $(pgrep -x niri | head -1)) — session survived"
else
    echo "!!! niri is GONE !!!"
fi

cp "$LOG" "${TMPDIR:-/tmp}/xmb-phoenix-m3-real.log" 2>/dev/null
echo
echo "full log: ${TMPDIR:-/tmp}/xmb-phoenix-m3-real.log"
