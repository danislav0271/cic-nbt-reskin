#!/usr/bin/env python3
"""Make a link stub from a QNX shared library of the car.

The libraries in the CIC's image file system have no section headers (mkifs strips them), so a
linker cannot read their exports. Their dynamic segment is intact, because the run-time loader
needs it. This tool walks it (program headers -> PT_DYNAMIC -> DT_SYMTAB, DT_STRTAB, DT_HASH,
DT_SONAME) and writes an assembler file that defines every exported symbol with the same name,
binding and type; data objects get their real size, because the linker uses the size for copy
relocations. Assembled with `-shared -Wl,-soname,<SONAME>` it is a stand-in for the linker only:
the program records DT_NEEDED <SONAME> and the CIC loads its real library.

Only names, kinds and sizes leave the car library; no code or data.

    mkstub.py LIB OUT.S      write the stub source, print the SONAME
    mkstub.py --list LIB     print the exported symbols
"""
import struct
import sys

PT_LOAD, PT_DYNAMIC = 1, 2
DT_NULL, DT_HASH, DT_STRTAB, DT_SYMTAB, DT_SONAME = 0, 4, 5, 6, 14
STB_LOCAL, STB_GLOBAL, STB_WEAK = 0, 1, 2
STT_NOTYPE, STT_OBJECT, STT_FUNC = 0, 1, 2
SHN_UNDEF = 0
# Symbols every link defines by itself.
OWN_BY_LINKER = {"_DYNAMIC", "_GLOBAL_OFFSET_TABLE_", "_PROCEDURE_LINKAGE_TABLE_", "_edata",
                 "edata", "_end", "end", "__end", "__bss_start", "_etext", "etext"}


def load_segments(data):
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise ValueError("not a 32-bit little-endian ELF")
    phoff, = struct.unpack_from("<I", data, 28)
    phentsize, phnum = struct.unpack_from("<HH", data, 42)
    return [struct.unpack_from("<8I", data, phoff + i * phentsize) for i in range(phnum)]


def file_offset(segments, addr):
    for kind, off, vaddr, _paddr, filesz, _memsz, _flags, _align in segments:
        if kind == PT_LOAD and vaddr <= addr < vaddr + filesz:
            return off + addr - vaddr
    raise ValueError("address 0x%x is in no loaded segment" % addr)


def c_string(data, off):
    return data[off:data.index(b"\0", off)].decode("latin-1")


def exports(data):
    """(SONAME, [(name, binding, type, size)]) of a shared library."""
    segments = load_segments(data)
    dyn = [s for s in segments if s[0] == PT_DYNAMIC]
    if not dyn:
        raise ValueError("no dynamic segment")
    tags, off = {}, file_offset(segments, dyn[0][2])
    while True:
        tag, value = struct.unpack_from("<iI", data, off)
        if tag == DT_NULL:
            break
        tags.setdefault(tag, value)
        off += 8
    for need in (DT_HASH, DT_STRTAB, DT_SYMTAB):
        if need not in tags:
            raise ValueError("dynamic tag %d missing" % need)
    strtab = file_offset(segments, tags[DT_STRTAB])
    symtab = file_offset(segments, tags[DT_SYMTAB])
    count = struct.unpack_from("<II", data, file_offset(segments, tags[DT_HASH]))[1]
    soname = c_string(data, strtab + tags[DT_SONAME]) if DT_SONAME in tags else None
    out = []
    for i in range(1, count):
        name_off, _value, size, info, _other, shndx = struct.unpack_from("<IIIBBH", data,
                                                                       symtab + 16 * i)
        name = c_string(data, strtab + name_off)
        binding, kind = info >> 4, info & 15
        if not name or binding == STB_LOCAL or shndx == SHN_UNDEF or name in OWN_BY_LINKER:
            continue
        out.append((name, binding, kind, size))
    return soname, sorted(out)


def stub_source(soname, symbols):
    lines = ["/* Link stub for %s, made by toolchain/mkstub.py. Never loaded: the CIC */" % soname,
             "/* loads its real library. Names, kinds and data sizes only. */",
             "\t.text"]
    for name, binding, kind, _size in symbols:
        if kind == STT_OBJECT:
            continue
        lines += ["\t.%s %s" % ("weak" if binding == STB_WEAK else "globl", name),
                  "\t.type %s,@%s" % (name, "function" if kind == STT_FUNC else "notype"),
                  "%s:" % name, "\trts", "\tnop"]
    lines += ["\t.data", "\t.balign 4"]
    for name, binding, kind, size in symbols:
        if kind != STT_OBJECT:
            continue
        lines += ["\t.%s %s" % ("weak" if binding == STB_WEAK else "globl", name),
                  "\t.type %s,@object" % name, "\t.size %s,%d" % (name, size), "%s:" % name]
        if size:
            lines += ["\t.zero %d" % size, "\t.balign 4"]
    return "\n".join(lines) + "\n"


def main(argv):
    if len(argv) == 3 and argv[1] == "--list":
        soname, symbols = exports(open(argv[2], "rb").read())
        print("# %s: %d exports" % (soname, len(symbols)))
        for name, binding, kind, size in symbols:
            print("%-6s %-6s %6d %s" % ({STT_FUNC: "FUNC", STT_OBJECT: "OBJECT"}.get(kind, kind),
                                        "WEAK" if binding == STB_WEAK else "GLOBAL", size, name))
        return 0
    if len(argv) != 3:
        sys.stderr.write(__doc__)
        return 2
    soname, symbols = exports(open(argv[1], "rb").read())
    if not soname:
        sys.stderr.write("%s: no SONAME\n" % argv[1])
        return 1
    with open(argv[2], "w") as f:
        f.write(stub_source(soname, symbols))
    print(soname)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
