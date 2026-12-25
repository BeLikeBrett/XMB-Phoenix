# The background

Settings, Theme Settings, Theme:

| | |
| --- | --- |
| **Original** | The wave with sparkles drifting over it |
| **Classic** | The same wave without them |

It follows the calendar and the clock, as the PS3 does: twelve palettes, one a
month, blending into the next, and a sun and moon that cross the sky. Colour
repaints it in one of your choosing. A photo can be the wallpaper instead.

The simulation, the shaders and nearly all the numbers are from
[OpenXMB](https://github.com/phenom64/OpenXMB), which worked them out from the
console's firmware. Its own notes are in that project under
`docs/development/firmware-wave.md`.

## How a frame is made

`src/render/components/console_wave_renderer.cppm`, all off-screen:

1. **Sky**, 64 x 32: this month's and next month's palettes, lit for the hour.
2. **Ribbon**, full size: a sheet of simulated cloth. Every fold adds light.
3. **Composite**: both together, tone mapped.
4. **Glow**: the bright parts, blurred at six sizes and added back.
5. **Sparkles**, if wanted: discs, then their glints. Moving through the menu
   stirs them.
6. `render()` puts the finished picture on the screen.

The simulation costs about 0.05 ms of processor time a frame.

Everything is drawn at the screen's own resolution, whatever that is. **Theme Settings >
Detail** set to High draws the ribbon at twice that in each direction and averages, which
smooths the edges of thin folds. On an RX 7800 XT at 2560x1440 the whole background takes
0.24 ms of a frame on Normal and 0.30 ms on High.

## What we changed

**The time of day.** OpenXMB moved the sun at a constant speed, worked out from one
captured frame at 02:57. We have a recording of the console's Classic theme over a
whole day (firmware 4.93 in RPCS3, sixteen times of day, 17 minutes each). Against
that, noon and night were right and the hours around dawn and dusk were not: up to
40 of 255 away.

The date of the recording was not written down, but the palettes gave it away: 15
August. With that known, the sun, the moon and the day/night blend were solved for at
31 moments. The result: the sun lingers around noon and falls away towards midnight,

    x = hours from noon / 12
    sun = 12 h ± 12 h * (0.1626 x + 0.8374 x^2.9687)

and dawn and dusk follow a tanh, like everything else in the shader. The formula was
fitted only to the August recording, yet it also lands on OpenXMB's December frame:
sun at 6.18 (console 6.25), blend 0.811 (console 0.817).

| Sky, average distance from the console | before | after |
| --- | --- | --- |
| Whole day | 20.7 of 255 | 2.1 of 255 |
| Worst hour | 40.2 | 3.8 |

**The sparkles** step 60 times a second, as on the console. On a faster screen they
are now carried along between steps, so they glide at any refresh rate.

## The ribbon

Its shape never repeats, so it can only be compared on average. Thirteen moments
across sixteen minutes at noon:

| | console | ours |
| --- | --- | --- |
| Rows it covers, of 1080 | 337 | 332 |
| Total light | 8824 | 9666 |
| Height on screen | 438 | 440 |
| How far it swings | 29 | 29 |
| Brightest folds | 67 ± 11 | 82 ± 16 |

The brightest folds may be a touch too bright. The recording went through a video
codec, which dulls exactly those, so nothing was changed for it.

## Testing

`tests/wave-test.py` checks the sky against the recorded colours
(`tests/data/console-sky.json`). `PHOENIX_WAVE_TIME="month day hour seconds"` fixes
the moment, for example:

    PHOENIX_WAVE_TIME="8 15 18.5 200" xmb-phoenix --background-only

The sparkles have not been measured against the console: the recording is of
Classic, which has none.
