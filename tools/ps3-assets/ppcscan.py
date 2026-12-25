#!/usr/bin/env python3
"""Find the code that materialises a given string's address, in a PPC64 ELF.

PowerPC has no absolute-address operand, so a pointer to a string is always
built by a pair of instructions:

    lis  rD, hi           addis rD, 0, hi     opcode 15
    ori  rD, rD, lo    or ori   rA, rS, lo    opcode 24
    addi rD, rD, lo                           opcode 14  (lo is signed, so hi
                                                          is pre-adjusted)

Scanning .text for those pairs recovers every reference to a string, which is
how you find the function that reads a file whose name you know, in a stripped
binary.
"""
import struct
import sys


class Elf:
    def __init__(self, path):
        self.data = open(path, "rb").read()
        d = self.data
        assert d[:4] == b"\x7fELF" and d[5] == 2, "want big-endian ELF"
        (self.entry, self.phoff, self.shoff) = struct.unpack(">QQQ", d[24:48])
        self.phentsize, self.phnum = struct.unpack(">HH", d[54:58])
        self.segs = []
        for i in range(self.phnum):
            o = self.phoff + i * self.phentsize
            p_type, p_flags = struct.unpack(">II", d[o:o + 8])
            p_off, p_vaddr, _, p_filesz, p_memsz = struct.unpack(">QQQQQ",
                                                                 d[o + 8:o + 48])
            if p_type == 1 and p_filesz:
                self.segs.append((p_vaddr, p_off, p_filesz, p_flags))

    def v2o(self, vaddr):
        for va, off, sz, _ in self.segs:
            if va <= vaddr < va + sz:
                return off + (vaddr - va)
        return None

    def o2v(self, off):
        for va, o, sz, _ in self.segs:
            if o <= off < o + sz:
                return va + (off - o)
        return None

    def exec_segs(self):
        return [s for s in self.segs if s[3] & 1]


def find_string(elf, needle):
    """All (vaddr, text) for NUL-terminated strings containing `needle`."""
    out, start = [], 0
    d = elf.data
    while True:
        i = d.find(needle, start)
        if i < 0:
            return out
        s = d.rfind(b"\0", max(0, i - 200), i) + 1
        e = d.find(b"\0", i)
        v = elf.o2v(s)
        if v is not None:
            try:
                out.append((v, d[s:e].decode("latin1")))
            except Exception:
                pass
        start = i + 1


def refs_to(elf, target, window=64):
    """Instruction pairs that build `target`. Returns [(vaddr, how)]."""
    hits = []
    hi_full = (target >> 16) & 0xFFFF
    lo = target & 0xFFFF
    # addi/lwz sign-extend the low half, so the high half is pre-incremented.
    hi_adj = (hi_full + 1) & 0xFFFF
    for va, off, sz, flags in elf.exec_segs():
        d = elf.data[off:off + sz]
        for i in range(0, len(d) - 3, 4):
            w = struct.unpack_from(">I", d, i)[0]
            op = w >> 26
            if op != 15:                      # addis
                continue
            rd = (w >> 21) & 0x1F
            ra = (w >> 16) & 0x1F
            imm = w & 0xFFFF
            if ra != 0 or imm not in (hi_full, hi_adj):
                continue
            signed = imm == hi_adj
            for j in range(i + 4, min(i + 4 + window, len(d) - 3), 4):
                w2 = struct.unpack_from(">I", d, j)[0]
                op2 = w2 >> 26
                if op2 == 24 and not signed:                 # ori
                    s, a, u = (w2 >> 21) & 0x1F, (w2 >> 16) & 0x1F, w2 & 0xFFFF
                    if s == rd and a == rd and u == lo:
                        hits.append((va + i, "lis+ori"))
                        break
                if op2 in (14, 32, 36, 58, 62) and signed:   # addi/lwz/stw/ld/std
                    a = (w2 >> 16) & 0x1F
                    u = w2 & 0xFFFF
                    if a == rd and u == lo:
                        name = {14: "addi", 32: "lwz", 36: "stw",
                                58: "ld", 62: "std"}[op2]
                        hits.append((va + i, f"lis+{name}"))
                        break
                # rD overwritten -> the pair cannot complete
                if op2 == 15 and ((w2 >> 21) & 0x1F) == rd:
                    break
    return hits


def main():
    elf = Elf(sys.argv[1])
    print(f"{sys.argv[1]}: entry {elf.entry:#x}, {len(elf.segs)} loadable segments")
    for va, off, sz, fl in elf.segs:
        print(f"   vaddr {va:#010x}  off {off:#010x}  size {sz:#x}  "
              f"flags {'RWX'[0] if fl&4 else '-'}{'W' if fl&2 else '-'}{'X' if fl&1 else '-'}")
    for needle in sys.argv[2:]:
        print(f"\n=== strings containing {needle!r} ===")
        for v, s in find_string(elf, needle.encode()):
            r = refs_to(elf, v)
            print(f"  {v:#010x}  {s[:70]!r}")
            for a, how in r:
                print(f"        referenced from {a:#010x}  ({how})")
            if not r:
                print(f"        no direct lis-pair reference (likely in a pointer table)")


if __name__ == "__main__":
    main()
