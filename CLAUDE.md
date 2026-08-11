# CLAUDE.md — rules for this repository

This is **Brett's private fork** of `phenom64/OpenXMB`. Read `PLAN.md` before
touching anything; it is the source of truth for scope and ordering.

## Documents and their jobs

| File | Job |
| --- | --- |
| `PLAN.md` | What we are building, in what order. Source of truth. |
| `PROGRESS.md` | Running log of what actually happened. Append an entry at the end of every milestone and every session that changed code. |
| `docs/RESEARCH.md` | Findings and rationale, with evidence. Update when a new fact is *verified*, not when one is guessed. |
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
6. **Root filesystem is chronically at ~99%.** Check `df -h /` before starting
   anything that produces a large build tree. Never start M9 (CEF) without
   headroom.

## Build

```bash
cmake --preset dev && cmake --build --preset dev
```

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

## Upstream

`upstream` remote is `phenom64/OpenXMB`. It is slow-moving (52 commits, last
burst 2026-05-27). Pull from it deliberately, never automatically. Record every
merge in `FORK.md`.
