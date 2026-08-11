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

---

## 2. Scripts

| Script | What it does |
| --- | --- |
| `scripts/headless-smoke.sh` | Configure, build, install, and assert the installed tree has the binaries and assets it should. Set `OPENXMB_RENDER_SMOKE=1` to also run the render smoke. |
| `scripts/headless-render-smoke.sh` | Renders frames headless and checks them with `render-image-check.py`. |
| `scripts/session-quit-safety-test.sh` | Regression test for the quit-kills-the-desktop bug. **Run this after touching `src/session.cpp`.** |
| `scripts/m3-real-steam-test.sh` | End-to-end launch/quit against real Steam. `observe` inspects without quitting; `full` does the round trip. |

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
