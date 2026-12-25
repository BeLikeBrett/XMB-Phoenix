# Brief — correct the button-prompt row

**Self-contained on purpose.** Every number you need is inlined below with the
section it came from, so you do not have to read the 107 KB reference document
to start. Read `CLAUDE.md` (repository rules) and this file. Consult
`docs/research/PS3-XMB-REFERENCE.md` only if you need context for a specific value.

## What exists

`shell::render_controller_buttons()` — `src/app/shell.cppm:106` — draws the
XMB's button-prompt row (the `✕ Enter   ○ Back   △ Options` line). It came from
upstream and **every visual decision in it is a guess**. The plumbing around it
is fine and should be kept:

- each menu supplies its own prompts via `get_button_actions()`
- glyph textures live in `buttonTextures[]`, loaded by `reload_button_icons()`
  (`src/app/shell.cpp:1371`)
- `component::render_controller_buttons()` (`src/app/shell.cpp:111`) forwards to
  it, so components call it without reaching into the shell

Call sites, all of which currently pass a centre x of `0.5f`:

| File | y |
| --- | --- |
| `src/app/components/main_menu.cpp:495` | 0.9 |
| `src/app/components/message_overlay.cpp:200` | 0.9 |
| `src/app/components/progress_overlay.cpp:80` | 0.9 |
| `src/programs/image_viewer.cppm:67` | 0.95 |
| `src/programs/text_viewer.cppm:237` | 0.95 |
| `src/programs/video_player.cppm:445` | 0.95 |

## What the console actually does

All figures are at **720p internal**, measured from a 2560×1440 capture of a
real system modal, except where marked otherwise.

| Property | Value | Source |
| --- | --- | --- |
| Alignment | **left-aligned**, not centred | §7.3a |
| Row baseline | **y ≈ 0.833 H** | §7.3a |
| Glyph size | **12 × 13 px** = 0.0181 H, very nearly square | §7.3a |
| Gap, glyph → label | **12 px** | §7.3a |
| Label size | Rodin **13 px** (≈ 0.6 × an unselected row label) | §7.3a, §5.4 |
| Show / hide | **100 ms fade, linear** (`accelMode` 0x0), on the shadow plane | §7.1 |
| Structure | each button is an **icon plane + a shadow plane** | §7.1 |
| Separator | **none** — explicitly checked for at four thresholds | §7.3a |

**Wording is verbatim Sony**, from `system_plugin`'s English text tree (§7.1):
**Enter**, **Back**, **Cancel**, **Options**; also OK, Yes, No, and
*"Press the PS button."* In-game the wording changes — `": Back"` becomes
`": Back to Game Screen"`, the leading colon being where the glyph substitutes
(§7.3). The shell already tracks in-game state via `set_ingame_mode()`.

**The confirm button follows the ✕/○ swap** rather than being hardcoded: `%E`
and `%e` are glyph-substitution escapes in the firmware's own strings (§7.5b).
The shell already has a `controller-type` setting to drive this
(`src/menu/settings_menu.cpp:590`).

## Converting these to what the renderer wants

`src/app/components/main_menu.cppm` lines 230, 288 and 295 already derive this
and the reasoning is correct — **reuse it, do not re-derive it, do not change
it**:

- `draw_text`'s `y` is the **cap top** for Rodin
- `draw_text`'s `scale` is **one line height in NDC**
- **NDC spans 2** across the screen, so a fraction of screen height halves
- Rodin's cap height is 780/1000 em (§5.1)

## Rules

1. **Never invent a number.** Every value above carries a section. If you need
   one that is not here, look it up in `docs/research/PS3-XMB-REFERENCE.md`; if it is not
   there either, **stop and report it as an open question**. Do not fill the gap
   with something plausible. Three numbers in this project have already had to be
   walked back because someone did exactly that, and they stayed wrong and
   invisible for weeks.
2. **Do not touch sprite or background code.** The wave, the spline,
   `video_background`, category icon art and their motion are out of scope and
   parked. If the change appears to need them, stop and report.
3. **Never signal a process group** — no `kill(-pgid)`, `killpg` or `pkill -g`.
   Under this systemd session the compositor, the bar, every terminal and every
   game share one process group, so a group kill logs Brett out of his desktop.
   It has happened once already. Kill by pid, refusing pid 1, self and ancestors.
4. Match the surrounding style. The codebase is terse; keep it terse. C++23
   modules — interface units `.cppm`, implementations `.cpp`. Where you encode a
   measured value, cite its section in a comment the way the existing code does.

## Build and verify

```
cmake --preset dev && cmake --build --preset dev
```

**"Compiles" is not "works"** (`CLAUDE.md` rule 5). Verify by rendering, with the
headless harness, so you never take over Brett's display:

```
{ sleep 3; echo "keyboard down 79 1073741903 0"; echo "keyboard up 79 1073741903 0"; \
  sleep 2; echo quit; } | \
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./xmb-phoenix.bin
```

Then **measure the dumped frames** and report your numbers against the targets
above — row y as a fraction of height, glyph size, gap, label size.

Two traps that have cost this project time:

- **A running shell overwrites `config.json` on disk.** It serialises the whole
  document from memory at startup, so it silently reverts edits made underneath
  it. Edit config only with the shell stopped.
- Do not run the shell fullscreen on the real display. Headless is enough here.

## Done when

The prompt row renders left-aligned at 0.833 H with the measured glyph and label
sizes at all six call sites, fades in and out over 100 ms, uses the verbatim
strings, and follows `controller-type` for the ✕/○ swap — **verified by frame
measurement, not by a clean compile**.

Then append an entry to `docs/PROGRESS.md` (newest at top) in the voice of the
entries already there: what landed, what you measured, what bit you, what is
open. Report back measured-vs-target numbers, anything you could not do and why,
and anywhere the reference was silent or ambiguous.
