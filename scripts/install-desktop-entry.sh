#!/bin/sh
# Installs the XMB Phoenix launcher and its desktop entry into the user's own
# directories. Touches nothing outside $HOME and needs no privileges.
#
#   ~/.local/bin/xmb-phoenix                       -> symlink to scripts/xmb-phoenix
#   ~/.local/share/applications/xmb-phoenix.desktop
#   ~/.local/share/icons/hicolor/.../xmb-phoenix.png
#
# Re-runnable: every step overwrites its own previous output and nothing else.
set -eu

ROOT_DIR=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
BIN_DIR="$HOME/.local/bin"
APP_DIR="$HOME/.local/share/applications"
ICON_DIR="$HOME/.local/share/icons/hicolor/128x128/apps"

mkdir -p "$BIN_DIR" "$APP_DIR" "$ICON_DIR"

# The launcher itself, symlinked so edits in the repo take effect immediately.
ln -sf "$ROOT_DIR/scripts/xmb-phoenix" "$BIN_DIR/xmb-phoenix"
chmod +x "$ROOT_DIR/scripts/xmb-phoenix"
echo "    $BIN_DIR/xmb-phoenix -> scripts/xmb-phoenix"

# The icon. Prefer the shell's own settings toolbox from the build tree; it is
# the closest thing the asset set has to a mark for the shell as a whole.
#
# Deliberately *copied* rather than symlinked into the icon theme: the build
# tree's copy may be firmware-derived (assets/ps3 is gitignored for that
# reason), and a copy under $HOME stays local where a symlink into a shared
# theme directory invites it to travel.
for candidate in \
    "$ROOT_DIR/build/default/share/xmb-phoenix/icons/icon_category_settings.png" \
    "$ROOT_DIR/build/dev/share/xmb-phoenix/icons/icon_category_settings.png"; do
    if [ -f "$candidate" ]; then
        cp -f "$candidate" "$ICON_DIR/xmb-phoenix.png"
        echo "    $ICON_DIR/xmb-phoenix.png"
        break
    fi
done

cat > "$APP_DIR/xmb-phoenix.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=XMB Phoenix
GenericName=Console Shell
Comment=The PlayStation 3 XMB, as a desktop shell
Exec=$BIN_DIR/xmb-phoenix
TryExec=$BIN_DIR/xmb-phoenix
Icon=xmb-phoenix
Terminal=false
Categories=System;
Keywords=xmb;ps3;playstation;shell;console;
StartupNotify=false
Actions=Fullscreen;

[Desktop Action Fullscreen]
Name=Open Fullscreen
Exec=$BIN_DIR/xmb-phoenix --fullscreen
EOF
echo "    $APP_DIR/xmb-phoenix.desktop"

# Refresh the caches where the tools exist; both are optional and both are
# harmless if the directory is already current.
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$APP_DIR" >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "$HOME/.local/share/icons/hicolor" >/dev/null 2>&1 || true
fi

echo
echo "Installed. Launch it from the app menu, or run: xmb-phoenix"
echo "Right-click the entry for 'Open Fullscreen'."
