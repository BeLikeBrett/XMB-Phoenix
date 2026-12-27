#!/bin/sh
# Puts the XMB Phoenix plugin into a Vencord built from source, which is the only
# kind that takes plugins of one's own (https://docs.vencord.dev/installing/custom-plugins).
#   install-plugin.sh <Vencord folder>
# Then restart Discord.
set -eu
HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
VENCORD=${1:?which folder is Vencord in?}
[ -d "$VENCORD/src/plugins" ] || { echo "$VENCORD is not Vencord's source" >&2; exit 1; }
mkdir -p "$VENCORD/src/userplugins"
rm -rf "$VENCORD/src/userplugins/xmbPhoenix.desktop"
cp -r "$HERE/vencord/xmbPhoenix.desktop" "$VENCORD/src/userplugins/"
cd "$VENCORD" && pnpm build
