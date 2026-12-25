# Icon quality — why ours look softer than the console's

**Scope note.** Sprite *behaviour* and background rendering are out of scope for
the current work (`docs/research/RESEARCH-PLAN.md`). Icon **asset quality** is explicitly back
in, at Brett's request on 2026-08-14: *if icons are lower quality than the
console's, they should be upscaled.* This document establishes whether they are,
by how much, and what to do about it. It covers all menu icons, not only the
Settings column.

## The source art, settled

**T2, exhaustive** (§3.1): all 3034 GIM textures in all 122 firmware RCOs were
parsed. **128×128 is all Sony shipped for menu icons**, and all eighteen
Settings-column icons are exactly **128×128 DXT5**. Nothing larger than 240×240
exists in any icon-shaped texture, and the 178×178 set is different content
(album art, avatars), not higher-resolution versions of the same icons.

So there is no bigger original to extract. Higher fidelity has to be
manufactured.

## How far each icon is being stretched

Draw sizes are fractions of screen height, from
`src/app/components/main_menu.cppm`. The pixel figures are those fractions at
Brett's display, **2560×1440**. The magnification is against the 128 px source.

| Element | Fraction of H | px @1440p | Magnification |
| --- | --- | --- | --- |
| Category icon, unselected | 0.1126 | 162 | 1.27× |
| Category icon, **selected** | 0.1618 | 233 | **1.82×** |
| Row icon, unselected | 0.0764 | 110 | 0.86× *(a downscale — fine)* |
| Row icon, **selected** | 0.1764 | 254 | **1.98×** |

**Now compare the console.** At its native 720p the XMB draws the focused
category icon at **128×128 from a 128×128 source — 1:1, pixel-exact**. At 1080p
it is 194×194, or 1.52× (§6.3, psx-place figures).

**That is the whole finding.** On a 1440p screen this shell magnifies its two
most prominent icon states by **1.8–2.0×**, where the console at 720p magnified
them not at all. The icons are not worse because anything was done wrong — they
are worse because the display is twice the console's height and the art did not
grow with it. Brett's read was correct, and it is not a fidelity question: being
soft here is not what the console looked like.

## Two things are quietly making it worse than it has to be

**1. We ship the DXT5 copy, not the RGBA8888 one.** The `.p3t` theme supplies
the 63 well-known icon ids as 128×128 **RGBA8888**, while the RCO's
`explore_category_*` textures are **DXT5** — block-compressed, lossy, with the
artifacts sitting right on the alpha edge. Same art, same size, one is lossless.
`CLAUDE.md` and §3.1 both already flag this as *"the one genuinely free
improvement available"*, and it has not been taken.

**2. `sharpen_icon()` is dead code.** `tools/ps3-assets/build-asset-set.py:185`
defines it, Lanczos-resamples 128→256, and documents the exact problem it
solves — *"block artifacts sit right on the alpha edge, and nearest/bilinear
magnification at draw time makes them read as a hard outline"*. **Nothing calls
it.** The `ICONS` loop in `main()` does a plain `shutil.copyfile`. Verified: the
97 icons on disk are still at their native sizes (39 at 128×128, the rest small
glyphs). So every icon is being magnified by the GPU's bilinear sampler at draw
time, which is precisely what that docstring warned against.

## What to do, in order of value for effort

1. **Take the theme's RGBA8888 copies.** Free, lossless, no upscaling involved,
   already documented as the right move. Do this first — it changes what the
   later steps are working from.
2. **Wire up `sharpen_icon()`.** It exists and is not called. Lanczos to 256
   fixes the *edge* problem — it stops bilinear magnification amplifying block
   artifacts — but it cannot invent detail. Cheap, strictly better than today.
3. **Offline super-resolution at asset-build time.** This is the step that
   actually recovers apparent detail. Icons are flat, hard-edged, near-vector
   art, which is the content class anime/line-art SR models are trained for —
   they will beat Lanczos substantially here, unlike on photographic content.
   The tooling is already proven on this machine: ncnn-Vulkan super-resolution
   runs on the 7800 XT (the same stack used for the Spider-Man upscale work).
   Upscale 4× to 512, then resample down to the target draw size.
4. **Redraw as vector.** The highest quality and the only one that is resolution
   independent — sharp at any display size, forever. There is precedent in this
   repo: `make_square_glyph()` already draws the square button glyph as vector
   art *"that stays sharp at any size"*, because the firmware ships no clean
   square. 63 icons is a lot of work, but **the 18 Settings icons are a bounded
   subset** and they are simple wrench-and-gear motifs. A good candidate for a
   later pass.

Steps 1 and 2 are corrections. Steps 3 and 4 are improvements.

## The fidelity question this raises, stated rather than dodged

Steps 3 and 4 make the shell's icons **sharper than the console's ever were**.
That is a deliberate departure from 1:1 reproduction, and this project's whole
discipline is that departures get recorded rather than absorbed silently.

It is a sanctioned one — Brett asked for it directly, and the reasoning holds:
the console was pixel-exact at its own resolution, so reproducing its *softness*
at 1440p would be reproducing an artifact of 2006 hardware rather than reproducing
the design. **Matching the console means matching how sharp it looked on its own
display, not how blurry its assets become on a modern one.**

What must not drift with it: size, placement, colour, translucency and motion
all stay exactly as measured. This is a change to the art's resolution and
nothing else.

## Open

- **Which SR model.** Not chosen here, and it should be picked by comparing
  candidates on the actual icons rather than on reputation. A side-by-side at
  the real draw sizes (233 px and 254 px) is the test that matters.
- **Whether row icons need it at all.** Unselected rows are a *downscale* at
  0.86×, so they are already fine; only the selected states are magnified. It
  may be that only the selected states want the treatment.
- **Whether the 0.1618 / 0.1764 selected sizes are final.** They come from the
  implementation session's fit, and §9's open question 5 still has the
  unselected row-icon quad bounded rather than pinned (51–58 px @720p at only
  0.46–0.59 correlation). If those sizes move, the magnification figures move
  with them — but not the conclusion, which holds across the whole plausible range.

## Done 2026-12-24

* **Mipmaps** in the engine, so a large icon shown small no longer shimmers.
* **The four Messages icons** are drawn again as sharp 768 px shapes to the outlines
  of Sony's own small ones: `tools/ps3-assets/draw-message-icons.py`. The old ones
  are in `assets/ps3/icons/before-redraw`; `--restore` puts them back. They had also
  been darkened to about 190 where every other icon shows 238.
* **The glow round a selected label** is a real blur of the letters now, within a few
  levels of the console's from 2 to 20 px out (`ps3-format-folder-4k.png`).
* The shell blends in linear light and the console did not, so any alpha copied off
  the console has to be converted first.
