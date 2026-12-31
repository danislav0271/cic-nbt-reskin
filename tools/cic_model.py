#!/usr/bin/env python3
"""Control tree of the CIC screens from the car's res/ResDB.model (names, ids and rectangles; big-endian fields).

  python tools/cic_model.py find NAME        # records that contain a class name (regular expression)
  python tools/cic_model.py show REC         # every class name of a record with the numbers after it
"""
import re
import struct
import sys
from functools import lru_cache
from pathlib import Path

import resdb

DB = Path(__file__).resolve().parent.parent / "dumps/stick_v14/res/ResDB.model"


@lru_cache(maxsize=None)
def records():
    d = DB.read_bytes()
    out = {}
    for n, (off, size) in enumerate(resdb.sections(d)):
        if not size:
            continue
        ix, _ = resdb.block(d, off)
        for i in range(struct.unpack_from("<I", ix, 0)[0]):
            fl, rid, o, ln = struct.unpack_from("<HHII", ix, 4 + 12 * i)
            out[(n, rid)] = resdb.block(d, o)[0] if fl & 2 else d[o:o + ln]
    return out


NAME = re.compile(rb"\x00\x00\x00([\x05-\x40])((?:C[A-Z]|I[A-Z])[A-Za-z0-9_]{3,62})")


def names(b):
    for m in NAME.finditer(b):
        n = m.group(1)[0]
        s = m.group(2)
        for k in (n, n - 1):
            if len(s) >= k and k > 3:
                yield m.start(), m.start() + 4 + n, s[:k].decode()
                break


def main(a):
    if a[:1] == ["find"]:
        pat = re.compile(a[1])
        for k, b in records().items():
            hit = [n for _, _, n in names(b) if pat.search(n)]
            if hit:
                print(k, len(b), sorted(set(hit)))
    elif a[:1] == ["show"]:
        for k, b in records().items():
            if str(k[1]) == a[1]:
                lst = list(names(b))
                print(k, len(b), "head", b[:lst[0][0]].hex() if lst else b[:80].hex())
                for i, (s, e, n) in enumerate(lst):
                    end = lst[i + 1][0] if i + 1 < len(lst) else len(b)
                    print("%5d %-42s %s" % (s, n, b[e:end].hex(" ", 4)[:700]))
    else:
        print(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
