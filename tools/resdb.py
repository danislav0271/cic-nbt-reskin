#!/usr/bin/env python3
"""Read the CIC HMI resource databases (ResDB.bitmap, ResDB.model, ...).

Layout (found in HmiMain, F30 CIC build B1107-501-1123S):
  0x000  u8 major (6 or 7), u8 minor, u32 crc32, u32 0xDEADBEEF (endianness marker)
  0x00a  256 x (u32 offset, u32 size), big endian: section table; section 1 = item index
  0x80a  256 bytes table
  0x90a  data
A compressed block is: u32 uncompressed size (little endian), then a UCL NRV2D
(8-bit bit buffer) stream. HmiMain's decoder is at 0x08d545bc.

  python tools/resdb.py info ResDB.bitmap
  python tools/resdb.py extract ResDB.bitmap OUTDIR      every image as PNG
  python tools/resdb.py pack ResDB.bitmap REPLDIR OUT     replace images (REPLDIR/<id>.png), write a new database
"""
import struct
import sys
from pathlib import Path


def nrv2d_8(src, pos, out_len):
    """UCL NRV2D decompressor, 8-bit bit buffer. Returns (bytes, end position)."""
    dst = bytearray()
    bb = 0
    ilen = pos
    last_m_off = 1

    def getbit():     # bb = bb*2; refill when the low 8 bits run empty (sentinel bit)
        nonlocal bb, ilen
        bb = (bb * 2) & 0x1FF
        if not (bb & 0xFF):
            bb = src[ilen] * 2 + 1
            ilen += 1
        return (bb >> 8) & 1

    while True:
        while getbit():
            dst.append(src[ilen])
            ilen += 1
        m_off = 1
        while True:
            m_off = m_off * 2 + getbit()
            if getbit():
                break
            m_off = (m_off - 1) * 2 + getbit()
        if m_off == 2:
            m_off = last_m_off
            m_len = getbit()
        else:
            m_off = ((m_off - 3) * 256 + src[ilen]) & 0xFFFFFFFF
            ilen += 1
            if m_off == 0xFFFFFFFF:     # end of stream
                break
            m_len = (m_off ^ 0xFFFFFFFF) & 1
            m_off >>= 1
            m_off += 1
            last_m_off = m_off
        m_len = m_len * 2 + getbit()
        if m_len == 0:
            m_len = 1
            while True:
                m_len = m_len * 2 + getbit()
                if getbit():
                    break
            m_len += 2
        m_len += 1 if m_off > 0x500 else 0
        start = len(dst) - m_off
        if start < 0:
            raise ValueError(f"lookbehind overrun at output {len(dst)}")
        for k in range(m_len + 1):
            dst.append(dst[start + k])
        if len(dst) > out_len:
            raise ValueError("output overrun")
    return bytes(dst), ilen


class _Bits:
    """Writes an NRV2D stream in the order the decoder reads it: a flag byte is
    reserved in the output when its first bit is needed; bits fill it MSB first."""

    def __init__(self):
        self.out = bytearray()
        self.pos = 0
        self.n = 8

    def bit(self, b):
        if self.n == 8:
            self.out.append(0)
            self.pos = len(self.out) - 1
            self.n = 0
        if b:
            self.out[self.pos] |= 0x80 >> self.n
        self.n += 1

    def byte(self, x):
        self.out.append(x)

    def gamma_off(self, v):
        """Offset prefix code (v >= 2): rounds of (data, stop[, continuation])."""
        rounds = [(v & 1, 1, None)]
        y = v >> 1
        while y != 1:
            bp = y & 1
            z = (y >> 1) + 1
            rounds.insert(0, (z & 1, 0, bp))
            y = z >> 1
        for data, stop, cont in rounds:
            self.bit(data)
            self.bit(stop)
            if not stop:
                self.bit(cont)

    def gamma_len(self, v):
        """Length code (v >= 2): the bits after the leading 1, each followed by a stop bit."""
        bits = bin(v)[3:]
        for k, ch in enumerate(bits):
            self.bit(ch == "1")
            self.bit(k == len(bits) - 1)


def _match_len(d, i, p, limit):
    """Longest L <= limit with d[i:i+L] == d[p:p+L] (p < i; overlap allowed)."""
    if d[i:i + 2] != d[p:p + 2]:
        return 0
    lo, hi = 2, 2
    while hi < limit and d[i:i + min(hi * 2, limit)] == d[p:p + min(hi * 2, limit)]:
        lo = hi = min(hi * 2, limit)
    hi = min(hi * 2, limit)
    while lo < hi:
        mid = (lo + hi + 1) // 2
        if d[i:i + mid] == d[p:p + mid]:
            lo = mid
        else:
            hi = mid - 1
    return lo


def nrv2d_compress(d, window=1 << 17, chain=16):
    """UCL NRV2D compatible stream (greedy LZ77 with hash chains). Pure Python."""
    w = _Bits()
    n = len(d)
    heads = {}
    last_off = 1
    i = 0

    def insert(pos):
        if pos + 3 <= n:
            heads.setdefault(d[pos:pos + 3], []).append(pos)

    while i < n:
        best_len, best_off = 0, 0
        limit = n - i
        if limit >= 2 and i >= last_off:       # repeated offset is the cheapest match
            L = _match_len(d, i, i - last_off, limit)
            if L >= 2 + (last_off > 0x500):
                best_len, best_off = L, last_off
        if limit >= 3:
            cands = heads.get(d[i:i + 3])
            if cands:
                for p in reversed(cands[-chain:]):
                    off = i - p
                    if off > window:
                        break
                    L = _match_len(d, i, p, limit)
                    if L > best_len + 1 or (L > best_len and off < best_off):
                        best_len, best_off = L, off
                        if L == limit:
                            break
        if best_len >= 2 + (best_off > 0x500):
            w.bit(0)
            if best_off == last_off:
                w.gamma_off(2)
                hi_needed = True
            else:
                hi_needed = False
            m = best_len - 1 - (best_off > 0x500)
            hi, lo = (m >> 1, m & 1) if m <= 3 else (0, 0)
            if hi_needed:
                w.bit(hi)
            else:
                raw = ((best_off - 1) << 1) | (1 - hi)
                w.gamma_off((raw >> 8) + 3)
                w.byte(raw & 0xFF)
                last_off = best_off
            w.bit(lo)
            if m > 3:
                w.gamma_len(m - 2)
            for k in range(best_len):
                insert(i + k)
            i += best_len
        else:
            w.bit(1)
            w.byte(d[i])
            insert(i)
            i += 1
    w.bit(0)                                   # end marker: offset code 0x1000002 + byte 0xff
    w.gamma_off(0x1000002)
    w.byte(0xFF)
    return bytes(w.out)


def pack_block(data):
    """A compressed block: u32 size (LE) + NRV2D stream."""
    return struct.pack("<I", len(data)) + nrv2d_compress(data)


def block(d, off):
    """Decompress the block at off: (data, end offset)."""
    size, = struct.unpack_from("<I", d, off)
    data, end = nrv2d_8(d, off + 4, size)
    if len(data) != size:
        raise ValueError(f"block at 0x{off:x}: got {len(data)} bytes, header says {size}")
    return data, end


def sections(d):
    return [struct.unpack_from(">II", d, 0x0A + 8 * i) for i in range(256)]


def index(d):
    """Section 1: u32 count, then count x (u16 type, u16 id, u32 offset, u32 size), little endian.
    Type 2 = a compressed image block; type 0 = a 5-byte descriptor (not decoded yet)."""
    idx, _ = block(d, sections(d)[1][0])
    n, = struct.unpack_from("<I", idx, 0)
    return [struct.unpack_from("<HHII", idx, 4 + 12 * i) for i in range(n)]


# Image block (after decompression): "DM", u16 w, u16 h, u32 0, u16 w, u16 h, u8 format, u8 sub, pixels.
# format 8 / 9: 4 bytes per pixel, byte order B G R A (9 has real alpha); format 4: 8-bit alpha mask.
def image(blk):
    if blk[:2] != b"DM":
        raise ValueError("not an image block")
    w, h = struct.unpack_from("<HH", blk, 2)
    fmt, sub = blk[14], blk[15]
    px = blk[16:]
    from PIL import Image
    if fmt in (8, 9) and len(px) == w * h * 4:
        return Image.frombytes("RGBA", (w, h), px, "raw", "BGRA"), fmt
    if fmt == 4 and len(px) == w * h:
        a = Image.frombytes("L", (w, h), px)
        white = Image.new("RGBA", (w, h), (255, 255, 255, 255))
        white.putalpha(a)
        return white, fmt
    raise ValueError(f"format {fmt}/{sub} {w}x{h} with {len(px)} bytes")


META_BASE = 55000     # image id N has a 5-byte record id N-55000: >HHB height, width, format


def make_image_block(img, fmt):
    """Uncompressed image block for a PIL image in CIC format 4, 8 or 9."""
    img = img.convert("RGBA")
    w, h = img.size
    if fmt == 4:
        px = img.getchannel("A").tobytes()
    elif fmt in (8, 9):
        px = img.tobytes("raw", "BGRA")
    else:
        raise ValueError(f"format {fmt} not supported")
    return struct.pack("<2s6HBB", b"DM", w, h, 0, 0, w, h, fmt, 2 if fmt == 8 else 1) + px


def rebuild(d, replace):
    """New database bytes. replace: {image id: uncompressed image block}.
    Unchanged items keep their stored bytes (shared offsets stay shared); replaced
    images get a new compressed block and, if the size changed, a new metadata record.
    The header (and its crc field) is copied unchanged except the index section."""
    ents = index(d)
    keys = {iid: k for k, (flag, iid, off, size) in enumerate(ents)}
    new_items = {}                                  # entry number -> (flag, bytes)
    for iid, blk in replace.items():
        if iid not in keys or iid - META_BASE not in keys:
            raise ValueError(f"id {iid} is not an image in this database")
        new_items[keys[iid]] = (2, pack_block(blk))
        w, h = struct.unpack_from("<HH", blk, 2)
        new_items[keys[iid - META_BASE]] = (0, struct.pack(">HHB", h, w, blk[14]))
    out = bytearray(d[:0x90A])
    placed = {}                                     # old (offset, size) -> new (offset, size)
    table = []
    for k in sorted(range(len(ents)), key=lambda k: ents[k][2]):
        flag, iid, off, size = ents[k]
        if k in new_items:
            flag, data = new_items[k]
            loc = (len(out), len(data))
            out += data
        else:
            if (off, size) not in placed:
                placed[(off, size)] = (len(out), size)
                out += d[off:off + size]
            loc = placed[(off, size)]
        table.append((k, flag, iid, loc))
    table.sort()
    idx = struct.pack("<I", len(table)) + b"".join(
        struct.pack("<HHII", flag, iid, o, s) for _, flag, iid, (o, s) in table)
    ioff = len(out)
    out += pack_block(idx)
    struct.pack_into(">II", out, 0x0A + 8, ioff, len(out) - ioff)
    return bytes(out)


def verify(d, expect_changed=None):
    """Decode every item of a database; returns (items checked, image blocks)."""
    n = imgs = 0
    blocks = {}
    for flag, iid, off, size in index(d):
        if flag == 2:
            data, end = block(d, off)
            if end != off + size:
                raise ValueError(f"id {iid}: stream length {end - off} != index size {size}")
            if data[:2] == b"DM":
                imgs += 1
                if expect_changed is not None and iid in expect_changed:
                    blocks[iid] = data
        n += 1
    return n, imgs, blocks


def main(argv):
    if len(argv) == 5 and argv[1] == "pack":
        # pack ORIGINAL REPLDIR OUT: REPLDIR holds <id>.png (or <id>_anything.png) images
        from PIL import Image
        d = Path(argv[2]).read_bytes()
        ents = {iid: (flag, off) for flag, iid, off, size in index(d)}
        replace = {}
        for f in sorted(Path(argv[3]).glob("*.png")):
            iid = int(f.stem.split("_")[0])
            flag, off = ents[iid]
            old = block(d, off)[0] if flag == 2 else d[off:off + 16]
            replace[iid] = make_image_block(Image.open(f), old[14])
        new = rebuild(d, replace)
        Path(argv[4]).write_bytes(new)
        n, imgs, blocks = verify(new, set(replace))
        bad = [i for i in replace if blocks.get(i) != replace[i]]
        print(f"{len(replace)} images replaced -> {argv[4]} ({len(new)} bytes); "
              f"{n} items decode, {imgs} images; mismatches: {bad or 'none'}")
        return 1 if bad else 0
    if len(argv) == 4 and argv[1] == "extract":
        d = Path(argv[2]).read_bytes()
        out = Path(argv[3])
        out.mkdir(parents=True, exist_ok=True)
        ok = bad = 0
        for typ, iid, off, size in index(d):
            if typ != 2:
                continue
            try:
                img, fmt = image(block(d, off)[0])
                img.save(out / f"{iid:05d}_{img.width}x{img.height}_f{fmt}.png")
                ok += 1
            except ValueError as e:
                print(f"id {iid}: {e}", file=sys.stderr)
                bad += 1
        print(f"{ok} images written to {out}, {bad} failed")
        return 0
    if len(argv) != 3 or argv[1] != "info":
        return __doc__
    d = Path(argv[2]).read_bytes()
    print(f"major {d[0]} minor {d[1]}  marker {struct.unpack_from('<I', d, 6)[0]:#x}")
    for i, (o, s) in enumerate(sections(d)):
        if o or s:
            print(f"section {i}: offset 0x{o:x} size {s}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
