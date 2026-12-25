# How the XMB moves

Read frame by frame off recordings of the real XMB at 60 fps (2026-12-24). Lengths
are of a 1920x1080 picture unless they say otherwise. `scripts/transition-test.py`
holds the shell to the first table.

## One curve

Nearly everything is the same exponential chase: each 60 Hz frame covers **23.8 %
of what is left** (time constant 60.4 ms), in both directions. There is no fixed
duration. The "610 ms" and "267 ms" in older notes are how long it took a
frame-difference detector to go quiet, and using them as durations is what made
the shell feel slow and wrong.

It is computed from elapsed time, so a faster display draws more steps of the same
movement rather than a quicker one.

## Opening a submenu or folder

| What | Does |
| --- | --- |
| The column | slides left: 360 px in Game, 265 px in Settings and Photo |
| Other rows | slide 189 px, shrink to 0.926 about the screen's centre, fade to 10 % |
| Other categories | slide 139 px, rise 6 px, same shrink, fade to nothing |
| The opened row | icon dims to 0.68, label fades out, the marker ◄ travels with it |
| The category's icon | dims to about 0.92 |
| The children | fade in where they are, a few frames later |
| The wave | goes soft, on the same curve |

Closing runs the curve back, except that the children fade **linearly**, over
172 ms.

## The △ menu

Quicker: time constant about 36 ms. The chosen icon grows 1.36 times, its title
moves 39 px of 720 to the right and drops to 0.36; neighbours move 13 px of 720
outward and drop to 0.47; the categories shrink to 0.956 and drop to 0.28; the
clock and captions go. The panel then fades in linearly over 200 ms, sliding 12 px
of 1280 from the right. It is brightest at its left edge and gone by 0.89 of the
width. The wave goes soft here too.

The console waits about 130 ms before the panel. We wait 50 (a choice: it feels
quicker).

## Windows (the keyboard)

Arrive about 10 % too large and settle while fading in; leave growing by 10 %,
fading linearly over 170 ms. The screen behind is darkened to 57 % as shown, which
in the shell's linear blending is an alpha of 0.84, and more slowly than the window
moves.

## Not measured

* Deeper levels: that the category icon stays parked while they slide is inferred.
* The boot fade and the fades around starting a game.
* The Information screen (the column seems to go first, then the page comes).
