# Implementation brief — make a still frame match the console

You are implementing measured PS3 XMB findings in Brett's private fork of
XMB Phoenix at `~/Projects/XMB Phoenix`.

**Goal:** a still frame of XMB Phoenix should look essentially identical to a still
frame of the real PS3 XMB. **Animations and timing are explicitly not this
pass** — Brett accepts those may be off. Geometry, icon scaling, typography,
colour treatment and the icon set are what must match.

## Read first, in this order

1. `CLAUDE.md` — repo rules. Follow them exactly, especially rule 3 (verify,
   don't assume), rule 5 (never claim a milestone done without running it),
   rule 6 (check `df -h /` before a big build tree) and **rule 7 (never signal
   a process group** — it logs the desktop out; kill by pid, refusing pid 1,
   self and ancestors).
2. **`docs/research/PS3-XMB-REFERENCE.md`** — the research this implements. Source of
   truth for every number below. Each claim carries a source tier.
3. `PLAN.md`, `docs/PROGRESS.md` for context.

## Do not edit these files

Another session is actively writing them:

```
docs/research/PS3-XMB-REFERENCE.md   docs/research/RESEARCH.md   docs/PROGRESS.md   CLAUDE.md
docs/data/**   docs/notes/**   tools/ps3-assets/**
```

Put your own notes in `docs/research/IMPLEMENTATION-NOTES.md`; they will be folded in.

Also **do not touch** `~/.config/rpcs3` or `/satassd/rpcs3-xmb` — another
session is using the emulator and the firmware dump.

## The numbers

All lengths are fractions of **screen height**, which is how `base_size` works:
`draw_image_a` yields an icon `base_size * H` wide because `renderImage`
divides scaleX by the aspect ratio.

### Crossbar — §6.2

| Quantity | Value |
| --- | --- |
| Crossbar pitch | **0.1856 H ± 0.0007** — see note below |
| Category icon quad, **unselected** | **0.1126 H** (~81 px @720p) |
| Category icon quad, **selected** | **0.1618 H** (~117 px @720p) |
| Selected ÷ unselected | **1.44×** |
| Selected icon vertical offset | **≈ 7 px up @720p** — the selected icon rides *above* the unselected centre line |
| Category icon alpha, **unselected** | **≈ 0.20** — §6.2b-1, supersedes the old 0.59 |
| Category icon alpha, **selected** | **≈ 0.28** (one sample) |

**This is the structural bug.** The renderer currently draws every category
icon at one `base_size`. The console draws the *selected* one larger. That is
why no single value ever matched a capture. Fix it.

**Pitch — use 0.1856.** An earlier revision of this brief said 0.1850, which
came from one method on one capture. Two methods across two console
resolutions now give 0.1850 and 0.1863; the 0.7 % spread is which gap each
excludes, not a real disagreement. **§6.2a.**

**The layout is resolution-independent.** Captures at native 1280×720 and
native 1920×1080 of the same state overlay with pitch, first-icon x and
crossbar y identical to **0.0 px**. One set of fractional constants is correct
at every resolution — **do not build per-resolution tables**. §6.2a.

### Vertical column — §6.2

- Submenu row pitch **0.0743 H** (~53.5 px @720p). Confirmed three times.
- Unselected row icon quad **0.0715–0.0792 H**, centre ≈ **0.0755**, over five
  measurements across both sessions. It lands on the row pitch — the icons just
  touch, a useful sanity check.
- Selected row icon quad **≈ 0.1764 H**, i.e. **≈2.31×** the unselected (one
  measurement of one row, so weaker than the unselected figure).
- **Content** rows (avatars, saved data) draw on a semi-transparent plate.
  **Menu rows do not** — it is not a selection highlight.
- **Only the selected row shows its subtitle** (`info` text) under the label.
  Unselected rows show the label alone. Verified in a live capture.
- **Rows extend above the crossbar as well as below**, and scrolling moves rows
  past a fixed selected position rather than moving a cursor down a list.

### Typography — §5

- Face: **Rodin**, `assets/ps3/SCE-PS3-RD-R-LATIN2.TTF`. Sony's "Regular" cut is
  **`usWeightClass` 600**, not 400 — a normal-weight face renders too thin.
- Metrics: em 1000, **cap height 0.780 em**, x-height 0.553, descender 0.203,
  line height 0.973.

| Element | px @720p | Relative |
| --- | --- | --- |
| Row label, unselected | 21–22 | 1.000 |
| Row label, **selected** | **same as unselected** | **1.000** — the console marks selection with **colour and glow**, not size |
| Dialog body, modal hint | 15 | ≈ 0.70 |
| Category label | 13–15 | **0.6–0.7** |
| Button-prompt label | 13 | ≈ 0.6 |
| Clock | 17 | ≈ 0.78 |

`category_label_scale` stops being a fit, but do not use three decimals: the
category label solves to 13 px on one capture and 15 px on another. **0.6–0.7**;
0.667 is a reasonable pick.

### Icons — §1, §3

- The XMB's visible icons are **theme** resources, 128×128 **RGBA8888** — not
  the DXT5 copies in `explore_category_*.rco`. Prefer lossless where available.
  Check what `scripts/fetch-ps3-assets.sh` produces against `assets/ps3/icons`.
- Crossbar order, observed end to end: **Users, Settings, Photo, Music, Video,
  Game, Network, PlayStation Network, Friends**. There is **no TV column**.
- **The PlayStation Network icon is full-opacity colour** (blue disc, white PS
  mark) while every other category glyph is translucent silver. It also has no
  theme slot. A renderer that tints all category icons uniformly gets it wrong.
- **Two row-icon classes** — §3.6a-2. **Utility/menu rows** use square art in a
  **square** quad (the common case; keep square quads there). **Game folders**
  use the wide 314×178 art drawn wide, and are a **composite**: folder art, the
  icon of one contained item laid inside it, and an item-count subtitle
  ("2 Titles"). `item_tex_ps2game_folder` is the only coloured folder. The
  game-folder evidence is tier 3 (compressed footage of a themed console) —
  structure and proportions sound, exact art and colour not.
- Complete row → icon → label → subtitle inventory:
  `docs/data/xmb-menu-tree.json` (198 rows, 111 with icons) and
  `docs/data/xmb-menu-tree.txt`. The Settings table in §3.3 is verified against
  a live capture.
- Every **second-level** settings row uses one generic icon
  (`tex_sett` / `icon_setting_item`), not bespoke ones.

### Button-prompt row — §7.1, §7.3a

- Four buttons only: cross, circle, triangle, square, each with a shadow plane.
- Glyph **12×13 px @720p** (0.0181 H); **12 px** gap glyph → label; label Rodin
  13 px; row **left-aligned**, baseline ≈ **0.833 H**. **No separator rule.**
- Firmware wording: "Enter", "Back", "Cancel", "Options", "OK", "Yes", "No".
- Prompt fade is **100 ms linear** — the only animation duration the firmware
  states anywhere.

### Sound — §2

- The XMB has **two** UI click waveforms, not five. **A** serves cursor-move,
  decide/enter, column-open and options; **B** serves cancel/back. Horizontal
  and vertical cursor movement are the **same** sound. Verified by recording the
  console — it plays them at unity gain, unshifted.
- Full event → sound table in §2.3.

### Background / theme — §4.3a

Scope decision from Brett: he does **not** want a bit-exact "original black".
He wants the modern default look (**Original**) plus the theme and colour
options the console ships (Theme: Original / Classic / installed `.p3t`;
Color: a 1–7 scale, 5 = Normal; times the per-month day/night gradient).

Note `shaders/original.frag` currently draws thin bright ribbons on a flat
field, which resembles **Classic**, not **Original**. Original is a soft wide
wave with star and bokeh particles over the per-month gradient. **Do not
rewrite the wave pipeline** — it is a real port of the console's spline code —
but flag it in your notes if the presentation is diverging.

## How to work

- Start by reading `src/render/`, `src/menu/`, `src/app/` and finding where
  `base_size`, the crossbar pitch, label scale and icon drawing live. Say what
  you found before changing it.
- Match the surrounding terse style. C++23 modules: `.cppm` interfaces, `.cpp`
  implementations.
- **Label every constant with its source**, e.g.
  `// measured: 0.1856 H, docs/research/PS3-XMB-REFERENCE.md §6.2a`. Never present an
  invented value as sourced — if you need a number that is not in the
  reference, mark it as an assumption in your notes.
- **Build:** `cmake --preset dev && cmake --build --preset dev`
- **Run and verify.** AuroreEngine has a headless mode that dumps frames:

  ```sh
  cd build/dev
  export PHOENIX_ASSET_DIR=$PWD/share/xmb-phoenix PHOENIX_LOCALE_DIR=$PWD/locales
  { sleep 3; echo quit; } | \
    DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/xmbframes ./xmb-phoenix.bin
  ```

  Then look at the frames. `tools/ps3-assets/measure-xmb.py <frame> <height>`
  reports crossbar pitch, icon quad sizes (template-matched against the real
  firmware art) and type sizes — the same method the research used, so
  before/after numbers are directly comparable. Read it, don't edit it.

- **The primary check is the overlay, not the individual numbers.** Measuring
  quantities one at a time cannot catch *"there is empty space where there
  should not be"* — an offset nobody thought to measure stays invisible.

  ```sh
  python3 tools/ps3-assets/overlay-compare.py \
      /satassd/rpcs3-xmb/reference/xmb-users-1080.png \
      /tmp/xmbframes/<your-frame>.png --out /tmp/ovl
  ```

  Reference **red**, yours **cyan**, aligned content **grey**; a fringe is an
  error and its width is the size of the error. It also prints pitch, pitch
  ratio, first-icon and mean x offset, and crossbar y centre for both frames
  with deltas.

  Reference captures (**Sony material — never commit them**, reference by
  absolute path; read-only to you, as is everything under
  `/satassd/rpcs3-xmb` and `~/.config/rpcs3`):

  | Path | State |
  | --- | --- |
  | `/satassd/rpcs3-xmb/reference/xmb-users-1080.png` | **easiest 1:1 target** — Users column, three rows |
  | `/satassd/rpcs3-xmb/reference/xmb-settings-1080.png` | Settings column, eight rows, selected row shows its subtitle |
  | `/satassd/rpcs3-xmb/reference/xmb-settings-720.png` | same state at 720p |
  | `/satassd/rpcs3-xmb/reference/xmb-game-720.png` | Game column, shows the selection highlight box |

  To compare like for like, set `layout.json` to the console's nine columns in
  order — Users, Settings, Photo, Music, Video, Game, Network, PlayStation
  Network, Friends — and open the Users column.

  **Loop:** render → overlay → fix the largest fringe → repeat. Record the
  deltas as they close ("pitch ratio 1.076 → 1.002") in your notes; that is
  what shows this is converging. **Do not claim 1:1 without an anaglyph that is
  grey.**

- **Trap that has already cost time:** the settings menu can rewrite
  `background-type` into `~/.config/xmb-phoenix/config.json`, so a stray keypress
  silently reverts the shell to the old procedural background and your
  screenshot looks like nothing changed. Check the config before believing a
  screenshot.

## When you finish

Write `docs/research/IMPLEMENTATION-NOTES.md`: what you changed, what you **verified by
running** (with before/after measured numbers), what you could not do and why,
and anything in the research that turned out wrong or unimplementable. Be
explicit about what is unverified.

---

## Addendum — the boot sound (added after the brief was written)

Brett wants the real PS3 boot chime on launch, replacing whatever XMB Phoenix plays
at startup. Full detail in `docs/research/PS3-XMB-REFERENCE.md §2.4`.

- `dev_flash/vsh/resource/coldboot_stereo.ac3` — AC-3, 48 kHz, 2.0, 640 kbps,
  **10.016 s**. (`coldboot_multi.ac3` is the 5.1 variant; stereo is our default.)
- Decode: `ffmpeg -i coldboot_stereo.ac3 out.wav`
- **Do not trim the silence.** The chime is audible from **0.782 s to 7.921 s**
  inside a 10.016 s slot. That leading silence is deliberate — audio and the
  boot animation share one timeline — so stripping it desynchronises the chime
  from the logo.
- `coldboot.raf` is **not** audio; it is the boot animation container (§7.4a).

Extend `scripts/fetch-ps3-assets.sh` to produce it, and wire the shell's
startup sound to it.

---

## Revision history of the numbers

Several figures in this brief have been corrected, some more than once. If you
hardcoded an early one, check it against this list. Full working in
`docs/research/PS3-XMB-REFERENCE.md §6.2c` and `§6.2b-1`.

| Quantity | Was | **Now** |
| --- | --- | --- |
| Crossbar pitch | 0.1850 H | **0.1856 H ± 0.0007** |
| Category quad, unselected | 0.0930 H | **0.1126 H** |
| Category quad, selected | 0.1278 H | **0.1618 H** |
| Selected ÷ unselected | 1.37× | **1.44×** |
| Selected icon vertical offset | *not known* | **≈7 px up @720p** |
| Row icon quad, unselected | 0.075 H | **0.0715–0.0792 H**, centre ≈0.0755 |
| Row icon, selected | 2.0× | **≈2.31×** (0.1764 H) |
| Selected row label | 1.227× larger | **same size** — colour and glow |
| Selection highlight box | on menu rows | **content rows only** |
| Category label ratio | 0.5625 → 0.591 | **0.6–0.7** |
| Category icon alpha | 0.59 | **≈0.20 unselected, ≈0.28 selected** |
| Folder icons | "never square" | **two classes** — square for menu rows, wide for game folders |

**Why so many.** Two causes, both now fixed at the source:

1. A **broken NCC normalisation** in `tools/ps3-assets/measure-xmb.py` —
   it subtracted the *window's* mean once instead of each patch's own mean,
   which biases the recovered size low. Fixed. Anything measured with it before
   the fix, at a correlation below ~0.8, is suspect.
2. **Single-capture ratios quoted to three decimals.** A ratio from one capture
   is not a measurement. Quote ranges.

Treat a number here with a stated range as a range, not an average to round.
