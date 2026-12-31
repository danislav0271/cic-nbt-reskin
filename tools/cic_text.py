#!/usr/bin/env python3
"""CIC text database (res/ResDB.text from the car): the stock HMI texts in every language.

Layout (same container as the other ResDB files, see tools/resdb.py):
- section table at 0x0a; each used section is one compressed block = one language table:
  u32 count, then count x (u16 flags, u16 id, u32 file offset, u32 length), little endian.
- the string is at the file offset. flags & 2: the string is a compressed block (u32 size +
  UCL NRV2D, as everywhere in ResDB). flags & ~2: 16 = Latin-1, 4 = UTF-8, 8 = UTF-16LE.
- section 0 holds keys (e.g. "_datum", "_14812"), section 7 the placeholder "<nicht übersetzt>".
- the language of a section is identified from the content (ids 3016 "Date:", 17688 "Cancel",
  12784 "Calendar") and follows the slot numbering of the NBT text.db (tools/nbt_text.py).

NBT kept the CIC text numbering for most texts: of 8242 ids present in both databases, 5087 have
the same en-GB text and 6173 the same German text (`compare`, case and outer spaces ignored).
Ids are not always reused for the same text, so a match must be checked per id.

  python tools/cic_text.py langs
  python tools/cic_text.py get ID [SECTION]
  python tools/cic_text.py find TEXT [SECTION]
  python tools/cic_text.py compare [SECTION]      CIC vs NBT text by id (default 2, English)

Car file: dumps/stick_v14/res/ResDB.text.
"""
import struct
import sys
from functools import lru_cache
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import resdb as R  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
DB = ROOT / "dumps/stick_v14/res/ResDB.text"

LANG = {0: "keys", 1: "de", 2: "en-GB", 3: "en-US", 4: "es", 5: "it", 6: "fr",
        7: "placeholder", 8: "nl", 9: "ar", 14: "pt", 17: "ru", 18: "pl", 19: "el", 20: "tr",
        21: "hu", 23: "sv"}

ENC = {16: "latin-1", 4: "utf-8", 8: "utf-16-le"}


@lru_cache(maxsize=None)
def _db():
    return DB.read_bytes()


@lru_cache(maxsize=None)
def table(section):
    """{id: (flags, offset, length)} of one language section."""
    d = _db()
    off, size = R.sections(d)[section]
    if not size:
        raise KeyError(f"section {section} is empty")
    blk, _ = R.block(d, off)
    n, = struct.unpack_from("<I", blk, 0)
    out = {}
    for i in range(n):
        flags, tid, o, ln = struct.unpack_from("<HHII", blk, 4 + 12 * i)
        out[tid] = (flags, o, ln)
    return out


def decode(flags, off, length):
    d = _db()
    if flags & 2:
        raw, _ = R.block(d, off)
    else:
        raw = d[off:off + length]
    enc = ENC.get(flags & ~2)
    if enc is None:
        raise ValueError(f"unknown text flags {flags}")
    return raw.decode(enc)


def get(tid, section=2):
    e = table(section).get(tid)
    return decode(*e) if e else None


def sections():
    d = _db()
    return [i for i, (o, s) in enumerate(R.sections(d)) if s]


def find(text, section=2):
    t = table(section)
    return [(k, decode(*e)) for k, e in sorted(t.items()) if text.lower() in decode(*e).lower()]


def compare(section=2):
    import nbt_text as N
    nbt = N.table(section)
    cic = {k: decode(*e) for k, e in table(section).items()}
    common = [k for k in cic if k in nbt]
    same = [k for k in common if cic[k].strip().lower() == nbt[k].strip().lower()]
    return len(cic), len(nbt), len(common), len(same)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    if argv[1] == "langs":
        for s in sections():
            print(s, LANG.get(s, "?"), len(table(s)), repr(get(17688, s)))
    elif argv[1] == "get":
        tid = int(argv[2], 0) & 0xFFFF
        print(repr(get(tid, int(argv[3]) if len(argv) > 3 else 2)))
    elif argv[1] == "find":
        for k, s in find(argv[2], int(argv[3]) if len(argv) > 3 else 2):
            print(k, repr(s))
    elif argv[1] == "compare":
        n_cic, n_nbt, common, same = compare(int(argv[2]) if len(argv) > 2 else 2)
        print(f"CIC {n_cic} ids, NBT {n_nbt} ids, common {common}, same text {same}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
