#!/bin/sh
# Starts the friends helper. Arguments go straight through; --fake is a made-up cast.
exec python3 "$(CDPATH= cd -- "$(dirname "$0")" && pwd)/discord-friends.py" "$@"
