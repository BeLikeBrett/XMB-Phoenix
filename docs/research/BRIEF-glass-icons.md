# Brief — glass refraction applies below the top row only

**Small, well-specified task.** Read this file and `CLAUDE.md`. Do not read
`docs/research/PS3-XMB-REFERENCE.md` end to end — it is 107 KB and you do not need it.

## What Brett wants

The **grandparent icons** — the top row of the crossbar: Settings, Photo, Music,
Video, Game, Network, Users, Friends, PlayStation Network — **always have the
glass look, no matter what the option is set to. On or off.**

Everything *below* them — row icons, submenu icons, every child icon — is what
the *Icon Glass Refraction* option in System Settings controls.

So the option stops being global and becomes "glass for the icons under the top
row". The top row is glass unconditionally.

## Where the code is

`src/app/components/main_menu.cpp:105`, `draw_icon()`, is the single branch:

```cpp
if(config::CONFIG.iconGlassRefraction) {
    renderer.draw_image_glass(icon, x, y, w, h);
} else {
    renderer.draw_image(icon, x, y, w, h);
}
```

It has exactly two callers, and the split you need runs straight through them:

| Caller | What it draws | New behaviour |
| --- | --- | --- |
| `main_menu.cpp:722`, in `render_crossbar()` | **the grandparent icons** | **always glass** |
| `main_menu.cpp:182` | row / submenu entry icons | obeys the option |

The obvious shape is an extra parameter on `draw_icon()` — something like
`bool force_glass = false` — with `render_crossbar()` passing `true`. Use
whatever fits the surrounding style; it is terse, so keep it terse.

**Leave these alone:** `src/app/shell.cppm:200` and `:394` also branch on the
option, but they are **button-prompt glyphs**, not crossbar icons. They keep
obeying the option.

## Also update the setting's wording

`src/menu/settings_menu.cpp:725` currently reads:

```
"Icon Glass Refraction"  /  "Apply liquid-glass effect to icons"
```

The subtitle is now wrong — it no longer applies to *all* icons. Reword it to
say it applies to the icons below the top row. Match the console's voice: a
one-sentence statement of what it does, sentence case with significant words
capitalised. Look at the neighbouring entries for the house style.

## Rules

1. **Do not touch sprite or background code** — nothing under `src/render/`,
   `shaders/`, or `video_background`. Another session owns that area.
2. **Never signal a process group** — no `kill(-pgid)`, `killpg`, `pkill -g`.
   The compositor, bar, terminals and games share one process group here, so a
   group kill logs Brett out of his desktop. Kill by pid, refusing pid 1, self
   and ancestors.
3. **Do not touch RPCS3** and do not run the shell fullscreen on a real display
   — a capture rig is live on DP-2.
4. `git status` shows unrelated modified files from other sessions. Do not
   revert, stash or commit anything you did not change.
5. Do not invent numbers. Nothing here needs a measurement, but if you find
   yourself wanting one, stop and ask rather than guessing.

## Build and verify

```
cmake --preset dev && cmake --build --preset dev
```

"Compiles" is not "works" (`CLAUDE.md` rule 5). Verify by rendering headless, so
you never take over a display:

```
DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./xmb-phoenix.bin
```

Check **both** states of the option — on and off — and confirm from the dumped
frames that the top-row icons look identical in both, while the row icons below
them change. That is the whole point of the change, so it is the thing to prove.

**Known environment issue:** icon textures may render transparent in the dev
environment — a pre-existing AuroreEngine resource-loader problem, not yours. If
you hit it, say plainly what you could not see rather than claiming success.

## Done when

Top-row crossbar icons render with glass in both states of the option, icons
below them follow the option, the setting's subtitle describes the new
behaviour, and you have frames showing it. Then append a `docs/PROGRESS.md` entry
(newest at top) in the voice of the existing entries and report what you
changed.
