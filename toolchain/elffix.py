#!/usr/bin/env python3
"""Make a fresh SH-4 ELF acceptable to the CIC's QNX 6.3.2 loader, or refuse it.

Run by the compiler driver after every link. GNU ld may emit things the 2008 `ldqnx` does not
know. This fixes what is safe to fix and fails on the rest, so a bad file never reaches the car:

- ELFOSABI_GNU (ld sets it when GNU-only symbol kinds are present) -> System V, as stock files;
- STB_GNU_UNIQUE (from libstdc++ template statics) -> STB_GLOBAL;
- refused: STT_GNU_IFUNC, a PT_TLS segment (no TLS on QNX 6.3), DT_GNU_HASH, DT_RUNPATH (the
  QNX loader searches only DT_RPATH),
  a machine other than SH (42), big endian.

    elffix.py FILE      fix in place; prints what changed; exit 1 on refusal
"""
import struct
import sys

EM_SH, OSABI_SYSV, OSABI_GNU = 42, 0, 3
STB_GLOBAL, STB_GNU_UNIQUE, STT_GNU_IFUNC = 1, 10, 10
SHT_SYMTAB, SHT_DYNSYM, SHT_DYNAMIC = 2, 11, 6
PT_DYNAMIC, PT_TLS = 2, 7
DT_NULL, DT_HASH, DT_RUNPATH, DT_GNU_HASH = 0, 4, 29, 0x6FFFFEF5


def fix(d):
    notes, errors = [], []
    if d[:4] != b"\x7fELF" or d[4] != 1:
        return notes, ["not a 32-bit ELF"]
    if d[5] != 1:
        errors.append("big endian")
    if struct.unpack_from("<H", d, 18)[0] != EM_SH:
        errors.append("machine is not SH")
    phoff, shoff = struct.unpack_from("<II", d, 28)
    phentsize, phnum, shentsize, shnum = struct.unpack_from("<HHHH", d, 42)
    for i in range(phnum):
        p_type, p_off, _v, _p, p_filesz = struct.unpack_from("<5I", d, phoff + i * phentsize)
        if p_type == PT_TLS:
            errors.append("PT_TLS segment (thread-local data is not supported on QNX 6.3)")
        if p_type == PT_DYNAMIC:
            tags = set()
            for off in range(p_off, p_off + p_filesz, 8):
                tag = struct.unpack_from("<i", d, off)[0]
                if tag == DT_NULL:
                    break
                tags.add(tag & 0xFFFFFFFF)
            if DT_HASH not in tags:
                errors.append("no DT_HASH (link with --hash-style=sysv)")
            if DT_GNU_HASH in tags:
                errors.append("DT_GNU_HASH present (link with --hash-style=sysv)")
            if DT_RUNPATH in tags:
                errors.append("DT_RUNPATH present: the QNX loader reads only DT_RPATH "
                              "(link with --disable-new-dtags)")
    sections = [struct.unpack_from("<10I", d, shoff + i * shentsize) for i in range(shnum)]
    for _n, sh_type, _f, _a, sh_off, sh_size, sh_link, _i, _al, entsize in sections:
        if sh_type not in (SHT_SYMTAB, SHT_DYNSYM) or not entsize:
            continue
        strings = sections[sh_link][4]
        for off in range(sh_off, sh_off + sh_size, entsize):
            info = d[off + 12]
            binding, kind = info >> 4, info & 15
            if binding != STB_GNU_UNIQUE and kind != STT_GNU_IFUNC:
                continue
            name_off = strings + struct.unpack_from("<I", d, off)[0]
            name = d[name_off:d.index(b"\0", name_off)].decode("ascii", "replace")
            if kind == STT_GNU_IFUNC:
                errors.append("IFUNC symbol " + name)
            else:
                d[off + 12] = (STB_GLOBAL << 4) | kind
                notes.append("UNIQUE -> GLOBAL: " + name)
    if d[7] == OSABI_GNU:
        d[7] = OSABI_SYSV
        notes.append("OSABI GNU -> System V")
    return notes, errors


def main(argv):
    if len(argv) != 2:
        sys.stderr.write(__doc__)
        return 2
    data = bytearray(open(argv[1], "rb").read())
    notes, errors = fix(data)
    for e in errors:
        sys.stderr.write("elffix: %s: %s\n" % (argv[1], e))
    if errors:
        return 1
    if notes:
        open(argv[1], "wb").write(data)
        for n in notes:
            print("elffix: %s: %s" % (argv[1], n))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
