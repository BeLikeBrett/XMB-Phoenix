# XMB Phoenix Fork — Research Findings

Date of survey: 2026-08-11. Everything below was verified against the real
upstream repos and against this machine, not recalled.

---

## 1. What upstream actually is

### `phenom64/OpenXMB` (forked to `BeLikeBrett/XMB Phoenix`, private)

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

Lineage: XMB Phoenix is a reinterpretation of **`JnCrMx/xmbshell`** (464 commits,
more active, C++20, Linux-focused). XMB Phoenix's additions over xmbshell are the
PS3-accurate "original" background renderer (`original_renderer.cppm` +
`original_particles.cppm`), the blur/zoom modal overlay work, macOS (MoltenVK)
and Windows (vcpkg/Clang) support, and Syndromatic branding.

**Why we forked XMB Phoenix and not xmbshell:** the `original_renderer` wave +
particle pass is the closest thing to the real PS3 background that exists in
open source, and the modal blur/zoom polish is genuinely nice. The cost is that
XMB Phoenix carries macOS/Windows portability weight we do not need.

### `phenom64/AuroreEngine` (forked to `BeLikeBrett/AuroreEngine`, private)

~6k lines. `src/window.cppm` (1463 lines) is the whole windowing/Vulkan
bring-up: SDL2 window → `VK_KHR_surface` → swapchain → `phase` render loop.
Also `gui_renderer`, `font_renderer` (FreeType), `image_renderer`,
`simple_renderer`, `resource_loader`, `input`, `texture`.

XMB Phoenix pins the engine at `a55db74` via `FetchContent`. That commit is exactly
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

> **Superseded on 2026-12-27.** The shell is now the parent of what it starts, in a gamescope
> of its own (`docs/STAGE.md`). The layer-shell overlay below is still what runs without the shell.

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
  is what `tests/layer-shell-test.sh` does.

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
with Crab Game. See `CLAUDE.md` rule 7 and the incident entry in `docs/PROGRESS.md`.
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
   compositor-ish clients. Needs an early smoke test against XMB Phoenix, before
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

> **What the console actually does now lives in
> [`docs/research/PS3-XMB-REFERENCE.md`](PS3-XMB-REFERENCE.md).** That document is the
> implementation reference — the complete sound table, the complete menu
> row → icon inventory, fonts, geometry, the `.p3t` theme format and the
> interaction timings, each with its source tier. This section stays as the
> record of *how* the fork researches the console; put new findings about the
> console in the reference, not here.
>
> It also corrects four things below and in `docs/PROGRESS.md` — see its §8.
> Most importantly: **the XMB's visible icons are theme resources, not plugin
> RCO resources**, which is why text-based rows have looked wrong.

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

**Both were implemented and verified by re-measuring XMB Phoenix through the same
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

## 9. The background is a recording of the console, not a shader

Every attempt to reproduce the XMB wave procedurally — `wave_renderer`, then
`original_renderer`, then `spline_renderer` ported from the reference WebGL
implementation — got close and stayed wrong. The background is now the
console's own, recorded off RPCS3 running firmware 4.93's `vsh.self` and played
back as video. How the capture was made, and how the crossbar icons and text
were removed from it, is in `/satassd/rpcs3-xmb/wave/README.md`;
`~/Videos/XMB-WAVE-STATUS.md` is the capture side's own running status.

**The files.**

| file | what it is |
| --- | --- |
| `~/Videos/xmb-wave-24h.mkv` | the master. 2560×1440 HEVC qp18, 8-bit full range, 24 h 2 min, 65 GB, one unbroken segment. Never modified; fingerprint `544afed5ade8035f09d3ab6b3add5113` over the first 100 MB. |
| `~/Videos/xmb-wave-30min.mkv` | a 30 min `-c copy` slice of the master for development. Same bits, no re-encode. |
| `xmb-sample-{0600,1300,1900,2330}-*.mkv` | 20 s samples across the day, **already re-centred** — they are not raw crops. |

Config: `background-type: "video"`, `background-video: <path>`, and
`background-video-rect` (below). Read at startup; `~` expands.

**Playback.** `src/render/components/video_background.cppm`. One private thread
decodes and converts; the render thread only memcpys a finished frame into a
per-swapchain-image staging buffer and records the upload, so nothing about the
video runs on the critical path. Frames are presented against a `steady_clock`
started at the first frame, so playback runs at the source's own rate whatever
the shell renders at, and the file plays **in order from the start** when the
shell boots, looping at the end.

### 9.1 The geometry, and what full-screen playback costs

The recorder's own log (`/satassd/rpcs3-xmb/wave/logs/rec-seg-001.log`) says
`selected region 640,700 2560x1440`, out of a console frame of 3840×2160. So
the capture is the **centre two-thirds horizontally and the bottom two-thirds
vertically** of what the console draws. 55 % of the console's frame is not in
the file at all.

That leaves two options and no third:

* **Full-screen** (`background-video-rect: [0,0,1,1]`, the default). Everything
  in the wave is **1.5× larger** than the console draws it, relative to a
  crossbar that is laid out in console proportions.
* **Placed** (`[0.166667, 0.324074, 0.666667, 0.666667]`, the measured crop).
  Correct scale and position, but 55 % of the screen has no source and has to
  be synthesised. Tried, with edge continuation and a distance-proportional
  blur along the edge: the top reads well, because the console's own top third
  is smooth gradient, but the left and right bands read as visible streaking.

**Full-screen is the shipped default**, because the re-centring tooling is built
around it and because the alternative's synthesised sides look worse than the
magnification does. The `rect` knob stays so a future full-frame capture drops
in without a code change.

**Borrowing the missing sides from elsewhere in the same clip does not work**,
which is worth recording so it is not tried twice. The wave drifts right, so in
principle content off the left edge scrolls into frame later. Measured by
normalised cross-correlation of a 2560×700 band against itself at increasing
time offsets:

| gap | best offset | correlation |
| --- | --- | --- |
| 2 s | 88 px | 0.88 |
| 5 s | 544 px | 0.84 |
| 10 s | **544 px** | 0.83 |
| 15 s | **544 px** | 0.84 |
| 45 s | 190 px | 0.36 |

An identical best offset at 5, 10 and 15 s means the field is **not
translating** — the ribbons reorganise in place, and the ~44 px/s seen at short
gaps is local motion, not scroll. Content off the left edge never arrives
intact. Only a full-frame re-capture recovers it, and the icon band at y 500–660
sits *above* the wave, so it is gradient that `recentre24.py`'s existing sky
synthesis could fill.

### 9.2 Verified, not assumed

| Claim | Evidence |
| --- | --- |
| The shell shows the source's exact pixels | Headless render at 2560×1440 against the matching source frame: **mean absolute difference 0.0000, maximum 0** over a 1200×380 UI-free region. Sampling must be frame-accurate — a neighbouring frame reads ~0.17 mean / 15 max, which is frame offset, not loss. |
| Playback is 1× and in order | 20 s headless run; the last frame matched source *t* = 19.25 s with a sharp minimum. |
| Decoding is affordable | 1440p HEVC decodes at 684 fps here (11× real time, 12 threads); the shell sits at ~25 % of one core with the video running. |
| The master is 60 fps, not 62.5 | `r_frame_rate` reports 125/2, but packet timestamps are 16.7 ms apart. 125/2 is the lowest rate that represents millisecond-quantised timestamps — an artifact, not the rate. **Do not "correct" it with `-itsscale`**; that was tried and it made playback 58 fps. |

**Colour conversion is libswscale's default on purpose** for the master. It
carries no colour tags and `wf-recorder` was given no colour flags, so
swscale's defaults are the exact inverse of what encoded it. A tagged clip (the
re-centred samples are `bt709`, 10-bit, full range) is converted with the matrix
it declares instead. The J-suffixed pixel format is mapped to the plain one with
`srcRange` set explicitly, because passing the J format makes swscale warn once
per frame; this was checked bit-identical before and after. The full-range trap
that nearly ruined the capture is documented in
`~/Videos/XMB-WAVE-STATUS.md`.

### 9.3 Sharpening, and why it belongs in the shader

The shell shows the file's pixels exactly (§9.2), so anything soft is soft in
the file — a diffuse wave through two generations of HEVC. Sharpening therefore
has to add local contrast rather than recover detail, and the place to do it is
at draw time, not baked in: no third encode generation, no disk, and the
strength can be retuned without re-rendering hours of video.
`background-video-sharpness`, 0 to 1, applied in `shaders/video_bg.frag`.

**AMD FidelityFX CAS, not an unsharp mask.** CAS scales its boost by how much
headroom the local 3×3 neighbourhood has, so flat gradient is left alone while
ribbon edges and the sparkle stars get the contrast. Measured on one fixed
source frame (2026-08-14), so the numbers are the filter and not two different
moments of playback:

| strength | wave detail | wave noise | sky detail | sky noise |
| --- | --- | --- | --- | --- |
| 0.00 | 0.00010 | 0.00673 | 0.00076 | 0.01084 |
| 0.50 | 0.00032 | 0.00679 | 0.00169 | 0.01142 |
| 0.75 | 0.00041 | 0.00683 | 0.00208 | 0.01168 |
| 1.00 | 0.00063 | 0.00695 | 0.00299 | 0.01235 |

"detail" is mean |horizontal gradient|; "noise" is the standard deviation of
what survives a 9-tap high-pass, which is where banding and compression texture
would show. At full strength the wave gains **6.3× local detail for 3 % more
noise**. The sky is the constraint, not the wave, but it turns out to be a very
soft one — CAS barely touches it, because flat gradient has no local contrast
for the filter to act on.

Re-measured against the shipped re-centred file (qp14 10-bit), relative to 0.6:

| strength | wave detail | sky noise vs source |
| --- | --- | --- |
| off | 0.46× | 1.00× |
| 0.60 | 1.00× | 1.01× |
| 0.75 | 1.14× | 1.01× |
| **0.80** | **~1.20×** | **~1.02×** |
| 1.00 | 1.62× | 1.03× |

**0.8 is the shipped default.** It doubles-and-a-bit the source's local detail
while leaving sky noise within 2 % of untouched, and shows no ringing or
banding on a 1:1 crop. The headroom above it is real if more is ever wanted.

Measuring this by rendering the shell twice at different settings does **not**
work: playback is wall-clock driven, the two runs land on different video
frames, and the difference measured is mostly the content moving. Apply the
filter to a single decoded frame instead.

### 9.4 The specks at the top of the screen — CAS amplifying grain

Reported 2026-08-14: faint dots scattered across the sky near the top of the
screen. Three questions, answered in order.

**Does the console do this?** Yes. Measured with a morphological top-hat (a
point detector that ignores ribbons) over six 3840×2160 RPCS3 frames and four
moments of the re-centred file, binned by fraction of screen height:

| region | console (median) | re-centred file (median) |
| --- | --- | --- |
| top 10 % | 80.8 /Mpx | 118.3 /Mpx |
| 10–20 % | 94.9 /Mpx | 96.7 /Mpx |

The console's own sparkle field reaches the top of the frame at the same order
of density, and the per-frame spread on the console (0 to 390 in the top 10 %)
covers the file's value. **The content is right; nothing to fix there.**

**So what changed?** The sharpening. CAS measures contrast as a *ratio*, so a
one-level wobble in near-flat sky reads as significant to it. Applied to the
frame matching the report, ungated CAS at 0.8 turned **271 specks/Mpx into
31 475** — a 116× amplification of grain that is invisible in the file itself.
That is what was photographed.

**The fix** is an absolute noise floor on top of CAS's relative measure. A plain
3×3 range cannot separate the two, because the ribbons are smooth enough that
their 3×3 contrast looks like grain; what separates them is *coherence* — grain
is isolated pixels, a ribbon edge is sustained. So the gate measures luma range
over a 17-tap sparse probe (the 3×3 plus a ring at radius 2–3) and fades
sharpening in from 3 to 6 levels:

| | top-band specks/Mpx | wave detail |
| --- | --- | --- |
| source | 271 | 0.00036 |
| CAS 0.8, ungated | 31 475 | 0.00122 |
| **CAS 1.0, gated** | **395** | **0.00046** |

1.5× the source's speck count instead of 116×, and the wave still gains. In the
running shell the gated pass measures **2.46× the source's local detail against
1.56× with sharpening off**. Shipped default is now **1.0** — with the gate in
place the strength costs nothing in specks, so it may as well be at maximum.

**Two measurement traps, both hit while chasing this:**

1. **The top 300 rows of a *rendered* frame contain UI** — the Restart/Turn Off
   prompts and the clock. A point detector counts their text as thousands of
   specks and swamps the signal. Measure a UI-free strip (x 60–480 works).
2. **A numpy model of CAS must work in linear light.** The shader samples an
   `_Srgb` texture, so it sharpens linear values; modelling it on 8-bit sRGB
   bytes gives the wrong answer. The gamma-space model said the gate cost most
   of the sharpening benefit, which the real pipeline contradicts.

**Frame pacing.** The queue is 8 frames deep and the clock rebases onto the
decoder once playback falls 0.15 s behind. Both numbers exist because a shallow
queue makes the decoder the bottleneck whenever the shell renders slower than
the source runs, and playback then slips until it has to jump — a large jump is
what reads as the background lurching.

## 10. Sources

- <https://github.com/phenom64/OpenXMB>
- <https://github.com/phenom64/AuroreEngine>
- <https://github.com/JnCrMx/xmbshell>
- <https://github.com/ValveSoftware/gamescope>
- <https://deepwiki.com/ValveSoftware/gamescope/2.3-wayland-server>
- <https://github.com/Plagman/gamescope/issues/288> (external application overlay)
- <https://wiki.archlinux.org/title/Gamescope>
- <https://deepwiki.com/iw4x/launcher/6.1-steam-library-detection-and-vdfacf-parsing>
