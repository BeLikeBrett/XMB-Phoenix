#!/usr/bin/env python3
"""Write a minimal PS3 PARAM.SFO.

Used to make the XMB render a real game row so its folder icon can be measured
in situ. A game directory with a valid PARAM.SFO but no ICON0.PNG falls back to
the console's default folder art, which is the whole point.

PSF is little-endian:

    header  u32 magic '\\0PSF', u32 version, u32 key_table_off,
            u32 data_table_off, u32 entries
    index   u16 key_off, u16 fmt, u32 data_len, u32 data_max, u32 data_off
    keys    NUL-terminated, padded to 4
    data    values, each padded to its data_max

fmt 0x0204 = UTF-8 string (NUL-terminated), 0x0404 = int32.
"""
import struct
import sys
import os

FMT_STR = 0x0204
FMT_INT = 0x0404

# The reserved width of each string field, as Sony writes them.
SONY_FIELD_MAX = {
    "APP_VER": 8,
    "CATEGORY": 4,
    "LICENSE": 512,
    "PS3_SYSTEM_VER": 8,
    "TITLE": 128,
    "TITLE_ID": 16,
    "VERSION": 8,
}


def build(entries):
    """entries: ordered [(key, value)]; str -> string, int -> int32."""
    keys, data, index = bytearray(), bytearray(), bytearray()
    for key, value in entries:
        key_off = len(keys)
        keys += key.encode() + b"\0"
        data_off = len(data)
        if isinstance(value, int):
            fmt, blob, maxlen = FMT_INT, struct.pack("<i", value), 4
        else:
            blob = value.encode() + b"\0"
            # **Sony's own field sizes, not a 4-byte round-up.** Every real
            # PARAM.SFO reserves a fixed maximum per key, and vsh reads the
            # fields at those widths: a TITLE declared 24 bytes wide where the
            # console expects 128 puts every later field at the wrong offset, and
            # the XMB draws the whole title as **Corrupted Data** (measured on
            # the rig, 2026-08-21 — the entries scanned fine and still refused).
            # Anything not in the table keeps the old 4-alignment.
            maxlen = SONY_FIELD_MAX.get(key, (len(blob) + 3) & ~3)
            if len(blob) > maxlen:
                blob = blob[:maxlen - 1] + b"\0"
            fmt = FMT_STR
        data += blob + bytes(maxlen - len(blob))
        index += struct.pack("<HHIII", key_off, fmt, len(blob), maxlen, data_off)

    keys += bytes((-len(keys)) % 4)
    header_len = 0x14 + len(index)
    key_table = header_len
    data_table = key_table + len(keys)
    header = struct.pack("<4sIIII", b"\0PSF", 0x00000101,
                         key_table, data_table, len(entries))
    return bytes(header + index + keys + data)


def main():
    out = sys.argv[1]
    title = sys.argv[2]
    title_id = sys.argv[3]
    # Key order matters to some parsers: Sony writes them alphabetically.
    entries = [
        ("APP_VER", "01.00"),
        ("ATTRIBUTE", 0),
        ("BOOTABLE", 1),
        ("CATEGORY", "HG"),
        ("LICENSE", "Test entry for XMB folder-icon measurement."),
        ("PARENTAL_LEVEL", 0),
        ("PS3_SYSTEM_VER", "01.0000"),
        ("RESOLUTION", 63),
        ("SOUND_FORMAT", 279),
        ("TITLE", title),
        ("TITLE_ID", title_id),
        ("VERSION", "01.00"),
    ]
    os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, "wb").write(build(entries))
    print(f"wrote {out}  ({os.path.getsize(out)} bytes)  TITLE={title!r} "
          f"TITLE_ID={title_id}")


if __name__ == "__main__":
    main()
