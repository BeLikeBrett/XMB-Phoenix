# OpenXMB Fork — Research Findings

Date of survey: 2026-08-11. Everything below was verified against the real
upstream repos and against this machine, not recalled.

---

## 1. What upstream actually is

### `phenom64/OpenXMB` (forked to `BeLikeBrett/OpenXMB`, private)

| Fact | Value |
| --- | --- |
| Base commit at fork | `84f153f` "Prepare 0.1.0 beta release" |
| Last upstream activity | 2026-05-27 (one burst; before that, Sep 2025) |
| Commits | 52 |
| Source size | ~11.8k lines under `src/` |
| Language | C++23 **with modules** (`.cppm` partitions) |
| Renderer | Vulkan via `AuroreEngine` (a rebrand of `dreamrender`) |
| Window/input/audio | SDL2 + SDL2_image + SDL2_mixer |
| Build | CMake ≥3.28 + Ninja, `FetchContent` for engine/i18n/argparse/json |
| License | GPLv3 (engine parts MPL-2.0) |

Lineage: OpenXMB is a reinterpretation of **`JnCrMx/xmbshell`** (464 commits,
more active, C++20, Linux-focused). OpenXMB's additions over xmbshell are the
PS3-accurate "original" background renderer (`original_renderer.cppm` +
`original_particles.cppm`), the blur/zoom modal overlay work, macOS (MoltenVK)
and Windows (vcpkg/Clang) support, and Syndromatic branding.

**Why we forked OpenXMB and not xmbshell:** the `original_renderer` wave +
particle pass is the closest thing to the real PS3 background that exists in
open source, and the modal blur/zoom polish is genuinely nice. The cost is that
OpenXMB carries macOS/Windows portability weight we do not need.

### `phenom64/AuroreEngine` (forked to `BeLikeBrett/AuroreEngine`, private)

~6k lines. `src/window.cppm` (1463 lines) is the whole windowing/Vulkan
bring-up: SDL2 window → `VK_KHR_surface` → swapchain → `phase` render loop.
Also `gui_renderer`, `font_renderer` (FreeType), `image_renderer`,
`simple_renderer`, `resource_loader`, `input`, `texture`.

OpenXMB pins the engine at `a55db74` via `FetchContent`. That commit is exactly
`AuroreEngine`'s HEAD, so the two forks are in sync at fork time.

---

## 2. What upstream says it still has to do

From `milestones.txt` (upstream's own roadmap, YAML-ish):

| ID | Goal | Upstream status |
| --- | --- | --- |
| M1 | Scaffold, static XMB, JSON config | done |
| M2 | Navigable XMB with text + icons | done (placeholder art) |
| M3 | Music playback + visualiser + ducking | **planned, unstarted** |
| M4 | Video player | software decode present; HW accel + subtitles planned |
| M5 | Libretro emulation overlay | **planned, unstarted** |
| M6 | CEF web browser (OSR) | **planned, unstarted** |
| M7 | DVD / Blu-ray disc media | **planned, unstarted** |
| M8 | Perf / release pass | wip |

`src/modules/{browser,disc,libretro}.cppm` exist but are stubs behind
`ENABLE_BROWSER` / `ENABLE_DISC_MEDIA` / `ENABLE_LIBRETRO`, all default `OFF`.

**Critically: nothing in upstream's roadmap covers what this fork is for.**
There is no game library, no game launching, no process supervision, and no
in-game overlay anywhere in upstream's plan. Upstream's "overlay" language in M5
means *libretro's own* overlay inside the shell's own window — not an overlay
drawn on top of a separate, already-running game. That whole axis is new work.

---

## 3. Assessment of upstream's plan — where we agree and where we don't

### Agree, keep as-is
- **M3 music + visualiser.** Genuinely missing, genuinely part of the XMB
  identity, and cheap: SDL2_mixer is already a dependency and the engine already
  has the renderers needed for a visualiser.
- **Data-driven menu layout.** Upstream lists it as "optional, later". We
  promote it to *required*, see below.
- **Icon atlas + LRU cache.** Right call. Becomes load-bearing the moment a
  Games column with 45+ pieces of cover art exists.
- **JSON config as the single source of truth.** Already true, no YAML anywhere
  despite `milestones.txt` being YAML-shaped. Keep it.

### Disagree — changing course

1. **Perf as a milestone (M8) is premature.** Upstream schedules a perf pass as
   its own numbered milestone. The only performance number that will ever matter
   for this fork is *"what does the XMB overlay cost while a game is rendering at
   full tilt"* — and that number cannot be measured until the overlay exists.
   Moving perf work after the overlay, and making it measurement-driven rather
   than a checklist.

2. **Data-driven menus are not optional.** Upstream keeps XMB layout in C++
   (`main_menu.cppm`, `menu/*.cppm`) and calls JSON layout a maybe. Every new
   column then costs a C++ edit and a module rebuild. Since this fork adds at
   minimum a Games column plus per-source sub-columns (Steam / Heroic / Lutris /
   Flatpak / ROMs), this gets done *before* the library work, not after. Scope is
   deliberately small: a JSON schema for columns/items, not a plugin system.

3. **Cross-platform parity is dead weight here.** Upstream carries MoltenVK
   paths, a vcpkg manifest, MSVC `#embed` workarounds, and a Linux+macOS CI
   matrix. This is a personal Linux build. Policy: don't *break* other platforms
   gratuitously, but never let them constrain a design. Everything Linux-only
   (layer-shell, evdev, Steam/Heroic/Lutris paths) goes behind
   `if(LINUX)` / `#if defined(__linux__)` guards and ships regardless.

4. **Disc media (M7) is cut.** No drive, no keys, no interest.

5. **CEF browser (M6) goes last.** Wanted, but it drags in ~1GB of build
   artifacts and this machine's root filesystem is at 99% (32G free). It is
   scheduled dead last and gated on disk headroom.

6. **Repo hygiene.** Upstream commits `.DS_Store` files (root, `src/`,
   `src/app/`, `src/render/`) and PNG screenshots inside `interfaceFX/`. Cleaned
   in the fork; `.gitignore` extended.

---

## 4. The in-game overlay — architecture decision

This is the hard part and the reason the fork exists. Four candidate designs
were evaluated.

### Option A — gamescope external overlay
gamescope 3.16.23 (installed) does define the X11 atom
`GAMESCOPE_EXTERNAL_OVERLAY` — confirmed by `strings /usr/bin/gamescope`,
alongside `GAMESCOPE_FOCUSABLE_WINDOWS`, `GAMESCOPE_FOCUSED_APP`, and friends.
`gamescopectl` ships and speaks the `gamescope-control` Wayland protocol.

**Rejected as the primary path.** It only works for games actually launched
inside a gamescope instance, requires `--expose-wayland` (which the local notes
flag as harmful to controller routing under ScopeBuddy), and makes the overlay's
availability depend on how a given game happened to be started. Kept as a
possible *additional* backend later, not the foundation.

### Option B — Vulkan layer injection (MangoHud model)
Draw XMB into the game's own swapchain from inside the game process via an
implicit Vulkan layer.

**Rejected.** Works for rendering, but there is no sane way to steal input from
the host process, it breaks on OpenGL/D3D-on-Proton paths differently, and this
machine already has a history of implicit-layer fallout (the Korthos
`low_latency` layer black-screening KWin). Not worth the blast radius.

### Option C — become a nested compositor (gamescope clone)
XMB hosts games as Wayland clients, so compositing an overlay is trivial.
**Rejected** as months of work reimplementing gamescope. (Also explicitly
declined.)

### Option D — wlr-layer-shell overlay surface on the host compositor ✅ **CHOSEN**

XMB stays a persistent process. While a game runs, it maps a
`zwlr_layer_shell_v1` surface on the **`overlay`** layer, full-screen on the
focused output, with `keyboard_interactivity = exclusive`.

Why this wins:
- The `overlay` layer is above *every* normal window by protocol, including
  fullscreen games and including a nested gamescope window. So it works for
  native games, Proton games, gamescope-nested games, Heroic, Lutris,
  emulators — uniformly, with no per-game special casing.
- niri (running `26.04-modified` here) implements wlr-layer-shell, and there is
  in-house precedent: `~/Projects/niri-app-search` already uses a layer-shell
  overlay surface successfully on this exact compositor.
- Transparency is free, so the live game shows through a dimmed scrim — which is
  what the in-game XMB looked like.
- Exclusive keyboard interactivity solves keyboard input routing at the
  protocol level.

Cost: AuroreEngine is SDL2-only, and SDL has no layer-shell support. A native
Wayland surface backend has to be written. That is the single largest new piece
of engine work and is scoped as its own milestone.

### Gamepad input isolation (the part layer-shell does *not* solve)

The compositor routes keyboard and pointer, but **not** gamepads — games read
`/dev/input/event*` (evdev) or `/dev/hidraw*` directly, and neither cares which
window has focus. So opening the overlay would otherwise leave the game still
responding to the stick.

Verified on this machine: user `brett` is in group `input` (gid 992), and
`/dev/input/event*` is `crw-rw---- root:input`. **No root, no udev rule, no
setuid needed.**

Design:
- A persistent evdev reader enumerates gamepads (devices advertising
  `EV_KEY`/`BTN_GAMEPAD`) and listens regardless of window focus — this is also
  how the Home/PS button (`BTN_MODE`) is caught while a game is focused.
- On overlay open: `EVIOCGRAB` every gamepad. The kernel then delivers those
  events to us only. Release on close.
- **Known gap:** SDL's HIDAPI backend (`SDL_JOYSTICK_HIDAPI`, on by default,
  used for DualSense/DualShock) reads `hidraw` and bypasses evdev entirely, so
  `EVIOCGRAB` does not stop it. Mitigation: we are the launcher, so we inject
  `SDL_JOYSTICK_HIDAPI=0` into the environment of games we start, forcing them
  onto the evdev path. Games *not* started by us remain a gap.
- **Upgrade path if the gap bites:** a `uinput` virtual pad proxy — grab the real
  device permanently, re-emit through a virtual pad that games see, and simply
  stop forwarding while the overlay is up. This is Steam Input's model. It also
  hides the Home-button press itself from the game. Deferred until proven
  necessary.

Decision taken: **games are not paused.** No `SIGSTOP`. The game keeps rendering
behind a dimmed overlay; online sessions survive.

### What building option D actually taught us *(verified 2026-08-11, M4)*

The design survived contact. Facts worth not rediscovering:

- **A layer surface anchored to all four edges with `set_size(0, 0)` is
  configured to the full output.** No need to query the output's mode and no
  race against a resolution change: the compositor hands back the size in the
  `configure` event. Verified at both 2560x1440 (DP-1) and 1920x1080 (DP-2).
- **Transparency needed no engine change.** Vulkan reported
  `supportedCompositeAlpha: { Opaque | PreMultiplied }` on the layer surface,
  and `window.cppm` already prefers `PreMultiplied` when offered. The existing
  `ingame_mode` clear colour (alpha 0.5) therefore renders as a genuine dimmed
  scrim over live windows, with no shader or render-pass work.
- **The compositor's first `configure` must arrive before Vulkan touches the
  surface.** `create()` blocks in `wl_display_roundtrip` until it does;
  committing a buffer to an unconfigured layer surface is a protocol error.
- **The layer-shell path selects a better present mode than the SDL one.**
  `Mailbox` with 5 swapchain images natively, versus `FifoRelaxed` with 4
  through XWayland. Both measure 59.8 FPS with the config's 100 FPS cap, so the
  60-on-a-165 Hz-display question from M0 is *not* an XWayland artefact. Still
  M7's problem, not M4's.
- **`wayland-scanner` output is not valid C++.** The layer-shell XML names
  `get_layer_surface`'s last argument `namespace`, which the scanner copies
  verbatim into the generated header. Fix is a one-word rename in the vendored
  XML — see `AuroreEngine/third_party/protocols/README.md`.
- **`xdg-shell` is a link-time dependency of the layer-shell protocol**, because
  `zwlr_layer_surface_v1::get_popup` references `xdg_popup`. Generate both or
  fail to link.
- **`wlr-protocols` is still not packaged**, but `wayland-protocols` 1.49 (which
  *is* installed, and supplies `xdg-shell`) is enough alongside a vendored copy
  of the one XML.
- **niri exposes the surface for verification.** `niri msg -j layers` lists
  namespace, output, layer and keyboard interactivity, so a test can assert the
  surface exists on the right layer instead of squinting at a screenshot. This
  is what `scripts/m4-layer-shell-test.sh` does.

Open for M5, not defects:
- The surface takes **no keyboard** (`keyboard_interactivity: none`) and there
  is no SDL window to receive keys, so nothing can drive the XMB in layer-shell
  mode yet. Input arrives with the evdev router.
- Nothing yet maps or unmaps the surface on demand — it is created at startup
  and lives for the process. Toggling is M5's job.

---

## 5. Game library integration — verified facts

All artwork is available **locally**; no network and no SteamGridDB dependency
for the common case.

### Steam
- Root: `~/.local/share/Steam` (with `~/.steam/steam` symlinked to it).
- Libraries: `steamapps/libraryfolders.vdf` — VDF text format, `"path"` per
  entry. Only one library on this box, containing **45 `appmanifest_*.acf`**
  files.
- Per-game metadata: `steamapps/appmanifest_<appid>.acf`, also VDF text
  (`appid`, `name`, `installdir`, `StateFlags`, `SizeOnDisk`).
- Non-Steam shortcuts: `~/.steam/steam/userdata/229618189/config/shortcuts.vdf`
  (binary VDF — different parser).
- **Artwork (confirmed present):**
  `~/.steam/steam/appcache/librarycache/<appid>/` containing
  `library_600x900.jpg` (portrait cover), `library_hero.jpg`,
  `library_hero_blur.jpg`, `logo.png`, `header.jpg`.
  Note this is the *newer* per-appid-directory layout, not the old flat
  `<appid>_library_600x900.jpg` naming — parsers written against old blog posts
  will miss it.
- `userdata/*/config/grid/` (custom art) is empty here.
- Launch: `steam -applaunch <appid>`. Steam reparents the game, so the launched
  pid is not the game — process tracking has to walk the tree or match on the
  install directory.

#### Real process layout of a running game *(verified 2026-08-11, Crab Game)*

Measured, not assumed — this is what a launched game actually looks like. Four
processes resolve inside `steamapps/common/<installdir>`:

```
pid=204574  pgid=188988  via=cwd  reaper
pid=204575  pgid=188988  via=cwd  srt-bwrap
pid=204638  pgid=204638  via=cwd  pv-adverb
pid=204662  pgid=204638  via=exe  Crab Game.x86_64
```

- The install-directory match **works**, and works for both native and
  containerised games: this one runs inside a **pressure-vessel** container
  (`srt-bwrap`, SteamLinuxRuntime soldier), not as a bare process. The game
  binary matches on `exe`; Steam's `reaper` matches on `cwd`.
- `/proc` reports **resolved** paths. `~/.steam/steam` is a symlink to
  `~/.local/share/Steam`, so any prefix comparison must canonicalise first or it
  silently matches nothing.
- SIGTERM to the game binary alone is sufficient; `reaper`, `srt-bwrap` and
  `pv-adverb` all exit once it does.

#### ⚠ Steam games share the compositor's process group

`pgid=188988` above **is niri's pid**. Under a systemd user session the user
manager starts the compositor, the bar and every terminal in one process group,
and Steam — launched from that session — inherits it, as do its games:

```
PID     PPID    PGID     SID     COMMAND
188988  791     188988   188988  niri
189046  791     188988   188988  qs        (brett-shell)
189639  791     188988   188988  kitty
193697  193588  188988   188988  steam
```

So `kill(-getpgid(game_pid), SIGTERM)` **logs the user out**. This is not
theoretical: it happened on 2026-08-11 with Overwatch 2 and again reproduced
with Crab Game. See `CLAUDE.md` rule 7 and the incident entry in `PROGRESS.md`.
Identify game processes individually and signal them by pid.

### Heroic (Flatpak `com.heroicgameslauncher.hgl` v2.22.0)
Config under `~/.var/app/com.heroicgameslauncher.hgl/config/heroic/`.
Launch: `flatpak run com.heroicgameslauncher.hgl --no-gui heroic://launch/<runner>/<appid>`.

### Lutris (native, `/usr/bin/lutris`)
Library DB: `~/.local/share/lutris/pga.db` (SQLite — easy, typed queries).
Cover art: `~/.local/share/lutris/coverart/`.
Launch: `lutris lutris:rungameid/<id>`.

### Flatpak apps + native desktop entries
`flatpak list --app` shows 15 apps (Prism Launcher, Sober, Minecraft Bedrock
Launcher, ModManager, etc.). Upstream's `applications_menu.cppm` already scans
`.desktop` files, so this is mostly a matter of classifying game vs app.

---

## 6. Toolchain verification on this machine

Everything below was actually run, not assumed.

| Check | Result |
| --- | --- |
| C++23 named modules, clang 22.1.8 + CMake 4.4.2 + Ninja 1.13.2 | ✅ builds and runs |
| C++23 named modules, gcc 16.1.1 | ✅ builds and runs |
| `clang-scan-deps` | ✅ present at `/usr/bin/clang-scan-deps` |
| Vulkan | ✅ 1.4.354, `AMD Radeon RX 7800 XT (RADV NAVI32)` |
| gamescope | 3.16.23-2, `gamescopectl` present |
| niri | `26.04 (v26.04-modified)` — the locally patched build |
| `/dev/input` access | ✅ user in `input` group |

Dependencies present: `sdl2-compat`, `sdl2_image`, `vulkan-headers`,
`vulkan-icd-loader`, `glslang`, `spirv-tools`, `shaderc`, `gettext`,
`nlohmann-json`, `spdlog`, `freetype2`, `glm`, `fmt`, `ffmpeg 9.0`, `wayland`.

**Missing / needed** *(both resolved — kept for the record)*:
- ~~`sdl2_mixer`~~ — hard `find_package(SDL2_mixer REQUIRED)`. Installed in M0.
- ~~`wayland-protocols`~~ — installed in M0; supplies `xdg-shell`.
  `wlr-protocols` was never packaged and is not needed:
  `wlr-layer-shell-unstable-v1.xml` is vendored in
  `AuroreEngine/third_party/protocols/` (M4 stage 2).

---

## 7. Risks

1. **Root filesystem is 99% full — 32G free** (`/dev/nvme0n1p2`, 1.8T, mostly
   Steam games). A modules-heavy C++ build tree is not small, and CEF later is
   ~1GB+. This is the top practical risk to the plan.
2. **FFmpeg 9.0 vs upstream's expectations.** Upstream targets Ubuntu 24.04-era
   FFmpeg. FFmpeg 9 removed and renamed APIs; the video player is a likely first
   build break.
3. **Implicit Vulkan layers on this box.** The Korthos `low_latency` layer is
   deliberately enabled system-wide here and is known to break other Vulkan
   compositor-ish clients. Needs an early smoke test against OpenXMB, before
   time is sunk into diagnosing a "our bug" that isn't ours.
4. ~~**Steam process tracking.**~~ **Resolved 2026-08-11 (M3).** Matching on the
   install directory works, including for pressure-vessel containerised games —
   see §5. It was fiddlier than it looked, but in an unanticipated way: the
   hazard was not *finding* the game but *stopping* it. See the process-group
   warning in §5.
5. **SDL2 vs a native Wayland surface in one process.** SDL is still wanted for
   audio (SDL2_mixer), controller enumeration and image loading while the video
   backend is bypassed. Needs care that `SDL_Init` without `SDL_INIT_VIDEO` still
   serves those subsystems.
   **Update 2026-08-11 (M4 stage 1):** SDL2 here negotiates
   `VK_KHR_xlib_surface`, i.e. it runs through **XWayland** and is not a Wayland
   client at all. That makes the split cleaner than feared — the native provider
   is not competing with an SDL Wayland connection, because there isn't one — but
   it also means nothing in the current path can be reused for layer-shell.
6. **Destructive code paths tested against the live session.** M3's quit path
   was first exercised on the running desktop and took it down. Anything that
   signals, grabs input or takes over the display gets a sandboxed harness
   first — see `docs/TESTING.md` and `CLAUDE.md` rule 8.

---

## 8. Matching the real XMB — sources, in order of authority

Added 2026-08-11, after a fidelity pass that initially leaned on the wrong
source. Anything claiming to describe PS3 behaviour should say which of these
it came from.

### 8.1 The console's own executable (best)

RPCS3 boots firmware 4.93's `vsh.self` — the actual XMB — and it renders. This
is the only source that answers questions about the crossbar itself, because
the crossbar's layout and motion live in `vsh.self`, not in any resource file.

Setup, findings and complete teardown instructions:
`/satassd/rpcs3-xmb/CLEANUP.md`. Measurements: `notes/xmb-geometry.md`.
It lives on `/satassd` because the root filesystem sits at 98%.

Gotchas already paid for:
- `--installfw` does **not** work with `--no-gui`; it silently refuses.
- First boot compiles ~389 PPU modules and takes several minutes. The cache
  makes later boots quick.
- It boots into the first-run setup wizard, not the crossbar.
- `pkill -f rpcs3...` matches the shell running it. Kill by pid, skipping self
  — the same trap §3 of `docs/TESTING.md` records for `pgrep -f`.

**Measure against the gradient, not absolute brightness.** The XMB's icons are
translucent silver over a strong vertical gradient, so a fixed threshold finds
nothing. Comparing each pixel to the median of its own row cancels the gradient
and finds them cleanly.

**Verified measurements** (normalised to screen height, which is how the
renderer's `base_size` works — `draw_image_a` yields an icon `base_size * H`
pixels wide because `renderImage` divides scaleX by the aspect ratio):

| Quantity | Real XMB | Was |
| --- | --- | --- |
| Category icon width | 0.0729 H | 0.075 when open — fine |
| Crossbar pitch | **2.545 icon widths** | **1.5** |
| Icon row centre | 0.2701 H | 0.25 — close |

**Not** verified: the category label's size. The background wave spans the full
screen width and contaminates every sampling band; estimates ranged 0.23–0.59.

### 8.2 The firmware's own resources

RCO animation trees carry real durations, in milliseconds, plus an `accelMode`
easing field. Every animation in the shipped RCOs is `duration="100"` with
`accelMode="0x0"`. Useful, but they cover button-prompt fades only.

Extraction is automated by `scripts/fetch-ps3-assets.sh`; the two decoders in
`tools/ps3-assets/` exist because the available tooling was wrong (RCOMage's
VAG converter) or absent (no Linux GIM decoder).

### 8.3 RetroArch — last resort

RetroArch's XMB driver is a reimplementation by people who cared, not the
thing itself. Its constants (`XMB_DELAY` 166.67ms, out-quad for position) were
used for the animation timing before §8.1 was available. **That timing is now
gone** — §8.5 replaced it with a measurement, and the RetroArch model turned
out to be the wrong *shape*, not merely the wrong duration. Nothing in the
crossbar's motion derives from RetroArch any more. Do not reach for RetroArch
when §8.1 or §8.2 can answer the question.

### 8.4 Observed but not yet quantified

- Background: teal/cyan at top fading to violet/purple at the bottom, wide soft
  translucent ribbons, many small star particles. Distinctly not the flat blue
  with thin bright ribbons that `shaders/original.frag` currently draws.
- Submenu rows extend above the crossbar as well as below.
- The clock sits in a bordered box; user avatars are rounded squares.
- Boot shows a PHOTOSENSITIVE EPILEPSY notice — black, white, left-aligned —
  before the XMB.

### 8.5 Scroll motion and key repeat *(measured 2026-08-11)*

Captured at 165 fps with a direction held, on DP-1 via direct KMS capture.
Full method, data and confidence notes:
`/satassd/rpcs3-xmb/notes/xmb-scroll-timing.md`.

**The motion is an exponential chase, not a fixed-duration tween.** Each frame
the console moves the rendered position a constant fraction of the *remaining*
distance toward a selection that jumps instantly on input:

    pos += (target - pos) * k,    k = 0.2411 per frame at 60 Hz  (tau = 60.4 ms)

The remaining distance decays by a constant 0.759 per console frame, which is
the signature of this model and of no other. Fitted against the same step:

| Model | RMS |
| --- | --- |
| exponential chase | **0.0128** |
| 167 ms + out-quad (the RetroArch-derived value it replaced) | 0.1115 |

Simulating the full eight-step slide tracks the capture to within **0.024 icon
pitches** mean error. So the previous timing was the wrong *shape*, not merely
the wrong duration — which is why no amount of tuning the duration fixed it.

**Key repeat is a constant rate**, recovered by inverting the update rule to
reconstruct the target staircase: **300 ms**, then **50 ms** horizontally and
~72 ms vertically. It does not accelerate — the horizontal intervals were a
flat `[18, 3, 3, 3, 3, 3, 3]` console frames.

**And yet the crossbar visibly accelerates while held**, which was the open
question. Because the target runs ahead of a position that only ever closes a
fraction of the gap, the lag grows from 1.00 to 1.31 icon widths and velocity
is proportional to lag: **14.5 → 19.0 pitches/s, a 1.3x wind-up**. It is an
emergent property of a constant `k` against a constant repeat rate, not an
acceleration curve — and a per-step tween cannot reproduce it, because it
restarts at zero velocity on every step. Brett's recollection was right about
the phenomenon; the mechanism is simpler than a hand-tuned ramp.

**Both were implemented and verified by re-measuring OpenXMB through the same
pipeline:** k = 0.2427 (tau 60.0 ms) against the console's 0.2337 (62.6 ms),
and a repeat schedule of 283 ms then a flat 50 ms.

Repeat had to move into the shell, because the input sources disagreed: a held
keyboard key arrived as a stream of `SDL_KEYDOWN`s at the *compositor's* rate
(niri: 600 ms then ~40 ms), while a held d-pad button arrived exactly once and
never repeated at all. `shell::begin_hold`/`tick_hold` now drive both, which
also filters the compositor's auto-repeat for free — a repeat is just another
`key_down` for a direction already held.

**Limits.** The crossbar has 9 categories and the Settings column 13 rows, so
the rate was only observed over 7 and 11 repeats; a change beyond that is
untested. The vertical `k` is not separately established, because a column's
row lattice *deforms* as it scrolls (the selected row renders larger and gains
a subtitle); the vertical repeat rate comes from steady-state velocity, which
is robust to that.

---

## 9. Sources

- <https://github.com/phenom64/OpenXMB>
- <https://github.com/phenom64/AuroreEngine>
- <https://github.com/JnCrMx/xmbshell>
- <https://github.com/ValveSoftware/gamescope>
- <https://deepwiki.com/ValveSoftware/gamescope/2.3-wayland-server>
- <https://github.com/Plagman/gamescope/issues/288> (external application overlay)
- <https://wiki.archlinux.org/title/Gamescope>
- <https://deepwiki.com/iw4x/launcher/6.1-steam-library-detection-and-vdfacf-parsing>
