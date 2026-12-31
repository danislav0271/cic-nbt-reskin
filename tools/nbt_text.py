#!/usr/bin/env python3
"""NBT text database (bmw/db/text.db): read the per-language text tables.

Format (decoded on the PC; loader in HmiMain3D):
- same container as images.db: magic de ca fb ad, at 0x20 256 big-endian offsets (one slot per
  language id, 0 = none) to 0x18-byte descriptors; descriptor +4 = big-endian offset of the block;
- block: u32 BE flags (1 = compressed), u32 BE stored size, then the data. Compressed data =
  u32 LE uncompressed size + UCL NRV2D (8-bit) stream: CHmiDatabaseResourceProvider::loadResource
  0x8d0c4da -> 0x8d49be0 (reads the LE size) -> 0x8d49c88 -> 0x8d49cac (the NRV2D loop:
  m_off = (m_off - 1) * 2 + bit, m_off 2 reuses the last offset);
- text: UTF-16LE with BOM, lines "id<TAB>text" separated by LF.
Language per slot below is identified from the content (string 1000 "no faults"), not from code.


  python tools/nbt_text.py langs
  python tools/nbt_text.py get ID [SLOT ...]
  python tools/nbt_text.py find TEXT [SLOT]
"""
import struct
import sys
from functools import lru_cache
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import resdb  # noqa: E402  (nrv2d_8)

ROOT = Path(__file__).resolve().parent.parent
TEXT_DB = ROOT / "nbt_src/nbt/opt/hmi/data/ro/bmw/db/text.db"

LANG = {1: "de", 2: "en-GB", 3: "en-US", 4: "es", 5: "it", 6: "fr", 8: "nl", 9: "ar", 10: "zh-TW",
        11: "zh-CN", 12: "ko", 13: "ja", 14: "pt", 17: "ru", 18: "pl", 19: "el", 20: "tr", 21: "hu",
        23: "sv", 27: "sk", 28: "cs", 29: "sl", 30: "da", 31: "no", 32: "fi"}


def slots(d):
    if d[:4] != b"\xde\xca\xfb\xad":
        raise ValueError("not an NBT database")
    out = {}
    for i in range(256):
        desc, = struct.unpack_from(">I", d, 0x20 + 4 * i)
        if desc:
            out[i], = struct.unpack_from(">I", d, desc + 4)
    return out


def block(d, off):
    flags, size = struct.unpack_from(">II", d, off)
    data = d[off + 8:off + 8 + size]
    if flags & 1:
        usize, = struct.unpack_from("<I", data, 0)
        out, end = resdb.nrv2d_8(data, 4, usize)
        if len(out) != usize or end != len(data):
            raise ValueError(f"block at {off:#x}: decoded {len(out)}/{usize}, used {end}/{len(data)}")
        return bytes(out)
    return data


@lru_cache(maxsize=None)
def _db():
    return TEXT_DB.read_bytes()


@lru_cache(maxsize=None)
def table(slot):
    """{id: text} of one language slot."""
    d = _db()
    raw = block(d, slots(d)[slot])
    text = raw.decode("utf-16-le")
    if text.startswith("﻿"):
        text = text[1:]
    out = {}
    for line in text.split("\n"):
        if "\t" in line:
            k, v = line.split("\t", 1)
            if k.isdigit():
                out[int(k)] = v
    return out


def get(text_id, slot=1):
    return table(slot).get(text_id)


def find(text, slot=1):
    return sorted(k for k, v in table(slot).items() if v == text)


def main(argv):
    if len(argv) > 1 and argv[1] == "langs":
        for s, off in sorted(slots(_db()).items()):
            print(s, LANG.get(s, "?"), hex(off), len(table(s)))
        return 0
    if len(argv) > 2 and argv[1] == "get":
        for s in [int(a) for a in argv[3:]] or [1, 2]:
            print(s, LANG.get(s, "?"), get(int(argv[2]), s))
        return 0
    if len(argv) > 2 and argv[1] == "find":
        print(find(argv[2], int(argv[3]) if len(argv) > 3 else 1))
        return 0
    print(__doc__)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
