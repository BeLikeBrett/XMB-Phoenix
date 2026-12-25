#!/usr/bin/env python3
"""Checks the OSK's key tables against the ones extracted from the firmware.

`osk_overlay.cppm` carries the English keyboard as four string literals per
shift state, because a keyboard that cannot come up without a JSON file in the
right place is worse than one with four literals in it. The cost of that choice
is that the literals can drift from the source of truth, which is
`docs/data/osk-layouts.json` — itself re-derivable from the console's own
decrypted `oskfullkeypanel_plugin.prx` at 0x403c0 by
`tools/ps3-assets/extract-osk-layouts.py`.

This closes that gap: it parses the literals back out of the header and asserts
they are exactly the firmware's rows, in order. See
docs/research/PS3-XMB-REFERENCE.md 7.5.

    tests/osk-layout-test.py
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HEADER = ROOT / "src/app/components/osk_overlay.cppm"
DATA = ROOT / "docs/data/osk-layouts.json"


def literals(name: str) -> list[str]:
    """Pull one `std::array<std::string_view, rows> <name>{...}` block."""
    source = HEADER.read_text(encoding="utf-8")
    match = re.search(
        r"\b" + re.escape(name) + r"\s*\{(.*?)\}\s*;", source, re.S)
    if not match:
        raise SystemExit(f"{HEADER.name}: no array named {name}")
    # Only the quoted strings; C++ escapes \" and \\ are the only ones used.
    found = re.findall(r'"((?:[^"\\]|\\.)*)"', match.group(1))
    return [s.replace('\\"', '"').replace("\\\\", "\\") for s in found]


def band_rows_from_source() -> dict[str, list[tuple[str, int, str]]]:
    """Pull the two `std::vector<fn_key>` band rows out of osk_overlay.cpp.

    The band is not in the header with the key tables: it is data in the
    implementation, so it needs its own reader. Each entry is
    `{fn::action, "label", span, t::tint}`.
    """
    source = (ROOT / "src/app/components/osk_overlay.cpp").read_text(encoding="utf-8")
    out: dict[str, list[tuple[str, int, str]]] = {}
    for name in ("upper", "lower"):
        match = re.search(
            r"std::vector<fn_key>\s+" + name + r"\s*\{(.*?)\n\s*\};", source, re.S)
        if not match:
            raise SystemExit(f"osk_overlay.cpp: no band row named {name}")
        out[name] = [
            (m.group(1), int(m.group(2)), m.group(3))
            for m in re.finditer(
                r"\{\s*fn::(\w+)\s*,\s*\"(?:[^\"\\]|\\.)*\"\s*,\s*(\d+)\s*,\s*t::(\w+)\s*\}",
                match.group(1))
        ]
    return out


def check_band() -> int:
    """The function band, against docs/research/PS3-XMB-REFERENCE.md 7.5c.

    Sourced from Sony's own illustration of the screen (keyboard001.jpg) and the
    per-key crops (in_key_*.jpg): two rows of ten cells, four singles + three
    doubles then six singles + two doubles, colour-coded gold / blue / mint.
    Hard-coded here so that a future edit to the band has to come past this test
    and the reference section together.
    """
    want = {
        "upper": [
            ("symbol", 1, "gold"), ("blank_gold", 1, "gold"),
            ("accent_set", 1, "gold"), ("case_toggle", 1, "gold"),
            ("backspace", 2, "blue"), ("space", 2, "blue"),
            ("line_break", 2, "blue"),
        ],
        "lower": [
            ("cursor_up", 1, "blue"), ("cursor_down", 1, "blue"),
            ("caret_left", 1, "blue"), ("caret_right", 1, "blue"),
            ("mini_keyboard", 1, "mint"), ("blank_mint", 1, "mint"),
            ("input_mode", 2, "mint"), ("enter", 2, "mint"),
        ],
    }
    got = band_rows_from_source()
    failures = 0
    for name, expect in want.items():
        have = got[name]
        total = sum(span for _, span, _ in have)
        if total != 10:
            print(f"  FAIL  band {name} spans {total} cells, not the grid's 10")
            failures += 1
        if have == expect:
            print(f"  ok    band {name}: {len(have)} keys, {total} cells, matches 7.5c")
            continue
        failures += 1
        print(f"  FAIL  band {name} does not match 7.5c")
        for i in range(max(len(have), len(expect))):
            h = have[i] if i < len(have) else "<missing>"
            e = expect[i] if i < len(expect) else "<missing>"
            flag = " " if h == e else "<"
            print(f"          {i}: {h} {flag} reference {e}")
    return failures



# The console's ABCA table, read off docs/ref-osk/mode-accent.png at 1920x1080
# (7.5p). Transcribed once, here, so the source and this file cannot drift apart
# without the test saying so.
ACCENT = [
    ["\u00e0", "\u00e1", "\u00e2", "\u00e3", "\u00e4", "\u00e5", "\u00e6", "\u00e7", "[", "]"],
    ["\u00e8", "\u00e9", "\u00ea", "\u00eb", "\u00ec", "\u00ed", "\u00ee", "\u00ef", ";", ":"],
    ["\u00f1", "\u00f2", "\u00f3", "\u00f4", "\u00f5", "\u00f6", "\u00f8", "\u0153", "`", "\u00a1"],
    ["\u00df", "\u00f9", "\u00fa", "\u00fb", "\u00fc", "\u00fd", "\u00ff", ",", ".", "\u00bf"],
]


def check_accent():
    """The accent table in the source must be the console's, cell for cell."""
    src = HEADER.read_text(encoding="utf-8")
    m = re.search(r"accented\{\{(.*?)\}\};", src, re.S)
    if not m:
        print("  FAIL  accent: no `accented` table in osk_overlay.cppm")
        return 1
    rows = re.findall(r"\{([^{}]*)\}", m.group(1))
    # Split on the quoted strings, not on commas: one of the cells *is* a comma
    # and splitting on it silently turned a 10-key row into 11.
    got = [re.findall(r'"((?:[^"\\]|\\.)*)"', r) for r in rows]
    if got == ACCENT:
        print(f"  ok    accent: {len(got)} rows match the console capture")
        return 0
    print("  FAIL  accent")
    for i in range(max(len(got), len(ACCENT))):
        g = got[i] if i < len(got) else "<missing>"
        w = ACCENT[i] if i < len(ACCENT) else "<missing>"
        print(f"          row {i}: {g} {'<' if g != w else ' '} console {w}")
    return 1


def check_symbols():
    """The palette is the 32 ASCII punctuation code points, in order, 7 per row.

    The source generates them from four ranges rather than transcribing them, so
    what this checks is that those ranges are the right ones -- change one bound
    and the set stops being ASCII punctuation, which is what would go unnoticed.
    """
    want = [chr(c) for c in list(range(0x21, 0x30)) + list(range(0x3A, 0x41))
            + list(range(0x5B, 0x61)) + list(range(0x7B, 0x7F))]
    src = HEADER.read_text(encoding="utf-8")
    bounds = re.findall(r"for\(char c = (0x[0-9A-Fa-f]+); c <= (0x[0-9A-Fa-f]+); c\+\+\)", src)
    got = []
    for lo, hi in bounds:
        got += [chr(c) for c in range(int(lo, 16), int(hi, 16) + 1)]
    if got == want and len(want) == 32:
        print(f"  ok    symbols: {len(got)} ASCII punctuation marks, in order")
        return 0
    print(f"  FAIL  symbols: source yields {len(got)} chars {''.join(got)!r}, "
          f"console has {len(want)} {''.join(want)!r}")
    return 1


def main() -> int:
    if not DATA.is_file():
        print(f"missing {DATA} — run tools/ps3-assets/extract-osk-layouts.py",
              file=sys.stderr)
        return 2

    ascii_block = json.loads(DATA.read_text(encoding="utf-8"))["full_keyboard"]["ascii"]
    rows = [r["keys"] for r in ascii_block["rows"]]
    if len(rows) != 8:
        print(f"expected the ascii block to be 4 unshifted + 4 shifted, got {len(rows)}",
              file=sys.stderr)
        return 2
    expected = {"unshifted": rows[:4], "shifted": rows[4:]}

    failures = 0
    for name, want in expected.items():
        got = literals(name)
        if got == want:
            print(f"  ok    {name}: {len(got)} rows match the firmware table")
            continue
        failures += 1
        print(f"  FAIL  {name}")
        for i in range(max(len(got), len(want))):
            g = got[i] if i < len(got) else "<missing>"
            w = want[i] if i < len(want) else "<missing>"
            flag = " " if g == w else "<"
            print(f"          row {i}: {g!r} {flag} firmware {w!r}")

    for name, want in expected.items():
        for i, row in enumerate(want):
            if len(row) != 10:
                print(f"  FAIL  {name} row {i} is {len(row)} keys, not the grid's 10")
                failures += 1

    failures += check_band()
    failures += check_accent()
    failures += check_symbols()

    print()
    if failures:
        print(f"{failures} mismatch(es) against {DATA.relative_to(ROOT)} "
              f"and docs/research/PS3-XMB-REFERENCE.md 7.5c")
        return 1
    print("OSK key tables agree with the firmware extraction, "
          "and the function band with 7.5c")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
