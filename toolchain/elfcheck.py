#!/usr/bin/env python3
"""Check an SH-4 ELF built by our toolchain before it may go near the CIC.

    elfcheck.py [--module] [--allow LIB ...] FILE ...

Every file: 32-bit, little endian, machine SH, OSABI System V, DT_HASH and no DT_GNU_HASH, no
PT_TLS, no text relocations, NEEDED only libraries present on the CIC (or --allow).
Programs (ET_EXEC): interpreter /usr/lib/ldqnx.so.2, first segment at 0x08040000.
--module (a shared object loaded into HmiMain with dlopen by path): ET_DYN and no constructors or
destructors at all (.ctors/.dtors/.init_array/.fini_array/DT_INIT/DT_FINI), because HmiMain does
not run a plugin's static constructors (CFW docs/abi/cic-sh4.md).
Exit 0 when every file passes.
"""
import struct
import sys

CIC_LIBS = {"libc.so.2", "libm.so.2", "libgf.so.1", "libsocket.so.2"}
PT_LOAD, PT_DYNAMIC, PT_INTERP, PT_TLS = 1, 2, 3, 7
DT = {"NULL": 0, "NEEDED": 1, "HASH": 4, "STRTAB": 5, "SONAME": 14, "INIT": 12, "FINI": 13,
      "TEXTREL": 22, "RUNPATH": 29, "FLAGS": 30, "INIT_ARRAYSZ": 27, "FINI_ARRAYSZ": 28, "GNU_HASH": 0x6FFFFEF5}
DF_TEXTREL = 4


def check(path, module, allowed):
    d = open(path, "rb").read()
    errs = []
    if d[:4] != b"\x7fELF" or d[4] != 1 or d[5] != 1:
        return ["not a 32-bit little-endian ELF"]
    e_type, machine = struct.unpack_from("<HH", d, 16)
    if machine != 42:
        errs.append("machine %d is not SH" % machine)
    if d[7] != 0:
        errs.append("OSABI %d is not System V" % d[7])
    phoff, shoff = struct.unpack_from("<II", d, 28)
    phentsize, phnum, shentsize, shnum, shstrndx = struct.unpack_from("<HHHHH", d, 42)
    ph = [struct.unpack_from("<8I", d, phoff + i * phentsize) for i in range(phnum)]
    loads = [p for p in ph if p[0] == PT_LOAD]

    def off(addr):
        for p in loads:
            if p[2] <= addr < p[2] + p[4]:
                return p[1] + addr - p[2]
        raise ValueError(hex(addr))

    if any(p[0] == PT_TLS for p in ph):
        errs.append("PT_TLS segment")
    tags = []
    for p in ph:
        if p[0] == PT_DYNAMIC:
            for o in range(p[1], p[1] + p[4], 8):
                t, v = struct.unpack_from("<iI", d, o)
                if t == 0:
                    break
                tags.append((t & 0xFFFFFFFF, v))
    names = {t for t, _ in tags}
    strtab = dict(tags).get(DT["STRTAB"])

    def string(v):
        o = off(strtab) + v
        return d[o:d.index(b"\0", o)].decode("latin-1")

    needed = [string(v) for t, v in tags if t == DT["NEEDED"]]
    if tags:
        if DT["HASH"] not in names:
            errs.append("no DT_HASH")
        if DT["GNU_HASH"] in names:
            errs.append("DT_GNU_HASH present")
        if DT["RUNPATH"] in names:
            errs.append("DT_RUNPATH present (the QNX loader reads only DT_RPATH)")
        flags = dict(tags).get(DT["FLAGS"], 0)
        if DT["TEXTREL"] in names or flags & DF_TEXTREL:
            errs.append("text relocations (code not position independent)")
        extra = [n for n in needed if n not in CIC_LIBS | allowed]
        if extra:
            errs.append("NEEDED not on the CIC: " + ", ".join(extra))
    if e_type == 2:
        interp = [p for p in ph if p[0] == PT_INTERP]
        if not interp or d[interp[0][1]:interp[0][1] + interp[0][4]].rstrip(b"\0") != b"/usr/lib/ldqnx.so.2":
            errs.append("interpreter is not /usr/lib/ldqnx.so.2")
        if not loads or loads[0][2] != 0x08040000:
            errs.append("first segment not at 0x08040000")
        if module:
            errs.append("--module given, but this is a program")
    elif e_type == 3:
        if module:
            for key in ("INIT", "FINI", "INIT_ARRAYSZ", "FINI_ARRAYSZ"):
                if dict(tags).get(DT[key]):
                    errs.append("DT_%s: constructors/destructors are not run in HmiMain" % key)
            if shnum and shoff:
                sh = [struct.unpack_from("<10I", d, shoff + i * shentsize) for i in range(shnum)]
                so = sh[shstrndx][4]
                for s in sh:
                    nm = d[so + s[0]:d.index(b"\0", so + s[0])].decode("latin-1")
                    if nm in (".ctors", ".dtors", ".init_array", ".fini_array") and s[5] > 4:
                        errs.append("section %s is not empty" % nm)
    else:
        errs.append("ELF type %d is neither a program nor a shared object" % e_type)
    return errs


def main(argv):
    module, allowed, files = False, set(), []
    it = iter(argv[1:])
    for a in it:
        if a == "--module":
            module = True
        elif a == "--allow":
            allowed.add(next(it))
        else:
            files.append(a)
    if not files:
        sys.stderr.write(__doc__)
        return 2
    bad = 0
    for f in files:
        errs = check(f, module, allowed)
        print("%s: %s" % (f, "OK" if not errs else "FAIL"))
        for e in errs:
            print("  - " + e)
        bad += bool(errs)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
