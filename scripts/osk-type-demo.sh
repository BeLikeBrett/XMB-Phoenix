#!/usr/bin/env bash
# Type "hello" on OpenXMB's on-screen keyboard, one key at a time.
#
# Two things this has to get right, both learned the hard way:
#
#  * **Press and release must be separate writes.** The headless harness reads
#    stdin once per frame, so a down and its up written together are still one
#    read apart — and the release was not being seen at all until the *next* key
#    arrived, leaving the key held. The shell then auto-repeated it (300 ms, then
#    every 50 ms) and a single press became eleven moves. Written separately with
#    a 50 ms gap, the hold is far below the repeat threshold and one press is one
#    move.
#  * **The background must not be the 4K video.** With it the shell renders at
#    ~2 FPS, so even correct input lands frames apart. On the spline background it
#    renders at ~245 FPS. See OPENXMB_CONFIG below.
DOWN="81 1073741905"; UP="82 1073741906"; LEFT="80 1073741904"; RIGHT="79 1073741903"; OK="40 13"
k() {
    printf 'keyboard down %s 0\n' "$1"; sleep 0.05
    printf 'keyboard up %s 0\n'   "$1"; sleep "${2:-0.28}"
}
# grid: row0 1234567890 | row1 qwertyuiop | row2 asdfghjkl' | row3 zxcvbnm,.?
sleep 5
k "$DOWN"; for _ in 1 2 3 4 5; do k "$RIGHT"; done; k "$OK" 0.7    # h (2,5)
k "$UP";   for _ in 1 2 3; do k "$LEFT"; done;      k "$OK" 0.7    # e (1,2)
k "$DOWN"; for _ in 1 2 3 4 5 6; do k "$RIGHT"; done; k "$OK" 0.7  # l (2,8)
k "$OK" 0.7                                                        # l
k "$UP"; k "$OK" 3.0                                               # o (1,8)
echo quit
