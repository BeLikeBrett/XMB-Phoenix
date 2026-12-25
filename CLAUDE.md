# CLAUDE.md — rules for this repository

This is **Brett's private fork** of `phenom64/OpenXMB`. Read `PLAN.md` before
touching anything; it is the source of truth for scope and ordering.

## Documents and their jobs

| File | Job |
| --- | --- |
| `PLAN.md` | What we are building, in what order. Source of truth. |
| `PROGRESS.md` | Running log of what actually happened. Append an entry at the end of every milestone and every session that changed code. |
| `docs/RESEARCH.md` | Findings and rationale about *this fork*, with evidence. Update when a new fact is *verified*, not when one is guessed. |
| `docs/RESEARCH-PLAN.md` | What is still to be found out, and the implementation queue ordered by confidence. Says which scope decisions are settled. Sprite and background behaviour are out of its scope. |
| `docs/PS3-XMB-REFERENCE.md` | What the *console* does — sounds, icons, fonts, geometry, themes, timings. Every claim carries a source tier. Implementation reference; put new PS3 findings here. |
| `docs/TESTING.md` | How to run the headless harness and the test scripts, and the gotchas that have already cost time. |
| `docs/FRIENDS.md` | The Friends category: what the console does (Part 1) and how Discord backs it (Part 2). Read Part 2 before touching the sidecar. |
| `docs/DISCORD-CLIENT.md` | Operating the Friends sidecar: setup, the socket protocol, the status mapping, and the pacing rules that keep the account unremarkable. |
| `UI-REPLICATION.md` | **How to match console chrome without guessing.** Grid fitting, composite-alpha solving, the linear-colour trap, difference maps. Read before changing any constant that positions, sizes or colours chrome. |
| `docs/ref-osk/` | Console captures of the keyboard's modes, at 1080p. Ground truth for the key tables. |
| `FORK.md` | How this fork diverges from upstream and how to sync. |
| `README.md` | Upstream's. Left alone except for the fork banner. |

Docs live at the project root (or `docs/`), never nested inside source
packages.

## Hard rules

1. **Do not relitigate the decisions in `PLAN.md §2`.** Session model, overlay
   mechanism, no-pause, gamepad isolation, platform scope and the disc-media cut
   are settled. If new evidence genuinely overturns one, change `PLAN.md` in the
   same commit as the code, and say so.
2. **Linux only.** Never let macOS/Windows portability constrain a design.
   Linux-only code goes behind `if(LINUX)` / `#if defined(__linux__)` guards and
   ships. Do not add MoltenVK or vcpkg work.
3. **Verify, don't assume.** This codebase is C++23 *modules* and the local
   toolchain is bleeding-edge (clang 22 / gcc 16 / CMake 4.4 / FFmpeg 9).
   Upstream targets Ubuntu 24.04. Anything that "should work" probably needs a
   build to prove it.
4. **The engine is a fork too.** `~/Projects/AuroreEngine`
   (`BeLikeBrett/AuroreEngine`, private) is checked out locally and CMake points
   at it. Engine changes are ours to make — do not work around an engine
   limitation in app code when the seam belongs in the engine.
5. **Never claim a milestone is done without running it.** "Compiles" is not
   "works". `PLAN.md` gives each milestone an explicit *Done when* — meet it.
6. **Check `df -h` before anything that writes a lot.** Root has recovered to
   **86% (256G free)** as of 2026-08-14 — the "chronically 99%" note is retired,
   but it got there once and will again. `/satassd` is now the tight one at
   **97% (72G free)**, and it holds the research tree and the 65G wave capture.
   Never start M9 (CEF) without headroom.
7. **Never signal a process group.** No `kill(-pgid, ...)`, no `killpg`, no
   `pkill -g`. Under a systemd user session the compositor, the bar, every
   terminal and every Steam-launched game share one process group, so a group
   kill logs the user out — this has already happened once, on 2026-08-11. Stop
   a game by identifying its processes individually (`exe`/`cwd` under the
   install directory) and signalling them by pid, refusing pid 1, self, and any
   ancestor of self. Evidence in `docs/RESEARCH.md §5`.
8. **Test destructive paths off the live session.** Anything that signals
   processes, grabs input devices or takes over the display gets a sandboxed
   harness before it is ever pointed at the real desktop, and a dry run that
   prints what it *would* affect before it affects anything. `PROGRESS.md`
   records what happens when this rule is skipped. See `docs/TESTING.md`.
9. **A regression test must be seen to fail.** When adding one for a bug, run it
   against the unfixed code and confirm it fails before trusting it.


10. **Do not eyeball a visual difference.** Every constant that positions, sizes
    or colours chrome is a measurement, and `UI-REPLICATION.md` says how to take
    it: render at the reference's resolution, fit the grid sub-pixel first, solve
    for composite alpha rather than retuning a palette, remember that shader
    colours in this pipeline are **linear**, and work a tiled difference map
    top-down instead of comparing screenshots side by side. Changing a number
    because something "looks off" is how this project acquired three confidently
    commented wrong explanations that each survived for weeks.
## Build

```bash
cmake --preset dev && cmake --build --preset dev
```

Run `scripts/session-quit-safety-test.sh` after touching `src/session.cpp`, and
run windowed (`--no-fullscreen`) after touching window or surface creation —
headless skips `initWindow()` entirely. Surface-provider changes also need
`scripts/m4-layer-shell-test.sh`, which covers the second surface path.
See `docs/TESTING.md`.

**This machine is also Brett's gaming PC.** A build at `-j16` on six cores, or
anything else that eats the box, lands on whatever he is playing — on
2026-08-20 a rebuild plus an emulator put the machine at 29.3 GB of its 30 GB
and killed an Overwatch session twice. Anything heavier than this project's own
build goes through `capped` (on PATH, source at
`/satassd/rpcs3-xmb/wave/capped.sh`), which runs it in a systemd scope with a
memory ceiling, a CPU quota and a low CPU weight:

```bash
capped ninja -C build -j4 …          # defaults: 8G max, 400% CPU, weight 20, nice 10
CAP_CPU=800% capped …                # when nothing else is running
```

Never start the RPCS3 rig, a long capture or a full emulator build while a game
is running without asking first.

Presets: `default` (Release), `dev` (Debug + compile_commands.json), `ci`.
Feature flags: `ENABLE_VIDEO_PLAYER` (ON), `ENABLE_LIBRETRO`, `ENABLE_BROWSER`,
`INTERFACE_FX_DEBUG` (all OFF). `ENABLE_DISC_MEDIA` is dead here — leave OFF.

## Code conventions

- C++23 modules. Interface units are `.cppm`, implementations `.cpp`. Follow the
  existing partition layout (`src/app`, `src/menu`, `src/programs`, `src/render`).
- Match the surrounding style. The upstream code is terse; keep it terse.
- Config is JSON (`config.json`) and nothing else. There is no YAML in this
  project despite `milestones.txt` looking like YAML.
- Assets resolve through `XMB_ASSET_DIR`; locales through `XMB_LOCALE_DIR`.

## Matching the PS3

Fidelity claims need a source, and there is a hierarchy — see
`docs/RESEARCH.md §8`:

1. **The console's own executable.** RPCS3 boots firmware 4.93's `vsh.self`,
   the real XMB. Only this answers questions about the crossbar, whose layout
   and motion live in `vsh.self` rather than any resource file. Setup and
   teardown: `/satassd/rpcs3-xmb/CLEANUP.md`.
2. **Firmware resources.** RCO animation trees carry real durations and easing
   modes. `scripts/fetch-ps3-assets.sh` extracts assets.
3. **RetroArch's XMB driver — last resort.** It is a reimplementation, not the
   thing. Anything still derived from it is provisional and must say so.

**The XMB's visible icons are theme resources, not plugin RCO resources.** A
`.p3t` supplies 63 well-known `icon_*` ids as 128×128 **RGBA8888**; the
`explore_category_*.rco` textures the asset script currently extracts are the
DXT5 *fallback* art, and several are not what the crossbar shows at all. See
`docs/PS3-XMB-REFERENCE.md §1`.

Assets extracted from firmware live in `assets/ps3/` and are **gitignored**.
This fork descends from a GPLv3 project and has a remote; Sony material must
not be committed. The build falls back to the bundled placeholders without them.

## Upstream

`upstream` remote is `phenom64/OpenXMB`. It is slow-moving (52 commits, last
burst 2026-05-27). Pull from it deliberately, never automatically. Record every
merge in `FORK.md`.
