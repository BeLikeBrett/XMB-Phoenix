# One screen

The shell is the parent, as on a console: the store, Steam's windows, launchers and games open
inside it, one at a time, and the XMB comes up over whatever is there.

`scripts/xmb-phoenix` starts [gamescope](https://github.com/ValveSoftware/gamescope), Valve's
compositor from the Steam Deck, with the shell in it. The desktop sees one window. Without
gamescope, or with `PHOENIX_NO_STAGE=1`, the shell runs as an ordinary window and games open
beside it.

## Who is on the screen

`src/stage.cpp` watches every window that opens in there and puts it in a group (`STEAM_GAME` on
the window). gamescope runs with `-e`, its Steam mode, and shows the group the shell names in
`GAMESCOPECTRL_BASELAYER_APPID`. A window nobody has sorted yet is not shown at all, so nothing
flashes up.

| Group | What |
| --- | --- |
| shell | the XMB |
| game | games, launchers |
| steam | Big Picture, a question of Steam's |
| unseen | "Launching...", Steam's ordinary window |

When a window goes, the one before it is back: a game started in the store goes back to the
store, and the store to the shell.

## The XMB over it

A second, see-through window with `STEAM_OVERLAY` on it, which gamescope lays over the rest
(`engine/src/gamescope_surface_provider.cpp`). It is hidden by making it transparent: unmapped,
its last picture stays on the screen.

| PS button | |
| --- | --- |
| over a game or the store | the XMB |
| in that XMB | back |
| in the shell, with something running behind it | to that |

Keys and mouse moves typed for Steam's windows go through XTest to the display in there
(`src/pad_keys.cpp`), so they cannot reach the desktop.

## Launch options with a gamescope in them

Many people start games with `gamescope -W … -- %command%` or ScopeBuddy. That is a second gamescope
inside ours, and it breaks: *CreateSwapchainKHR: Creating swapchain for non-Gamescope swapchain*.
`scripts/inside` is first in the PATH of everything started in here, with a `gamescope` that leaves
out gamescope's own options and runs what follows the `--`. Everything else in the launch options
stays: variables, `gamemoderun`, MangoHud. A game that calls `/usr/bin/gamescope` by its full path
is not caught.

## Steam

It has to run in there to open its windows there. If it is open on the desktop when a game or the
store is chosen, the shell asks before it closes and reopens it. A Steam the shell started closes
with the shell. The rest is in [STEAM.md](STEAM.md).

## Proven, and not

`tests/steam-test.py` runs all of this with the real launcher and the real gamescope, in a private
desktop, against a pretend Steam. Not measured: what gamescope between a game and the screen costs
in latency.
