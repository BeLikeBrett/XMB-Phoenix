#!/bin/sh
# Rebuilds assets/ps3 from PS3 firmware resources.
#
# The XMB's own icons, sounds and font are Sony's. They are not in this repo
# and must not be committed to it (see .gitignore) — this fork descends from a
# GPLv3 project and has a remote. The build treats assets/ps3 as optional and
# falls back to the bundled placeholders when it is missing, so this script is
# only needed if you want the real thing.
#
# What it does:
#   1. downloads the firmware resource containers and system fonts
#   2. builds RCOMage (the only tool that reads .rco) and dumps them
#   3. decodes GIM textures to PNG and VAG sounds to WAV with tools/ps3-assets
#   4. maps them onto OpenXMB's asset filenames
set -eu

ROOT_DIR=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
WORK_DIR=${OPENXMB_PS3_WORK_DIR:-"${TMPDIR:-/tmp}/openxmb-ps3-assets"}
OUT_DIR="$ROOT_DIR/assets/ps3"

# Firmware 4.11 resources. The XMB's look barely changed across firmwares, and
# this tree is a plain checkout rather than a PUP that would need unpacking.
FW_BASE=${OPENXMB_PS3_FW_BASE:-"https://raw.githubusercontent.com/skrptktty/ps3-firmware-beginners-luck/master/PS3_411/update_files/dev_flash"}

RCOS="system_plugin.rco xmb_ingame.rco xmb_plugin_normal.rco
      explore_plugin_full.rco explore_category_game.rco explore_category_music.rco
      explore_category_photo.rco explore_category_video.rco explore_category_network.rco
      explore_category_friend.rco explore_category_sysconf.rco explore_category_user.rco
      impose_plugin.rco"
# Rodin regular is the XMB's UI face.
FONTS="SCE-PS3-RD-R-LATIN2.TTF SCE-PS3-RD-B-LATIN2.TTF SCE-PS3-RD-L-LATIN2.TTF"

for tool in curl git make python3; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing required tool: $tool" >&2; exit 1; }
done
python3 -c "import PIL" 2>/dev/null || { echo "Missing python3 Pillow (pacman -S python-pillow)" >&2; exit 1; }

mkdir -p "$WORK_DIR/rco" "$WORK_DIR/font" "$WORK_DIR/dump"

echo "==> Downloading firmware resources into $WORK_DIR"
for f in $RCOS; do
    [ -s "$WORK_DIR/rco/$f" ] && continue
    curl -sfL -o "$WORK_DIR/rco/$f" "$FW_BASE/vsh/resource/$f" \
        || echo "  skipped $f (not in this firmware)"
done
for f in $FONTS; do
    [ -s "$WORK_DIR/font/$f" ] && continue
    curl -sfL -o "$WORK_DIR/font/$f" "$FW_BASE/data/font/$f" \
        || echo "  skipped $f"
done

# RCOMage is the only thing that reads .rco. Its VAG decoder is not used — see
# tools/ps3-assets/vag2wav.py for why — but its dumper is fine.
if [ ! -x "$WORK_DIR/RCOMage/src/rcomage" ]; then
    echo "==> Building RCOMage"
    [ -d "$WORK_DIR/RCOMage" ] || git clone -q --depth 1 \
        https://github.com/kakaroto/RCOMage.git "$WORK_DIR/RCOMage"
    # Its VSMX decompiler uses the three-argument Windows swprintf, which does
    # not compile against glibc.
    sed -i 's/swprintf (tmp, L" %ls,", prev->str);/swprintf (tmp, MAX_TEXT_LEN, L" %ls,", prev->str);/' \
        "$WORK_DIR/RCOMage/src/vsmx.c"
    (cd "$WORK_DIR/RCOMage" && ./autogen.sh >/dev/null 2>&1 && make -j"$(nproc)" >/dev/null 2>&1)
fi
RCOMAGE="$WORK_DIR/RCOMage/src/rcomage"
INI_DIR="$WORK_DIR/RCOMage/data"

echo "==> Dumping resource containers"
for rco in "$WORK_DIR"/rco/*.rco; do
    name=$(basename "$rco" .rco)
    mkdir -p "$WORK_DIR/dump/$name"
    "$RCOMAGE" dump "$rco" - --ini-dir "$INI_DIR" \
        --resdir "$WORK_DIR/dump/$name" --text - >/dev/null 2>&1 || true
done

echo "==> Decoding textures and sounds"
python3 "$ROOT_DIR/tools/ps3-assets/gim2png.py" \
    "$WORK_DIR/dump" "$WORK_DIR/icons" | tail -n 1
python3 "$ROOT_DIR/tools/ps3-assets/vag2wav.py" \
    "$WORK_DIR/dump/system_plugin" "$WORK_DIR/sounds" >/dev/null

echo "==> Building the asset set"
rm -rf "$OUT_DIR"
python3 "$ROOT_DIR/tools/ps3-assets/build-asset-set.py" \
    "$WORK_DIR/icons" "$WORK_DIR/sounds" "$WORK_DIR/font" "$OUT_DIR"

echo
echo "Done. Re-run cmake to stage them:"
echo "    cmake --preset dev && cmake --build --preset dev"
