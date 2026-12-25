#!/usr/bin/env bash
# Identify which layout_grid_table index drives which on-screen quantity.
#
# The table is 4602 unlabelled numbers and value-matching cannot identify an
# index -- searching for the measured 133 px crossbar pitch returns 45
# candidates. A binary search per quantity would need ~13 boots each and the
# searches diverge after the first split, so they cannot share boots.
#
# Instead: bit-encode the probe. In run k, scale every entry whose index has
# bit k set. A quantity that is driven by index i then changes in exactly the
# runs {k : bit k of i is set}, so 13 runs read off all 13 bits of *every*
# quantity at once, in parallel.
#
# A quantity computed from several entries will appear to change in too many
# runs; that shows up as a recovered index whose table value does not match the
# observation, which is the check that keeps this honest.
set -eu

ETC=$HOME/.config/rpcs3/dev_flash/vsh/etc
TABLE=$ETC/layout_grid_table_720.txt
ORIG=${XMB_RIG:-$HOME/rpcs3-xmb}/probe/layout_grid_table_720.txt.orig
OUT=${XMB_RIG:-$HOME/rpcs3-xmb}/probe
FACTOR=${FACTOR:-1.20}
BITS=${BITS:-13}

[ -f "$ORIG" ] || { echo "no pristine table at $ORIG" >&2; exit 1; }

restore() { cp "$ORIG" "$TABLE"; echo "restored the pristine table"; }
trap restore EXIT INT TERM

FIRST=${1:-0}
LAST=${2:-$((BITS - 1))}

for k in $(seq "$FIRST" "$LAST"); do
    python3 - "$ORIG" "$TABLE" "$k" "$FACTOR" <<'PY'
import sys
src, dst, bit, factor = sys.argv[1], sys.argv[2], int(sys.argv[3]), float(sys.argv[4])
out = []
for i, line in enumerate(open(src)):
    s = line.strip()
    if s and (i >> bit) & 1:
        try:
            v = float(s)
            s = f"{v * factor:.4f}".rstrip("0").rstrip(".")
        except ValueError:
            pass
    out.append(s)
open(dst, "w").write("\n".join(out) + "\n")
PY
    echo "=== run bit $k  (scaled every index with bit $k set by $FACTOR) ==="
    ${XMB_RIG:-$HOME/rpcs3-xmb}/probe.sh "$OUT/bit$k.png" 120 || echo "  run bit $k FAILED"
done

restore
trap - EXIT INT TERM
echo "all $BITS runs done"
