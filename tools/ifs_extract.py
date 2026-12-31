#!/usr/bin/env python3
"""List or extract files from QNX image filesystems ("imagefs") inside a raw flash dump.

Some IFS2 files cannot be copied by path on the running CIC ("Can't open source
file", e.g. /usr/Hmi/bin/HmiMain), so the dump script copies the raw partition
/dev/fs0p2 (read only) and this tool takes the files out on the PC.

  python tools/ifs_extract.py --list  dumps/<run>/raw/fs0p2.img
  python tools/ifs_extract.py IMAGE OUTDIR                  every file
  python tools/ifs_extract.py IMAGE OUTDIR usr/Hmi/bin/HmiMain usr/HBproject/...   only these

Format (QNX <sys/image.h>), little endian unless the header says big endian:
  image_header: "imagefs" + flags(1) + image_size(4) + hdr_dir_size(4) + dir_offset(4) ...
  directory entries from base+dir_offset, each: size(2) extattr(2) ino(4) mode(4)
  gid(4) uid(4) mtime(4), then
    regular file: offset(4) size(4) path     (offset counts from the image base)
    directory:    path
    symlink:      sym_offset(2) sym_size(2) path, target at entry+sym_offset
  An entry of size 0 ends the directory.
Every "imagefs" header in the dump is tried. Files that would land outside OUTDIR
(absolute path or "..") are refused. Nothing is written next to the dump itself.
"""
import re
import struct
import sys
from pathlib import Path, PurePosixPath

S_IFMT, S_IFREG, S_IFDIR, S_IFLNK = 0o170000, 0o100000, 0o040000, 0o120000
FLAG_BIGENDIAN = 0x01


def cstr(b):
    return b.split(b"\0", 1)[0].decode("latin-1")


def parse_image(d, base):
    """Entries of the image at base: list of (kind, path, a, b). None if not an image."""
    if d[base:base + 7] != b"imagefs":
        return None
    e = ">" if d[base + 7] & FLAG_BIGENDIAN else "<"
    image_size, hdr_dir_size, dir_off = struct.unpack_from(e + "III", d, base + 8)
    if not (0 < dir_off < hdr_dir_size <= image_size) or base + image_size > len(d):
        return None
    entries, p, end = [], base + dir_off, base + hdr_dir_size
    while p + 24 <= end:
        size, _, _, mode = struct.unpack_from(e + "HHII", d, p)
        if size == 0:
            break
        if size < 24 or p + size > end:
            return None                     # not a valid directory
        kind = mode & S_IFMT
        if kind == S_IFREG:
            off, fsz = struct.unpack_from(e + "II", d, p + 24)
            if off + fsz > image_size:
                return None
            entries.append(("file", cstr(d[p + 32:p + size]), base + off, fsz))
        elif kind == S_IFDIR:
            entries.append(("dir", cstr(d[p + 24:p + size]), 0, 0))
        elif kind == S_IFLNK:
            so, ss = struct.unpack_from(e + "HH", d, p + 24)    # target is at path[sym_offset]
            target = d[p + 28 + so:p + 28 + so + ss].decode("latin-1")
            entries.append(("link", cstr(d[p + 28:p + 28 + so]), target, 0))
        else:
            entries.append(("other", cstr(d[p + 32:p + size]), mode, 0))
        p += size
    return entries


def images(d):
    for m in re.finditer(b"imagefs", d):
        ents = parse_image(d, m.start())
        if ents:
            yield m.start(), ents


def safe_target(outdir, path):
    pp = PurePosixPath(path)
    if not path or pp.is_absolute() or ".." in pp.parts:
        return None
    return outdir.joinpath(*pp.parts)


def main(argv):
    sys.stdout.reconfigure(errors="replace")
    if len(argv) >= 3 and argv[1] == "--list":
        d = Path(argv[2]).read_bytes()
        found = False
        for base, ents in images(d):
            found = True
            print(f"# image at 0x{base:x}: {len(ents)} entries")
            for kind, path, a, b in ents:
                if kind == "file":
                    elf = " ELF" if d[a:a + 4] == b"\x7fELF" else ""
                    print(f"file  {b:>10}  0x{a:08x}  {path}{elf}")
                elif kind == "link":
                    print(f"link  {'':>10}  {'':10}  {path} -> {a}")
                else:
                    print(f"{kind:5} {'':>10}  {'':10}  {path}")
        return 0 if found else "no image filesystem found"
    if len(argv) < 3:
        return __doc__
    d = Path(argv[1]).read_bytes()
    outdir = Path(argv[2])
    want = {w.lstrip("/") for w in argv[3:]}
    done, refused, links = set(), [], []
    for base, ents in images(d):
        for kind, path, a, b in ents:
            if kind == "link":
                links.append(f"{path} -> {a}")
            if kind != "file" or (want and path not in want) or path in done:
                continue
            t = safe_target(outdir, path)
            if t is None:
                refused.append(path)
                continue
            t.parent.mkdir(parents=True, exist_ok=True)
            t.write_bytes(d[a:a + b])
            done.add(path)
            print(f"{b:>10}  {path}{'  ELF' if d[a:a + 4] == b'\x7fELF' else ''}")
    if links:
        outdir.mkdir(parents=True, exist_ok=True)
        (outdir / "SYMLINKS.txt").write_text("\n".join(links) + "\n", encoding="utf-8")
    for r in refused:
        print(f"REFUSED (path outside the output folder): {r}", file=sys.stderr)
    missing = sorted(want - done)
    for m in missing:
        print(f"NOT FOUND: {m}", file=sys.stderr)
    print(f"{len(done)} files extracted to {outdir}")
    return 1 if (missing or not done) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
