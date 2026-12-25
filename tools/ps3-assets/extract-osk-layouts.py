#!/usr/bin/env python3
"""Extract the PS3 on-screen keyboard's key layouts from the firmware plugins.

The keycaps are not in any RCO resource — the key art is blank and the object
tree has no keycap object (docs/research/PS3-XMB-REFERENCE.md 7.5). They are plain
null-terminated UTF-16BE string tables inside the decrypted plugin binaries,
one string per keyboard row, on a 24-byte stride.

Two plugins, two input methods:

  oskfullkeypanel_plugin.prx   the QWERTY grids, 10 columns x 4 rows,
                               two shift states, one block per script
  oskpanel_plugin.prx          the phone-style multi-tap cycle table

Inputs are the *decrypted* .prx, which `rpcs3 --decrypt` produces from the
firmware's .sprx without keys of your own (see 10.1). Usage:

    extract-osk-layouts.py <dir-with-prx> [-o osk-layouts.json]

Writes JSON and prints a summary. No Sony artwork is involved: this is text.
"""

import argparse
import json
import pathlib
import sys

# Where each block starts, and what it is. Offsets are into the decrypted
# .prx and were found by scanning for UTF-16BE "qwerty"; they are recorded
# rather than re-derived so the output is stable and reviewable.
FULLKEY_BLOCKS = [
    (0x402E8, "latin_fullwidth", "Full-width Latin, the ABC/123 mode"),
    (0x403C0, "ascii", "ASCII / English"),
    (0x40540, "latin_variant", "Second Latin variant"),
    (0x405B8, "japanese_hiragana", "Japanese hiragana"),
    (0x406A8, "japanese_katakana", "Japanese katakana"),
    (0x40798, "russian", "Russian, YTsUKEN"),
    (0x408A0, "bopomofo", "Bopomofo / Zhuyin"),
    (0x40918, "cangjie", "Cangjie"),
    (0x40960, "korean_jamo", "Korean jamo"),
    (0x409C0, "latin_accented", "Latin accented, the ABC-grave mode"),
    (0x40A80, "polish", "Polish"),
    (0x40B10, "turkish", "Turkish"),
    (0x40BB8, "korean_jamo_2", "Korean jamo, second block"),
]

MULTITAP_START = 0x36240
MULTITAP_END = 0x363A0

STRIDE = 24  # bytes per row record


def utf16be_at(data, off, limit=64):
    """Decode one null-terminated UTF-16BE string."""
    out = []
    i = off
    while i + 1 < len(data) and len(out) < limit:
        cp = (data[i] << 8) | data[i + 1]
        if cp == 0:
            break
        out.append(chr(cp))
        i += 2
    return "".join(out)


def rows_at(data, off, count):
    """Read `count` consecutive row records, skipping empty slots."""
    rows = []
    for n in range(count):
        s = utf16be_at(data, off + n * STRIDE)
        if s:
            rows.append({"offset": hex(off + n * STRIDE), "keys": s})
    return rows


def extract_fullkey(path):
    data = path.read_bytes()
    blocks = {}
    for n, (start, key, label) in enumerate(FULLKEY_BLOCKS):
        # 4 unshifted + 4 shifted is the shape, but several blocks are shorter
        # and the table is contiguous — so bound each block by the next one's
        # start or it silently swallows its neighbour's rows.
        nxt = FULLKEY_BLOCKS[n + 1][0] if n + 1 < len(FULLKEY_BLOCKS) else start + 8 * STRIDE
        count = min(8, max(0, (nxt - start) // STRIDE))
        rows = rows_at(data, start, count)
        blocks[key] = {"label": label, "start": hex(start), "rows": rows}
    return blocks


def extract_multitap(path):
    data = path.read_bytes()
    entries = []
    i = MULTITAP_START
    while i + 1 < MULTITAP_END:
        cp = (data[i] << 8) | data[i + 1]
        if cp == 0:
            i += 2
            continue
        s = utf16be_at(data, i)
        entries.append({"offset": hex(i), "cycle": s})
        i += len(s) * 2
    return entries


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("prx_dir", type=pathlib.Path,
                    help="directory holding the decrypted .prx files")
    ap.add_argument("-o", "--output", type=pathlib.Path,
                    default=pathlib.Path("osk-layouts.json"))
    args = ap.parse_args()

    full = args.prx_dir / "oskfullkeypanel_plugin.prx"
    panel = args.prx_dir / "oskpanel_plugin.prx"
    for p in (full, panel):
        if not p.exists():
            sys.exit(f"missing {p} — decrypt it with `rpcs3 --decrypt` first")

    result = {
        "source": "PS3 firmware 4.93, decrypted plugin binaries",
        "tier": "T1 — the console's own code",
        "grid": {"columns": 10, "rows": 4, "shift_states": 2},
        "caveat": (
            "The row strings are verbatim data. The block names and their "
            "boundaries are this script's segmentation of one contiguous "
            "table, inferred from the scripts the rows are written in — so a "
            "row near a boundary may belong to its neighbour. Only the ASCII "
            "block at 0x403c0 is confirmed to be the clean 4+4 shape."
        ),
        "full_keyboard": extract_fullkey(full),
        "multitap": extract_multitap(panel),
    }
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2))

    ascii_rows = result["full_keyboard"]["ascii"]["rows"]
    print(f"wrote {args.output}")
    print(f"  {len(result['full_keyboard'])} layout blocks, "
          f"{len(result['multitap'])} multi-tap entries")
    print("  English layout:")
    for r in ascii_rows:
        print(f"    {r['keys']}")


if __name__ == "__main__":
    main()
