# PROGRESS

Append-only log. Newest entry at the top. One entry per milestone and per
session that changed code. `PLAN.md` says what we intend; this says what
happened.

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
