# Steam behind the shell

Steam has to run for its games to start. It does not have to be seen.
`src/steam.cpp` talks to it, `src/overlay.cpp` looks after its windows and the
controller, `src/app/components/steam_store.cpp` is the store.

## In the background

The shell starts `steam -silent -nofriendsui -nojoy` a few seconds after itself, unless
Steam is up already (Settings > Game Settings > Steam in the Background).

| Switch | Does |
| --- | --- |
| `-silent` | no window |
| `-nofriendsui` | no friends list, no chat windows |
| `-nojoy` | Steam keeps its hands off the controllers. Not documented by Valve; it is registered in `steamclient.so` |

Games start with `steam -applaunch <id>`. Steam puts up a small "Launching" window first, which
is kept behind the shell for four seconds. One that is still there after that has a question to
ask, comes to the front, and the controller becomes a mouse on it.

## The controller

Games hear the controller itself, as the PlayStation or Xbox pad it is. Steam Input is not in
between, and the overlay takes the pad away from everybody while the XMB is up.

Reading a pad raw (`/dev/hidraw`) goes around that, so everything started from the shell gets
`SDL_JOYSTICK_HIDAPI=0` and `PROTON_DISABLE_HIDRAW=1`. The price is adaptive triggers and
haptics in the few games that do them over that road.

Where a window knows only keyboard and mouse, the overlay types for you (`src/pad_keys.cpp`,
through `/dev/uinput`):

- **Big Picture** has a key for every controller button. The table is Steam's own, in its
  interface code: Enter and Escape for ✕ and ○, F3 and F4 for □ and △, F6 and F7 for L1 and R1,
  with Shift L2 and R2, F8 and F9 for SELECT and START.
- **Any other window** gets a mouse: left stick, ✕ or R2 to click, □ or L2 for the right button,
  right stick to scroll, △ for Enter, ○ for Escape. For a game's own launcher: PS button, △ on the
  "Quit" row, Use Controller as Mouse.

## The store

PlayStation Network > Steam Store fades to black, opens Big Picture and sends it to the shop
front. The PS button closes it again. Steam then opens its ordinary window, which is closed, and
the shell comes back out of black.

## The XMB over a game

The shell starts its own overlay and takes it along when it quits (Settings > Game Settings >
In-Game XMB). `scripts/install-overlay-service.sh` is for having the overlay without the shell.
The PS button: over a game, the XMB; in the XMB, back to the game; in the store, back to the
shell; in the shell with a game behind it, to the game.

Knowing which window is in front takes niri or Sway. Elsewhere games and the overlay work, and
the store opens, but its windows are not looked after.

## Proven, and not

`tests/steam-test.py` runs all of the above in a private desktop against a pretend Steam.
Not seen yet with the real one: that `-nojoy` still does what it says, that Big Picture takes the
keys, and how long the real windows take.
