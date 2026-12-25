# Replicating a console UI, measured

Rules for matching XMB Phoenix's chrome to the PS3's. Written after a pass where
every remaining difference turned out to be a number nobody had measured, and
where three separate wrong explanations survived for weeks because they were
argued about rather than tested.

**The one rule:** if you are about to change a constant because something "looks
off", you are guessing. Measure it, change it, re-measure it. Everything below is
how.

---

## 0. Never eyeball

A difference you can see is a difference you can measure, and the measurement is
almost always five minutes. Eyeballing costs more than measuring, because a wrong
guess gets committed with a confident comment attached and the next session
inherits it as fact. Three examples from this project, all of which cost a day or
more:

* "the extracted label art is truncated, so the console must not use it" — it was
  the extractor dropping 16 bytes (§7.5o), and five band labels were drawn as
  strings for weeks as a result;
* "our font is too light" — the ink colour was written in sRGB into a linear
  pipeline (§7.5n);
* "the focus is a wash over the key" — it is the *key* drawn near-opaque
  (`osk_overlay.cpp`, `focus_cap`).

Each was settled in one measurement once someone made one.

## 1. Render at the reference's resolution

Do not scale either image before comparing. Scaling a 1440p render onto a 720p
capture manufactured an apparent 1.76x glyph-size error that cost a session. If
the console capture is 1280x720, render at 1280x720:

    DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_WIDTH=1280 \
    DREAMRENDER_HEADLESS_HEIGHT=720 DREAMRENDER_HEADLESS_OUTPUT_DIR=... ./xmb-phoenix.bin

Magnify *after* measuring, with `Image.NEAREST`, for looking at.

## 2. Get the grid before anything else

Every other measurement is relative to it, and a 2 % error in pitch reads as a
6 px error in the last column that looks like a glyph-offset bug.

Fit phase and pitch by **sub-pixel seam detection**: take a profile along the axis
through a glyph-free strip, find local minima, then fit a parabola to each
minimum's three samples for the sub-pixel position. Consecutive pitches that agree
to two decimals (35.95 / 36.01 / 36.03) are a real lock. Do **not** use a matched
filter that maximises "cell centres bright minus seams dark" over start and pitch
— it locks onto multiples and reported this grid's row pitch as 38.67 when it is
36.00.

## 3. Solve for the composite, do not retune the palette

When a whole element is the wrong brightness, sample it at many heights in both
frames and solve

    console = a * ours + (1 - a) * background

for `a` at each height. **If one `a` fits the whole gradient, the difference is an
alpha and not a colour** — the console is compositing where you are drawing solid.
This found `key_alpha` (0.445), `band_alpha` (0.47) and the candidate window's
tint. Retuning three channel endpoints to match two sample points would have
"worked" at those two points and been wrong everywhere between.

## 4. Colours in this pipeline are linear

The shell renders into a `B8G8R8A8Srgb` framebuffer, so a colour a shader writes
is treated as linear and encoded on the way out. A value copied from a screenshot
sampler lands roughly **60 counts too light**. Convert through the piecewise sRGB
curve:

    lin = c/12.92                    if c <= 0.04045
    lin = ((c + 0.055)/1.055)**2.4   otherwise

and expect the pipeline to land ~5 % under, so close the last step on the render.
Values already in the file that look "too dark to be their stated measurement"
were closed on the render and are correct — do not "fix" them.

## 5. Recover the renderer's own behaviour from two renders

When you need to know what a texture *actually* looks like after this renderer has
sampled it — not what the PNG contains — render the same element twice with two
known parameter sets and solve. With a cap drawn at tint alpha `t` over a known
underlay, two frames give two equations per row for the texture's per-row alpha
and colour, and from there any candidate mechanism can be scored without a model
of the art in the loop. This is what settled the focus: four mechanisms scored
3.33 / 6.36 / 8.57 / 13.73 rms, and the winner was not the one that had been
assumed.

**Score against the floor.** The *unfocused* key matches the console at rms 4.06,
so 3.33 is as close as anything gets and further fitting is noise. Always know
what your best possible score is before chasing a better one.

## 6. Difference maps, not screenshots side by side

Align both frames on the grid origin, put the cursor on the *same cell* in both,
take the absolute difference, tile it and rank the tiles. The ranking is the work
queue; the map says which way to move. A side-by-side comparison cannot show you
that "Prediction" is 58 px wide where it should be 51.

    d = |A[y0:y1, x0:x1] - B[y0+dy:y1+dy, x0:x1]|.mean(axis=2)

Mean absolute error over the region is the single number to report. This project
went 12.7 -> 11.2 in one pass of working the map top-down.

## 7. Measure ink, not cells

Cross-correlating whole key cells reported a horizontal residual of **zero** while
the glyphs inside them were 20 px out: the correlation was dominated by the key
body and its gradient, which did line up. Measure the label's own bounding box and
ink-weighted centroid, per cell, and compare the same character in both — right
side bearings differ per glyph, so cross-character comparisons are meaningless.

Useful ink masks:

    dark ink on a light key   luminance < 120
    navy on a coloured key    blue - red > 35 and luminance < 130

## 8. Art places itself — check before you scale

Console UI textures are composed on **fixed-size canvases with the content offset
inside them**, so blitting 1:1 puts them where they belong and any scaling is
almost certainly wrong. `LABEL_L1`'s pill occupies x 5..32 of a 74-wide canvas and
`LABEL_SELECT`'s x 5..71 — the canvas is sized for the longest label. Scaling it
up to make L1 "look right" made SELECT overflow. Likewise `MODE_SYMBOL` lands on
the console's x to within 0.3 px at natural size.

Two corollaries:

* **Caps carry their drop shadow past their solid part.** `tbase2x3` is 20 px wide
  and holds alpha 249 for eight columns before decaying to 2. A nine-slice must
  anchor caps by their *solid* width and let the shadow hang outside the box, or
  the frame's visible edge lands short — here by 9 px.
* **A soft halo is not the icon.** `LABEL_UP`'s solid arrow is x 54..71, y 33..43
  of a 72x54 canvas under a wide soft halo; tinting the whole texture greyed the
  key.

## 9. Regressions must be seen to fail

Repo rule 9, restated here because it applies hardest to measurement: after
writing a check that a table matches the firmware, break the table on purpose and
watch it fail. A layout test that has never failed is decoration.

---

## The tools

    tools/ps3-assets/gim2png.py       any PS3 GIM -> PNG
    tools/ps3-assets/overlay-compare.py  blend / anaglyph / diff of two frames
    scripts/fetch-ps3-assets.sh       dump RCOs and install the textures
    /satassd/rpcs3-xmb/osk/oskrun.sh  drive the console headless and grab frames

**Closed-loop navigation on the console.** Roughly one pad press in three is
swallowed in a nested RPCS3 session, so open-loop sequences drift and you end up
somewhere you did not intend with no record of it. Press one step, read the cursor
back off a frame, repeat. Detect the cursor **relative to each row's median**, not
globally — the band's coloured keys sit around 160 where an unfocused grid key is
already 197, so a global maximum can never report a band row at all.
