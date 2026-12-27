# Testing

How to actually run this thing without a display, and how to exercise the
dangerous paths without taking the desktop down.

`docs/PROGRESS.md` records what a test *found* on a given day. This file is the
reference for how to *run* one.

---

## 1. Headless rendering

AuroreEngine has a headless mode that renders real frames and reads commands on
stdin, so the whole UI can be driven without taking over the display. This is
the primary test harness — prefer it to anything that needs the screen.

```sh
cd build/dev
export PHOENIX_ASSET_DIR=$PWD/share/xmb-phoenix PHOENIX_LOCALE_DIR=$PWD/locales
{ sleep 3; echo "keyboard down 79 1073741903 0"; echo "keyboard up 79 1073741903 0";
  sleep 2; echo quit; } |
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./xmb-phoenix.bin
```

Commands on stdin: `keyboard down|up <scancode> <keysym> <mod>`,
`axis <n> <value>` and `quit`.

**`axis` drives a game-controller stick**, which the harness could not do before
2026-08-17 — added to AuroreEngine (`src/window.cppm`, `handle_headless_commands`)
because the OSK's draggable window is stick-only and therefore was untestable, and
"compiles" is not "works". `n` is SDL's own axis number and `value` its raw range:

| Axis | `n` | Range |
| --- | --- | --- |
| Left stick X / Y | 0 / 1 | −32768 … 32767 |
| Right stick X / Y | 2 / 3 | −32768 … 32767 |

A stick **stays where you put it** — SDL only reports changes, so `axis 3 32767`
holds the stick down until an `axis 3 0` releases it. That is also true of the real
device, which is why anything driven by a stick has to integrate per frame rather
than per event.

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

**One press is one move, since 2026-12-24.** Before that a `down` and its `up`
could land half a second apart and the shell auto-repeated in between, so counted
key presses drifted. The release was stuck in C's `stdin` buffer, where the
engine's check could not see it; `headless_line_ready()` now unties `std::cin`.
It is still more robust not to walk the crossbar at all: point
`$PHOENIX_LAYOUT` at a cut-down layout that puts the column you want first:

```json
{ "columns": [ { "id": "psn", "type": "psn" },
               { "id": "friends", "type": "friends" } ] }
```

That exact layout is checked in at `tests/layouts/friends.json`. **Point
`$PHOENIX_LAYOUT` at a path that exists** — a missing file is a *warning*, not
an error, and the shell quietly falls back to the built-in eleven-column layout,
which makes every counted keypress in a driver script land somewhere else.

Column 0 is selected at startup, so that needs no navigation at all.

**Headless never touches the Discord helper.** With no screen the shell uses the
stand-in friends whatever the config says, because connecting makes the helper
sign in to a real account: a handful of test runs side by side got it refused on
2026-12-24. `PHOENIX_FRIENDS_LIVE=1` overrides, for a run meant to test exactly that.

**Set `DREAMRENDER_HEADLESS_OUTPUT_DIR`.** Without it every frame is saved to
`output/` in the current folder, thousands of them.

**Headless does not exercise everything.** `initWindow()` is skipped entirely
when headless, so the whole `surface_provider` path is untested by any of the
above. Changes to window or surface creation must be run windowed:

```sh
./xmb-phoenix.bin --no-fullscreen
```

and checked for the `Created window (...)`, `Using extensions: ...` and
`Swapchain of format ...` lines.

The layer-shell backend is a second surface path that headless also skips; see
`layer-shell-test.sh` below.

---

## 2. Scripts

| Script | What it does |
| --- | --- |
| `tests/run-all.sh` | Every test below that needs no real desktop, account or game. |
| `tests/session-quit-safety-test.sh` | Regression test for the quit-kills-the-desktop bug. **Run this after touching `src/session.cpp`.** |
| `tests/real-steam-test.sh` | End-to-end launch/quit against real Steam. `observe` inspects without quitting; `full` does the round trip. |
| `tests/layer-shell-test.sh` | Brings the shell up as a wlr-layer-shell surface on the live session and proves it with `niri msg layers` + `grim`. **Run this after touching the Wayland surface provider.** |
| `tests/overlay-test.py` | The in-game overlay, end to end, in a private headless sway with a made-up pad: opens, takes the pad, gives it back, quits a pretend game. About 35 s, never touches the live desktop. **Run this after touching `src/overlay.cpp`, `src/session.cpp` or the surface code.** Set `PHOENIX_TEST_OUT_DIR` to keep the log and pictures. |
| `tests/media-columns-test.py` | Photo, Music and Video on files it makes with known colours: play, end, broken file, folders, huge photo, empty folder. **Run this after touching `src/programs/` or `files_menu.cpp`.** |
| `tests/settings-test.py` | Every setting that changes the computer, with pretend `pactl`, `nmcli`, `bluetoothctl` and `timedatectl` that write down what they were asked, and a pretend Internet of a known speed. Changes nothing on this machine. `--pictures DIR` keeps a picture of each page. **Run this after touching `system.cpp`, `connection_test.cpp` or `system_rows.cpp`.** |
| `tests/pointer-test.py` | The mouse pointer is hidden until the mouse is used, and hides again. |
| `tests/startup-test.py` | Buttons pressed while the screen is still black do nothing, and the black lifts gradually. |
| `tests/wave-test.py` | The background against colours recorded from a real console at eight hours of the day, sparkles on and off, and that it moves. **Run this after touching anything in `src/render`.** |
| `tests/transition-test.py` | Fits the shell's movement to the console's curve (`ANIMATIONS.md`): the slide, the soft wave, a second level, the fade out. **Run this after touching `main_menu` or the fades in `shell.cpp`.** |
| `tests/steam-test.py` | The one screen: the real launcher with gamescope in a private sway, and a pretend Steam. The store, the XMB over it, a game, a question of Steam's, a Steam that was open before. **Run this after touching `stage`, `steam`, `overlay`, `pad_keys` or the launcher.** |
| `tests/player-test.py` | The film and song player, in that same rig: the film's pictures tell their own time, so the line can be held against them. **Run this after touching `playback` or `media_player`.** |
| `tests/disc-test.py` | Game discs: in, turning, starting, out. |
| `tests/album-test.py` | Albums in the Game column: the right title changes, and the shell outlives it. **Run this after touching `games_menu`.** |
| `tests/game-boot-test.py` | Starting a game: black, the game, and back. |
| `tests/browser-test.py` | The Internet Browser against a web server of its own. |
| `tests/osk-layout-test.py` | The on-screen keyboard's layout and typing. |
| `tests/files-menu-shrink-test.sh` | Regression test for a crash when a folder has fewer entries than the last. |
| `tests/boot-latency-test.sh` | Times how long after launch the window actually covers the screen. **Run this after touching anything on the path to the first frame** — `window::init()`, the SDL init split, the initial cleared frame. |

**With memory checks.** `cmake --preset asan && cmake --build build/asan`, then
`PHOENIX_BUILD_DIR=$PWD/build/asan tests/<test>`: any fault in memory stops the
shell and the test fails, with the place in its log.

### `boot-latency-test.sh`

Launches windowed and small, polls `niri msg windows` until an XMB Phoenix window
exists, and fails if that took longer than `PHOENIX_BOOT_BUDGET_MS` (400 by
default). It is a real regression test: it was checked against a build without
the initial cleared frame and reports 892 ms there.

A windowed launch lands on **whichever output has focus**, so the script refuses
to run when that is the capture rig (`PHOENIX_CAPTURE_OUTPUT`, default `DP-2`).
Focus the other monitor first.

### `session-quit-safety-test.sh`

Builds a process group holding a *bystander* whose cwd is outside the game's
install directory (standing in for niri) and a *game* whose cwd is inside it,
then drives the real binary through launch and quit and asserts the game died
and the bystander did not.

Runs entirely on fake processes — safe to run any time. PASS/FAIL by exit code.

It was validated against the pre-fix binary before being trusted, and *does*
fail there. A regression test nobody has ever seen fail proves nothing; if you
rewrite it, re-check it the same way.

### `real-steam-test.sh`

```sh
tests/real-steam-test.sh observe   # launch + inspect /proc, do NOT quit
tests/real-steam-test.sh full      # launch, inspect, quit from the XMB
PHOENIX_TEST_APPID=619820 tests/real-steam-test.sh full   # different game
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

### `layer-shell-test.sh`

```sh
tests/layer-shell-test.sh --dry-run              # print the plan, touch nothing
tests/layer-shell-test.sh                        # focused output, 8s
tests/layer-shell-test.sh --output DP-1 --ingame # named output, transparent
```

This one *does* take over a monitor, so it is bounded: the run is a fixed number
of seconds, the surface asks for no keyboard (`--keyboard`, default `none`, so
the terminal keeps focus), and the shell is stopped with `SIGTERM` **to its own
pid** — never a process group (`CLAUDE.md` rule 7). It fails if niri is gone
afterwards.

Verification is direct rather than visual: `niri msg -j layers` must list an
`xmb-phoenix` surface on the requested layer and output. `grim` also captures the
screen into the evidence directory so transparency can be eyeballed.

Options: `--output`, `--layer`, `--keyboard`, `--ingame`, `--seconds`,
`--dry-run`. Point `PHOENIX_LAYER_TEST_OUT_DIR` somewhere to keep the evidence.

With `keyboard_interactivity: none` the compositor sends no keys. `--overlay` asks
for the keyboard while it is up, and reads gamepads itself (`src/overlay.cpp`).

---

## 2b. The on-screen keyboard

Its real entry point is four levels down a column (Friends -> Message Box ->
Create Message) and held keys auto-repeat past every one of them, so it cannot
be reached by the driver at all. Open it directly instead:

```sh
cd build/dev
{ sleep 4; echo "keyboard down 40 13 0"; echo "keyboard up 40 13 0";
  sleep 2; echo quit; } |
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames \
  ./xmb-phoenix.bin --osk-demo
```

`--osk-demo` (or `PHOENIX_OSK_DEMO=1`) opens the keyboard at startup and logs
what it returns: `OSK demo: accepted "..."` or `OSK demo: cancelled`. Grep for
those rather than reading frames — they are the only proof the callbacks ran.

**Notification toasts** have a hook too, and it is the one that most needs one:
the whole screen is timing, and there is no way to raise a real toast on a
machine with nobody online.

```sh
cd build/dev
{ sleep 8; echo quit; } |
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames \
  ./xmb-phoenix.bin --notify-demo
```

`--notify-demo` (or `PHOENIX_NOTIFY_DEMO=1`) raises one of each shape and then a
20-strong burst. Two things to grep for rather than reading frames:

* `Notification rect: x … y … (w … h …, N line(s))` — the settled geometry, one
  line per toast, which is how the layout is measured (§7.7/NOTIFICATIONS.md).
* `Notification: more than 8 in a minute; dropping the rest` — the burst policy
  firing. 25 raises should become 8 queued toasts.

For the **real** trigger path, run the shell against a churning fake sidecar:

```sh
tools/discord-friends/run.sh --fake --churn 4 --socket /tmp/friends.sock &
printf '{ "friends": { "provider": "sidecar", "socket": "/tmp/friends.sock" },
  "messages": { "provider": "sidecar", "socket": "/tmp/friends.sock" } }' > /tmp/xmb.json
cd build/dev && PHOENIX_CONFIG=/tmp/xmb.json DREAMRENDER_HEADLESS=1 \
  DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./xmb-phoenix.bin
```

The first snapshot must raise **nothing** however many Friends are online — that
is the startup grace — and a Friend flipping to online after that must raise
exactly one.

**The Comment screen** has its own hook for the same reason — △ on your own row
then a menu choice, both of which auto-repeat walks past:

```sh
cd build/dev
{ sleep 4; echo quit; } |
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames \
  ./xmb-phoenix.bin --comment-demo
```

`--comment-demo` (or `PHOENIX_COMMENT_DEMO=1`) opens it pre-filled — an empty
field says nothing about where the text sits in it — and its OK only logs
`Comment demo: would publish "..."`, so nothing is written to Discord. This
screen was laid out off a photograph, so rendering and *measuring* it is the only
way to check the numbers (§7.7g).

**Driving the keyboard: two traps that make input look broken.** Both cost an
afternoon; `tests/osk-layout-test.py` has them both handled.

1. **Send the press and the release as separate writes.** The harness reads stdin
   once per frame. A `down` and its `up` written together are still one read apart,
   and the release was not seen *at all* until the next key arrived — so the key
   stayed held, the shell's auto-repeat fired (300 ms, then every 50 ms) and **one
   press became eleven moves**. Written separately with a ~50 ms gap the hold is
   far under the threshold and one press is exactly one move:

   ```sh
   printf 'keyboard down %s 0\n' "$KEY"; sleep 0.05
   printf 'keyboard up %s 0\n'   "$KEY"; sleep 0.28
   ```

2. **Do not drive the UI on the video background.** Decoding the 4K day-cycle
   puts the headless shell at **~2 FPS**, so even correct input lands frames apart
   and the repeat fires anyway. On the old spline background it renders at **~245 FPS**.
   Point `PHOENIX_CONFIG` at a copy of `config.json` with
   `"background-type": "original"`.

Also: `stdbuf -o0` the driver script. A script piped into the shell has a
**fully buffered** stdout, so without it every keypress flushes in one burst when
the script exits and all the timing collapses.

**Seeing where the cursor is.** The OSK focus is a brighter silver on a silver key
and does not survive being hunted for in a frame dump — an early detector locked
onto the key gradient instead and reported the same cell for every frame. The
overlay logs each move at debug level instead:

```
OSK cursor: right -> row 2 col 6
```

Grep that rather than trying to read the highlight out of a JPEG.

**Recording the shell with sound.** Headless normally skips audio with the window.
`DREAMRENDER_HEADLESS_AUDIO=1` keeps it, so a headless run gives frames *and* a
playable audio device — no compositor and no taking over a display:

```sh
pactl load-module module-null-sink sink_name=oskrec
ffmpeg -f pulse -i oskrec.monitor out.wav &          # capture only the shell
SDL_AUDIODRIVER=pulseaudio DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_AUDIO=1 ... ./xmb-phoenix.bin
pactl move-sink-input <xmb-phoenix.bin stream> oskrec        # PULSE_SINK is NOT honoured
```

**`PULSE_SINK` does not work here** — the stream lands on the default sink anyway,
so find it (`pactl list short sink-inputs`, match the client to `xmb-phoenix.bin`) and
`move-sink-input` it. Do *not* change the default sink instead: that mutes whatever
else is playing on the desktop. the recipe above is
what produced the "typing hello" clip.

**Landing on a function key deterministically.** The band's Enter spans grid
columns 9-10, so a burst of Rights (which clamps at column 9) followed by one
Down lands on Enter every time. That is how the accept path is tested without
fighting the repeat.

---

## 2c. The compose card

Same problem, one level worse: composing is reached by *replying*, which is five
levels down (Friends -> Message Box -> Received -> a message -> Reply). Open it
directly:

```sh
cd build/dev
{ sleep 4; echo "keyboard down 40 13 0"; echo "keyboard up 40 13 0";
  sleep 3; echo quit; } |
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames \
  ./xmb-phoenix.bin --compose-demo
```

`--compose-demo` (or `PHOENIX_COMPOSE_DEMO=1`) opens the card pre-filled the way
a reply is — recipient `onlineBOB`, subject `Re: Good game`, empty body — and
**never sends**: its handler only logs
`Compose demo: would send to <name> (<id>) subject "..." body "..."`. Grep for
that line; it is the proof the whole chain ran, and it is safe to run at any time
because no socket is involved.

The card opens focused on the **body** when it has a recipient (a reply does), and
on **To** when it does not (Create Message).

Two things worth driving from here, both fixed on 2026-08-20:

* **Cancelling the keyboard brings the card back.** X on a field, then Escape:
  the last frame must be the card, not the wallpaper. A regression here looks
  like the bare XMB and needs a second ○ to leave (§7.7ai).
* **A subject sends on its own.** The demo starts with a subject and an empty
  body, so Down Down X straight from the opening state logs
  `… subject "Re: Good game" body ""`. That send used to be refused. The full round trip, all of which the
line above proves at once:

```
X on the body      -> the OSK, titled with the correspondent
type, then Enter   -> the text lands on the card's first ruled line
Down               -> Send
X                  -> the send handler runs
```

**Dragging the keyboard.** The OSK is a movable window (§7.5e) and the right stick
moves it, so:

```sh
echo "axis 3 32767"   # push the keyboard down the screen
sleep 1
echo "axis 3 0"       # let go — without this it keeps moving
```

The window is clamped to a 50-unit margin, so it stops rather than leaving the
screen; a drag that appears to do nothing has usually already hit the clamp. The
**left** stick will not move it — that one is aliased to the d-pad and moves the key
cursor.

**Comparing against the console.** `tools/ps3-assets/overlay-compare.py` takes a
reference and a candidate and writes a blend, an anaglyph and a difference image.
It is how the OSK's window width was found to be wrong: every individual
measurement looked right and the *ratio* of grid to prediction box did not. Crop
both to the keyboard's own bounding box first — Sony's `keyboard001.jpg` is an
annotated figure, so its red callout boxes wreck any absolute difference number,
and only the alignment in the blend is worth reading.

**Send refuses an empty message on purpose.** No recipient or no body answers
`unsupported | error_rumble` and logs nothing — so a run that produces no
`would send` line is a *pass* for that case, not a broken hook. Verify the guard
by sending without typing first, then again with text.

Reaching the real thing through the Friends column does work if you want the
whole path (it is how the Reply wiring was verified): 4× Right clamps onto
Friends, Down enters it, 8× Up clamps onto Message Box, then Return four times —
Message Box, Received, the message, Reply. Run it against a `--fake` sidecar
(§4) so the Send button cannot reach Discord.

Useful keys here: Tab (43/9) is triangle = **Space**, Escape (41/27) is circle =
**Cancel**, Return (40/13) is cross = press the key under the cursor.

The key tables themselves are checked separately, and do not need the shell:

```sh
tests/osk-layout-test.py
```

It diffs the literals in `osk_overlay.cppm` against
`docs/data/osk-layouts.json`, which is re-derived from the console's own
decrypted plugin by `tools/ps3-assets/extract-osk-layouts.py`.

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
- **The renderer holds 4096 vertices per frame** (`simple_renderer::vertexCount`).
  Drawing a gradient as a stack of one-pixel rows costs ~160 vertices a shape,
  which is fine for one plate and fatal for a keyboard — the OSK grid ran the
  buffer dry after three keys and the rest rendered as labels on nothing. It
  looks like a layout bug. Use `draw_quad` with per-vertex colours for anything
  drawn dozens of times.
- **`wayland-scanner` output does not compile as C++ unmodified.** The
  layer-shell XML names an argument `namespace`. See
  `AuroreEngine/third_party/protocols/README.md`.

---

## 4. The Friends sidecar

The helper is a separate process (`docs/DISCORD-CLIENT.md`), and it has a `--fake` mode
that serves the same eleven-Friend cast over the *real* socket and protocol with no
account and no network. Every test below is safe to run at any time.

```sh
# the helper's own tests, with a pretend Discord app on one side and a pretend shell on the other
python3 tools/discord-friends/selftest.py

# drive the shell against it, headless
tools/discord-friends/run.sh --fake --wait --socket /tmp/friends.sock &
printf '{ "friends": { "provider": "sidecar", "socket": "/tmp/friends.sock" } }' > /tmp/xmb.json
cd build/dev
PHOENIX_CONFIG=/tmp/xmb.json PHOENIX_LAYOUT=tests/layouts/friends.json \
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./xmb-phoenix.bin
```

`--wait` holds the sidecar signed out so the PlayStation™Network column's row
drives the sign-in, which is the path that exercises the shell→sidecar
direction. Add `--churn 5` to watch the column re-sort itself live.

**Auto Sign-In needs both processes to test.** It is read by the sidecar at
*its* start (`--config`, defaulting to the shell's `config.json` and honouring
`PHOENIX_CONFIG`) and applied again by the shell on *its* start, so the
interesting case is a sidecar left running across a shell restart — which is how
it runs for real. Point both at one throwaway config:

```sh
printf '{ "friends": { "provider": "sidecar", "socket": "/tmp/friends.sock",
  "auto-signin": true } }' > /tmp/xmb.json
tools/discord-friends/run.sh --fake --config /tmp/xmb.json --socket /tmp/friends.sock &
```

Then drive the shell: △ on Account Management, toggle the switch, and check
`/tmp/xmb.json` **immediately** — it is written on the keypress, not on exit, so
a `kill -9` on `xmb-phoenix.bin` must not lose it. Relaunch the shell with the sidecar
still up and the account should be made to agree with the switch.

Kill the shell **by pid** (`pgrep -x xmb-phoenix.bin`), never by process group — see
CLAUDE.md rule 7.

**And `pgrep -x`, not `pgrep -f`.** `-f` matches against the whole command line,
which includes *the shell command doing the matching* — so
`for p in $(pgrep -f "…--fake…"); do kill $p; done` finds its own subshell in the
list and kills it, taking the rest of the script with it. It cost two runs on
2026-08-20 before the pattern was spotted, and it looks exactly like a hung
command rather than a self-inflicted kill. Match the executable with `-x`, or
filter `ps -eo pid,cmd` and drop your own `$$`.

**The config file is rewritten on exit.** The shell serialises its whole config
when it shuts down, so a hand-written test config comes back expanded — and
before the `friends` section was added to `save_config`, the setting was
silently erased between runs, which looked exactly like the provider being
ignored. If a setting stops taking effect, check it survived the last save.

**Never point a `--fake` run at the real last-seen file.** It writes to
`friends-lastseen-fake.json` on purpose: the real one cannot be regenerated
(FRIENDS.md §2.5). The `XDG_DATA_HOME` override in the selftest is belt and
braces.

### Recording the shell with sound, in sync

`scripts/` does not carry the recorder (it needs a PipeWire null sink and is a
one-off), but the sync rule is worth keeping because getting it wrong is silent
and convincing.

**Do not derive the frame rate from wall-clock time.** The obvious
`frames / (end - start)` counts the two-odd seconds of Vulkan init and asset
loading before the first frame is written, so it *underestimates* the rate; the
video then plays slow and the audio drifts steadily ahead of the picture. On a
22-second clip that put the sound about 0.74 s early at the start and a further
0.3 s out by the end — which reads as sounds that are "doubled or delayed", and
sent me looking for a bug in the audio path that was not there.

Take the rate from the **frames' own mtimes**, and offset the audio by the gap
between the recorder starting and the first frame landing:

    fps = (n - 1) / (mtime(last) - mtime(first))
    ffmpeg -framerate $fps -i av/%05d.jpg -ss $(mtime(first) - audio_t0) -i av.wav ...

**Verify it rather than trusting it.** Track something visual whose timing is
known — the focused key's x centroid jumps one cell per cursor move — and compare
those times with the audio's onset times. Correct sync shows a constant small
offset and no growth across the clip; the fixed recorder measures +0.02 s mean
with a −0.05 s change over 11.6 s, which is inside the sampling resolution. The
drag is silent by design, so its visual events have no audio to pair with and must
be excluded.

**One press is one sound.** Recording five deliberate moves 0.95 s apart gives
exactly five onsets, and a single cursor sound is a clean 40 ms transient — 20 ms
of rise, a peak at 25 ms, back to the noise floor by 60 ms, no tail. If sounds
appear to repeat, suspect the timeline before the mixer.

### Recording the console's own audio

`/satassd/rpcs3-xmb/osk/oskrun.sh` drives the console; its audio comes out of
RPCS3's ordinary PipeWire stream, so it can be captured without touching anything
else on the desktop:

    MOD=$(pactl load-module module-null-sink sink_name=ps3rec)
    pactl move-sink-input <rpcs3's id> ps3rec
    ffmpeg -f pulse -i ps3rec.monitor -ac 1 -ar 48000 out.wav

Two traps, both of which cost a restart each:

* **`Master Volume: 0`** in the capture profile's `config.yml`. RPCS3 still opens
  a sink-input and PipeWire still reports it RUNNING, so everything looks correct
  and the recording is digital silence. Set it to 100 to record, and put it back
  afterwards — the rig is deliberately silent for the wave capture.
* **Exactly one `oskpad.py hold`.** Each one creates its own uinput device, and
  the emulator binds to whichever existed when it started. A second daemon can
  win the FIFO and press buttons into a device nothing is listening to — the log
  says "pressed right", the screen does not move, and there is no error anywhere.
  `grep -c "XMB Cull Pad" /proc/bus/input/devices` must be 1.

Identify a captured sound by the **cosine similarity of its magnitude spectrum**
against the candidate samples rather than by waveform correlation: the emulator's
audio path shifts phase enough that direct correlation reads ~0.2 for a true
match, where the spectral measure gives 0.69-0.79 for the right sample against
0.25-0.31 for the wrong one. Check the references against *each other* first — if
they are not well separated, the test proves nothing.
