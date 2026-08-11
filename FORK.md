# Fork notes

## Identity

| | |
| --- | --- |
| This fork | `BeLikeBrett/OpenXMB` (**private**) — `origin` |
| Upstream | `phenom64/OpenXMB` — `upstream` |
| Fork point | `84f153f` — "Prepare 0.1.0 beta release", 2026-05-27 |
| Engine fork | `BeLikeBrett/AuroreEngine` (private), checked out at `~/Projects/AuroreEngine` |
| Engine fork point | `a55db74` — matches the SHA upstream OpenXMB pinned, so the two were in sync at fork time |
| Licence | GPLv3 (engine parts MPL-2.0). A private personal fork carries no distribution obligations; if this is ever published, the existing licence files already satisfy them. |

Forks are private, so they are *not* GitHub forks (GitHub forks of public repos
are always public). They are independent repos with upstream added as a second
remote — which works identically for merging.

## Syncing from upstream

```bash
git fetch upstream
git log --oneline HEAD..upstream/master     # see what's new
git merge upstream/master                    # deliberate, never automatic
```

Record every merge below.

| Date | Upstream range merged | Notes |
| --- | --- | --- |
| 2026-08-11 | — | Fork created at `84f153f`. |

## Intended divergence

These are deliberate and should **not** be reconciled back toward upstream:

- **Linux-only.** macOS/MoltenVK and Windows/vcpkg support is not maintained
  here. See `CLAUDE.md` rule 2.
- **Disc media (upstream M7) is cut.** `ENABLE_DISC_MEDIA` stays OFF and
  `src/modules/disc.cppm` is not developed.
- **Perf pass reordered.** Upstream's M8 is deferred until after the overlay
  exists so it can be measurement-driven. See `docs/RESEARCH.md §3`.
- **Data-driven menu layout is mandatory**, where upstream lists it as optional.
- **Engine is consumed from a local checkout**, not `FetchContent` at a pinned
  upstream SHA. `DREAMRENDER_LOCAL` is baked into the `default` preset.
- **Windows CMake presets and the GitHub Actions CI workflow are deleted.** The
  CI was an Ubuntu + macOS-14 configure matrix; it burns Actions minutes on a
  private repo and cannot pass now that the build requires a local engine
  checkout. Testing is local — see the headless harness in `PROGRESS.md`.
- **Five subsystems that upstream has no plans for**: Wayland layer-shell
  surface backend, game library service, game supervisor, evdev input router,
  control IPC. See `PLAN.md §3`.

## Engine-side changes (`BeLikeBrett/AuroreEngine`)

Changes made in the engine fork rather than worked around in app code, per
`CLAUDE.md` rule 4. Each will conflict with an upstream engine sync.

| Commit | Change |
| --- | --- |
| `8828a9b` | `surface_provider` seam (`AuroreEngine/src/surface_provider.cppm`). `window` no longer talks to SDL for its window, instance extensions, `VkSurfaceKHR`, drawable size or software present; `sdl_surface_provider` is the default and `window::set_surface_provider` swaps in another. Needed because SDL2 cannot create a `wlr-layer-shell` surface. |
| `a9ebb39` | `wayland_surface_provider` — native `wayland-client` + `zwlr_layer_shell_v1` backend behind that seam, plus a vendored `wlr-layer-shell-unstable-v1.xml` and `wayland-scanner` codegen in `src/CMakeLists.txt`. All of it is gated on `DREAMRENDER_HAVE_WAYLAND`, which only turns on for Linux with the libraries present, so builds elsewhere are untouched. `window.cppm` needed no further changes. |

## Upstream branches of note

- `master` — mainline, what we forked.
- `RSX-26` — an upstream working branch. Not merged; inspect before assuming
  it contains anything wanted.
