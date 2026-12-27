#!/bin/sh
# Regression test for the crash where entering a subdirectory from a row past
# the first aborts the shell.
#
# files_menu::start_scan_async() replaces the whole entry list with a single
# "Loading..." placeholder, but leaves selected_submenu where it was. The
# crossbar renderer then walks from selected_submenu-1 down to 0 calling
# get_submenu(i), and entries.at(i) throws out_of_range on the next frame:
#
#   vector::_M_range_check: __n (which is 3) >= this->size() (which is 1)
#
# Runs headless, so it needs no display and touches nothing outside its own
# temporary directory. PASS/FAIL by exit code.
set -eu

ROOT_DIR=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
PRESET=${PHOENIX_CMAKE_PRESET:-dev}
BUILD_DIR=${PHOENIX_BUILD_DIR:-"$ROOT_DIR/build/$PRESET"}
APP=${PHOENIX_TEST_APP:-"$BUILD_DIR/xmb-phoenix.bin"}

[ -x "$APP" ] || { echo "No executable at $APP; build the $PRESET preset first." >&2; exit 1; }

RUN_DIR=$(mktemp -d "${TMPDIR:-/tmp}/xmb-phoenix-files-shrink.XXXXXX")
cleanup() { rm -rf "$RUN_DIR"; }
trap cleanup EXIT INT TERM

# A directory whose 5th entry (index 4) is a subdirectory to descend into.
# Folders come first and by name, so the names fix the ordering.
BROWSE="$RUN_DIR/browse"
mkdir -p "$BROWSE"
for n in 1 2 3 4; do mkdir -p "$BROWSE/folder$n"; done
mkdir -p "$BROWSE/subdir"
# Give the subdirectory few enough entries that the stale selection is well
# past its end once the rescan collapses the list.
: > "$BROWSE/subdir/only.txt"

cat > "$RUN_DIR/layout.json" <<EOF
{ "columns": [ { "id": "photo", "type": "files", "path": "$BROWSE" } ] }
EOF

export PHOENIX_LAYOUT="$RUN_DIR/layout.json"
export PHOENIX_ASSET_DIR=${PHOENIX_ASSET_DIR:-"$BUILD_DIR/share/xmb-phoenix"}
export PHOENIX_LOCALE_DIR=${PHOENIX_LOCALE_DIR:-"$BUILD_DIR/locales"}
export DREAMRENDER_HEADLESS_OUTPUT_DIR="$RUN_DIR/frames"
export SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy}

DOWN="81 1073741905 0"
RETURN="40 13 0"
press() { echo "keyboard down $1"; echo "keyboard up $1"; sleep 0.4; }

LOG="$RUN_DIR/xmb-phoenix.log"
drive() {
    sleep 3                       # let the first scan settle
    press "$DOWN"                 # enter the column
    for _ in 1 2 3 4; do
        press "$DOWN"             # walk to the subdirectory at index 4
    done
    sleep 1
    press "$RETURN"               # descend: this collapses the entry list
    sleep 3                       # render frames with the stale selection
    echo quit
}
# The crash aborts the app, which would take the script with it under set -e.
if drive | DREAMRENDER_HEADLESS=1 "$APP" > "$LOG" 2>&1; then
    STATUS=0
else
    STATUS=$?
fi

echo "-------------------"
if grep -q "Uncaught exception" "$LOG"; then
    echo "exception: $(grep -m1 'Exception:' "$LOG" | sed 's/.*Exception: //')"
fi
echo "exit status: $STATUS (want: 0)"

if [ "$STATUS" -ne 0 ]; then
    echo
    echo "FAIL: the shell died descending into a subdirectory from row 4."
    exit 1
fi
echo
echo "PASS: the shell survived a menu shrinking under a stale selection."
