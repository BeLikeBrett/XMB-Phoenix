#!/usr/bin/env bash
# XMB Phoenix — set up the Friends sidecar's virtualenv.
#
# Python 3.12 on purpose: 3.13 removed `audioop`, which discord.py's voice path
# still imports, and this box's system Python is 3.14. The sidecar needs no
# voice support, but the import happens at library load either way.
#
# The venv lives beside this script and is gitignored. It is *not* shared with
# anything else on the machine: the library here automates a user account and
# should not be importable by accident from another project.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
venv="$here/.venv"

if ! command -v uv >/dev/null; then
    echo "uv not found; install it or create the venv by hand with python3.12 -m venv" >&2
    exit 1
fi

uv venv --python 3.12 "$venv"
uv pip install --python "$venv/bin/python" -U discord.py-self

"$venv/bin/python" - <<'PY'
import discord
print(f"discord.py-self {discord.__version__} ready")
PY

cat <<EOF

Done. Next:

  1. Put your user token in ~/.config/xmb-phoenix/discord-token and chmod 600 it.
  2. Start the sidecar:  $here/run.sh
  3. Point the shell at it — config.json:

       "friends": { "provider": "sidecar" }

Read docs/DISCORD-CLIENT.md first if you have not. It explains what this
process does and does not do, and why the pacing rules matter.
EOF
