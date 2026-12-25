#!/bin/sh
# Keeps the in-game overlay waiting in the background, so the PS button works
# whenever you are logged in. Touches only ~/.config/systemd/user.
#
#   install-overlay-service.sh            write the service, do not start it
#   install-overlay-service.sh --enable   write it, start it now and at every login
#   install-overlay-service.sh --remove   stop it and take it away
set -eu

UNIT_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
UNIT=xmb-phoenix-overlay.service
ROOT_DIR=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)

if [ "${1:-}" = "--remove" ]; then
    systemctl --user disable --now "$UNIT" || true
    rm -f "$UNIT_DIR/$UNIT"
    systemctl --user daemon-reload
    echo "removed $UNIT"
    exit 0
fi

mkdir -p "$UNIT_DIR"
cat > "$UNIT_DIR/$UNIT" <<EOF
[Unit]
Description=XMB Phoenix in-game overlay (PS button)
PartOf=graphical-session.target
After=graphical-session.target
StartLimitIntervalSec=120
StartLimitBurst=4

[Service]
ExecStart=$ROOT_DIR/scripts/xmb-phoenix --overlay
Restart=on-failure
RestartSec=3

[Install]
WantedBy=graphical-session.target
EOF
systemctl --user daemon-reload
echo "wrote $UNIT_DIR/$UNIT"
if [ "${1:-}" = "--enable" ]; then
    systemctl --user enable --now "$UNIT"
fi
