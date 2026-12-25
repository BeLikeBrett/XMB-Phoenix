# Rules for working on XMB Phoenix

A Linux console shell that looks and moves like the PS3's XMB. `README.md` says
what it is, `docs/ROADMAP.md` what comes next.

## Layout

| Path | What |
| --- | --- |
| `src/app` | The shell, its windows and overlays |
| `src/menu` | The columns |
| `src/programs` | Photo viewer, media player, text viewer |
| `src/browser` | The browser's own process (CEF) |
| `src/render`, `shaders` | Backgrounds and effects |
| `engine` | Aurore, the renderer. Change it freely: it belongs to this project |
| `assets` | Icons, sounds, font, default column layout |
| `tests` | Regression tests, run against a finished build |
| `tools` | The Discord helper, and the scripts that prepare console assets |
| `docs` | How each part works. `docs/research` is the evidence behind the numbers |

`docs/PROGRESS.md` is the log. Add an entry whenever code changes.

## Hard rules

1. **Never signal a process group.** No `kill(-pgid, …)`, no `killpg`, no
   `pkill -g`. Under a systemd user session the compositor, the terminals and the
   games can share one group, so a group kill logs the user out. That has
   happened. Stop a game by finding its processes one by one and signalling each
   pid, refusing pid 1, self and any ancestor of self.
   `docs/research/RESEARCH.md §5`.
2. **Test destructive paths off the live session.** Anything that signals
   processes, grabs input or takes over the display gets a sandbox first, and a
   dry run that prints what it would affect.
3. **A regression test must be seen to fail** against the unfixed code.
4. **"Compiles" is not "works".** Run it before saying it is done.
5. **Do not eyeball a visual difference.** Every constant that positions, sizes
   or colours something is a measurement; `docs/research/UI-REPLICATION.md` says
   how to take it. Shader colours here are linear.
6. **Fidelity claims need a source.** In order: the console's own executable, its
   resource files, then other people's reimplementations, marked as provisional.
   `docs/research/PS3-XMB-REFERENCE.md` gives the source of each claim.
7. **Linux only.** Do not add portability layers. Do fix an engine limitation in
   the engine, not around it in the shell.
8. **Keep the credits.** Licence headers stay on files that came from someone
   else, and `CREDITS.md` gets a line for anything new that is ported.
9. **Tests never use a real account.** Not Discord, not Steam.
10. **No recorded or personal data in git:** no friends' names or ids, no home
    folder paths, no captures of a real desktop.

## Build and test

```sh
cmake --preset dev && cmake --build --preset dev
tests/run-all.sh
```

After touching `src/session.cpp` run `tests/session-quit-safety-test.sh`; after
the overlay or the surface code `tests/overlay-test.py`. Headless skips
`initWindow()` completely, so window and surface changes also need a windowed run
and `tests/layer-shell-test.sh`. `docs/TESTING.md` has the rest.

## Style

- C++23 modules: interfaces in `.cppm`, implementations in `.cpp`.
- Match the code around you and keep it terse. Comments say why, not what.
- Settings are JSON in `~/.config/xmb-phoenix`.

## The original project

`upstream` is `phenom64/OpenXMB`, which this grew out of and which is still very
active. Port features from it by hand, one at a time, with credit. Never merge it
and never push to it.
