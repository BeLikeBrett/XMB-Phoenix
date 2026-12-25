#!/usr/bin/env python3
"""Decode Sony GIM textures (PS3 firmware, big-endian) to PNG.

gimconv is Windows-only, so this parses the container directly. Only the
formats the XMB resources actually use are implemented; anything else is
reported rather than guessed at.

GIM is a tree of 16-byte-headed chunks:
    u16 type, u16 pad, u32 size, u32 next, u32 data_offset
Type 0x04 (IMAGE) carries an image header describing format, size and where
the pixels start.
"""
import io
import struct
import sys
from pathlib import Path

from PIL import Image

MAGIC = b".GIM1.00\x00PSP\x00\x00\x00\x00"

CHUNK_FILE = 0x02
CHUNK_PICTURE = 0x03
CHUNK_IMAGE = 0x04
CHUNK_PALETTE = 0x05

# GIM pixel formats.
RGBA5650, RGBA5551, RGBA4444, RGBA8888, INDEX4, INDEX8, INDEX16, INDEX32 = range(8)
DXT1, DXT3, DXT5 = 8, 9, 10

FORMAT_NAMES = {
    RGBA5650: "RGBA5650", RGBA5551: "RGBA5551", RGBA4444: "RGBA4444",
    RGBA8888: "RGBA8888", INDEX4: "INDEX4", INDEX8: "INDEX8",
    INDEX16: "INDEX16", INDEX32: "INDEX32",
    DXT1: "DXT1", DXT3: "DXT3", DXT5: "DXT5",
}

BITS_PER_PIXEL = {
    RGBA5650: 16, RGBA5551: 16, RGBA4444: 16, RGBA8888: 32,
    INDEX4: 4, INDEX8: 8, INDEX16: 16, INDEX32: 32,
}

# Bytes per 4x4 compressed block.
DXT_BLOCK_BYTES = {DXT1: 8, DXT3: 16, DXT5: 16}
DXT_FOURCC = {DXT1: b"DXT1", DXT3: b"DXT3", DXT5: b"DXT5"}


def decode_dxt(payload, fmt, width, height):
    """Decodes DXT1/3/5 by wrapping the payload in a DDS container.

    Note the block payload is *not* byte-swapped: although GIM's own headers
    are big-endian, the compressed texture data is stored exactly as a DDS
    reader expects. Swapping it produces a green-tinted checkerboard.
    """
    swapped = payload

    header = bytearray(128)
    header[0:4] = b"DDS "
    struct.pack_into(
        "<IIIIII", header, 4,
        124,             # dwSize
        0x000A1007,      # CAPS | HEIGHT | WIDTH | PIXELFORMAT | LINEARSIZE | MIPMAPCOUNT
        height, width,
        len(swapped),    # dwPitchOrLinearSize
        0,               # dwDepth
    )
    struct.pack_into("<I", header, 28, 1)  # dwMipMapCount
    struct.pack_into("<II", header, 76, 32, 0x4)  # ddspf dwSize, DDPF_FOURCC
    header[84:88] = DXT_FOURCC[fmt]
    struct.pack_into("<I", header, 108, 0x1000)  # DDSCAPS_TEXTURE

    return Image.open(io.BytesIO(bytes(header) + bytes(swapped))).convert("RGBA")


def unpack_pixel(fmt, value):
    """Returns (r, g, b, a) for one non-indexed pixel value."""
    if fmt == RGBA8888:
        return (value & 0xFF, (value >> 8) & 0xFF,
                (value >> 16) & 0xFF, (value >> 24) & 0xFF)
    if fmt == RGBA5650:
        r, g, b = value & 0x1F, (value >> 5) & 0x3F, (value >> 11) & 0x1F
        return (r * 255 // 31, g * 255 // 63, b * 255 // 31, 255)
    if fmt == RGBA5551:
        r, g, b = value & 0x1F, (value >> 5) & 0x1F, (value >> 10) & 0x1F
        a = 255 if (value >> 15) & 1 else 0
        return (r * 255 // 31, g * 255 // 31, b * 255 // 31, a)
    if fmt == RGBA4444:
        r, g, b, a = (value & 0xF, (value >> 4) & 0xF,
                      (value >> 8) & 0xF, (value >> 12) & 0xF)
        return (r * 17, g * 17, b * 17, a * 17)
    raise ValueError(f"not a direct-colour format: {fmt}")


def unswizzle(data, width_bytes, height):
    """PSP/PS3 GIM swizzling: 16-byte x 8-row blocks in raster order."""
    out = bytearray(len(data))
    block_w, block_h = 16, 8
    blocks_per_row = width_bytes // block_w
    src = 0
    for by in range(height // block_h):
        for bx in range(blocks_per_row):
            for row in range(block_h):
                dst = (by * block_h + row) * width_bytes + bx * block_w
                out[dst:dst + block_w] = data[src:src + block_w]
                src += block_w
    return bytes(out)


def read_chunks(data, offset, end, depth=0):
    """Yields (type, header_offset, data_offset, size)."""
    while offset < end - 15:
        ctype, _, size, next_off, data_off = struct.unpack(
            ">HHIII", data[offset:offset + 16])
        if size == 0 or offset + size > len(data) + 16:
            return
        yield ctype, offset, offset + data_off, size
        if ctype in (CHUNK_FILE, CHUNK_PICTURE) and depth < 4:
            yield from read_chunks(data, offset + data_off,
                                   offset + size, depth + 1)
        if next_off == 0 or next_off < 16:
            return
        offset += next_off


def parse_image(data, chunk_data_off):
    """Parses an IMAGE/PALETTE chunk body into a dict."""
    hdr = data[chunk_data_off:chunk_data_off + 0x30]
    (hdr_size, _, fmt, swizzled, width, height,
     bpp_align, pitch_align, height_align) = struct.unpack(">HHHHHHHHH", hdr[:18])
    data_offset, = struct.unpack(">I", hdr[0x18:0x1C])
    return {
        "format": fmt,
        "swizzled": bool(swizzled),
        "width": width,
        "height": height,
        "pitch_align": pitch_align,
        "pixels_at": chunk_data_off + data_offset,
    }


def decode(path):
    data = path.read_bytes()
    if data[:16] != MAGIC:
        raise ValueError("not a PS3 GIM file")

    image = palette = None
    for ctype, head, data_off, size in read_chunks(data, 0x10, len(data)):
        if ctype == CHUNK_IMAGE and image is None:
            image = parse_image(data, data_off)
            # Where its pixels stop. The file may go on: 600 of them end in a
            # block of file information, which is not picture.
            image["end"] = min(len(data), head + size)
        elif ctype == CHUNK_PALETTE and palette is None:
            palette = parse_image(data, data_off)

    if image is None:
        raise ValueError("no image chunk")

    fmt = image["format"]
    width, height = image["width"], image["height"]

    if fmt in DXT_BLOCK_BYTES:
        # Compressed textures are stored as whole 4x4 blocks, so the stored
        # image is rounded up and cropped back to the real size.
        blocks = ((width + 3) // 4) * ((height + 3) // 4)
        need = blocks * DXT_BLOCK_BYTES[fmt]
        start = image["pixels_at"]

        # **The header's own offset points one block early.** Across all 388
        # DXT5 textures in the explore_category_* dumps, the file is exactly one
        # block longer than `pixels_at` plus the blocks the image needs -- never
        # zero, never two -- and reading from `pixels_at` rolls every image one
        # block (4 px) to the right, wrapping the last column of each row round
        # to the front. That wrap is visible: it is the sliver that made a status
        # badge look like two badges crammed together. Anchoring the payload to
        # the *end* of the data instead of its stated start fixes it without
        # having to guess which field is lying, and it is a no-op for a file that
        # has no slack.
        slack = image["end"] - start - need
        if 0 < slack <= DXT_BLOCK_BYTES[fmt]:
            start += slack

        payload = data[start:start + need]
        out = decode_dxt(payload, fmt, (width + 3) // 4 * 4, (height + 3) // 4 * 4)
        return out.crop((0, 0, width, height)), FORMAT_NAMES[fmt], False

    bpp = BITS_PER_PIXEL[fmt]

    # Rows are padded out to the alignment the hardware wanted.
    align = image["pitch_align"] or 16
    row_pixels = ((width * bpp // 8 + align - 1) // align) * align * 8 // bpp
    row_bytes = row_pixels * bpp // 8

    # **The header's stated offset is early here too**, exactly as it is for the
    # DXT textures above, and by the same one-alignment-unit amount. Every
    # uncompressed GIM in the OSK dumps is 16 bytes longer than `pixels_at` plus
    # the rows it needs, and reading from `pixels_at` rolls each row left by
    # 16/bytes-per-pixel columns, wrapping what falls off round to the far side.
    #
    # It is visible on the small textures and was mistaken for bad art twice:
    # `MODE_GUIDE_ALPHABET` is 29 px wide on a 32 px pitch, so 16 bytes is a
    # *half-row* shift and its "a" came out as two fragments at opposite edges
    # (§7.5i blamed the extraction, correctly, but stopped at "broken").
    # `EN_LABEL_MODE` is 140 on a 144 pitch and lost its final "e" the same way.
    # Anchoring to the end of the image's chunk recovers both. (Measured there it
    # is 16 bytes in every one of the 2155 uncompressed textures in the dumps;
    # measured to the end of the *file* it is 84 to 108 in 600 of them, which is
    # how those kept their shift until 2026-12-24.)
    start = image["pixels_at"]
    slack = image["end"] - start - row_bytes * height
    if 0 < slack <= align:
        start += slack
    raw = data[start:start + row_bytes * height]
    if len(raw) < row_bytes * height:
        raw = raw + bytes(row_bytes * height - len(raw))
    if image["swizzled"]:
        raw = unswizzle(raw, row_bytes, height)

    out = Image.new("RGBA", (width, height))
    pixels = out.load()

    if fmt in (RGBA5650, RGBA5551, RGBA4444, RGBA8888):
        step = bpp // 8
        code = {2: "<H", 4: "<I"}[step]
        for y in range(height):
            base = y * row_bytes
            for x in range(width):
                value, = struct.unpack_from(code, raw, base + x * step)
                pixels[x, y] = unpack_pixel(fmt, value)
    elif fmt == INDEX8 and palette is None:
        # The OSK panels store their key legends as INDEX8 with **no palette
        # chunk at all**, and the pixel data runs exactly to EOF. These are not
        # broken: they are 8-bit alpha masks for white ink, which is how every
        # key label, pad-button legend and mode indicator on the on-screen
        # keyboard is stored. The plugin tints them at draw time, which is why
        # the same LABEL_* texture can appear in any colour.
        for y in range(height):
            base = y * row_bytes
            for x in range(width):
                pixels[x, y] = (255, 255, 255, raw[base + x])
    elif fmt in (INDEX4, INDEX8):
        if palette is None:
            raise ValueError("indexed image with no palette")
        pal_bpp = BITS_PER_PIXEL[palette["format"]]
        pal_step = pal_bpp // 8
        pal_code = {2: "<H", 4: "<I"}[pal_step]
        entries = palette["width"] or (16 if fmt == INDEX4 else 256)
        table = []
        for i in range(entries):
            value, = struct.unpack_from(pal_code, data,
                                        palette["pixels_at"] + i * pal_step)
            table.append(unpack_pixel(palette["format"], value))
        for y in range(height):
            base = y * row_bytes
            for x in range(width):
                if fmt == INDEX8:
                    index = raw[base + x]
                else:
                    byte = raw[base + x // 2]
                    index = (byte & 0x0F) if x % 2 == 0 else (byte >> 4)
                pixels[x, y] = table[index] if index < len(table) else (0, 0, 0, 0)
    else:
        raise ValueError(f"unsupported format {FORMAT_NAMES.get(fmt, fmt)}")

    return out, FORMAT_NAMES.get(fmt, str(fmt)), image["swizzled"]


def main():
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    dst.mkdir(parents=True, exist_ok=True)
    names = sys.argv[3:] or None

    ok = fail = 0
    for gim in sorted(src.rglob("*.gim")):
        if names and gim.stem not in names:
            continue
        try:
            img, fmt, swz = decode(gim)
            img.save(dst / f"{gim.stem}.png")
            print(f"{gim.stem:34s} {img.size[0]:4d}x{img.size[1]:<4d} "
                  f"{fmt}{' swizzled' if swz else ''}")
            ok += 1
        except Exception as exc:  # noqa: BLE001 - report and keep going
            print(f"{gim.stem:34s} FAILED: {exc}")
            fail += 1
    print(f"\n{ok} decoded, {fail} failed")


if __name__ == "__main__":
    main()
