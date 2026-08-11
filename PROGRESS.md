# PROGRESS

Append-only log. Newest entry at the top. One entry per milestone and per
session that changed code. `PLAN.md` says what we intend; this says what
happened.

---

## 2026-08-11 — The PS3's own wave pipeline, and a crossbar that was half again too wide

**Status: M4 done, M5 not started.** Fidelity work.

**Researching before writing paid off.** Brett's instinct that "some try-hard
nerds have already recreated it" was right, and better sourced than expected:
`linkev/PlayStation-3-XMB` (MIT) recovered the structure of the console's own
`spline.elf` in Ghidra — tier 1-2 on `docs/RESEARCH.md §8`, not RetroArch tier.
The procedural shader it replaces was guesswork.

Ported: the 361-entry table, the eight-pass kernel with its fixed store
offsets, the index formula, and the cubic B-spline basis whose sixths are the
`1/6` constant in the binary. **Not** ported because it does not exist
statically: the descriptor stream driving the kernel lives only in runtime
memory, so it is synthesised. The motion is PS3-*shaped*, not PS3-identical,
and the code says so rather than implying otherwise.

**A wrong assumption corrected.** The background is not "teal to violet" — that
is *August, in daylight*. The console picks a two-stop gradient per month from
its own `.dds` resources, with a separate after-dark variant. December is red,
January grey, and night variants start bright and fall to near black.

**The crossbar was half again too wide, and that is what "everything looks
zoomed out" was.** The 2.545 pitch committed earlier divided the console's icon
*spacing* by the width of the visible *glyph*, while the code multiplies by
`base_size`, the drawn *quad* — and the quad is wider, because the icon art
carries transparent padding. Two different denominators. Measured identically
on both at 1440p: console 241.5px spacing with an 84px glyph, OpenXMB 367px
with an 86px glyph. The glyphs already matched; only spacing was wrong.
Against the quad it is 1.717.

The arithmetic is decisive, and is why this should have been caught sooner: at
2.545 the eight gaps between nine categories span 2936px on a 2560px screen, so
the crossbar ran off both edges and only six icons were ever visible. At 1.717
it spans 1932px and all nine fit, as on the console.

**Three constants are fitted to a capture rather than read from firmware, and
are labelled that way:** the gradient is scaled to about a fifth of the raw
`.dds` stops plus an ambient lift (the raw stops are far brighter than what the
console actually puts on screen), plus the wave's opacity and vertical offset.
Endpoints now land within a few counts of the console — top 71,115,154 against
69,125,151; bottom 69,69,118 against 72,61,112 — and the ribbons came from
+142/255 over the background down to +76, against the console's +69.

**A trap worth recording.** The settings menu can change `background-type` and
persist it, so a stray keypress silently reverts the shell to the old shader
and the next screenshot looks like nothing changed. Brett spotted exactly that
in a screenshot before the measurement did.

**The crossbar's scale was wrong three times, for one reason.** Each attempt
compared "median icon height" across the whole crossbar, which is meaningless
here: the glyphs fill very different fractions of their quads (0.42 for game,
0.70 for application, and `icon_category_application.png` is 178x178 where
every other icon is 128x128), so every capture averaged a different mix of
artwork and produced a different answer. Cropping the same region of both
captures to the same scale and *looking* settled it immediately. Final: quad
0.145 H, pitch 1.264 (264px, matching the console exactly), label 0.40.

**The icons are glass, not paint.** The console's icon body sits at 0.59 alpha
over the background; ours drew at 0.94, which is why the crossbar read as white
stickers pasted over the scene. Now 0.63. The label stays full white, as the
console keeps it.

### Where this stands, for whoever picks it up

Working and verified: the spline background (`background-type: "spline"`, the
default) at 59.8 FPS, monthly day/night gradients, sparkles, crossbar scale,
pitch, label size and icon alpha all measured against RPCS3 captures.

Still open, roughly by visible impact:

1. **Sparkles cluster** in a horizontal band; the console scatters them across
   the lower screen and brightens them along the crest.
2. **The `original` (launch-era black) gradient is guessed**, not firmware
   data — those resources are not in the 4.93 dump. Needs a real source.
3. **`category_label_scale` is still a fit**, not a measurement.
4. Then the untouched list: Games column, epilepsy boot screen, clock in a
   bordered box, avatars as rounded squares, the on-screen keyboard for profile
   names, and wiring up `make_button_glyphs()`/`sharpen_icon()`.

Two traps that cost time here, both worth knowing before touching this again:

- **The settings menu writes `background-type` back to `config.json`.** A stray
  keypress silently reverts the shell to the old procedural shader, and the
  next screenshot looks like the change did nothing. Check the config before
  believing a screenshot.
- **Synthetic input goes to whatever is focused**, and RPCS3 sits fullscreen on
  the same output. Keypresses meant for OpenXMB reached the emulator and opened
  its video settings. Focus by window id and confirm which window answered.

## 2026-08-11 — The crossbar's motion, measured; and the d-pad made to repeat

**Status: M4 done, M5 not started.** Fidelity work, not milestone work.

**The animation timing is no longer provisional, and it was the wrong shape.**
Captured the real XMB at 165 fps with a direction held and measured position
per frame. The console does not tween over a fixed duration at all. Every
frame it moves the rendered position a constant fraction of the *remaining*
distance toward a target that jumps instantly on input:

    pos += (target - pos) * k,   k = 0.2411 per frame at 60 Hz  (tau = 60.4 ms)

The remaining distance decays by a constant 0.759 per console frame, which no
fixed-duration easing does. Against the same step the exponential fits at RMS
0.0128 where the RetroArch-derived 167 ms out-quad fits at 0.1115, and
simulating the whole eight-step slide tracks the capture to within 0.024 icon
pitches. So the old value was not merely mistuned — tuning its duration could
never have fixed it. Nothing in the crossbar's motion comes from RetroArch now.

**Does it accelerate while held? Yes — and nothing in it is an acceleration
curve.** The key repeat is a flat 300 ms then 50 ms (`[18, 3, 3, 3, 3, 3, 3]`
console frames; ~72 ms vertically). But because the target runs ahead of a
position that only ever closes a fraction of the gap, the lag grows from 1.00
to 1.31 icon widths and velocity follows it: 14.5 → 19.0 pitches/s, a **1.3x
wind-up**. Brett's memory of acceleration was right; the mechanism is emergent,
and a per-step tween cannot reproduce it because it restarts at zero velocity
every step.

**The d-pad did not repeat at all.** Chasing the repeat schedule turned this
up: `shell::button_down` fired once per physical press, while arrow keys got
the *compositor's* auto-repeat (niri: 600 ms then ~40 ms) because the engine
forwards every `SDL_KEYDOWN` including OS repeats. So the two inputs disagreed
and neither matched the console. Repeat now lives in the shell
(`begin_hold`/`end_hold`/`tick_hold`), drives keyboard and d-pad identically at
the measured schedule, and needs no engine change — tracking the held direction
filters the compositor's repeat for free, since a repeat is just another
`key_down` for a direction already held.

**Verified by re-measuring OpenXMB through the same pipeline**, not by eye:
k = 0.2427 (tau 60.0 ms) against the console's 0.2337 (62.6 ms), and a repeat
of 283 ms then a flat 50 ms. Brett confirmed the d-pad by hand.

**Method worth keeping.** Icons are translucent silver over a strong gradient,
so thresholds find nothing; subtracting each row's median cancels the gradient,
and the bar's position is then the *phase* of the icon lattice, extracted with
one Fourier term — sub-pixel, and immune to icons entering and leaving at the
edges. Inverting the update rule reconstructs the target staircase, which is
what made the repeat schedule directly readable. Scripts live in
`/satassd/rpcs3-xmb`, measurements in `notes/xmb-scroll-timing.md`.

**Two limits stated rather than papered over.** The crossbar has 9 categories
and the Settings column 13 rows, so the rate was seen over 7 and 11 repeats
only; a change beyond that is untested. And the vertical `k` is *not*
separately established — a column's row lattice deforms as it scrolls, because
the selected row renders larger and gains a subtitle, so the rigid-lattice
method degrades there. The vertical repeat rate comes from steady-state
velocity, which survives that.

Picked up along the way: column row pitch is **105.90 px = 0.0735 H**, almost
exactly one icon width, though spacing is *not* uniform — the selected row is
taller. And rows visibly extend **above** the crossbar, not only below.

## 2026-08-11 — PS3 fidelity pass, and a real XMB to measure against

**Status: M4 done, M5 not started.** This session was not milestone work; it
was making the shell actually look and behave like an XMB.

**The important change is methodological.** Earlier fidelity work leaned on
RetroArch's XMB driver, which is a reimplementation, not the thing itself.
That is now a last resort. Three better sources, in order of authority:

1. **The console's own executable.** RPCS3 0.0.42 boots firmware 4.93's
   `vsh.self` — the real XMB — and it renders. That gives capturable ground
   truth on this machine. Setup, findings and teardown are documented in
   `/satassd/rpcs3-xmb/CLEANUP.md`; measurements in `notes/xmb-geometry.md`.
2. **The firmware's own resources.** RCO animation trees carry durations in
   milliseconds and an `accelMode` easing field. Every animation in the
   shipped RCOs is `duration="100" accelMode="0x0"` — but these cover only
   button-prompt fades. The crossbar's motion is inside `vsh.self`, which is
   why the emulator matters.
3. RetroArch, only where nothing above answers the question.

**First measurement, and it was a real error.** The crossbar's horizontal
pitch is **2.545 icon widths** on the console; the code used **1.5**. The
icons were sitting at roughly 60% of real spacing, which is most of why it
read as cramped. Measured from a 2560x1440 capture by comparing each pixel
against the median of its own row so the background gradient cancels, then
grouping contiguous columns — seven icons, consistent spacing. Also confirmed
icon width 0.0729 of screen height and icon row centre 0.2701, both of which
the code already had about right.

**One measurement deliberately not trusted.** The category label's size could
not be measured cleanly: the background wave spans the full screen width and
contaminated every sampling band, giving answers from 0.23 to 0.59 of the icon
width. It is set to 0.28 as an *estimate* and labelled as such. It needs a
frame with no wave behind the label.

Also this session, verified by running:

- **Assets are real firmware art.** Category icons from `xmb_ingame.rco`,
  Rodin as the UI face, the XMB's UI sounds, and the cross/circle/triangle
  prompts. `scripts/fetch-ps3-assets.sh` rebuilds the set from scratch; the
  assets themselves are gitignored, because this fork descends from a GPLv3
  project and has a remote.
- **Two decoders written**, because the available tooling was wrong or absent:
  RCOMage's VAG converter produces identical output for distinct sounds, so
  `vag2wav.py` decodes PS-ADPCM directly (validated bit-for-bit against
  RCOMage on a file where they should agree); `gim2png.py` handles GIM
  including DXT1/3/5, which no Linux tool did.
- **A false alarm worth recording.** Four UI sounds decode identically. That
  is a genuine firmware fact — they share one waveform and differ only in
  their embedded names — not a decoder bug.
- **A wrong assumption worth recording.** PS3 GIM stores DXT block data
  little-endian, *not* byte-swapped, despite the container's headers being
  big-endian. Swapping produces a green checkerboard. Fixing that took the
  decode from 306/712 textures to 712/712.
- **128x128 is the native category-icon size in firmware 4.11 and 4.93.**
  There is no sharper source; softness at 1440p is inherent to magnifying art
  the console drew at 720p. Only the geometric glyphs (30x30, arrows 25x12)
  can honestly be improved, by redrawing them as vectors.
- **Settings** now follows the console's shape, **Users** uses its wording,
  boot no longer shows a vendor wordmark or progress bar, and the news ticker
  is gone (the PS3 shows only the clock).
- **Two bugs fixed.** Rodin's `ff` ligature rasterises blank, so "Turn Off
  System" rendered as "Turn O System" — ligatures are now off for UI text
  (engine `27983d6`). And `files_menu::start_scan_async()` never reset
  `selected_submenu`, aborting the shell on entering a subdirectory from any
  row past the first; `scripts/files-menu-shrink-test.sh` was confirmed
  failing against the unfixed binary before the fix was trusted.

**Still open, in rough order of visible impact:** the background wave (teal to
violet with wide soft ribbons and star particles, versus the current flat
blue); scroll acceleration on hold, which is unverified and the reason the
animation timing is still provisional; the Games column; submenu row spacing;
and wiring up the icon-sharpening helpers, which are written but not yet
called.

Next: capture the real XMB with a direction held, at high frame rate. That one
measurement unblocks the animation work.

## 2026-08-11 — M4 complete: the XMB renders as a layer-shell overlay

**Status: M4 done.** The shell can put itself on the `overlay` layer, full
screen, above every other window, transparently. That is the mechanism the
whole in-game XMB rests on, and it works.

`dreamrender::wayland_surface_provider` (engine `a9ebb39`) is the second
implementation of the stage-1 seam: it connects to the compositor itself, binds
`wl_compositor` / `zwlr_layer_shell_v1` / `wl_output`, anchors a surface to all
four edges of an output, and creates the `VkSurfaceKHR` through
`VK_KHR_wayland_surface`. `XMS.bin --layer-shell` selects it.

**Three things were expected to be hard and were not.**

- *Sizing.* Anchor to all four edges, `set_size(0, 0)`, and the compositor
  configures you to the whole output — no querying modes, no race with a
  resolution change. Correct at 2560x1440 and at 1920x1080 without special
  casing.
- *Transparency.* Vulkan reported `supportedCompositeAlpha: { Opaque |
  PreMultiplied }` and `window.cppm` already prefers `PreMultiplied`. The
  `ingame_mode` clear colour that upstream wrote for a dimmed in-game look
  just... works, over live windows. No shader work, no render-pass change.
- *The seam.* `window.cppm` needed **no** changes at all in stage 2. Stage 1 was
  the whole cost.

**One thing was harder than expected, and it is a build detail.**
`wayland-scanner` copies protocol argument names verbatim into the generated C
header, and the layer-shell XML names one `namespace` — a C++ keyword, so the
generated header does not compile in a C++ translation unit. The vendored XML
carries a one-word rename to `namespace_`; argument names never go on the wire.
Also `xdg-shell` has to be generated even though nothing here uses it, because
`zwlr_layer_surface_v1::get_popup` references `xdg_popup` and the link fails
without its interface symbols.

**Deliberately reused rather than widened.** A closed layer surface pushes
`SDL_QUIT`; a reconfigure or a change of preferred buffer scale pushes
`SDL_WINDOWEVENT`, so the existing swapchain-recreation path handles resizes
with no new engine code. The seam stayed the same size it was in stage 1.

Verified by running, on the live Niri session:

```
Created 2560x1440 layer surface (namespace "openxmb") on the overlay layer of monitor "DP-1"
Using extensions: VK_KHR_get_physical_device_properties2, VK_KHR_surface, VK_KHR_wayland_surface
Swapchain of format B8G8R8A8Srgb, present mode Mailbox, extent 2560x1440 and 5 images (composite alpha: { Opaque | PreMultiplied })
59.80 FPS
```

- `niri msg layers` lists `Namespace: "openxmb"` on the **Overlay layer** —
  the compositor's own account of it, not a screenshot's.
- `grim` screenshots confirm it: opaque, the XMB covers Steam, Discord and the
  bar completely; with `--ingame`, the same windows show through a dimmed
  scrim with the crossbar over them.
- Both monitors, via `--layer-output DP-1` / `DP-2`, each configured to its own
  size.
- Clean exit on SIGTERM, and niri, brett-shell and Steam all still running
  afterwards.

No regressions: windowed SDL still reports `VK_KHR_xlib_surface` +
`FifoRelaxed` at 59.8 FPS, headless still renders 1548 frames and exits 0, and
`scripts/session-quit-safety-test.sh` still passes.

New: `scripts/m4-layer-shell-test.sh` re-runs all of this. It takes over a
monitor, so it is bounded — fixed duration, no keyboard grab by default,
`SIGTERM` to a single pid (never a group, per rule 7), and it fails if niri is
missing afterwards. `--dry-run` prints the plan first.

**Incidental cleanup: `output/` is no longer tracked.** Headless runs dump JPEGs
into it, and 33,170 of them had gone into git history since `47760ba` — 2.4 GiB
of pack for a directory that is pure build output. Untracked and ignored. The
history still carries the objects; that is a rewrite, and not one to do
casually on a repo with a remote.

**What M4 does *not* give us.** With `keyboard_interactivity: none` and no SDL
window, nothing can drive the XMB in layer-shell mode — the surface renders but
does not respond. That is by design (`PLAN.md §2`: overlay input is evdev), and
it is exactly what M5 builds. Nor does anything toggle the surface yet; it is
created at startup and lives for the process.

Next: M5 — overlay mode. The evdev input router, `EVIOCGRAB`, the control
socket, and map/unmap of this surface on Home/PS.

---

## 2026-08-11 — M4 stage 1: the surface_provider seam

**Status: M4 in progress.** The engine seam is in; the layer-shell provider
itself is stage 2.

M4 is split deliberately. Stage 1 introduces the seam and ports the existing SDL
path onto it with **no behaviour change**, which is cheap to verify because the
app must render identically. Stage 2 builds the native provider behind it. That
ordering means a broken layer-shell surface can never be confused with a broken
refactor.

**The seam is smaller than expected.** `window.cppm` is 1462 lines and looked
thoroughly welded to SDL, but the surface concern turned out to be exactly five
touch points: instance extensions, `VkSurfaceKHR` creation, drawable size,
window creation, and the software-present blit used by the no-swapchain
workaround. All five now sit behind `dreamrender::surface_provider`
(`AuroreEngine/src/surface_provider.cppm`, engine commit `8828a9b`), with
`sdl_surface_provider` as the default and `window::set_surface_provider` to swap
in another before `init()`.

`surface_provider` takes a `surface_config`, not a `window_config` — a surface
backend has no business knowing about frame pacing, sample counts or physical
device selection, and keeping them apart also avoids a circular partition
dependency.

**Input is deliberately not part of the seam.** SDL keeps pumping keyboard and
controller events. An overlay takes its input from evdev (`PLAN.md §2`), so
there is nothing to abstract yet; providers get a `pump()` hook for their own
display queue and that is enough for stage 2.

Verified:

- Windowed startup — the path the refactor actually touches — reports the same
  geometry from the same logic, the same extension set, and builds the same
  swapchain:
  ```
  Created window (1280x800 @ 1920:0) on monitor "DP-1 27""
  Using extensions: VK_KHR_get_physical_device_properties2, VK_KHR_surface, VK_KHR_xlib_surface
  Swapchain of format B8G8R8A8Srgb, present mode FifoRelaxed, extent 1280x800 and 4 images
  ```
- `scripts/session-quit-safety-test.sh` still passes, so the headless path and
  the supervisor are unaffected.

**Worth noting for stage 2:** SDL2 chose `VK_KHR_xlib_surface`, i.e. it is
running through XWayland rather than natively. That is a second, independent
reason the native provider is needed — not merely that SDL cannot create a
layer-shell surface, but that the current path is not even a Wayland client.

Two headless-only null guards were added along the way: `initWindow()` is
skipped entirely when headless, so `drawable_size()` and `present_software()`
would have dereferenced a provider that was never constructed.

Next: M4 stage 2 — the native Wayland/`wlr-layer-shell` provider.

---

## 2026-08-11 — M3 caveat closed: verified against real Steam

**Status: M3 genuinely done.** The open caveat — "not yet run against real
Steam" — is closed, this time without losing the session.

`scripts/m3-real-steam-test.sh` runs the shell against a sandboxed Steam *root*
holding one real appmanifest and a symlink to the real `common` directory, so
the Game column has exactly one entry (no fragile navigation through 57 games)
while the install directory still canonicalises to the real path. A `steam` shim
on `PATH` restores the real `HOME`, so the launch reaches the already-running
Steam client. It has two phases: `observe` launches and inspects `/proc` without
quitting, `full` does the whole round trip.

Test subject: **Crab Game** (1782210) — 524 MB, native Linux, launches in a
second.

**The assumption M3 rested on holds.** With the game up, four processes resolve
inside the install directory:

```
pid=204574  pgid=188988  via=cwd  reaper
pid=204575  pgid=188988  via=cwd  srt-bwrap
pid=204638  pgid=204638  via=cwd  pv-adverb
pid=204662  pgid=204638  via=exe  Crab Game.x86_64
```

Note this is a **pressure-vessel container** (`srt-bwrap`, SteamLinuxRuntime
soldier), not a bare process, and tracking still works: the game binary matches
on `exe`, and Steam's `reaper` matches on `cwd`.

**And it is direct proof of the incident.** `reaper` and `srt-bwrap` carry
**pgid 188988 — niri's pid**. The old `kill(-getpgid(pid), SIGTERM)` would have
killed the compositor here exactly as it did with Overwatch 2. The same shape,
reproduced with a different game.

Full round trip:

```
07:34:54  Games: launching Crab Game (steam)
07:34:54  Session: launched Crab Game, waiting for its process
07:34:55  Session: Crab Game is running as pid 204574     <- /proc scan, 1s later
07:35:44  Session: asking Crab Game to quit
07:35:44  Session: sent SIGTERM to 4 process(es) of Crab Game
07:35:45  Session: Crab Game exited
```

Afterwards: no game processes left, and niri (188988), brett-shell (189046) and
Steam (193697) all still running. Uptime unbroken.

Incidental finding: SIGTERM to the game binary alone is enough — `reaper`,
`srt-bwrap` and `pv-adverb` all exit on their own once the game does. Signalling
all four is harmless but not strictly necessary.

**Testing trap worth remembering.** The first `observe` run reported "game no
longer running" when it was still running. `~/.steam/steam` is a symlink to
`~/.local/share/Steam` and the kernel reports the *resolved* path in `/proc`, so
a `pgrep` against the unresolved path silently matches nothing. Any check
against `/proc` paths must `readlink -f` first. (`session.cpp` was already
correct here — it calls `weakly_canonical`.) Relatedly, `pgrep -f` matches the
checking shell's own command line; use `ps` on explicit pids to confirm.

Next: M4 — the Wayland layer-shell backend in AuroreEngine.

---

## 2026-08-11 — Incident: "Quit game" logged the whole desktop out

**Status: fixed, with a regression test.** M3's supervisor had a bug severe
enough to end the user's session, and it did.

**What happened.** M3 shipped with the caveat "not yet run against real Steam".
That run happened at 07:12 with Overwatch 2 (appid 2357570). Fifty-five seconds
later the niri session died and dropped to SDDM. It looked like the PC had
rebooted. It had not — `uptime` was unbroken since 2026-08-09 and there was no
panic, no OOM kill and no coredump for the compositor. The journal said plainly:

```
07:12:03  steam[183684]: Adding process 188119 for gameID 2357570
07:13:05  niri[14691]: quitting due to receiving signal SIGTERM
```

niri was *sent* SIGTERM. By us.

**Why.** `quit_current()` killed the game's process **group**:

```cpp
pid_t group = ::getpgid(current_status.pid);
::kill(-group, SIGTERM);
```

The assumption was that a game and its children occupy a private process group.
Under a systemd user session that is false. Everything the user manager starts
shares one process group and session id, and Steam — and therefore every game
Steam launches — inherits it. Measured on this machine:

```
PID     PPID    PGID     SID     COMMAND
188988  791     188988   188988  niri
189046  791     188988   188988  qs            (brett-shell)
189052  791     188988   188988  swaybg
189639  791     188988   188988  kitty
193697  193588  188988   188988  steam          <- same group as the compositor
194052  193697  188988   188988  steam-runtime-launcher
```

`getpgid(overwatch_pid)` returned **188988 — niri's own pgid**, so `kill(-188988,
SIGTERM)` hit the compositor, the bar, the wallpaper and every terminal. One
press of "Quit Overwatch 2" logged the user out.

**The fix.** Do not signal process groups at all. `quit_current()` now collects
*every* process whose `exe` or `cwd` resolves inside the game's install
directory and SIGTERMs them individually. That set is exactly the game by
construction — no compositor has its executable under `steamapps/common`. A
second guard refuses to signal pid 1, ourselves, or any of our own ancestors
(walked via `/proc/<pid>/stat`), so the terminal and compositor that started the
shell can never be targets even if the directory match were somehow wrong.

`find_process_in` is now a thin wrapper over a shared `collect_processes_in`, so
polling and quitting agree on what counts as "part of the game".

**Regression test: `scripts/session-quit-safety-test.sh`.** It rebuilds the
dangerous shape in a sandbox — a process group holding a *bystander* (cwd
outside the install dir, standing in for niri) and a *game* (cwd inside it) —
then drives the real binary headless through launch and quit and asserts the
game died and the bystander did not. The test was checked against the old code
before being trusted:

| binary | game | bystander | verdict |
| --- | --- | --- | --- |
| old group-kill | dead | **dead** | FAIL — reproduces the logout |
| fixed | dead | alive | PASS |

Also folded in from the same session, unrelated to the incident:

- `find_process_in` matched on a bare string prefix, so `.../common/Overwatch`
  would claim a process belonging to `.../common/Overwatch 2`. Matching now
  stops at a path separator.
- `fetch_steam_art` treated *any* curl failure as "this game has no art" and
  wrote a permanent marker file. A timeout or an offline moment cost a game its
  cover forever. Only curl's exit 22 (a real HTTP error under `--fail`) marks
  art as missing now.
- `main_menu` dereferenced `menus[selected]` without checking for an empty
  crossbar, turning a total layout failure into a crash.
- `session::poll()` moved from `games_menu::tick` to `main_menu::render`.
  `tick()` only runs for the *selected* column, so browsing away from Game
  stopped the supervisor tracking the running game.

**Known gap, deliberately not closed here.** Quit sends SIGTERM and never
escalates. A game that ignores it keeps running; the "Quit" row stays up so the
user can press again. Whether to follow with SIGKILL after a timeout is an M5
decision, not a bugfix.

**Still not run against real Steam.** The M3 caveat stands, and after this it
stands for a better reason: the next real-game test should be done from a TTY or
a nested compositor, not from the live desktop session.

---

## 2026-08-11 — M3 complete: launching and the game supervisor

**Status: M3 done**, with one caveat recorded at the bottom.

New `openxmb.session` module (`src/session.cppm` + `src/session.cpp`): a small
state machine, `idle → starting → running → idle`.

- **Launch** double-forks and `setsid`s, so the game is never a child of the
  shell — no zombies, and signalling one never signals the other. Environment is
  injected on the way through, currently `SDL_JOYSTICK_HIDAPI=0` (forces SDL
  games onto evdev so M5's `EVIOCGRAB` can actually take the pad away) and
  `OPENXMB_LAUNCHED=1`.
- **Tracking works by scanning `/proc`,** not by watching the spawned pid. This
  is the crux: `steam -applaunch` hands off to the already-running Steam client
  and exits immediately, so the pid we spawn is worthless. Instead we look for a
  process whose `exe` or `cwd` resolves inside the game's install directory,
  which is the reliable link between a library entry and a real process.
  Rate-limited to one scan a second.
- **Exit detection** tolerates a launcher swapping one process for another under
  the same install directory (Proton does this), only declaring the game over
  when nothing under the directory is left. Gives up after 180s if the game
  never appears.
- **Quit** signals the process group, asking the kernel for the pgid via
  `getpgid` rather than assuming `pid == pgid` — the process found by scanning
  `/proc` is usually not the group leader.

In the UI, a **"Quit &lt;title&gt;" row appears at the top of the Game column**
while a game runs (PS3 behaviour: quitting is always one press away), showing
"Starting …" during the launch window. `games_menu::tick` polls the supervisor
and rebuilds the column when the running game changes.

Verified end to end with a sandboxed Steam rather than a real one: a fake
`$HOME` containing a synthetic `libraryfolders.vdf` + `appmanifest_999999.acf`,
and a stub `steam` on `PATH` that `cd`s into the install dir and execs a
long-lived process — exactly the re-parenting shape a real game has. The log
shows the whole lifecycle:

```
Library: found 1 Steam game(s) across 1 librar(y/ies)
Games: launching Fake Game (steam)
Session: launched Fake Game, waiting for its process
Session: Fake Game is running as pid 183337     <- found by /proc scan, not the spawned pid
Session: asking Fake Game (pid 183337) to quit  <- triggered from the XMB
Session: Fake Game exited
```

and no stray processes left behind. A separate run confirmed the "Quit Fake
Game" row renders at the top of the column while running.

**Caveat — not yet run against real Steam.** Launching an actual 45GB title
takes over the display and was not something to do unattended. The stub
exercises every line of the real path (real scan → real launch args → real
detached spawn → real `/proc` tracking → real signal), but the one thing it
cannot prove is that Steam's own process layout matches the assumption that the
game's `exe`/`cwd` sits under `steamapps/common/<installdir>`. Worth one manual
run of a small game.

Also fixed a testing-harness bug worth remembering: `pkill -f "sleep 120"`
matched the driver shell itself, because the pattern appeared inside its own
command line. Use `pkill -x -f` for exact matches when scripting these tests.

Next: M4 — the Wayland layer-shell backend in AuroreEngine.

---

## 2026-08-11 — M2 complete: game library service

**Status: M2 done.** 57 games in one column with real cover art.

New `openxmb.library` module (`src/library.cppm` + `src/library.cpp`):
- A tolerant **text VDF parser** for `libraryfolders.vdf` and `appmanifest_*.acf`.
  Keys are lower-cased on the way in because Valve mixes case (`appid` but
  `LastPlayed`), and a malformed file returns what it parsed instead of throwing.
- **Steam scanner** across every library folder. Filters out Proton, the Steam
  Linux Runtimes and Steamworks redistributables, and skips anything without
  `StateFlags & 4` (fully installed) so half-downloaded games don't appear.
- **Lutris scanner** via `lutris --list-games --json`. Chosen over reading
  `pga.db` directly: no SQLite dependency, and it already resolves cover paths.
- Cache at `~/.cache/openxmb/library.json`, written atomically (temp + rename).

New `games_menu` column type (`type: "games"` in `layout.json`). It shows the
cached library instantly, rescans on a background thread, and swaps results in
via a new `menu::tick()` virtual that `main_menu::render` calls once a frame for
the selected column. Default sort is **recently played first** (from the ACF's
`LastPlayed`), which a plain `.desktop` scan cannot do; `"category":
"alphabetical"` switches it. Options button rescans.

Two real bugs found by running it:
1. **Duplicate games.** First scan reported 87 Steam games. `~/.steam/steam` is a
   symlink to `~/.local/share/Steam` and `libraryfolders.vdf` names the latter,
   so the same `steamapps` was scanned under two names. Fixed by canonicalising
   library paths (`weakly_canonical`) before de-duplication. Now 53 Steam + 4
   Lutris = 57, all unique.
2. **Missing cover art.** Only 21 of 45 installed games had any local art —
   Steam only populates `appcache/librarycache` for games it has actually
   displayed. Fixed with a keyless fallback to the public store CDN
   (`cdn.cloudflare.steamstatic.com/steam/apps/<appid>/library_600x900.jpg`),
   cached forever in `~/.cache/openxmb/art/`, with a `.missing` marker so a game
   with genuinely no art costs one request ever. `OPENXMB_NO_ART_DOWNLOAD=1`
   keeps the scan strictly offline. Cover coverage went **21/45 → 50/57**.

Verified by running: the Game column renders portrait box art, ordered
Deadlock / Overwatch / Black Ops / Space Marine 2 / MechWarrior Online …, i.e.
genuinely by last-played.

**Heroic is deliberately not scanned.** Its config directory exists but every
store is empty (no `gog_store/installed.json`, no legendary or nile installs;
one junk sideload entry titled "Title"). Writing a scanner for a source with
nothing in it is speculative work — it goes in when there is something to find.
`PLAN.md §3 S2` still lists it.

Next: M3 — launching and the game supervisor.

---

## 2026-08-11 — M1 complete: data-driven menu layout

**Status: M1 done.** Columns now come from JSON and hot-reload.

New `openxmb.layout` module (`src/layout.cppm` + `src/layout.cpp`) parses a
`layout.json` into a list of `column_spec`. `main_menu::preload` no longer
hardcodes the ten columns; it calls `layout::load()` and runs each spec through
`main_menu::make_column`, a registry keyed on `type`
(`users` / `settings` / `files` / `applications` / `placeholder`).

Adding a *new kind* of column is still C++ — deliberate, this is a schema and
not a plugin system (`PLAN.md §4 M1`). Adding, removing, reordering, renaming
and re-pointing columns is pure JSON.

Resolution order: `$OPENXMB_LAYOUT` → `~/.config/openxmb/layout.json` →
`<asset dir>/layout.json` → compiled-in default.

Hot-reload: `main_menu::render` polls the file's mtime once a second and
rebuilds on change. Rebuilding tears down submenu state first — `current_submenu`
and `submenu_stack` are raw pointers into `menus`, so replacing the vector
without clearing them would dangle. The highlighted column is preserved **by
id**, not index, so inserting a column on the left doesn't move your selection.

Verified by running, not by inspection:
- Stock file loads: *"Loaded layout from …/layout.json with 10 column(s)"*.
- Hot-reload: overwrote `layout.json` mid-run with a 5-column layout →
  *"Layout file changed, rebuilding the crossbar"* → 5 columns, shell kept
  running, selection preserved.
- Reorder + rename + filter: a layout putting `game` first with
  `"name": "GAMES"` renders as GAMES in first position with the Steam titles
  still correctly filtered by the `Game` desktop category.
- Malformed JSON: a deliberately broken file logs the parse error and falls back
  to the built-in layout instead of failing to boot. A bad layout can never
  brick the shell.

Also: `layout.json` is staged into the dev build tree and the install tree
alongside the other shell assets.

Next: M2 — the game library service.

---

## 2026-08-11 — M0 complete: builds and runs on CachyOS + Niri

**Status: M0 done.** The XMB is on screen at 60 FPS.

Every M0 risk either cleared or was never real:
- **Built clean on the first attempt.** FFmpeg 9.0 (libavutil 61 / libswscale 10)
  did *not* break the video player, which was the predicted first casualty.
  One warning only (`nodiscard` on `std::vformat` in `config.cpp:211`).
- **Korthos `low_latency` implicit Vulkan layer is harmless here.** Real
  swapchain, real window, no crash. Do not chase this ghost again.
- **Disk:** reclaimed 11.5 GiB from the pacman cache (`paccache -rk1` +
  `-ruk0`); root went 32G → 44G free. `/satassd` has 429G free if a build tree
  ever needs to move.
- Installed `sdl2_mixer` (hard `find_package` requirement) and
  `wayland-protocols` (needed for the M4 layer-shell backend).

Verified by running:
- Headless render of 20 frames → correct XMB with wave background, columns and
  the settings/users menus.
- Windowed on Niri for 12s → **59.8 FPS**, rock steady. Note it sits at 60 on a
  165 Hz display despite `max-fps: 100`; present-mode selection is worth a look
  in M7, not now.
- Scripted navigation (see harness below) → columns and rows traverse correctly.

Changes made:
- `CMakePresets.json`: `default` now pins `clang`/`clang++` and
  `DREAMRENDER_LOCAL=$env{HOME}/Projects/AuroreEngine`, so
  `cmake --preset dev && cmake --build --preset dev` works with no extra flags
  and builds against our engine fork. Windows presets deleted.
- `.github/workflows/ci.yml` deleted. It was an Ubuntu + macOS-14 matrix; on a
  private repo it burns Actions minutes, and it could never pass now that the
  build wants a local engine checkout.

**Testing harness discovered — use this from now on.** AuroreEngine's headless
mode reads commands on stdin (`window.cppm:1364`), including
`keyboard down|up <scancode> <sym> <mod>`. Combined with
`DREAMRENDER_HEADLESS_OUTPUT_DIR` this drives the real UI and dumps frames as
JPEGs, so navigation can be tested without taking over the display:

```sh
cd build/dev
export XMB_ASSET_DIR=$PWD/share/shell XMB_LOCALE_DIR=$PWD/locales
{ sleep 3; echo "keyboard down 79 1073741903 0"; echo "keyboard up 79 1073741903 0"; \
  sleep 2; echo quit; } | \
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./XMS.bin
```

**Unexpected finding that affects M2:** the Game column is *already* populated —
`applications_menu` scans `.desktop` files and Steam writes one per installed
game, so ~45 titles list by name today. What is missing is what actually
matters: cover art (entries render with blank icons), the non-`.desktop` sources
(Heroic, Lutris, ROMs), and any notion of launching-and-tracking. M2's scope is
unchanged, but the starting point is better than assumed.

Next: M1 — data-driven menu layout.

---

## 2026-08-11 — Fork, research, plan

**Status: M0 not started.** Nothing has been built yet.

Done:
- Forked `phenom64/OpenXMB` → `BeLikeBrett/OpenXMB` (private) at `84f153f`,
  cloned to `~/Projects/OpenXMB` with `upstream` remote retained.
- Forked `phenom64/AuroreEngine` → `BeLikeBrett/AuroreEngine` (private) at
  `a55db74`, cloned to `~/Projects/AuroreEngine`. That SHA is exactly what
  upstream OpenXMB pins, so the two forks are in sync at fork time.
- Surveyed upstream: 52 commits, ~11.8k lines, C++23 modules, Vulkan + SDL2,
  last activity 2026-05-27. Read upstream's own roadmap (`milestones.txt`) and
  assessed it — see `docs/RESEARCH.md §3` for where we keep and where we depart.
- Evaluated four in-game-overlay architectures and chose wlr-layer-shell over
  gamescope atoms, Vulkan-layer injection, and writing a nested compositor.
  Rationale and rejections in `docs/RESEARCH.md §4`.
- Verified locally, by running it rather than assuming:
  - C++23 named modules build and run under **both** clang 22.1.8 and gcc 16.1.1
    with CMake 4.4.2 + Ninja. The scariest toolchain risk is not a risk.
  - Vulkan 1.4.354 on AMD RX 7800 XT (RADV NAVI32).
  - `GAMESCOPE_EXTERNAL_OVERLAY` really does exist in the installed gamescope
    3.16.23 — evaluated and rejected anyway.
  - User is in the `input` group, so evdev + `EVIOCGRAB` need no root, no udev
    rule, no setuid. This is what makes the gamepad-isolation design viable.
  - Steam artwork is all local at
    `~/.steam/steam/appcache/librarycache/<appid>/` in the newer per-appid
    directory layout — 45 installed titles, no network needed for covers.
- Wrote `PLAN.md`, `CLAUDE.md`, `FORK.md`, `docs/RESEARCH.md`.

Decisions taken (see `PLAN.md §2`): Niri client only, no custom session;
layer-shell overlay; games are never paused; `EVIOCGRAB` + `SDL_JOYSTICK_HIDAPI=0`
for pad isolation; disc media cut; music, libretro and CEF kept with CEF last.

Open risks carried into M0:
- Root filesystem at 99% (32G free) — top practical risk.
- `sdl2_mixer` is not installed and `find_package` requires it; needs
  `sudo pacman -S sdl2_mixer`.
- FFmpeg 9.0 here vs upstream's Ubuntu 24.04 target — expected first build break
  in the video player.
- Korthos `low_latency` implicit Vulkan layer is enabled system-wide on this box
  and has broken other Vulkan clients before. Smoke-test early so its failures
  are not misdiagnosed as ours.

Next: M0 — install `sdl2_mixer`, build, fix breakage, get the XMB on screen.
