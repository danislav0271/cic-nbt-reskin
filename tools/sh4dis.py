#!/usr/bin/env python3
"""CIC HmiMain (SH-4 little endian, from the car's IFS2 dump) by virtual address.

The file has no section headers; symbols come from PT_DYNAMIC (DT_SYMTAB, DT_STRTAB, DT_HASH).

  python tools/sh4dis.py syms [REGEX]        # dynamic symbols (value, size, name)
  python tools/sh4dis.py dis ADDR [COUNT]    # disassemble COUNT instructions (hex address)
  python tools/sh4dis.py strings REGEX       # printable strings with their addresses

Car binary: dumps/stick_v14/ifs2_raw/usr/Hmi/bin/HmiMain (never committed).
"""
import os
import re
import struct
import sys
from functools import lru_cache
from pathlib import Path

import capstone

ROOT = Path(__file__).resolve().parent.parent
ELF = Path(os.environ.get("SH4_ELF") or ROOT / "dumps/stick_v14/ifs2_raw/usr/Hmi/bin/HmiMain")   # or another car binary
D = ELF.read_bytes()
PH = []
_phoff, = struct.unpack_from("<I", D, 0x1C)
_phsz, _phn = struct.unpack_from("<HH", D, 0x2A)
for _i in range(_phn):
    PH.append(struct.unpack_from("<8I", D, _phoff + _i * _phsz))   # type off va pa filesz memsz flags align


def v2o(v):
    for t, off, va, pa, fs, ms, fl, al in PH:
        if t == 1 and va <= v < va + fs:
            return off + v - va
    return None


def o2v(o):
    for t, off, va, pa, fs, ms, fl, al in PH:
        if t == 1 and off <= o < off + fs:
            return va + o - off
    return None


@lru_cache(maxsize=None)
def dynamic():
    dyn = next(p for p in PH if p[0] == 2)
    out = {}
    o = dyn[1]
    while o < dyn[1] + dyn[4]:
        tag, val = struct.unpack_from("<iI", D, o)
        o += 8
        if tag == 0:
            break
        out.setdefault(tag, []).append(val)
    return out


@lru_cache(maxsize=None)
def symbols():
    dy = dynamic()
    symtab, strtab, hashtab = dy[6][0], dy[5][0], dy[4][0]
    nchain, = struct.unpack_from("<I", D, v2o(hashtab) + 4)
    so, st = v2o(symtab), v2o(strtab)
    out = []
    for i in range(nchain):
        name, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", D, so + 16 * i)
        n = D[st + name:D.index(b"\0", st + name)].decode("latin-1")
        out.append((value, size, info, shndx, n))
    return out


MD = capstone.Cs(capstone.CS_ARCH_SH, capstone.CS_MODE_LITTLE_ENDIAN | capstone.CS_MODE_SH4A | capstone.CS_MODE_SHFPU)


def dis(addr, count=40):
    """Linear sweep of count 16-bit words; words capstone cannot decode (literal pools) become .word."""
    o = v2o(addr)
    out = []
    a = addr
    while len(out) < count:
        ins = next(MD.disasm(D[o:o + 2], a), None)
        if ins is None:
            w, = struct.unpack_from("<H", D, o)
            out.append(f"{a:08x}  .word    {w:#06x}")
        else:
            out.append(f"{ins.address:08x}  {ins.mnemonic:8} {ins.op_str}")
        a += 2
        o += 2
    return out


def main(argv):
    if len(argv) >= 2 and argv[1] == "syms":
        pat = re.compile(argv[2]) if len(argv) > 2 else None
        for v, sz, info, sh, n in symbols():
            if n and (not pat or pat.search(n)):
                print(f"{v:#010x} {sz:6d} {'U' if sh == 0 else ' '} {n}")
        return 0
    if len(argv) >= 3 and argv[1] == "dis":
        print("\n".join(dis(int(argv[2], 16), int(argv[3]) if len(argv) > 3 else 40)))
        return 0
    if len(argv) >= 3 and argv[1] == "strings":
        pat = re.compile(argv[2].encode())
        for m in re.finditer(rb"[\x20-\x7e]{4,}", D):
            if pat.search(m.group()):
                print(hex(o2v(m.start()) or 0), m.group().decode())
        return 0
    print(__doc__)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
