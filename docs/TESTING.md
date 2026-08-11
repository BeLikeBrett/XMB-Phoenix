# Testing

How to actually run this thing without a display, and how to exercise the
dangerous paths without taking the desktop down.

`PROGRESS.md` records what a test *found* on a given day. This file is the
reference for how to *run* one.

---

## 1. Headless rendering

AuroreEngine has a headless mode that renders real frames and reads commands on
stdin, so the whole UI can be driven without taking over the display. This is
the primary test harness — prefer it to anything that needs the screen.

```sh
cd build/dev
export XMB_ASSET_DIR=$PWD/share/shell XMB_LOCALE_DIR=$PWD/locales
{ sleep 3; echo "keyboard down 79 1073741903 0"; echo "keyboard up 79 1073741903 0";
  sleep 2; echo quit; } |
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./XMS.bin
```

Commands on stdin: `keyboard down|up <scancode> <keysym> <mod>` and `quit`.

Useful SDL2 keys:

| key | scancode | keysym |
| --- | --- | --- |
| Right | 79 | 1073741903 |
| Left | 80 | 1073741904 |
| Down | 81 | 1073741905 |
| Up | 82 | 1073741906 |
| Return (`action::ok`) | 40 | 13 |

Crossbar navigation: columns are ordered by `layout.json` (`users, settings,
photo, music, video, tv, game, application, network, friends`) and selection
starts at index 0, so the Game column is 6× Right. Down enters the column.

**Headless does not exercise everything.** `initWindow()` is skipped entirely
when headless, so the whole `surface_provider` path is untested by any of the
above. Changes to window or surface creation must be run windowed:

```sh
./XMS.bin --no-fullscreen
```

and checked for the `Created window (...)`, `Using extensions: ...` and
`Swapchain of format ...` lines.

The layer-shell backend is a second surface path that headless also skips; see
`m4-layer-shell-test.sh` below.

---

## 2. Scripts

| Script | What it does |
| --- | --- |
| `scripts/headless-smoke.sh` | Configure, build, install, and assert the installed tree has the binaries and assets it should. Set `OPENXMB_RENDER_SMOKE=1` to also run the render smoke. |
| `scripts/headless-render-smoke.sh` | Renders frames headless and checks them with `render-image-check.py`. |
| `scripts/session-quit-safety-test.sh` | Regression test for the quit-kills-the-desktop bug. **Run this after touching `src/session.cpp`.** |
| `scripts/m3-real-steam-test.sh` | End-to-end launch/quit against real Steam. `observe` inspects without quitting; `full` does the round trip. |
| `scripts/m4-layer-shell-test.sh` | Brings the shell up as a wlr-layer-shell surface on the live session and proves it with `niri msg layers` + `grim`. **Run this after touching the Wayland surface provider.** |

### `session-quit-safety-test.sh`

Builds a process group holding a *bystander* whose cwd is outside the game's
install directory (standing in for niri) and a *game* whose cwd is inside it,
then drives the real binary through launch and quit and asserts the game died
and the bystander did not.

Runs entirely on fake processes — safe to run any time. PASS/FAIL by exit code.

It was validated against the pre-fix binary before being trusted, and *does*
fail there. A regression test nobody has ever seen fail proves nothing; if you
rewrite it, re-check it the same way.

### `m3-real-steam-test.sh`

```sh
scripts/m3-real-steam-test.sh observe   # launch + inspect /proc, do NOT quit
scripts/m3-real-steam-test.sh full      # launch, inspect, quit from the XMB
OPENXMB_TEST_APPID=619820 scripts/m3-real-steam-test.sh full   # different game
```

Run `observe` first. It prints exactly which pids a quit would signal, so the
blast radius is visible *before* anything is signalled.

It points the shell at a **sandboxed Steam root** holding one real appmanifest
and a symlink to the real `common` directory, so the Game column has exactly one
entry — no fragile navigation through 57 games — while the install directory
still canonicalises to the real path. A `steam` shim on `PATH` restores the real
`HOME` so the launch reaches the already-running Steam client.

Default subject is Crab Game (1782210): 524 MB, native Linux, launches in a
second.

### `m4-layer-shell-test.sh`

```sh
scripts/m4-layer-shell-test.sh --dry-run              # print the plan, touch nothing
scripts/m4-layer-shell-test.sh                        # focused output, 8s
scripts/m4-layer-shell-test.sh --output DP-1 --ingame # named output, transparent
```

This one *does* take over a monitor, so it is bounded: the run is a fixed number
of seconds, the surface asks for no keyboard (`--keyboard`, default `none`, so
the terminal keeps focus), and the shell is stopped with `SIGTERM` **to its own
pid** — never a process group (`CLAUDE.md` rule 7). It fails if niri is gone
afterwards.

Verification is direct rather than visual: `niri msg -j layers` must list an
`openxmb` surface on the requested layer and output. `grim` also captures the
screen into the evidence directory so transparency can be eyeballed.

Options: `--output`, `--layer`, `--keyboard`, `--ingame`, `--seconds`,
`--dry-run`. Point `OPENXMB_LAYER_TEST_OUT_DIR` somewhere to keep the evidence.

**There is no keyboard in layer-shell mode yet.** With
`keyboard_interactivity: none` the compositor sends no keys, and SDL has no
window to receive them anyway. Nothing can drive the XMB there until the evdev
input router lands in M5; `--ingame` and `--background-only` are how you choose
what it renders in the meantime.

---

## 3. Gotchas that have already cost time

- **`/proc` paths are resolved.** `~/.steam/steam` is a symlink to
  `~/.local/share/Steam`. A check against the unresolved path silently matches
  nothing and reports success. `readlink -f` first. (`session.cpp` is correct
  here — it calls `weakly_canonical`.)
- **`pgrep -f` matches the checking shell.** Your own `bash -c "... pgrep -f
  'Crab Game' ..."` contains the pattern, so counts are off by however many
  helpers are running. Confirm with `ps` on explicit pids.
- **`pkill -f "sleep 120"` matches its own driver script** for the same reason.
  Use `pkill -x -f` for exact matches.
- **A game that fails to appear is not necessarily a bug.** The supervisor gives
  up after 180s (`start_timeout`); Steam dialogs and shader pre-caching can eat
  a lot of that.
- **Headless runs dump frames into `output/` in the repo root** when run from
  there with the stock `config.json`. That directory is ignored now; it used to
  be tracked, and 33,170 JPEGs went into git history before anyone noticed.
  Pass `DREAMRENDER_HEADLESS_OUTPUT_DIR` explicitly.
- **`wayland-scanner` output does not compile as C++ unmodified.** The
  layer-shell XML names an argument `namespace`. See
  `AuroreEngine/third_party/protocols/README.md`.
