# Brief — make Settings behave like the console

**Self-contained.** Every number below was measured off the real console on
2026-08-14 and is recorded in `docs/research/PS3-XMB-REFERENCE.md` §7.3c. Read this file
and `CLAUDE.md`. Do **not** read the 107 KB reference end to end; consult §7.3b
and §7.3c only if you need context for a specific value.

This is the highest-confidence work available right now, because the behaviour
was filmed rather than inferred.

---

## The one big change

**The PS3 has no toggle widget. Anywhere.** Its entire Settings UI is 161 list
widgets against 9 checkbox groups and 5 spinners. A two-state setting is **a
two-row list reading `Off` then `On`**, in that order — 55 of the console's 101
two-option lists are exactly that.

`src/menu/settings_menu.cpp` uses `entry_bool` — an in-place toggle — in
**eleven** places: VSync, Icon Glass Refraction, Background Music, Controller
Rumble, Navigate Menus with Analog Stick, and six others. Every one of them
should become a two-row option list.

They all route through one helper, so this is **one change, not eleven**. It is
the largest single fidelity gap in the Settings UI.

## How an option list actually looks and behaves

Measured at **720p internal** (captured at 1920×1080 and scaled by 2/3):

| Property | Value | Fraction |
| --- | --- | --- |
| Option row pitch | 27 px | **0.0372 H** |
| Option column left edge | 851 px | **0.665 W** |
| Setting label left edge | 419 px | 0.327 W |
| Settings row pitch (existing, for reference) | — | 0.0735 H |

**The option pitch is almost exactly half the settings row pitch** (0.0372 vs
0.0735, agreeing to ~1 %). If your implementation derives one from the other,
say so in a comment.

**Behaviour, all observed:**

1. **A setting row carries its current value, right-aligned on its own row.** A
   row is a two-column layout: icon + label + subtitle on the left, current
   value on the right at 0.665 W. The shell does not do this today.
2. **The option list opens under the *value*, not under the label** — the column
   is right-aligned with the value, far from the label.
3. **While the list is open**, the parent row's label and subtitle **dim**, and
   the **sibling rows lose their text entirely, leaving only their icons**. The
   list replaces the siblings rather than overlaying them.
4. **Choosing commits immediately.** The contract is `OnActivatePage` →
   `OnInitMlist` → `OnScrollInMlist` → `OnPushMlist` (commits) →
   `OnCancelConfig`. There is **no apply step** — do not batch changes.
5. **Selection inside a list is carried by the glow**, not by brightness: the
   selected option peaks at 183 against 160 for the others, a far smaller
   contrast than the ~2× between setting rows.
6. **Only the selected row shows its subtitle.** Already true of the console's
   rows generally; keep it.

## Added mid-task, 2026-08-15 — measured after this brief was written

Three facts captured off the console *after* you started. None contradicts the
brief; all three replace things you would otherwise have had to guess.
Recorded in `docs/research/PS3-XMB-REFERENCE.md` §7.3c.

### 1. Dim the parent. Never blur it.

> **Out of date (2026-12-24):** the rows stay sharp, but the wave does go soft.
> `ANIMATIONS.md`.

Tested explicitly, because this project has a blur layer
(`src/app/layers/blur_layer.cpp`) and reaching for it here would be a plausible
mistake. Edge sharpness relative to contrast does **not** collapse when a
submenu opens, which it would under a real blur:

| Region | Nothing open | Submenu open | Option list open |
| --- | --- | --- | --- |
| Parent column icons | 0.105 | 0.177 | 0.084 |
| Background / wave | 0.087 | 0.194 | 0.085 |

**The console dims the parent with alpha and leaves it sharp.** Do not enable
`set_blur_background` for submenus or option lists.

### 2. A submenu row label is the SAME SIZE as a crossbar row label

Width per character at 720p equivalent, measured by §5.4's method:

| Element | width per char |
| --- | --- |
| Crossbar row label (*Game Settings*) | **10.77** |
| Submenu row label (*PS - Upscaler*) | **10.77** |
| Option list entry (*Normal* / *Full Screen*) | 8.56 / 7.58 |
| Row value, right-aligned (*Off*) | 5.78 |
| Row subtitle | 6.21 |

Identical to two decimals on comparable strings by one method. **A submenu is
not typeset smaller — it is the same list at the same size, moved.** Do not
scale submenu text down.

Option entries are smaller, about **0.7–0.8×** the row label. That is a range
and not a number on purpose: *Normal* and *Full Screen* disagree by letter
composition, so one string cannot pin it. **Pick a value inside that range and
label it as a range-derived choice in a comment** — do not present it as
measured. The value and subtitle figures are single short strings and are
weaker still.

### 3. Transition timings — the shell is 4.5× too fast

> **Out of date (2026-12-24):** 610 ms is a settling time and must not be used as a
> duration. The curve is in `ANIMATIONS.md`.

Measured by 60 fps capture with dead air between events:

| Event | Console | Shell today |
| --- | --- | --- |
| **Submenu open** | **≈610 ms** (600 / 617) | **133 ms** ← wrong |
| Submenu close | 267 ms | — |
| Option list open | 250 ms | — |
| Option list close | 100 ms | — |
| Column / row move | 233–317 ms | — |

`transition_submenu_activate_duration` in
`src/app/components/main_menu.cppm` is **133 ms**, an unsourced upstream value,
against the console's ≈610 ms. **Fix it to 610 ms.** It is a one-line change and
the largest single feel error found in the shell.

**Opening is ~2.3× slower than closing everywhere** — 610/267 and 250/100. Keep
that asymmetry; do not use one duration for both directions.

**Read these as settling times, not animation parameters.** They share one
method so they are mutually comparable and right for implementation, but an
exponential chase has no finite duration. Cite them as settling times in
comments.

## Wording — verbatim Sony conventions

- Two-option lists lead with the **negative**: `Off | On`, `Disable | Enable`,
  `Do Not Display | Display`.
- **`Automatic`**, never "Auto", and always first when present.
- **`Normal`** for the neutral rung of a scale, never "Default" or "Medium".
  Scales run fast-to-slow or short-to-long: `Fast | Normal | Slow`.
- Sentence case with significant words capitalised: *"Full Screen"*.
- Every row gets a one-sentence explanation of what it does, phrased as a
  statement: *"Adjusts settings for games."*

A real captured example, verbatim: **`Off | Normal | Full Screen`**.

## Rules

1. **Never invent a number.** Everything above has a source. If you need
   something not here, check §7.3b/§7.3c; if it is not there, **stop and report
   it as an open question**. Do not fill gaps with plausible values — that has
   cost this project three walked-back numbers.
2. **Do not touch sprite or background code**: nothing under `src/render/`,
   `shaders/`, or `video_background`. Another session owns that area.
3. **Never signal a process group** — no `kill(-pgid)`, `killpg`, `pkill -g`.
   The compositor, bar, terminals and games share one process group here, so a
   group kill logs Brett out. Kill by pid, refusing pid 1, self and ancestors.
4. **Do not run the shell fullscreen on the real display**, and do not touch
   RPCS3 — a capture rig is live on DP-2. Use the headless harness.
5. `git status` will show unrelated modified files from other sessions. Do not
   revert, stash or commit anything you did not change.

## Build and verify

```
cmake --preset dev && cmake --build --preset dev
```

Verify by rendering, not by compiling (`CLAUDE.md` rule 5):

```
DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./xmb-phoenix.bin
```

Measure the dumped frames and report your numbers against the targets above:
option pitch as a fraction of height, option column left edge as a fraction of
width, and that the value renders right-aligned on the setting row.

**Known environment issue:** icon textures may render transparent in the dev
environment — a pre-existing AuroreEngine resource-loader problem, not yours.
If you hit it, verify text and geometry and say plainly what you could not see.

## Done when

Two-state settings render as two-row `Off | On` lists at the measured geometry,
setting rows show their current value right-aligned, opening a list dims the
parent and drops the siblings' text, and choosing commits immediately — verified
by frame measurement. Then append a `docs/PROGRESS.md` entry (newest at top) in the
voice of the existing entries, and report measured-vs-target numbers plus
anything you could not source.
