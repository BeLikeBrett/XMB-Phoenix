#!/usr/bin/env bash
# OpenXMB — start the Friends sidecar with its own venv.
#
# Arguments are passed straight through, so:
#   run.sh --fake            the fixed cast, no account, no network
#   run.sh --wait            connect only when the XMB's PSN column says to
#   run.sh --log-level debug
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
python="$here/.venv/bin/python"

if [[ ! -x "$python" ]]; then
    if [[ " $* " == *" --fake "* ]]; then
        python="$(command -v python3)"      # the fake source imports no library
    else
        echo "no venv — run $here/setup-venv.sh first" >&2
        exit 1
    fi
fi

exec "$python" "$here/openxmb-discord-friends.py" "$@"
