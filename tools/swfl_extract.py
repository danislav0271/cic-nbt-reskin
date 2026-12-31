#!/usr/bin/env python3
"""Unpack a PSdZData flash container (swfl_*.bin.*) of the NBT head unit into plain files.

The container is a list of records, each: type(1) 0x14..(1) 0(1) length(4, little
endian) flags(2) then <length> bytes:
  type 1: container header (1 byte)
  type 2: file header text "TargetPath=/fs/sda0/repository/istep/...;Name=x;Tag=FIL;[Append=On;]CPU=.."
  type 4: file data; several type-4 records in a row belong to the same file
A header with Append=On continues the previous file of that name.
Paths are written under OUTDIR without the "/fs/sda0/repository/istep/" prefix.
Paths that would land outside OUTDIR are refused.

  python tools/swfl_extract.py nbt_src/swfl/swfl_00001280.bin.003_013_001 nbt_src/nbt
  python tools/swfl_extract.py --list FILE
"""
import struct
import sys
from pathlib import Path, PurePosixPath

PREFIX = "/fs/sda0/repository/istep/"


def records(d):
    pos = 0
    while pos + 9 <= len(d):
        t = d[pos]
        ln, = struct.unpack_from("<I", d, pos + 3)
        if pos + 9 + ln > len(d):
            raise SystemExit(f"record at 0x{pos:x} runs past the end: not a swfl container?")
        yield t, d[pos + 9:pos + 9 + ln]
        pos += 9 + ln
    if pos != len(d):
        raise SystemExit(f"{len(d) - pos} bytes left over at the end")


def files(d):
    """[(path, append, [data chunks])] in container order."""
    out = []
    for t, body in records(d):
        if t == 2:
            kv = dict(x.split("=", 1) for x in body.decode("latin-1").split(";") if "=" in x)
            path = kv.get("TargetPath", "") + kv.get("Name", "")
            out.append([path, kv.get("Append") == "On", []])
        elif t == 4:
            if not out:
                raise SystemExit("data before any file header")
            out[-1][2].append(body)
    return out


def target(outdir, path):
    rel = path[len(PREFIX):] if path.startswith(PREFIX) else path.lstrip("/")
    pp = PurePosixPath(rel)
    if not rel or pp.is_absolute() or ".." in pp.parts:
        return None
    return outdir.joinpath(*pp.parts)


def main(argv):
    if len(argv) == 3 and argv[1] == "--list":
        for path, app, chunks in files(Path(argv[2]).read_bytes()):
            print(f"{sum(map(len, chunks)):>11}  {'+' if app else ' '} {path}")
        return 0
    if len(argv) != 3:
        return __doc__
    src, outdir = Path(argv[1]), Path(argv[2])
    n, total = 0, 0
    for path, app, chunks in files(src.read_bytes()):
        t = target(outdir, path)
        if t is None:
            print(f"REFUSED: {path}", file=sys.stderr)
            continue
        t.parent.mkdir(parents=True, exist_ok=True)
        with open(t, "ab" if app else "wb") as f:
            for c in chunks:
                f.write(c)
        n += 0 if app else 1
        total += sum(map(len, chunks))
    print(f"{src.name}: {n} files, {total:,} bytes -> {outdir}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
