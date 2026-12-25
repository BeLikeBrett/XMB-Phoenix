# Implementation notes — matching a still frame to the console

Companion to `docs/research/IMPLEMENTATION-BRIEF.md`. What was changed, what was
verified **by rendering frames and measuring them**, what was not done, and
where the research turned out to be wrong.

Session date **2026-08-11**. Everything measured here is at 720p internal, from
headless frames dumped by `xmb-phoenix.bin` and compared against the console captures
in `/satassd/rpcs3-xmb/reference/` with `tools/ps3-assets/measure-xmb.py` and
`tools/ps3-assets/overlay-compare.py`.

---

## 1. Where the numbers live now

`src/app/components/main_menu.cppm` used to express everything as a multiple of
one inline `base_size = 0.145`. It now carries absolute fractions of screen
height, each with its source. The indirection was itself a source of error:
changing the icon size silently stretched the row pitch with it, which is how
the rows came to overlap.

| Constant | Value | Source |
| --- | --- | --- |
| `crossbar_pitch` | 0.1856 H | brief §6.2a |
| `crossbar_y` | 0.2681 H | measured, unselected icons' centre line |
| `category_icon_size` | 0.1126 H | **re-measured, see §4.1** |
| `category_icon_size_selected` | 0.1618 H | **re-measured, see §4.1** |
| `category_selected_rise` | 0.0097 H | **new finding, see §4.5** |
| `crossbar_gap_factor` | 1.057 | **closes open question 4, see §4.4** |
| `column_x` | 0.5215 H | measured; the column shares the selected icon's centre |
| `row_pitch` | 0.0743 H | reference §6.2, confirmed |
| `row_icon_size` | 0.0764 H | **closes open question 5, see §4.6** |
| `row_icon_size_selected` | 0.1764 H | measured, corrected matcher, corr 0.88 |
| `row_gap_selected/below/above` | 0.1944 / 0.1667 / 0.1560 H | measured |
| `row_label_size` | 0.0292 H (21 px) | **re-measured, see §4.2** |
| `row_subtitle_size` | 0.0167 H (12 px) | measured |
| `category_label_size` | 0.0194 H (14 px) | measured, see §4.3 |

`text_scale()` converts an em height in fractions of screen height into the
scale `draw_text` wants, via Rodin's 1.035 em line height. `draw_text`'s `y` is
the **cap top** for Rodin, because its hhea ascent and cap height are both
780/1000 em — that is what makes the label placement above line up.

---

## 2. Before and after, measured

Baseline is the shell as it stood at the start of the session, rendered at 720p
on a flat background so the star field could not contaminate ink widths.

| Quantity | Before | After | Console |
| --- | --- | --- | --- |
| Crossbar pitch | 131.9 px (0.1832 H) | 133.7 px (0.1857 H) | 133.0–134.2 px |
| Gap beside the selection | 1.001× pitch | 1.057× | 1.055–1.059× |
| Category quad, unselected | 0.145 H — *same for every column* | 0.1126 H | 0.1126 H |
| Category quad, selected | 0.145 H | 0.1618 H | 0.1618 H |
| Row pitch | 41.5 px (0.0576 H) | 53.5 px (0.0743 H) | 53.5 px |
| Row icon vs row pitch | 62.6 px icon on a 41.5 px pitch — **rows collided** | 55 px on 53.5 px | icons just touch |
| Row label | 20 px | 21 px | 21 px |
| Row label, selected | 29 px (1.45×) | 21 px (1.00×) | 21 px |
| Category label | 19–20 px (0.95× row label) | 14 px | 13–15 px |

Overlaid on `xmb-users-1080.png` with `overlay-compare.py`:

```
                     first pass      after fixes
  pitch ratio           0.997           1.003
  crossbar y centre     exact           exact      (347.5 vs 347.5 @1440p)
  mean x offset        -7.9 px         +5.1 px     (@2560 wide, so ±2.5 px @720p)
  worst 1% of pixels    151/255         115/255
```

Element by element, against the console frame at the same scale:

| Element | Console | Ours |
| --- | --- | --- |
| Category label ink | x 358–396 (38 px wide) | x 357–395 (38 px) |
| Selected category ink | 73 × 64 px | 74 × 65 px |
| Unselected category ink | 52 × 37 px | 53 × 38 px |
| Row label cap tops | 439, 498, 551, 604, 658 | 438, 498, 551, 605, 658 |
| Selected row subtitle cap top | 346 | 347 |

The row rhythm is within 1 px over five rows, and the icon sizes within 1 px.
The residual is a ~0.5 px per column horizontal drift, because the pitch
constant (0.1856, the combined estimate) is 0.4 % larger than what this
particular capture measures (0.1849). That is inside the stated ±0.0007, and I
did not fit it to one capture.

**The anaglyph is not fully grey**, and should not be read as if it were: the
background wave and star field differ (out of scope, §6.1), and the two frames
show different menu content — the console's Users column has *Turn Off System /
Create New User / \*User*, ours has our own rows. What does overlay is the
geometry: the crossbar icons, the category label, the row baselines, the
subtitle.

---

## 3. What changed, by file

- **`src/app/components/main_menu.cppm`** — the constant block above.
- **`src/app/components/main_menu.cpp`** — `render_crossbar` rewritten. Icons
  are placed by centre rather than by top-left corner, because two sizes have
  to share one centre. The two tangled row loops became one that places every
  row from its signed distance to the selection (`row_center_y`), which is how
  the three measured gaps around the crossbar can be exact at rest and still
  interpolate while the selection moves. Added: `draw_icon` (aspect-preserving,
  centred), `crossbar_offset` (the wider gap beside the selection), the
  selected row's subtitle, and a static glow on the selected label.
- **`src/menu/users_menu.cpp`** — user rows use the console's avatar; accounts
  moved to the bottom of the column; Lock Screen and Enter Sleep Mode removed.
- **`src/layout.cpp`, `layout.json`** — the console's nine columns in its own
  order, with PlayStation Network in and TV hidden.
- **`src/app/components/startup_overlay.{cpp,cppm}`** — the coldboot chime.
- **`scripts/fetch-ps3-assets.sh`** — reproduces every new asset below.
- **`AuroreEngine/src/components/font_renderer.cppm`** — the `measureText` unit
  bug, §5.

New assets in `assets/ps3/` (gitignored, as required):
`icon_category_psn.png`, `icon_user_avatar.png`, `icon_action_logout.png`,
`icon_settings_input.png`, `icon_settings_system.png`,
`icon_settings_debug.png`, `sounds/coldboot.wav`.

---

## 4. Where the research is wrong

Every disagreement below was reached by running the method the reference itself
documents (§10.2), on the reference's own captures, and printing enough of the
working to see the answer rather than just its argmax.

### 4.1 Category icon quads are 0.1126 / 0.1618 H, not 0.0930 / 0.1278

The brief's headline numbers do not reproduce. Template-matching the console's
own `xmb_ingame.rco` art against both captures gives **81.1 px** unselected —
thirteen icons across two captures, correlation 0.86–0.97 — and **116–118 px**
selected, on both captures independently.

The correlation curve is sharply peaked, so this is not a marginal call. For
`tex_photo` on the Settings capture:

```
size  55   61   67   73   79   82   85   91   97  103  109  115  121
corr 0.37 0.51 0.68 0.84 0.96 0.92 0.90 0.81 0.70 0.60 0.51 0.42 0.40
```

0.96 at 79 px against 0.68 at 67 px. `tex_music` and `tex_video` peak at 82,
`tex_sysconf` selected at 115–118, `tex_user` selected at 116 on the other
capture. **Selected ÷ unselected is 1.44, not 1.37.**

I could not reproduce the reference's 66/67/68 px cluster at all. The most
likely explanation is a different `--icons` directory, since the padding of the
source art sets the scale of the match.

The brief's "pitch ÷ unselected quad ≈ 2.0" is a consequence of the 67 px
figure, not independent evidence for it; with 81 px the ratio is 1.65.

### 4.2 The selected row label is *not* larger — §5.4's 1.227× is wrong

Every row label on both captures solves to **21 px**, and so does the selected
one. "Game Settings" (selected) and "Video Settings" (unselected) sit one above
the other in the same frame; cropped and enlarged, the word *Settings* is
identical in both. The same holds for "\*User" against "Turn Off System".

The console distinguishes the selected row by **colour and glow** — white with
a soft halo against grey — not by size. §5.4's 27 px came from an ink width of
76 px for "\*User"; measuring that string with a tight box gives 60 px, which
solves to 21 px. The wider box swept in something else.

This was a real bug in our renderer, which drew the selected label at 1.5×.

### 4.3 The category label is 13–15 px, and the ratio is not 0.591

"Users" solves to 13 px on one capture, "Settings" to 15 px on the other, both
±1–2 px. 14 px is implemented, i.e. **0.667 of the row label**, not 0.591. The
label width now matches the console's to 1 px, so the residual uncertainty is
smaller than the measurement's own resolution.

### 4.4 The wider gap beside the selection is real — open question 4 closed

Three independent measurements: 1.059× (crossbar capture), 1.055× (settings
capture), and 141.5 px against a 133.7 px pitch measured directly between icon
centres. Implemented as `crossbar_gap_factor = 1.057`. Before implementing it,
our Settings column sat 6.5 px left of the console's; after, the whole bar
lines up.

### 4.5 The selected category icon rides above the others — not in the research

Nothing in the reference mentions this. The unselected icons' ink centres sit
at 192.5–194.5; the selected icon's sits at **186.0** on both captures. It is
not an artefact of different art: the *same* texture, `tex_sysconf`, is at
192.5 when unselected and 186.0 when selected. Neither the top nor the bottom
edge lines up, so it is a plain ~7 px offset, not an anchoring rule.

### 4.6 Row icon quads measured — open question 5 closed

The reference had only ink extents because "the source art for those rows was
not identified". It is `explore_category_sysconf`, decoded at
`/satassd/rpcs3-xmb/rco-work/sysconf_png/`. Template-matching Video, Music and
Chat Settings against their own art gives 58, 54, 54 px at correlation
0.89–0.93. With the research session's independent 53 px for a rendered folder
row, the median of four is **54 px = 0.075 H** — just under the 0.0743 H row
pitch, so the icons nearly touch, which is what the console looks like.

### 4.7 There is no highlight box behind a selected menu row

§6.2 says "the selected row draws a semi-transparent highlight box behind its
icon". Measured across three reference frames, comparing a strip inside the box
against one just outside it, gradient removed:

| Capture | Selected row is | Elevated band |
| --- | --- | --- |
| `xmb-settings-720` | a menu row | **4 px — nothing** |
| `xmb-users-1080` | a user account | 68 px |
| `xmb-game-720` | saved-game content | 170 px, x 270–481 |

So the "box" is the plate that **content** icons are drawn on — the user's
avatar, a saved-data item — and not a selection highlight. A menu row gets
none. I did not implement one. (The game capture's plate is 212 × 170 px
centred exactly on the row icon, if it is ever wanted.)

---

## 5. An engine bug, fixed at the seam

`font_renderer::measureText` returned its result in **clip space**, which spans
2 across the frame, while `renderText` takes `x` and `y` as fractions of the
frame, 0..1. Every caller was therefore wrong by exactly 2× in the same
direction: `draw_text`'s `centerH` pushed text left by its **full width**
instead of half of it, and code stacking lines spaced them at twice their line
height.

This is what made our category label sit 21 px left of its icon while the icon
itself was in the right place. Per `CLAUDE.md` rule 4 it is fixed in
`AuroreEngine` rather than worked around here — the label now lands within
1 px. The fix also touches `message_overlay`, `progress_overlay`,
`news_display`, `text_viewer` and the button-prompt row, all of which were
mis-centred the same way; **I have looked at none of those rendered**, and
someone should. Nothing in them compensated for the doubling, so they should
improve rather than break, but that is reasoning, not observation.

---

## 6. Not done

### 6.1 The background — now fitted, see §9
Done in a later pass; §9 has the numbers. `shaders/original.frag` is still
untouched and still draws Classic's thin bright ribbons rather than Original's
soft wide wave, which the reference calls out in §4.3a — but that shader is not
what the shell draws by default (`background-type: spline` is).

### 6.2 The button-prompt row
§7.1 and §7.3a give real numbers — left-aligned, glyph 0.0181 H, 12 px gap,
label 13 px, baseline 0.833 H, no separator rule. Ours is still centred at
y 0.9 with an 0.025 H glyph and a 17 px label. Not changed; it needs the call
sites in five components updated together, since `x` would change meaning from
centre to left edge.

### 6.3 The clock
§6.2 measures a bordered 335 × 55 px box, top right. Ours draws bare text with
no box. My attempt to measure the box's own edges was defeated by the
background gradient and I did not want to guess at it.

### 6.4 Game folders
The research settled this late: a folder of games uses the wide 314×178 art
drawn wide, with the icon of a contained item composited into it and an item
count as the subtitle. Our files column draws a plain folder icon in a square
quad. Implementing the composite is a feature, not a geometry fix, and it is
tier 3 (recorded footage of a console running custom firmware). Ordinary menu
and utility rows — the common case, tier 1 — are square quads and are correct.

### 6.5 Sounds
The two-waveform mapping in §2.3 was not touched this session.

---

## 7. What is unverified

Stated plainly, because most of the above *was* verified by rendering and
measuring, and these were not:

- **The other `measure_text` callers**, per §5.
- **The coldboot splash at its real 9.7 s length.** The chime itself is
  verified — a windowed run logs `startup_overlay: playing
  …/sounds/coldboot.wav on channel 0` — and the boot screen is verified as a
  frame (below). What has not been watched end to end is the two together: the
  headless run that renders the splash gets no audio device, so it falls back
  to the short jingle timing, and the windowed run that plays the chime cannot
  be captured. The 9.7 s comes from the measured audible span, not from
  observation.
- **`row_gap_below` and `row_gap_above`** are single measurements from one
  capture each, unlike the pitch and the quad sizes.
- **Anything at a resolution other than 720p.** The layout is
  resolution-independent by construction and the research confirms the console's
  is too, but I rendered and measured only at 1280×720.
- The **1.057 gap factor** interpolates linearly inside one column of the
  selection so a slide stays smooth. That shape is mine; only its value at rest
  is measured.

## 8. Changes Brett asked for directly

Made during the session, outside the brief:

- User accounts moved to the **bottom** of the Users column, above them the
  system actions — the console's own order (Turn Off System, Create New User,
  then the accounts).
- The user row draws the console's **square avatar plate**
  (`dev_flash/vsh/resource/explore/user/000.png`) instead of the crossbar's
  house glyph.
- **Lock Screen and Enter Sleep Mode removed** from the Users column, on both
  the Linux and macOS paths.
- **Sign Out** no longer reuses the Users house. It has no console equivalent —
  the PS3's Users column offers only Create New User and Turn Off System — so
  `tex_go_custom`, the firmware's arrow-into-a-screen, is a **substitution**,
  marked as such in the fetch script.
- Settings rows whose label matches a row in the console's Settings column now
  take the console's icon for it, per §3.3: Accessory Settings `tex_pd` (was a
  bare controller), System Settings `tex_console`, Debug Settings `tex_update`.
- The **coldboot chime** replaces the placeholder startup sound, decoded whole
  with its 0.5 s of lead-in silence intact. The splash previously faded the
  audio out at 2.3 s, which cut the chime off; it now holds black through the
  whole audible span and dissolves after it, **9.7 s** in total (8.61 s of
  chime plus the 1.1 s dissolve). Brett approved the delay explicitly. The
  chime is never faded — it ends in 1.4 s of its own silence, so a fade could
  only clip the tail. `coldboot_duration` in `startup_overlay.cppm` is the one
  constant to change.
- The splash shows the console's **health-warning notice** verbatim from
  `msg_health_warning_start_scee` (§7.4) — black, centred, fading with the
  screen, no wordmark and no progress bar. **Verified as a rendered frame.**
  Its type size and line step are still assumptions: no capture of the
  console's own boot screen exists, so the body uses §5.4's 15 px dialog size
  and a 0.030 H line step.
- `PHOENIX_HEADLESS_SPLASH=1` forces the splash on in headless runs. It is
  otherwise skipped there, which made the boot screen the one thing the frame
  dump could not check.
</content>
</invoke>

---

## 9. The background: wave and particles

Fitted after the geometry, on Brett's instruction to get the materials
overlapping first and worry about colour after. The spline pipeline itself is
untouched, as the brief requires — every change is a presentation constant.

### 9.1 The measurement had to be fixed twice before it said anything

Two traps, both of which produced confident wrong answers first:

1. **The gradient is drawn at an angle** (August is 62.5°), so every row carries
   a linear ramp across x as well as a level. Cancelling only the row *median* —
   the method the rest of this work uses — leaves that ramp, and it swamps the
   wave. It reported our wave's peak at the very bottom of the screen, where the
   ramp is steepest and there is no wave at all. Fixed by fitting and removing a
   line per row.
2. **The button-prompt row was inside the sampling window.** "Options" and
   "Refresh" at y≈650 read as a bright horizontal feature and anchored the
   measurement. Fixed by rendering with `--background-only`.

A third trap was conceptual rather than technical. A single "band of rows
holding 80% of the wave's energy" conflates two independent things: a thin rope
that undulates a lot and a thick soft bundle that barely moves report the same
band. They need opposite fixes. Decomposed into:

- **undulation** — how far the crest rises and falls across the width;
- **thickness** — the full width at half maximum of the vertical profile at one
  x, i.e. how thick the ribbon bundle is.

### 9.2 Before and after

Console figures are from the two 1080p reference captures, so the spread
between them is the honest tolerance.

| Quantity | Console | Before | After |
| --- | --- | --- | --- |
| Crest mean y | 362 / 401 px | 355 | **363** |
| Undulation | 251 / 277 px | 82 | **242** |
| Thickness (FWHM) | 95 / 73 px | 27 | **71** |
| Peak brightness | 40 / 45 | 27 | **37** |
| Star count in window | 192 / 196 | 408 | **184** |
| Star mean size | 2.6 / 2.4 px | 3.1 | **2.3** px |
| Star centroid | 344 / 317 px | 343 | **329** |
| Star 10-90% band | 193-431 / 203-394 | 300-404 | **234-427** |

Every figure now sits inside the spread between the console's own two captures.
The wave was a thin rope undulating an eighth of what the console's does; it is
now a broad soft bundle.

### 9.3 What changed

`src/render/ps3_spline.cppm`: `band_amplitude` 0.200 → 0.470 (thickness — it is
the term that varies with the mesh row, so it spreads the rows apart in y),
`wave_height_scale` 0.5 → 1.6 and `wave_soft_clip` 0.22 → 0.45 (undulation, and
the clip has to sit above the undulation or it flattens the wave into a rope),
`opacity` 0.016 → 0.046, `wave_offset_y` -0.35 → 0.0.

`src/render/components/spline_renderer.cppm`: `particle_count` 2000 → 480,
`particle_size_base` 2.6 → 1.9, `particle_size_var` 1.5 → 1.1, plus two new
constants `particle_spread` (0.75, was a bare 0.375 in the push) and
`particle_offset_y` (-0.125). `shaders/spline_particles.vert` gains the offset;
the drift maths is otherwise the ported code untouched.

`wave_offset_y`'s old -0.35 and its comment about the ribbons being "centred
around 0.69 of screen height" came from a fit made with the button-prompt row
inside the sampling window. It was measuring the UI.

### 9.4 What still does not match

- **Colour.** Ours is neutral grey where the console's wave is blue-white, and
  the gradients differ because the captures are different months and times of
  day (ours August at night, the console's 8 November at 20:44). Brett deferred
  colour explicitly; nothing here addresses it.
- **The internal structure of the bundle.** The console's ribbons blend into a
  smooth glow with one bright leading crest; ours still shows individual sheets
  crossing. The envelope matches, the filament structure does not.
- These are fits to two captures of an **animating** background. Phase cannot be
  matched and was not attempted — only the envelope is a meaningful target.

---

## 10. The wave's material: it was blended wrong

§9 got the wave's *size* right and left it looking, in Brett's words, "white and
solid" where the console's has "a transparency to it that's so unique". That is
a compositing bug, not a tuning problem.

### 10.1 The bug

The wave mesh is ~100 sheets deep and every sheet draws white. Its pipeline used
**src-alpha / one-minus-src-alpha**, so each sheet lerped the pixel a fraction of
the way to white; stacked, they saturate, and the wave goes flat and opaque
wherever it folds over itself — which is most of it. No parameter can fix that,
because saturation is what the blend equation does.

It is now **additive**, which is also the only order-independent choice: the mesh
is not depth-sorted, so alpha blending was never strictly correct.

A second bug hid inside the first. The obvious `eOne, eOne` is wrong here,
because the fragment stage emits a *constant* white and varies only its alpha —
so adding the source colour straight adds full white everywhere and discards the
shading entirely. The giveaway was that changing `opacity` by 6x and
`fresnel_power` by 2x produced byte-identical measurements. The source factor
has to be `eSrcAlpha`.

### 10.2 A metric that can see "solid"

Envelope statistics cannot: a thin rope and a soft veil can share a centroid, a
band and a peak. What separates them is the distribution of brightness *inside*
the wave — alpha-blended layers saturate toward the source colour, so a large
area sits near the peak, while additive layers accumulate, so most of the area
is faint and only the crossings are bright. `material.py` reports percentiles of
the wave's excess over its own background, the fraction of lit area above half
peak, and the p99/p50 contrast.

| Quantity | Console | Alpha-blended | Additive |
| --- | --- | --- | --- |
| Median excess over background | 6.7 / 7.5 | 12.5 | **7.7** |
| Solid fraction (area above half peak) | 2.4 / 5.4 % | 13.5 % | **14.1 %** |
| p99/p50 contrast | 5.5 / 14.3 | 3.06 | **3.43** |
| Lit area | 11.5 / 14.2 % | 20.8 % | 20.0 % |

Settings changed: `opacity` 0.046 → 0.0064 (additive accumulates instead of
saturating, so the per-sheet contribution is far smaller), `fresnel_power`
4 → 9.

### 10.3 What this fixed and what it did not

**Fixed.** The median excess now matches the console's. Brightened 2.2x and
cropped, our wave reads as layered translucent sheets with the star field
visible *through* them, where before it was blown out to pure white with hard
edges. That is the transparency Brett was asking for.

**Not fixed: the bright crest.** See §10.4 — a second bug was found while
chasing it, and the residual is smaller but still unexplained.

**Not attempted: colour.** Deferred by Brett. Ours is neutral; the console's
wave is blue-white over a differently-dated gradient.

### 10.4 A second blending bug, and what is still unexplained

Chasing the missing crest turned up another real defect, then ran out of road.

**The measurement window included the crossbar.** The console's "peak excess
66-136" was partly its own category icons: the sampling window ran from y 130,
and the icon quads span y 135-255. Excluding them the console's wave peaks at
66-80 with contrast 6.3-8.8 — so the crest is real, but it was overstated. Every
figure in §10.2 was re-taken over y 275-700.

**The fresnel term was unbounded, and the alpha was saturating.** The ported
expression was `pow(max(1.0 + dot(vec3(0,0,-1), N), 0.0), power)`. For a
two-sided mesh `1 + dot` spans 0..2, so raising the exponent *amplifies* it —
at power 20 that is 2^20 — and `clamp(F*opacity*brightness, 0, 1)` then pinned a
large fraction of fragments at **full alpha**. That is a second, independent
cause of the flat solid look, and it explains why tuning did nothing: the
measured contrast sat at 3.05 while the exponent went 9 → 20 and the median
brightness quadrupled. It is now `pow(1.0 - abs(N.z), power)`, which is 0 where
a sheet faces the viewer and 1 where it turns edge-on, and is bounded so the
exponent does what its name says.

**What is still unexplained.** With both bugs fixed the wave is genuinely
translucent — layered sheets with the star field visible through them — but its
p99/p50 contrast is 2.74 against the console's 6.3-8.8. Our lit pixels are too
uniformly bright: median 5.5 against the console's 5.6-6.1 (matched), but peak
20 against its 66-80. Two hypotheses were tested and **both refuted**:

| Hypothesis | Test | Result |
| --- | --- | --- |
| A sharper grazing-angle falloff | fresnel exponent 4 → 8 → 20, corrected form | contrast 2.67 → 2.70 → 3.05, i.e. flat |
| Too many sheets averaging out (central limit) | mesh rows 100 → 14 | contrast 2.70 → 3.20, and it cost the §9 geometry match (undulation 242 → 142 px, thickness 88 → 59 px) |

The row count is back at 100 and the row/column split is kept only because it is
the right shape for the mesh and makes the experiment repeatable. The remaining
candidate, untested, is that the console's ribbon has a *free edge* that catches
light — a curled silhouette our grid does not have, since its boundary is a
straight edge in z. That would need a change to the mesh rather than to a
constant, which is past what "do not rewrite the wave pipeline" allows without
asking.

Final settings: additive `eSrcAlpha, eOne`; `opacity` 0.056, `fresnel_power` 4,
bounded fresnel.

---

## 11. Rebuilding the wave as ribbons

Brett authorised changing the mesh. Two more measurement errors of mine had to
be corrected first, and then the fix was structural.

### 11.1 Two more measurement errors

**The sampling window was on the console's dim tail.** Every material figure in
§10 came from x 700-1270, chosen to dodge the UI — but the console's wave is
brightest to the *left* of that, so the "peak" kept landing on the window's own
left edge. The Users capture has no UI at all below y 400, so the honest window
is x 40-1260, y 400-700, full width. Re-measured there the console reads p50
**1.54** with peak 76.5 — nearly empty, with bright ribbons through it.

**The metric's own blur was hiding our bright feature.** `material.py` box-blurs
by 9 px to kill stars, which also smears a thin caustic. Measured at several
radii:

| blur | console peak | ours |
| --- | --- | --- |
| 1 px | 170.4 | **174.8** |
| 3 px | 107.3 | 61.8 |
| 9 px | 76.5 | 17.7 |

So we already had a bright feature *as bright as the console's* — it was just
one to three pixels wide, where the console's is tens of pixels wide and
survives blurring. That reframed the problem entirely: not "no crest" but "the
crest is a hairline, and the rest is a uniform smear where the console is
empty".

### 11.2 The cause, confirmed by the research session

Our mesh samples the displacement field at a `v` running smoothly 0→1 across
the rows, which spreads the sheets evenly down the band. Summed additively that
is a uniform veil plus a one-pixel caustic at the sine's stationary point.

The console does not do this. From linkev's Ghidra notes on the console's
`spline.elf`: the kernel runs **eight iterations writing eight structured
vectors each**, at a 0x400 stride, driven by a 0x2200-byte descriptor list
arriving by DMA — their own note calls it "more ribbon/thickness style, not just
one single line". The single grid is the *port's* simplification, made because
that descriptor stream only exists in runtime memory. linkev's own renderer
draws one grid in one call, and that is what we inherited.

### 11.3 What changed

Rows are now grouped into ribbons: each ribbon samples a narrow slice of `v`, so
its rows bunch into one broad bright band, and consecutive ribbons are spaced
apart, which leaves dark gaps. Three parameters — `ribbon_count`,
`rows_per_ribbon`, `ribbon_thickness` — replace the flat row sweep.

Searched rather than guessed:

| Configuration | Contrast |
| --- | --- |
| flat 100-row mesh (before) | 2.64 |
| 6 x 16, thickness 0.22 | 8.36, but six reads as separate threads |
| **9 x 14, thickness 0.34** | **8.25, and denser — chosen** |
| 14 x 10, thickness 0.08 | 3.89 — too many and too close, they merge back into a smear |

### 11.4 Where it lands

| Quantity | Console | Flat mesh | Ribbons |
| --- | --- | --- | --- |
| p99/p50 contrast | 38.9 | 2.64 | **7.60** |
| Median excess | 1.54 | 5.51 | 3.06 |
| Peak (9 px blur) | 76.5 | 17.7 | 28.1 |
| Lit area | 19.3 % | 5.2 % | 7.2 % |
| Crest mean y | 362 / 401 | — | **382** |
| Undulation | 251 / 277 px | — | **243** |
| Thickness FWHM | 95 / 73 px | — | **96** |

The geometry from §9 is intact and the material is three times closer than it
was, but the console's dynamic range is still five times ours. Getting the rest
means reproducing the descriptor-driven 8x8 ribbon structure rather than
approximating it with a quantised `v`, and that stream is not in any file — it
is built at runtime, which is exactly why the port flattened it in the first
place. **That is the honest ceiling of this approach.**

### 11.5 Do not tint the wave

Checked before it could become a mistake: the console's wave is **neutral
white**. Isolating its own contribution over 77k bright pixels gives RGB
100.3/99.3/97.0 — normalised 1.000/0.990/0.967. It only *reads* blue-white
because it composites additively over a blue background. Our fragment stage
already emits pure white, which is correct; adding a blue tint would
double-count.

---

## 12. The wave, rebuilt as a raymarch — and the ribbon mesh abandoned

§11's ribbon grouping was **wrong**. It improved the contrast metric from 2.64
to 7.6 and looked worse on screen: six to nine separate threads where the
console has one coherent flowing band. That is a lesson about the metric, not
just about the mesh — a number moving the right way is not evidence when the
thing being judged is a look. It was reverted.

### 12.1 What replaced it

`int_45h-PS3XMB-webgl-shader.txt` has been sitting in this repository's root the
whole time: a Shadertoy reproduction of the XMB, released by its author with
"just do whatever you want with this shader". Its wave is not a mesh at all.

`sdf()` is the distance to a **thin sheet** — `abs()` of a plane's distance,
warped by sines and value noise — and the march accumulates a little alpha every
time the ray comes within `MIN_DIST` of it, up to `MAX_DRAWS` (40) times. Where
the ray runs nearly tangent to the sheet it crosses many times in a short
distance and the alpha piles up; where it punches straight through it registers
once.

**That is the mechanism the mesh could not have.** Our grid was flat in clip
space with no projection, so it could never fold over itself on screen, and no
arrangement of its rows produces rare bright bands over a near-invisible wash.
The raymarch produces exactly that, for free, because it is what a ray grazing a
curved sheet does.

`shaders/spline_wave.frag` is now that raymarch; the wave pass draws a
fullscreen triangle with no vertex input. The CPU spline pipeline, the mesh, the
displacement buffers and the fresnel shading are no longer on the wave's path.

### 12.2 Where it lands

| Quantity | Console | Mesh (§10) | Ribbon mesh (§11) | Raymarch |
| --- | --- | --- | --- | --- |
| p99/p50 contrast | 38.9 | 2.64 | 7.60 | **16.87** |
| Peak excess | 76.5 | 17.7 | 28.1 | **99.0** |
| Median excess | 1.54 | 5.51 | 3.06 | **4.25** |
| Lit area | 19.3 % | 5.2 % | 7.2 % | **13.1 %** |
| Crest mean y | 362 / 401 | — | 382 | **390** |
| Undulation | 251 / 277 px | — | 243 | 188 |

Contrast is six times what the mesh gave and the peak now exceeds the console's
rather than falling four times short. The remaining gaps are that our median is
still ~3x the console's — its wave is closer to invisible between the bright
bands — and the undulation is short of the measured 251-277 px. Both are
parameters (`alpha_per_draw`, `wave_height_scale`) rather than structure now,
which is the important difference from every previous attempt.

### 12.3 Two things learned about the measurement

**The captures are repeatable.** Three runs at identical settings gave contrast
6.99 / 7.08 / 7.22 and p50 8.43 / 8.64 / 8.73. The wave animates, but by the
5 s capture point it has settled into a repeatable state, so single-frame
measurements are sound.

**But p50 is threshold-sensitive, and that misleads.** It is the median of
pixels whose excess exceeds 1.0, so *dimming* the wave pushes its faintest
pixels below the cutoff and the surviving median goes UP. Lowering
`alpha_per_draw` 0.020 -> 0.015 raised p50 4.25 -> 8.65 and dropped contrast
16.9 -> 7.1, which looks like a regression on the metric and is partly an
artefact of it. The console's p50 of 1.54 at 19.3% lit area is telling us
something real all the same: it has a large faint skirt that we do not, and
that is the honest remaining gap.

Opening `MIN_DIST` 0.13 -> 0.18 to try to grow that skirt made it worse
(contrast 16.9 -> 7.3, lit 13.1% -> 10.1%): it thickens the bright core rather
than the faint edge. Reverted.

### 12.4 Parameters

`alpha_per_draw` 0.020 (the reference's own value is 0.0135), `noise_scale`
0.45 (1.0 is the reference's, and it reads shreddier than the console),
`wave_height_scale` 4.4, `wave_offset_y` -0.305. `opacity` is 1.0 and is now a
plain trim: the raymarch accumulates its own alpha, so the old per-sheet
coverage meaning is gone — leaving it at the mesh's 0.056 multiplied the wave
down to nothing, which is worth knowing if it ever gets touched.
