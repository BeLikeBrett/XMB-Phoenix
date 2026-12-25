# Real XMB scroll timing, measured from RPCS3

Source: firmware 4.93 `vsh.self` running in RPCS3 0.0.42, captured on DP-1 at
2560x1440 with `gpu-screen-recorder -w DP-1 -f 165 -fm cfr` (constant frame
rate, direct KMS capture — no portal). Console renders at 60 Hz, so each
console frame appears 2-3 times in the capture and can be recovered exactly.

Scripts, all in `/satassd/rpcs3-xmb`: `capture-hold.sh` (drive + record),
`measure-scroll.py` (position per frame), `fit-model.py` (identify the model),
`simulate.py` (validate it), `analyse-steps.py` (per-step breakdown).

## How position was measured

The icons are translucent silver over a strong vertical gradient, so an
absolute threshold finds nothing. Subtracting the median of each row cancels
the gradient. That leaves a 1-D profile with a peak per icon; because the
icons sit on a regular lattice, the bar's position is the *phase* of that
lattice, extracted with a single Fourier term at the lattice pitch:

    phase = arg( sum_x profile(x) * exp(-2*pi*i*x/pitch) )

This is sub-pixel accurate, needs no per-icon tracking, and is unaffected by
icons entering and leaving at the screen edges.

## The answer: it accelerates, but nothing in it is an acceleration curve

**The motion is an exponential chase, not a fixed-duration tween.** Each frame
the rendered position moves a constant fraction of the remaining distance
toward a target that jumps instantly on input:

    on input:      target += 1 step
    every frame:   pos += (target - pos) * k

Measured on the crossbar, the remaining distance decays by a constant ratio
every console frame — the signature of this model and of nothing else:

    ratios: 0.728 0.755 0.774 0.782 0.782 0.778 0.774 0.768 0.761 0.756 ...
    r = 0.7589   k = 1 - r = 0.2411 per frame at 60 Hz   tau = 60.4 ms

Against the same measured step, fit error:

| Model | RMS |
| --- | --- |
| exponential chase, k=0.241 | **0.0128** |
| 167 ms + out-quad (what XMB Phoenix had, from RetroArch) | 0.1115 |

Nearly 9x better. Simulating the full model against the captured 8-step slide
gives **mean error 0.024 icon pitches, max 0.052** over 1.15 s.

**Key repeat is a constant rate**, recovered by inverting the update rule to
reconstruct the target staircase (`target[n] = pos[n] + (pos[n+1]-pos[n])/k`),
which comes out as clean integer steps:

| | initial delay | then every |
| --- | --- | --- |
| Crossbar (horizontal) | 18 frames = **300 ms** | 3.16 frames = **~50 ms** |
| Column rows (vertical) | 18 frames = 300 ms | 4.34 frames = **~72 ms** |

The horizontal repeat intervals were `[18, 3, 3, 3, 3, 3, 3]` — flat, no
shortening. Total scroll durations are *slower* than a constant-rate model
predicts, never faster, so the rate does not accelerate.

**And yet the motion visibly accelerates.** Because the target keeps running
ahead of a position that only ever closes a fraction of the gap, the lag grows
while the direction is held, and velocity is proportional to lag:

    first repeat:  lag 1.00 pitch  -> 14.5 pitches/s
    steady state:  lag 1.31 pitch  -> 19.0 pitches/s     (measured 19.0)

A **1.3x speed-up** over the first few repeats, emerging from a constant k and
a constant repeat rate. This is why the crossbar feels like it winds up, and
it is not reproducible by a per-step fixed-duration tween, which restarts at
zero velocity on every step.

## Confidence

- **Horizontal: high.** Ratio spread std 0.019; model validated by simulation.
- **Vertical k: not separately established.** The column's lattice *deforms*
  as it scrolls — the selected row renders larger and gains a subtitle — which
  breaks the rigid-lattice assumption. Ratio spread std 0.072, and out-quad
  fits marginally better than exponential there. The vertical **repeat rate**
  (~72 ms) is from steady-state velocity, which averages over many frames and
  is robust to that deformation; treat it as medium confidence.
- **Untested: holds longer than ~12 steps.** The crossbar has only 9
  categories (8 steps) and the Settings column 13 rows (12 steps), so the rate
  was observed over 7 and 11 repeats respectively. A rate change beyond that
  cannot be ruled out from these captures.

## Geometry picked up along the way

- Crossbar pitch re-measured independently here: **268.85 px** at 1440p,
  against 267 px measured last session. Confirms 0.1856 H / 2.545 icon widths.
- **Column row pitch: 105.90 px = 0.0735 H**, i.e. almost exactly one icon
  width (0.0729 H). Total travel came to 12.05 pitches for 12 steps, which
  confirms the pitch is right on average — but spacing is *not* uniform: the
  selected row is taller than the rest.
- Rows extend **above** the crossbar as well as below — visible directly in
  `captures/scroll/settings-column.png`, where "System Update" sits above it.
