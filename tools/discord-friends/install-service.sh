#!/bin/sh
# Runs the Discord helper in the background from every login on. It waits for the
# Discord app and never starts it by itself (docs/DISCORD-CLIENT.md).
#   install-service.sh            at the next login
#   install-service.sh --remove   stop it and take it away
set -eu
HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
UNIT_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
UNIT=xmb-phoenix-discord-friends.service

if [ "${1:-}" = "--remove" ]; then
    systemctl --user disable --now "$UNIT" || true
    rm -f "$UNIT_DIR/$UNIT"
    systemctl --user daemon-reload
    exit 0
fi

mkdir -p "$UNIT_DIR" "$HOME/.local/share/xmb-phoenix" "$HOME/.cache/xmb-phoenix"
cat > "$UNIT_DIR/$UNIT" <<EOF
[Unit]
Description=XMB Phoenix friends (Discord helper)
Documentation=file:$HERE/../../docs/DISCORD-CLIENT.md
StartLimitIntervalSec=600
StartLimitBurst=5

[Service]
ExecStart="$HERE/run.sh" --log-level info
Restart=on-failure
RestartSec=30
NoNewPrivileges=true

[Install]
WantedBy=default.target
EOF
systemctl --user daemon-reload
systemctl --user enable "$UNIT"
echo "Starts at the next login. To start it now: systemctl --user start $UNIT"
