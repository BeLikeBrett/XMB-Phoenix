# The clock module, and key auto-repeat — measured from the console

Two measurements taken on **2026-08-20** against firmware **4.93** `vsh.self`
running in RPCS3 on the headless rig at `/satassd/rpcs3-xmb/wave`. Companion to
`PS3-XMB-REFERENCE.md`; the same source tiers apply:

| Tier | Meaning |
| --- | --- |
| **T1** | The console's own executable — `vsh.self` running in RPCS3, observed |
| **T2** | Firmware resources — RCO archives, fonts, layout tables |
| **M** | Measured here, from a T1 capture, with the method stated |
| **U** | Unsourced — flagged as such |

**Nothing here is fitted.** Every number is either read out of the firmware or
measured by a stated method against a capture. Things that could not be
determined are in §7, not filled in with a plausible value.

Reference frames and derived images referenced below live in this session's
scratchpad:
`/tmp/claude-1000/-home-brett/989e9737-ef63-4346-9861-22973e8b2879/scratchpad/clock/`
(`ref-out/` holds the tidied set). The extracted clock glyph is kept somewhere
durable: `/satassd/rpcs3-xmb/rco-work/icon_clock_64.png`.

---

## 0. Capture method, and the one trick that makes the numbers exact

The console renders at **1920x1080** (`Resolution: 1920x1080`,
`Resolution Scale: 100`) into a **3840x2160** headless sway output. By default
RPCS3 blits that with `Output Scaling Mode: Bilinear`, which smears every edge
by half a pixel and destroys any rim-width or alpha measurement.

**Setting `Output Scaling Mode: Nearest` makes the blit an exact 2x pixel
replication.** Verified, not assumed: every 2x2 block in a 3840x2160 grab has a
within-block spread of **0** across all three channels. A 2x box downsample of
the grab therefore recovers the console's own 1920x1080 framebuffer
bit-for-bit, and every figure below is a *console pixel*, not a resampled one.

The measurement config is `/satassd/rpcs3-xmb/wave/rpcs3-clock.yml` (a copy of
`rpcs3-capture.yml` with that one line changed).  `session.sh` now honours
`XMB_CFG=<path>` so the capture config is never edited in place:

    XMB_CFG=/satassd/rpcs3-xmb/wave/rpcs3-clock.yml ./session.sh boot

**All figures are quoted twice**: as a fraction of the frame (resolution
independent, which is how the console lays out — `PS3-XMB-REFERENCE.md §6.2a`)
and as pixels at 1920x1080.

### The three frames everything rests on

| File | State | Background behind the bar |
| --- | --- | --- |
| `x1.png` | XMB, logged in, Game column | **black**, RGB 0..1 |
| `b1.png` | login/user picker, console clock 00:38 | **black**, RGB 0..1 |
| `s3.png` | login/user picker, console clock 18:25 | **day gradient**, RGB ~(83, 98, 134) |

`b1` and `s3` are *the same screen at the same coordinates* over two very
different backgrounds. That pair is what makes the alpha solve exact (§2).
`b1` and `x1` were checked against each other first: the bar's per-row pixel
values are identical (90, 67, 49, 33, 19, 10, 4, ... top-down in both), so it
is the same element and the login-derived alphas transfer to the XMB.

---

## 1. Geometry of the bar

**T1/M**, from `x1.png` (XMB). Detection: over a black background the bar's own
pixels are the only non-zero content, so the outer contour is read directly at
a threshold of 20/255.

| Quantity | Fraction of frame | px @1920x1080 |
| --- | --- | --- |
| Bar top edge | **0.06944 H** | y = 75 |
| Bar bottom edge (last lit row) | **0.12222 H** | y = 132 |
| **Bar height** | **0.05370 H** | **58** |
| Bar left edge | **0.69219 W** | x = 1329 |
| Bar right end | **runs off the frame** | — |
| Visible width | 0.30781 W | 591 |
| **Corner radius** | **0.00463 H** | **5** |

**The bar has no right end.** At y = 75 and y = 132 the rim runs unbroken to
x = 1919, the last column of the frame, and a vertical cut at x = 1919 shows
the top and bottom rims with nothing between them. There is no right-hand cap
and no rounded right corner anywhere on screen: the bar is anchored off the
right edge and clipped by it. Drawing a closed rounded rectangle with a visible
right end is wrong.

**The corner radius** was measured on a 200 %-supersampled render (§6), where
the corner contour is resolved at 2x. Tracking the x of the rim's peak per row
from the top edge downwards gives 3028, 3028, 3028, 3025, 3023, 3022, 3021,
3021, 3021, 3020, 3019 and then constant — a quarter turn of **10 px at 4K =
5 px at 1080p**, i.e. r/h = 0.086 of the bar's own height.

**The bar's length is context dependent.** On the login/user-picker screen the
same bar starts at x = 1510.5 (0.7867 W) rather than 1329, with the same
height, same rim and same right-edge clipping. Both frames show the identical
string and glyph, so this is not text metrics — it is the module being laid out
differently in the two contexts. Only the XMB figure (1329) is the one to
implement; the login figure is recorded so a future capture of the login screen
is not mistaken for a contradiction.

---

## 2. What the bar actually is — fill, rim, and the blend

### 2.1 Method: a two-background solve

For a source-over composite `R = C·a + B·(1-a)`, two captures of the same pixel
over two known backgrounds give both unknowns exactly:

    1 - a = (R_day - R_night) / (B_day - B_night)
    C·a   = R_night - B_night·(1 - a)

`b1` gives `B_night ≈ 0.38` (measurably black) and `s3` gives `B_day`, modelled
by linear interpolation of the smooth gradient between six rows just above and
six rows just below the bar. Columns carrying text or the glyph *in either
frame* are excluded automatically (the two frames show different times, so the
glyph runs do not correspond — an early pass that ignored this produced
impossible C > 255 values in the text rows and is withdrawn).

**The method validates itself.** One row outside the bar on each side solves to
`1 - a = 1.0007 … 1.0016`, i.e. **a = 0.000 ± 0.002**, and the three channels
agree with each other to better than 1 % on every row inside it. Anything that
did not have this property would not be reported.

### 2.2 The fill

Rows 84..123 (the 40 rows between the two rim gradients) are flat:

**Fill = pure black, α = 0.049 ± 0.002.** Per-row α over those 40 rows ranges
0.0462..0.0514 with no trend, and the unpremultiplied colour solves to
`C = 0 ± 3` on all three channels. There is **no tint** and **no vertical
gradient** in the fill.

Consequences worth stating plainly, because they are what makes the console's
bar read as glass rather than as a painted plate:

* Over the night background (RGB ~0) the fill is **completely invisible** — the
  interior of the bar measures 0..1 of 255. Only the rim is visible at night.
* Over the day background (83, 98, 134) it darkens by 4..7 levels. That is the
  whole of it.

### 2.3 The rim

The rim is **not a stroke of constant width and colour**. It is a gradient that
starts at the outer edge and decays inwards over eight pixels, and it is
**identical on all four measured edges** — top, bottom and the left cap. (A
vertical cut through the left edge at mid-height gives 90, 67, 48, 32, 20, 11,
3, 1; the horizontal cut through the top edge gives 90, 67, 49, 33, 19, 10, 4,
1.)

**T1/M**, per row measured inwards from the outer edge, at 1080p:

| Offset (px) | Value over black (= premultiplied) | α | Unpremultiplied C |
| --- | --- | --- | --- |
| 0 | 90.0 | **0.3526** | **255** |
| 1 | 67.8 | 0.3042 | 223 |
| 2 | 48.7 | 0.2325 | 209 |
| 3 | 32.5 | 0.1691 | 193 |
| 4 | 19.8 | 0.1243 | 159 |
| 5 | 10.4 | 0.0879 | 119 |
| 6 | 3.3 | 0.0613 | 54 |
| 7 | 1.4 | 0.0556 | 25 |
| 8 | 1.3 | 0.0584 | 22 |
| ≥9 | 0.3 | 0.0490 | ≈ 0 (fill only) |

The outermost row solves to **exactly white at α = 0.353** (C = 255.1, and the
three channels give a = 0.3524 / 0.3500 / 0.3504 independently). That is the
single most useful number in this document.

### 2.4 Decomposed into two layers, which is how to draw it

The table above is one element with both colour and alpha varying per row.
It decomposes cleanly into **a black fill with a white glow over it**:

    R = 255·w + B·(1-w)·(1-s)

Solving that per row gives `s` (the fill) **constant at 0.048..0.052 on every
row except the outermost**, and:

| Offset (px) | White-glow α `w` |
| --- | --- |
| 0 | **0.3529** |
| 1 | 0.2659 |
| 2 | 0.1910 |
| 3 | 0.1275 |
| 4 | 0.0776 |
| 5 | 0.0408 |
| 6 | 0.0129 |
| 7 | 0.0055 |
| 8 | 0.0051 |
| ≥9 | ~0.001 |

The outermost row solves to `s ≈ 0` (−0.0005), i.e. **the black fill does not
cover the outer rim row** — the rim sits outside it. Everywhere else the fill
is uniform. Two layers, nine numbers, done.

Note that `w` is just the night-frame pixel value ÷ 255: because the night
background is black, **`x1.png`/`b1.png` are a direct readout of the module's
premultiplied white**. Any future re-measurement can be done from a single
night frame.

### 2.5 Does it differ over light and dark wallpaper?

Yes, and in exactly the way a source-over alpha blend must: the day/night
values are related by `R_day = R_night + B_day·(1-a)` with a single `a` per row
that reproduces all three channels. There is **no** multiply, screen or overlay
behaviour anywhere in the bar — the residual after the source-over model is
under one level of 255 across the whole bar.

### 2.6 What this corrects in `src/app/shell.cpp`

Recorded because these are the specific reasons the current bar reads as
painted-on rather than as glass. The current code (as of this measurement)
draws `rim = srgb_colour(113, 120, 138, 0.92)`, `shade = srgb_colour(30, 42,
66, 0.16)` and a `shadow(0, 0, 0, 0.30)` line just outside the rim.

| | Current | **Console** |
| --- | --- | --- |
| Rim | 2 px of solid (113,120,138) at α 0.92 | an 8 px **gradient**, white, α 0.353 → 0 |
| Fill | (30,42,66) at α 0.16 — blue, and 3x too strong | **black at α 0.049**, neutral |
| Outside the rim | a 1 px dark line at α 0.30 | **nothing** — α measures 0.000 one pixel out |
| Right end | closed, `clock_right_margin` 0.0104 | **runs off the right edge of the frame** |
| Corner radius | `plate_h/14` ≈ 4 px on a 58 px bar | 5 px (r/h = 0.086) |

The rim being a hard bright line is the largest single error: at α 0.92 the
console's own bar would be nearly opaque white at the edge, where it is
measurably 0.353.

---

## 3. The type

**T1/M.** Over the black background the text is white at full opacity (peak
255), so its ink is read directly.

The size was fitted by rendering the real firmware face —
`dev_flash/data/font/SCE-PS3-RD-R-LATIN2.TTF` — at 0.1 px steps and matching
the ink bounding box of the whole string, which is a far better discriminator
than glyph height (`PS3-XMB-REFERENCE.md §5.4`).

| Quantity | Fraction | px @1080p |
| --- | --- | --- |
| Face | SCE-PS3 Rodin LATIN2 **Regular** (`usWeightClass` 600) | |
| **Size** | **0.023611 H** | **25.5** |
| Cap height (flat caps `A M 1`) | **0.018519 H** | **20** |
| Round-glyph extent (`8 3 /`, with overshoot) | 0.020370 H | 22 |
| Ink top / bottom (whole string) | 0.087037 / 0.106481 H | y 94 / 115 |
| Baseline | 0.106481 H | y ≈ 115 |
| Ink left / right | 0.811979 / 0.917188 W | x 1559 / 1761 |
| Colour | **white, α = 1.0** | 255, 255, 255 |
| Letter spacing | **0** — default advances | |

**The fit is exact, and it closes independently three ways.** Rodin Regular at
25.5 px renders "21/8 12:38 AM" to an ink width of **203 px against a measured
203 px, error 0**, and an ink height of **22 px against a measured 22**. 25.5 px
at 1080p is **17 px at 720p**, which is exactly the figure
`PS3-XMB-REFERENCE.md §5.4` arrived at from a completely different capture.
And 20 / 25.5 = **0.784 em** against Rodin's documented cap height of 0.780 em
(§5.1).

**Letter spacing is zero**: the default advance widths reproduce the measured
ink width with zero error, so there is no tracking. The RCO agrees — `page_infobar`'s
`infotext1`/`infotext2` both carry `spacingHorizontal="0"` (**T2**).

**Vertical placement**: the cap band (95..114) has its centre at y = 104.5
against the bar's centre at 103.5. The text is centred in the bar to within one
pixel, sitting one pixel low.

---

## 4. The text shadow

**T1/M.** Shadows are invisible over black, so this is measured on the day
frame `s3.png` by subtracting the modelled fill (§2.2) and mapping the residual:
positive = glyph ink, negative = shadow. The map is
`ref-out/text-shadow-map.png` (green = ink, red = darkening).

**It is a soft halo, not a hard offset copy.** The map shows red all the way
around every glyph — including inside the clock glyph's ring — heavier on the
lower right. Cross-correlating the ink mask against the darkened mask gives the
displacement:

| Quantity | Fraction | px @1080p |
| --- | --- | --- |
| **Offset** | **+0.00208 W, +0.00370 H** | **+4 right, +4 down** |
| Reach | 0.00741 H | ~8 px beyond the ink |

Radial profile, as darkening of the underlying pixel (mean over all directions,
so the offset averages out), against a background of (83, 98, 134):

| Distance from ink (px) | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | ≥9 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Darkening (of 255) | 9.9 | **18.3** | 15.6 | 11.8 | 8.0 | 4.0 | 1.7 | 0.7 | 0.0 |

(The dip at d = 1 is glyph antialiasing brightening those pixels, not a real
notch in the shadow.)

**The firmware declares the shadow. T2:** `page_infobar`'s two `Text` elements
carry `shadowX="4" shadowY="-5" shadowPerspective="0" shadowRed="0.25"
shadowGreen="0.25" shadowBlue="0.25" shadowAlpha="1"`. The 4-right agrees with
the measurement exactly; `shadowY="-5"` is down-5 in the RCO's Y-up frame
against a measured down-4, which is within the ±1 px the correlation resolves.

**The blend is not determined — see §7.** The declared 0.25 grey at α 1 does
not survive contact with either capture, and the two captures disagree with
each other about what it can be.

---

## 5. The clock glyph

**T1/M.** An **analogue clock face**: a white ring with two hands, drawn at
full opacity (peak 255 over black).

| Quantity | Fraction | px @1080p |
| --- | --- | --- |
| **Size** | **0.02963 H square** | **32 x 32** |
| Position, x | 0.923958 .. 0.940104 W | 1774 .. 1805 |
| Position, y | 0.081481 .. 0.110185 H | 88 .. 119 |
| Vertical centre | 0.09583 H | 103.5 — **exactly the bar's centre** |
| Gap, text ink → glyph ink | 0.00625 W | 12 |
| Glyph right edge → frame right edge | 0.059375 W | 114 |
| Ring stroke | ~0.0028 H | ~3 |

**It is not in the firmware, and that is a finding, not a gap in the search.**
Two exhaustive searches, both negative:

1. **Every GIM texture in every RCO.** All 122 RCO dumps were decoded to PNG
   (3034 textures, `/satassd/rpcs3-xmb/rco-work/allpng/`) and each was
   premultiplied, ink-cropped, resampled to 48x48 and normalised-cross-
   correlated against the glyph. Best match **0.824**, `system_plugin/tex_busy`
   — the loading spinner, which is a circle and nothing more. Next: a plain
   circle, another plain circle. Nothing above 0.83.
2. **Every glyph in every firmware font.** All 28 TTFs in
   `dev_flash/data/font/` were walked over their full cmap — **104 562
   candidates** — rendered, ink-cropped, filtered to roughly square, and
   correlated the same way. Best **0.823**, `U+2299 ⊙` in the Chinese face.
   Again just circles.

So the glyph is drawn from inside `vsh.self`, exactly like the five category
icons that survive RCO blanking (`/satassd/rpcs3-xmb/wave/README.md`).

**Because it is drawn white at α 1 over a black background, the captured frame
*is* its alpha matte.** A 2x supersampled render was taken for this purpose
(§6) and exported as RGBA:

    /satassd/rpcs3-xmb/rco-work/icon_clock_64.png     64 x 64, white, alpha = coverage

That is the highest-fidelity copy of this asset that exists outside the
executable, and it is 2x the resolution the console itself displays.

---

## 6. Firmware resources for the bar itself — what was found and what it is not

**`tex_infobar` exists, and it is not this bar.** **T2.**

`system_plugin.rco` and `premo_plugin.rco` both ship a texture called
`tex_infobar`; the two files are byte-identical. Decoded it is **1 x 125
RGBA8888** — a one-pixel-wide vertical ramp meant to be stretched
horizontally. Every pixel is pure white; only alpha varies:

    y 0        α 26
    y 0..90    α rises 26 → 61
    y 90..122  α falls 61 → 30
    y 123      α 118      <- a bright line, two rows from the bottom
    y 124      α 87

That profile is **asymmetric, has a solid interior of α ~0.24, and has a bright
line only at the bottom**. The drawn bar is **symmetric top-to-bottom**, has an
interior of **black at α 0.049**, and has an equally bright rim on *all four*
edges. They are not the same thing. `tex_infobar` is preserved at
`ref-out/tex_infobar.png` for whoever wants to chase what it is actually for
(§7).

**What the RCO does tell us — the module's structure. T2**,
`vsh__resource__system_plugin.xml`, `page_infobar`:

    Plane  infobar
      Plane infoicon_shadow
      Plane infoicon
      Text  infotext1
      Text  infotext2

A bar plane, an icon with its own shadow plane, and two text runs. The icons
that occupy `infoicon` are the device indicators in `explore_plugin_full` —
`tex_infobar_ms`, `_sd`, `_usb_device`, `_psp`, `_psp_ms`, `_cf`,
`_digital_camera`, `_atrac_audio`, `_aad_new` — every one **46 x 46 RGBA8888**,
each with a `_shadow` twin. So the clock glyph's slot is shared with the
storage-device indicators, and 46 px is the art size Sony uses for it (drawn at
32 px @1080p, i.e. **downscaled**, which is consistent with everything else in
`PS3-XMB-REFERENCE.md §3.1`).

### The supersampled cross-check

To resolve the corner and the glyph better than the console's own 1080p, one
run was made with `Resolution Scale: 200` (internal render 3840x2160,
presented 1:1 into the 3840x2160 window — a genuine 4K render, verified: the
within-2x2 spread is 221, not 0).

It agrees with the native capture. Downsampling the 4K rim profile 2x gives
75.5, 66.5, 48, 32, 19.5, 11, 3, 1 against the native 90, 67, 49, 33, 20, 10,
4, 2 — identical from the second row inward. Only the outermost row differs,
because at 200 % the bar's edge lands mid-pixel and is split across two rows.
**The native figures in §2.3 are the ones to use**; the 200 % run is what the
glyph export and the corner radius come from.

`rpcs3-clock.yml` has been left at `Resolution Scale: 100`. Change that one
line to 200 to reproduce the supersampled capture.

---

## 7. Clock module — what could NOT be determined

* **The text shadow's colour and alpha, separately.** The two observations do
  not fit one source-over composite. Over black the halo measures **0.07..0.30
  of 255** at every distance — invisible, which forces the premultiplied colour
  to ~0, i.e. a black shadow. But over the day background the darkening is
  **flat across channels** (17.3, 17.9, 17.8 at peak) where a black shadow at a
  fixed α must darken in proportion to the background and so give (17.3, 20.4,
  27.8). A subtractive/darken blend clamped at zero fits both, and a
  source-over black does not — but that is **one hypothesis consistent with two
  measurements, not a measurement**, and it is recorded as such. What *is*
  reproducible: the offset (+4, +4), the 8 px reach, the radial profile in §4,
  and invisibility over black.
* **What `tex_infobar` is for.** It exists, it is shipped twice, and it is not
  the XMB clock bar. Not chased further.
* **The bar's right end.** It is off-screen in every frame captured, so its
  length, its right cap and its right corner radius are unknown. Only the
  left cap was measurable.
* **Why the bar's left edge differs between the XMB (x = 1329) and the login
  screen (x = 1510.5)** with identical content. Observed twice on each screen,
  not explained.
* **Whether the fill and rim change with the theme's Color 1–7 setting**
  (`PS3-XMB-REFERENCE.md §4.3a`). Only the default (5, "Normal") was captured.
* **Any behaviour of `infotext2`.** Only one text run was ever populated in the
  frames captured; what the second one carries is unknown.

---

## 8. Key auto-repeat — the headline

**T1/M. Six independent contexts. The result is the same in all of them, and it
contradicts the premise that the console accelerates.**

| | Frames @60 Hz | ms |
| --- | --- | --- |
| **Initial delay before the first repeat** | **18 ± 1** | **300 ± 17** |
| **Repeat interval thereafter — horizontal crossbar, on-screen keyboard, spinners** | **3.00** | **50.0** |
| **Repeat interval thereafter — XMB vertical column** | **3.97** | **66.2** |
| **Acceleration** | **none** | — |

The rate is flat. It was checked out to **217 consecutive repeats over 10.85
seconds** and does not shorten (§8.4).

### 8.1 Method

The rig's virtual pad, `padctl.py`, could only tap; a tap produces one step and
says nothing about repeat. It has been given **`hold <key> <secs>`** (plus
`keydown`/`keyup` for untimed holds), which writes the button down, sleeps, and
writes it up, logging both timestamps. `down`/`up` were deliberately *not* used
as command names — they collide with the d-pad directions, which the dispatcher
matches first.

Everything is measured in **console frames**, not wall clock, because the
console's repeat logic runs on its vblank. Two things had to be established
first:

* **The capture frame rate is derived, never assumed.** `ffprobe` per-frame
  `pts_time` over the navigation take: 2216 frames spanning 36.917 s =
  **59.9995 fps**. The container quantises PTS to 1 ms, so frame *index* is
  used for timing, not PTS.
* **The console really is at 60.00 fps.** Read live off the RPCS3 window title
  through the session's own sway IPC (`swaymsg -t get_tree` →
  `FPS: 60.00 | Vulkan | …`). This matters: the capture contains occasional
  duplicated frames (~4 % during motion), which at first looked like the
  emulator running slow. It is not — `VSync Mode: Disabled` in the capture
  config means the emulator's frames are not phase-locked to the compositor, so
  a compositor frame occasionally shows the same emulator image twice and
  occasionally skips one. **Net rate is exact; individual event times carry up
  to ±1 frame of jitter.** Every figure below is therefore averaged over many
  repeats.

### 8.2 The measurements

**A. XMB crossbar (horizontal), from video.** `nav1.mkv`. Position tracked as
the phase of a single Fourier term at the crossbar's lattice pitch — the method
`notes/xmb-scroll-timing.md` validated — then the input staircase reconstructed
by inverting the chase rule, `target[n] = pos[n] + (pos[n+1]-pos[n])/k`.

The reconstruction is clean: the recovered target is flat to ±0.03 between
steps and jumps by 0.96..1.07 at each one, which is the signature of this model
and of nothing else.

| Hold | Step frames | Initial delay | Then |
| --- | --- | --- | --- |
| RIGHT | 1259, 1276, 1280, 1283, 1286, 1289, 1292 | **17 frames** | 4, 3, 3, 3, 3 |
| LEFT | 1738, 1756, 1759, 1762, 1765, 1769, 1772, 1775 | **18 frames** | 3, 3, 3, 4, 3, 3, 3 |

Mean of the LEFT repeats: (1775 − 1756)/6 = **3.17 frames**.

**B. XMB vertical column, by threshold scan — no video at all.** The column's
row lattice deforms as it scrolls (the selected row grows and gains a
subtitle), which defeats phase tracking; the reconstructed staircase there is
noise and is not reported. A different method was used instead, and it is both
simpler and tighter.

The Settings column is a known 16-row list. From the top, hold Down for exactly
T seconds, screenshot, and identify the row reached. `N(T)` is a staircase
whose risers *are* the step times. Row identity comes from NCC of the
selected-row strip against 16 reference captures taken one press at a time;
every classification scored ≥ 0.87 with a clear margin over the runner-up, and
all 52 resets landed on row 0.

52 trials, T = 0.28 s to 1.30 s in 0.02 s steps:

| Step # | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| t since press (s) | **0.310** | 0.370 | 0.430 | 0.510 | 0.570 | 0.630 | 0.710 | 0.790 | 0.830 | 0.910 | 0.970 | 1.050 | 1.110 | **1.170** |

Each is bracketed to ±0.010 s. The observed intervals alternate 0.060 / 0.080,
which is exactly how a true interval of 0.0662 s aliases against a 0.020 s
sampling grid.

* **Initial delay 0.310 ± 0.010 s = 18.6 ± 0.6 frames.**
* **Interval = (1.170 − 0.310)/13 = 0.06615 ± 0.0011 s = 3.97 ± 0.07 frames.**

A straight line through all fourteen step times has residuals within ±0.017 s
and **no curvature** (§8.4).

**C. On-screen keyboard, typing.** Reached by Settings → System Settings →
System Name. Holding ✕ on a character key repeats it, and each character
appears instantly with no animation, so the field's ink right edge is a perfect
discrete counter: one jump of 26 px (4K) per repeat.

30 characters, event frames 183, 201, 204, 207, 210, 213, 217, 220, 223, 226,
228, 231, 234, 237, 240, 244, 247, 250, 252, 255, 258, 261, 264, 267, 271, 274,
277, 280, 282, 285.

* **Initial delay = 201 − 183 = 18 frames = 300.0 ms.**
* **Interval = (285 − 201)/28 = exactly 3.000 frames = 50.0 ms.**

**D. On-screen keyboard, Backspace.** ✕ is not needed — the OSK maps Backspace
to **□**, so it can be held without moving the cursor. Field pre-filled to its
limit, then □ held for 4 s; 37 deletions, detected the same way.

* **Initial delay = 19 frames = 316.7 ms.**
* **Interval, 35 repeats: mean 2.971 frames = 49.5 ms** (min 2, max 4).
* First half 3.000 frames, second half 2.944 — identical within jitter.

**E. Option list (Date and Time → Time Zone).** A long, uniform list. Phase
tracking works here (no deforming rows): the list scrolls **51.5 rows in 178
frames = 3.39 frames per step**. Less precise than A–D because it is a rate fit
through the chase rather than discrete events, and it is quoted for the
acceleration test in §8.4 rather than for the interval itself.

**F. The date spinner — the long-hold test.** Date and Time → Set Manually
gives a day field that **wraps 31 → 1**, so it is the only repeat on the console
found to be unbounded. Held Up for 12 s.

Per-repeat detection failed here (the digits crossfade over 2–3 frames, so at a
3-frame interval the transitions overlap and never separate). The **tens
digit** does separate: it only changes at 9→10, 19→20, 29→30 and 31→1, i.e.
after 9, 10, 10 and 2 steps. Those events are 7–30 frames apart and trivially
resolved.

Measured gaps between tens-digit changes, repeating cleanly for the whole hold:

    7, 26, 30, 29 | 7, 26, 30, 30 | 7, 27, 30, 30 | 7, 25, 30, 30 |
    8, 25, 31, 30 | 7, 26, 30, 29 | 7, 26, 30, 31 | 7 …

matching the step pattern 2, 9, 10, 10 — a cycle of **31 steps in 93 frames**.

* **3.000 frames per step, exactly.**

### 8.3 Summary table

| Context | Initial delay | Interval | Repeats seen | Span |
| --- | --- | --- | --- | --- |
| Crossbar, hold Right | 17 fr | ~3.2 fr | 5 | 0.3 s |
| Crossbar, hold Left | 18 fr | 3.17 fr | 7 | 0.4 s |
| XMB column, hold Down | 18.6 ± 0.6 fr | **3.97 ± 0.07 fr** | 14 | 1.17 s |
| OSK, character | 18 fr | **3.000 fr** | 29 | 1.45 s |
| OSK, Backspace | 19 fr | **2.971 fr** | 35 | 1.73 s |
| Option list | — | 3.39 fr | ~51 | 3.0 s |
| Date spinner | 19 fr | **3.000 fr** | **217** | **10.85 s** |

### 8.4 Acceleration: the answer is no

Brett's brief says the console accelerates the longer you hold. **The repeat
rate does not.** Three tests, at three timescales:

1. **XMB column, 15 steps over 1.17 s.** Fit a constant interval: residuals
   ±0.017 s, no systematic curvature. First six intervals average 0.0667 s,
   last six 0.0633 s — a 5 % difference at ~2σ of the bracketing resolution,
   i.e. not resolved.
2. **Option list, ~51 steps over 3.0 s.** A quadratic fit to the scroll
   position returns a coefficient of −1.4e-05 rows/frame², which over the whole
   window changes the rate by **−1.7 %** — i.e. flat, and if anything very
   slightly *slower*. By thirds: 3.361, 3.380, 3.653 frames/step, the last
   being the list decelerating into its end stop.
3. **Date spinner, 217 steps over 10.85 s.** Consecutive 31-step cycles took
   **92, 93, 94, 93, 93, 92, 94** frames. First cycle to last: no trend. Mean
   **93.00 frames per 31 steps = 3.0000 frames per step**, from t = 0.4 s to
   t = 11.2 s.

**What is really happening is already in `notes/xmb-scroll-timing.md`, and it
was re-derived here independently.** The *motion* accelerates while the *rate*
stays constant, because the crossbar chases its target exponentially and the
lag grows over the first few repeats. From the free decay after release in this
session's capture:

    ratio r = 0.7589 per console frame
    k = 1 - r = 0.2411
    tau = 60.4 ms

which reproduces the earlier session's 0.7589 / 0.2411 / 60.4 ms to four
figures, from a different recording. **That is the whole of the "acceleration",
and it is an animation property, not an input-timing property.** A per-step
fixed-duration tween restarts at zero velocity every step and cannot produce
it; a constant repeat rate feeding an exponential chase does, and gives the
measured ~1.3x wind-up.

### 8.5 What this means for the shell

* One repeat delay constant: **300 ms** (18 frames at 60 Hz).
* Two repeat intervals: **50 ms** for horizontal crossbar movement, the
  on-screen keyboard (both typing and Backspace) and spinners; **66.7 ms** for
  vertical movement in an XMB column.
* **No acceleration curve. Do not implement one.**
* The wind-up that makes it feel like acceleration comes free from the
  exponential chase at k = 0.2411/frame, which the shell should be running for
  the crossbar anyway.

---

## 9. Auto-repeat — what could NOT be determined

* **Whether the delay is 18 frames or 300 ms.** Every measurement is consistent
  with both (18 frames at 60 Hz *is* 300 ms) and nothing here distinguishes a
  frame counter from a millisecond timer. The same applies to 3 frames vs
  50 ms.
* **Why the XMB vertical column repeats at 4 frames when everything else
  repeats at 3.** Reproduced tightly (3.97 ± 0.07) but not explained. Note this
  also disagrees with `notes/xmb-scroll-timing.md`'s 4.34 frames / 72 ms, which
  was derived from steady-state velocity rather than from step times; the
  threshold scan here is the more direct measurement and 4 frames is the value
  to implement.
* **The option list's 3.39 frames.** It sits between the 3 and 4 frame values
  and is the only figure derived from a rate fit rather than discrete events.
  Whether option lists genuinely use a third rate, or whether the chase biases
  the fit, was not resolved.
* **Repeat behaviour beyond ~11 s of holding.** The date spinner is the only
  unbounded repeat found; 12 s was the longest hold taken.
* **Whether the pad is polled at 60 Hz.** All timings quantise to whole console
  frames, which is consistent with per-vblank polling, but the polling rate was
  not measured directly.
* **Whether Accessory Settings → "Key Repeat Interval" / "Key Repeat Speed"
  (`pd_keyrepeat_start`, `pd_keyrepeat_speed`) change any of this.** Those
  settings are documented for a physical USB keyboard; they were left at their
  defaults and their effect on pad repeat was not tested.

---

## 10. Rig notes for whoever measures next

* **`session.sh` now takes `XMB_CFG=<path>`** to select a config without
  editing `rpcs3-capture.yml`. `rpcs3-clock.yml` is the measurement config
  (identical to the capture one but `Output Scaling Mode: Nearest`).
* **`padctl.py` gained `hold <key> <secs>`, `keydown <key>` and
  `keyup <key>`.** Start it *before* `session.sh boot` — RPCS3 binds pads by
  path at boot and never rescans.
* **The console powers itself off after roughly an hour idle.** A run left
  sitting on the user picker came back to a black screen; the RPCS3 log showed
  a `SceVshForceShutdown` thread at 1:01:39 into the session. A black screen
  with a live emulator and a bound pad is a powered-off console, not a wedged
  one. Nudge the pad periodically on long sessions.
* **Boot after a hard kill shows "The database on the system storage will be
  rebuilt".** Press ✕, wait for the rebuild, then ✕ again on the user picker.
* **`/tmp` is a 15.5 GB tmpfs with `usrquota`, and filling it kills the Bash
  tooling outright** — the shell cannot write its own temp files, so every
  command returns exit 1 with no output and no error. 10.9 GB of stale frame
  dumps in a previous session's scratchpad caused exactly that at the start of
  this work. Clear extracted frames when finished; this session's video frames
  were held in `.npy` arrays under the scratchpad rather than as PNG dumps for
  the same reason.
* **All 3034 firmware textures are now decoded** to
  `/satassd/rpcs3-xmb/rco-work/allpng/<rco>/<name>.png` (19 MB, 12 s to
  regenerate). Template-matching against the whole firmware is cheap now.
* Recordings from this session: `/satassd/rpcs3-xmb/wave/repeat/` —
  `nav1.mkv` (crossbar + column), `osk1.mkv` (typing), `osk_bs.mkv`
  (Backspace), `tz.mkv` (option list), `spin.mkv` (date spinner).

---

## 11. Implemented — 2026-08-21

Both halves are in the shell. What follows is what was built and how it was
checked, so a later reader can tell measurement from implementation.

### The clock bar

`src/app/shell.cpp`, rewritten against §1–§5. Verified by re-measuring our own
headless frame the same way the console's was measured:

| | Console | Ours, measured back |
| --- | --- | --- |
| Bar rows | 75..132 (58 px) | **75..132 (58 px)** |
| Bar left | 0.69219 W (1329) | **0.69219 W (1329)** |
| Right end | runs off frame | **runs off frame** — the top rim reaches x 1919 |
| Text cap height | 20 px | **20 px** |
| Text ink top | y 94 | **y 94** |
| Glyph box | rows 88..119, cols 1774..1805 | **rows 88..119, cols 1773..1804** |

Three implementation traps, all of which produced a visibly wrong bar first:

1. **`draw_text`'s scale is twice the em.** `font_renderer::text_bounds`
   returns `scale * 0.5` as the height, so passing the measured 0.023611 H drew
   the clock at half size. The constant is `2.0f*0.023611f`.
2. **`draw_text`'s `y` is the ink top, not a centre or a baseline.** Deriving it
   from the bar's middle minus half the em put the type 15 px high; §3's
   measured ink top (0.087037 H) is used directly.
3. **The shadow must be black, not the RCO's declared 0.25 grey.** §7 records
   that the halo is *invisible over black*, and a 0.25 grey drawn over the XMB's
   dark top-right corner **lightens** it — a grey ghost under the time, which is
   exactly what the first attempt produced. Source-over black reproduces the
   invisibility exactly.

`rows` is `lround(bar_h/py)`, not a truncation: 0.05370 H is 57.996 px at 1080p
and `int()` drew a 57 px bar.

The clock glyph is the extracted 64x64 alpha matte from §5, installed as
`icons/icon_clock.png` — twice the resolution the console displays, replacing a
22x25 hand-made stand-in.

### Key auto-repeat

The delay was already 300 ms and horizontal already 50 ms. Two changes:

* **Vertical corrected from 72 ms to 66.7 ms** — 4 frames at 60 Hz. 72 was
  neither a frame count nor anything measured.
* **The on-screen keyboard now repeats its keys at all.** It previously did not:
  only directions could be held, so holding ✕ typed one character and holding
  Backspace deleted one. `component::repeats(action)` is a new opt-in that
  defaults to *no* — holding ✕ on a menu row must not activate it repeatedly —
  and `osk_overlay` overrides it for `ok` and `extra`.

**No acceleration was implemented, deliberately** (§8.4). The brief asked for
one; the console does not have one. Verified after the change: a 2.0 s hold of ✕
in the OSK types **34** characters against the 35 that 300 ms + 50 ms predicts.

**Still not done from this document:** the exponential chase (k = 0.2411/frame,
tau = 60.4 ms) that produces the *felt* acceleration is a crossbar animation
property and was not touched here.

---

## 12. Corrections after Brett looked at it — 2026-08-21

Two faults in the first implementation, both real:

**The rim was a linear ramp, and §2.4's is not.** The measured glow falls away
steeply — 0.353, 0.266, 0.191, 0.128, 0.078, 0.041, 0.013, 0.006, 0.005 — and
ramping 0.353 linearly over eight pixels puts roughly *twice* the light through
the middle of the gradient. That is what made the bar read as a lit tube rather
than as glass (*"the outline glass refraction looks weird as fuck"*). The nine
measured figures are now used directly, and the distance a pixel is from the rim
is `min(vertical, horizontal)` so the corners carry the same falloff as the edges
instead of two gradients stacking where they meet.

**The bottom edge came out thinner than the top.** The first version painted the
top/bottom band only on the innermost pass of the left-cap loop, so the two
gradients interacted differently at each end. Measured after the rewrite, at a
column clear of the text and the cap:

    top edge, inwards:  166 148 129 109  92  75  57  50  46  44
    bottom edge, up:    165 147 128 109  91  75  57  51  47  44

Symmetric to within one level, which is JPEG noise.

### The colour space, which is the part that actually matters

§2.4's alphas are **sRGB** figures from a console that blended in sRGB. This
renderer blends in **linear** — the swapchain is sRGB and converts on write — so
handing 0.3529 to a linear blend puts **166 of 255** on screen where the console
puts 90. Measured, not assumed: over a background of 47.3 the bar read 166,
against 164.1 predicted for a linear blend and 120.6 for an sRGB one.

A single draw cannot match an sRGB blend over every background. This matches the
one that matters: **over black**, by converting each alpha through sRGB->linear.
§2.2 shows the fill is completely invisible at night and the rim is the only part
of the bar there is, and §2.4 notes the night frame is a direct readout of the
premultiplied white — so the console's alpha *is* its over-black value. Verified
exact at all nine offsets:

    offset   0     1     2     3     4     5     6     7     8
    console  90.0  67.8  48.7  32.5  19.8  10.4   3.3   1.4   1.3
    ours     90.0  67.8  48.7  32.5  19.8  10.4   3.3   1.4   1.3

Over a *lit* background ours now sits slightly darker than the console would.
That is the deliberate cost of the choice, and it is the right way round for a
shell whose top-right corner is usually dark.

**Not addressed:** the clock is drawn inside the shell's `push_zoom`, so a
message overlay scales the whole bar including its rim. Pre-existing, unrelated
to the rim rewrite, and left alone.
