# Steam behind the shell

Steam has to run for its games to start. It does not have to be seen, and it does not start
until you pick a Steam game or the store.
`src/steam.cpp` talks to it, `src/overlay.cpp` looks after its windows and the
controller. That it all happens on the shell's own screen is [STAGE.md](STAGE.md).

## Out of sight

What needs Steam starts it as `steam -silent -nofriendsui -nojoy`. The shell never starts it on
its own.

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
inside the shell's screen only):

- **Big Picture** has a key for every controller button. The table is Steam's own, in its
  interface code: Enter and Escape for ✕ and ○, F3 and F4 for □ and △, F6 and F7 for L1 and R1,
  with Shift L2 and R2, F8 and F9 for SELECT and START.
- **Any other window** gets a mouse: left stick, ✕ or R2 to click, □ or L2 for the right button,
  right stick to scroll, △ for Enter, ○ for Escape. For a game's own launcher: PS button, △ on the
  Quit Game row, Use Controller as Mouse.

## The store

Game > Steam Store, or PlayStation Network > Steam Store. The screen goes black, Big Picture opens
in it and is sent to the shop front. The PS button brings the XMB up over it, and Quit Game
there closes it, as with a game. Steam then opens its ordinary window, which is closed
unseen.

## A Proton that is gone

A game set to a Proton that has since been deleted is started by Steam with none at all: the bare
.exe, which ends after a few seconds, and nobody says why. The shell looks first
(`steam::missing_proton`) and says which one is missing instead.

## The XMB over a game

The shell starts its own overlay and takes it along when it quits (Settings > Game Settings >
In-Game XMB). `scripts/install-overlay-service.sh` is for having it on the desktop without the
shell.

## Proven, and not

`tests/steam-test.py` runs all of the above in a private desktop against a pretend Steam.
Not seen yet with the real one: that `-nojoy` still does what it says, that Big Picture takes the
keys, and how long the real windows take.
