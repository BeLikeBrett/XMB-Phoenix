#!/usr/bin/env python3
"""Extract the presentation assets from a PS3 .pkg.

Why this exists: a digital title's own art — `ICON0.PNG`, `PIC0/1/2.PNG`,
`ICON1.PAM`, `SND0.AT3`, `PARAM.SFO` — is the reference for how the XMB draws a
downloaded game (docs/DIGITAL-GAMES.md §1), and there is no other way to see it.
RPCS3's `--installpkg` hangs headless, and a hand-written game folder is refused
by vsh as Corrupted Data, so this reads the package directly.

**It does not decrypt the executable.** EBOOT and the rest of `USRDIR` are
per-title encrypted and need a licence; nothing here tries, and nothing here
needs to. Only the metadata files at the root of the package are of interest and
those are plain once the package's own CTR layer is removed.

PS3 PKG layout, big-endian:

    0x00 u32 magic 0x7F504B47      0x14 u32 item_count
    0x18 u64 total_size            0x20 u64 data_offset
    0x28 u64 data_size             0x30 char content_id[0x30]
    0x70 u8  riv[0x10]             <- the CTR nonce

The body is AES-128-CTR under a key that is fixed for every retail package, with
the counter starting at `riv`. The item table sits at the start of the decrypted
body, 0x20 bytes an entry:

    u32 name_offset  u32 name_size  u64 data_offset  u64 data_size
    u32 flags        u32 padding

    pkgextract.py <file.pkg> <dest-dir> [names...]
"""
import os
import struct
import sys

import subprocess

# The retail package key. Public, and the same in every PS3 tool there has ever
# been — it protects nothing, it only obfuscates the container.
PKG_AES_KEY = bytes.fromhex("2E7B71D7C9C9A14EA3221F188828B8F8")

# The files worth having: everything the XMB itself probes for (§1) plus the SFO
# that names the title. USRDIR is deliberately not in this list.
DEFAULT_WANTED = (
    "PARAM.SFO",
    "ICON0.PNG", "ICON0_01.PNG", "ICON0_18.PNG",
    "ICON1.PAM", "ICON1_01.PAM", "ICON1_18.PAM",
    "PIC0.PNG", "PIC0_01.PNG", "PIC0_18.PNG",
    "PIC1.PNG", "PIC1_01.PNG", "PIC1_18.PNG",
    "PIC2.PNG", "PIC2_01.PNG", "PIC2_18.PNG",
    "SND0.AT3", "SND0_01.AT3", "SND0_18.AT3",
)


def ctr_stream(riv, offset, length):
    """The keystream for `length` bytes at `offset` into the package body.

    **Via the openssl binary**, because this machine has no Python AES module and
    installing one to read a file once is a poor trade. Encrypting zeros under
    CTR *is* the keystream, which is all that is wanted here.

    CTR advances one block per 16 bytes, so seeking means adding offset//16 to
    the counter and dropping the first offset%16 bytes of the result.
    """
    block = offset // 16
    skew = offset % 16
    counter = (int.from_bytes(riv, "big") + block) % (1 << 128)
    nonce = counter.to_bytes(16, "big")
    out = subprocess.run(
        ["openssl", "enc", "-aes-128-ctr",
         "-K", PKG_AES_KEY.hex(), "-iv", nonce.hex()],
        input=bytes(skew + length), capture_output=True, check=True).stdout
    return out[skew:skew + length]


def decrypt(blob, riv, offset):
    """XOR a slice of the body against its keystream."""
    ks = ctr_stream(riv, offset, len(blob))
    return bytes(a ^ b for a, b in zip(blob, ks))


def main():
    src, dest = sys.argv[1], sys.argv[2]
    wanted = set(sys.argv[3:]) or set(DEFAULT_WANTED)

    data = open(src, "rb").read()
    if data[:4] != b"\x7fPKG":
        raise SystemExit(f"{src} is not a PS3 package")

    item_count = struct.unpack(">I", data[0x14:0x18])[0]
    data_offset = struct.unpack(">Q", data[0x20:0x28])[0]
    content_id = data[0x30:0x60].rstrip(b"\0").decode()
    riv = data[0x70:0x80]

    print(f"{content_id}  ({item_count} items)")
    os.makedirs(dest, exist_ok=True)

    body = data[data_offset:]
    table = decrypt(body[:item_count * 0x20], riv, 0)

    got = 0
    for i in range(item_count):
        e = table[i * 0x20:(i + 1) * 0x20]
        name_off, name_len = struct.unpack(">II", e[0:8])
        file_off, file_len = struct.unpack(">QQ", e[8:24])
        flags = struct.unpack(">I", e[24:28])[0]

        name = decrypt(body[name_off:name_off + name_len], riv, name_off).decode(
            "ascii", "replace")
        if name not in wanted:
            continue
        # 0x80000000 marks a directory; only regular entries have content.
        if flags & 0x80000000 and file_len == 0:
            continue

        out = decrypt(body[file_off:file_off + file_len], riv, file_off)
        path = os.path.join(dest, name)
        open(path, "wb").write(out)
        print(f"  {name:16s} {file_len:>9,} bytes")
        got += 1

    print(f"\n{got} file(s) -> {dest}")


if __name__ == "__main__":
    main()
