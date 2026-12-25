# XMB Phoenix (Brett's fork) — PLAN

**This file is the source of truth for what we are building and in what order.**
`docs/PROGRESS.md` records what has actually happened. `docs/research/RESEARCH.md` records why
these decisions were made, with the evidence. If this file and the code disagree,
the file is wrong — fix it.

---

## 1. What this fork is for

Turn XMB Phoenix from "a pretty XMB-shaped desktop shell" into **a PS3-style console
front-end for this machine**:

1. **Shell mode** — a full-screen XMB you live in, like Steam Big Picture:
   browse and launch games from every source on the box, plus music, video,
   photos, settings.
2. **Overlay mode** — while a game is running, tap Home/PS and the XMB fades in
   *on top of the live game*, exactly like the PS3's in-game XMB. Navigate, then
   dismiss back into the game, or quit the game from the overlay.

Neither of those exists upstream, and neither is on upstream's roadmap. They are
the bulk of the work here.

## 2. Decisions already taken (do not relitigate)

| Decision | Choice |
| --- | --- |
| Session model | **Niri client only.** XMB is a persistent app inside the normal Niri session. No custom compositor, no separate login session. |
| Overlay mechanism | **wlr-layer-shell `overlay` layer**, full-screen, exclusive keyboard. Not gamescope atoms, not a Vulkan layer. |
| Game pause on overlay | **Never pause.** No `SIGSTOP`. Game keeps running behind a dimmed overlay; online sessions survive. |
| Gamepad isolation | `EVIOCGRAB` on open + inject `SDL_JOYSTICK_HIDAPI=0` into launched games. `uinput` proxy only if that proves insufficient. |
| Fork identity | `BeLikeBrett/XMB Phoenix`, **private**, name kept, `upstream` remote retained for merges. |
| Platforms | Linux is the only supported target. Other platforms may not be *gratuitously* broken but never constrain a design. |
| Background | **A recording of the console, not a shader.** The procedural attempts never matched; the wave is captured off RPCS3 and played back as video. "Original (PS3)" in Theme Settings *is* that recording. Classic keeps the shader. See `docs/research/RESEARCH.md §9`. |
| Cut from upstream roadmap | Disc media (DVD/Blu-ray) — dropped entirely. |
| Kept from upstream roadmap | Music + visualiser, libretro host, CEF browser (last). |

## 3. Architecture

```
                       ┌───────────────────────────────┐
                       │        xmb-phoenix (one process)  │
                       │                               │
   niri keybind ──IPC──▶  control socket               │
   Home/PS button ─────▶  input router (evdev)         │
                       │        │                      │
                       │        ▼                      │
                       │   shell state machine ────────┼──▶ game supervisor ──▶ launches games
                       │        │                      │         (fork/exec, env injection,
                       │        ▼                      │          process-tree tracking)
                       │   XMB renderer (AuroreEngine) │
                       │        │                      │
                       │   ┌────┴─────┐                │
                       │   │          │                │
                       │  SDL2      Wayland            │
                       │  window    layer-shell        │
                       │ (shell)    (overlay)          │
                       └───────────────────────────────┘
                              library service
                    (Steam .acf/.vdf, Heroic, Lutris, Flatpak,
                     .desktop, ROMs) → cached index + local artwork
```

### Five new subsystems

**S1 — Wayland layer-shell surface backend** *(in AuroreEngine)*
`dreamrender::window` is SDL2-welded: it creates the SDL window, asks SDL for
Vulkan instance extensions, and asks SDL for the `VkSurfaceKHR`. Extract a
narrow `surface_provider` seam — `required_instance_extensions()`,
`create_surface(instance)`, `extent()`, `pump_events()` — and give it two
implementations: the existing SDL2 one, and a new native Wayland one using
`wl_compositor` + `zwlr_layer_shell_v1` + `VK_KHR_wayland_surface` +
`xkbcommon` for keys. The renderer, resource loader and phases are untouched.

**S2 — Game library service**
Scan and index every game source on the box into one cached model
(`~/.cache/xmb-phoenix/library.json` + artwork paths), refreshed in the background:
Steam (`libraryfolders.vdf` → `appmanifest_*.acf` → per-appid artwork dir) and
Lutris (`lutris --list-games --json`) are implemented. Heroic is deferred until
it actually has games installed, and non-Steam `shortcuts.vdf` plus Flatpak/
`.desktop` game classification are still open. Exact paths and formats are
recorded in `docs/research/RESEARCH.md §5`.

**S3 — Game supervisor**
Launches a title, injects environment (`SDL_JOYSTICK_HIDAPI=0`, optional
gamescope/ScopeBuddy/MangoHud wrappers, Proton vars), tracks the process tree to
answer "is a game running and which one", exposes quit/kill, and drives the
shell's transition into and out of overlay mode.

**S4 — Input router**
Persistent evdev reader over all gamepads, independent of window focus. Detects
`BTN_MODE` (Home/PS) to toggle the overlay; `EVIOCGRAB`s the pads while the
overlay is up and releases on close. Feeds normalised events to the XMB.

**S5 — Control IPC**
Unix socket plus an `xmb-phoenix-ctl` binary, so a niri keybind can toggle the
overlay from the keyboard and scripts can query state.

---

## 4. Milestones

Ordered so that something is demonstrable at the end of each one. Each milestone
ends with a `docs/PROGRESS.md` entry.

### M0 — Build and baseline *(no features)*
Get upstream compiling and running on CachyOS + Niri as-is.
- Install `sdl2_mixer`; configure and build the `dev` preset.
- Fix whatever breaks — FFmpeg 9 API churn in the video player is the expected
  first casualty (`docs/research/RESEARCH.md §7.2`).
- Smoke-test against this box's implicit Vulkan layers (Korthos `low_latency`)
  before assuming any Vulkan weirdness is ours.
- Point `FetchContent` at the local `~/Projects/AuroreEngine` fork instead of
  upstream's pinned SHA, so engine changes are editable.
- Repo hygiene: drop committed `.DS_Store`s, extend `.gitignore`, retire the
  macOS/Windows CI matrix.
- **Done when:** XMB launches full-screen on Niri, navigates with keyboard and
  gamepad, at a sane frame rate.

### M1 — Data-driven menu layout
Move XMB columns/items out of C++ and into a JSON schema with hot-reload.
Deliberately a schema, not a plugin system.
- **Done when:** a new column can be added by editing JSON with no rebuild.

### M2 — Game library service (S2)
Steam first (it is 45 titles and all artwork is already local), then Heroic,
Lutris, Flatpak, `.desktop`. Background scan, cached index, icon atlas + LRU
cache for cover art.
- **Done when:** a Games column lists every installed game with real cover art.

### M3 — Launching and the game supervisor (S3) — ✅ **done 2026-08-11**
Launch from the XMB, track the process, show "now playing", quit from the shell.
- **Done when:** a Steam game launches from the XMB and the shell correctly
  knows both that it started and when it exited.
- **Met.** Verified end to end against real Steam with Crab Game: detected 1s
  after launch, quit from the XMB, game exits, desktop survives. Re-runnable via
  `tests/real-steam-test.sh`. One bug found the hard way — see the incident
  entry in `docs/PROGRESS.md` and `CLAUDE.md` rule 7.

### M4 — Wayland layer-shell backend (S1) — ✅ **done 2026-08-11**
The big engine milestone. `surface_provider` seam in AuroreEngine plus a native
Wayland/layer-shell implementation.
- **Done when:** the XMB can render itself as a transparent full-screen
  layer-shell surface above every other window on Niri.
- **Met.** `xmb-phoenix.bin --layer-shell` renders full-screen on the overlay layer at
  59.8 FPS, over Steam and Discord, on either monitor (`--layer-output`), and
  `--ingame` shows the desktop through it. Re-runnable via
  `tests/layer-shell-test.sh`, which verifies against `niri msg layers`.

Split into two stages so a broken surface can never be confused with a broken
refactor:

- **Stage 1 — the seam. ✅ done 2026-08-11** (engine `8828a9b`). Five touch
  points — instance extensions, `VkSurfaceKHR`, drawable size, window creation,
  software present — moved behind `dreamrender::surface_provider`, with
  `sdl_surface_provider` as the default. No behaviour change, verified by
  running windowed and comparing geometry, extensions and swapchain.
- **Stage 2 — the native provider. ✅ done 2026-08-11** (engine `a9ebb39`).
  `wayland-client` + `wlr-layer-shell` and `xdg-shell` protocol XML, registry
  binding, `VK_KHR_wayland_surface`. Input stays on SDL; the overlay's input
  arrives via evdev in M5, so the seam deliberately does not abstract it — which
  means nothing can drive the XMB in layer-shell mode until M5 lands.

### M5 — Overlay mode (S4 + S5) — **the payoff** — built, not yet proven on the real desktop
Persistent process, PS button and `xmb-phoenix ctl toggle` both open it, `EVIOCGRAB`
isolates the pad, the XMB fades in dimmed over the live game and lands on the
running game's Quit row, dismissing returns to play.
- **Done when:** Home during a Steam game opens the XMB over it, the stick drives
  the XMB and not the game, and dismissing returns to play cleanly.
- **Shown so far (2026-12-24):** all of that in `tests/overlay-test.py`, with
  a made-up pad and a pretend game in a private compositor.
- **Still to do before this is ✅:** the same with the real DualSense, Steam Input
  and a real game on niri. A game that reads the DualSense over hidraw is not
  isolated by `EVIOCGRAB`; the launch-time `SDL_JOYSTICK_HIDAPI=0` covers only
  games started from the XMB.

### M6 — Music and visualiser *(upstream M3)*
Playback is in (libmpv, 2026-12-24): Music and Video both play, with cover art and
the next song following. Left: music that keeps playing while you browse, PS3-style visualiser, ducking when overlays open.

### M7 — Polish and measurement-driven perf
Final theme artwork over placeholders, metadata panels, and a perf pass driven
by one number: **what the overlay costs while a game renders at full tilt.**
Deliberately after the overlay, not before — see `docs/research/RESEARCH.md §3`.

### M8 — Libretro host *(upstream M5)*
Cores hosted in-shell so ROMs launch like PS1 classics did on PS3.

### M9 — CEF browser *(upstream M6)* — **last, disk-gated**
~1GB of build artifacts. Root fs is at 99% (32G free). Do not start this
milestone without headroom.

---

## 5. Explicitly out of scope

- DVD / Blu-ray disc media (upstream M7).
- Windows and macOS as *supported* targets.
- Writing our own compositor.
- Pausing games on overlay open.
- Any network dependency for cover art in the common case (SteamGridDB is a
  fallback at most — Steam's local `librarycache` already has everything).
