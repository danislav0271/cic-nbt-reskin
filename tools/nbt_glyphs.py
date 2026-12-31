#!/usr/bin/env python3
"""NBT text layout shared by the Python reference and the C renderer's glyph pack.

HmiMain3D CHmiFreetypeGlyphRenderer (x86):
- prepareChar 0x8ae6f04: FT_Set_Char_Size(face, 0, size*64, 72, 72), FT_Load_Glyph(face, index, 4)
  (FT_LOAD_RENDER, default hinting), FT_Get_Glyph + FT_Glyph_Get_CBox, slot->advance (26.6) and
  the rendered bitmap (slot->bitmap.width/rows/buffer) are cached.
- getKerning 0x8ae6e18: FT_Get_Kerning(face, left, right, FT_KERNING_DEFAULT, &delta).
So: glyph bitmaps from FreeType with hinting, integer (hinted) advances, kerning from the
font's 'kern' table scaled to 26.6 and rounded to whole pixels (FT_PIX_ROUND; ppem >= 25, so
FreeType's small-size damping does not apply).

Glyph bitmaps come from Pillow's FreeType (getmask2, anchor "ls"). NOT proven: that the
FreeType version/hinting engine in NBT gives the same pixels, and how the NBT layout code adds
the pen steps (taken as pen += advance + kerning, the standard FreeType loop).
"""
import struct
from functools import lru_cache
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FONT = ROOT / "nbt_src/nbt/opt/hmi/data/ro/common/font/Frutiger.ttf"

# Characters packed for the renderer: printable ASCII and Latin-1 (German, French, Spanish ...).
CHARSET = [c for c in range(0x20, 0x7F)] + [c for c in range(0xA0, 0x100)]


def _tables(f):
    n, = struct.unpack_from(">H", f, 4)
    t = {}
    for i in range(n):
        tag = f[12 + 16 * i:16 + 16 * i].decode("latin-1")
        off, ln = struct.unpack_from(">II", f, 20 + 16 * i)
        t[tag] = (off, ln)
    return t


@lru_cache(maxsize=None)
def font_data():
    f = FONT.read_bytes()
    t = _tables(f)
    upem, = struct.unpack_from(">H", f, t["head"][0] + 18)
    # cmap: platform 3 encoding 1, format 4
    co = t["cmap"][0]
    nsub, = struct.unpack_from(">H", f, co + 2)
    cmap = {}
    for i in range(nsub):
        pid, eid, off = struct.unpack_from(">HHI", f, co + 4 + 8 * i)
        so = co + off
        fmt, = struct.unpack_from(">H", f, so)
        if pid == 3 and eid == 1 and fmt == 4:
            segx2, = struct.unpack_from(">H", f, so + 6)
            seg = segx2 // 2
            ends = struct.unpack_from(f">{seg}H", f, so + 14)
            starts = struct.unpack_from(f">{seg}H", f, so + 16 + segx2)
            deltas = struct.unpack_from(f">{seg}h", f, so + 16 + 2 * segx2)
            ro_pos = so + 16 + 3 * segx2
            ranges = struct.unpack_from(f">{seg}H", f, ro_pos)
            for k in range(seg):
                for c in range(starts[k], ends[k] + 1):
                    if c == 0xFFFF:
                        continue
                    if ranges[k] == 0:
                        g = (c + deltas[k]) & 0xFFFF
                    else:
                        p = ro_pos + 2 * k + ranges[k] + 2 * (c - starts[k])
                        g, = struct.unpack_from(">H", f, p)
                        if g:
                            g = (g + deltas[k]) & 0xFFFF
                    cmap[c] = g
            break
    # kern: version 0, subtables format 0 (horizontal)
    kern = {}
    if "kern" in t:
        ko = t["kern"][0]
        ver, n = struct.unpack_from(">HH", f, ko)
        p = ko + 4
        for _ in range(n):
            sver, slen, cov = struct.unpack_from(">HHH", f, p)
            if (cov >> 8) == 0 and (cov & 1):          # format 0, horizontal
                npairs, = struct.unpack_from(">H", f, p + 6)
                q = p + 14
                for i in range(npairs):
                    l, r, v = struct.unpack_from(">HHh", f, q + 6 * i)
                    kern[(l, r)] = kern.get((l, r), 0) + v
            p += slen
    return upem, cmap, kern


def _mulfix(a, b):
    s = -1 if (a < 0) != (b < 0) else 1
    return s * ((abs(a) * abs(b) + 0x8000) >> 16)


def _divfix(a, b):
    s = -1 if (a < 0) != (b < 0) else 1
    return s * (((abs(a) << 16) + (abs(b) >> 1)) // abs(b))


def kern_px(left, right, size):
    """FT_Get_Kerning(FT_KERNING_DEFAULT) in whole pixels for two code points."""
    upem, cmap, kern = font_data()
    v = kern.get((cmap.get(left, 0), cmap.get(right, 0)), 0)
    if not v:
        return 0
    x_scale = _divfix(size * 64, upem)
    k26 = _mulfix(v, x_scale)
    return ((k26 + 32) & ~63) >> 6


@lru_cache(maxsize=None)
def _pil_font(size):
    from PIL import ImageFont
    return ImageFont.truetype(str(FONT), size)


@lru_cache(maxsize=None)
def glyph(code, size):
    """(mask L image or None, left, top, advance): bitmap offset from the pen on the baseline
    (top < 0 is above the baseline), hinted integer advance."""
    font = _pil_font(size)
    ch = chr(code)
    adv = int(round(font.getlength(ch)))
    try:
        mask, off = font.getmask2(ch, mode="L", anchor="ls")
    except (OSError, ValueError):
        return None, 0, 0, adv
    from PIL import Image
    if mask.size[0] == 0 or mask.size[1] == 0:
        return None, 0, 0, adv
    im = Image.frombytes("L", mask.size, bytes(mask))
    if im.getbbox() is None:
        return None, 0, 0, adv
    return im, off[0], off[1], adv


def layout(text, size):
    """[(code, pen_x)], width: pen += advance, plus kerning between neighbours."""
    pen, out, prev = 0, [], None
    for ch in text:
        c = ord(ch)
        if prev is not None:
            pen += kern_px(prev, c, size)
        out.append((c, pen))
        pen += glyph(c, size)[3]
        prev = c
    return out, pen


def draw(img, text, size, x, baseline, colour):
    """Draw onto an RGBA image: each glyph is (colour, coverage) composited "over"."""
    from PIL import Image
    items, _ = layout(text, size)
    for c, px in items:
        m, left, top, _ = glyph(c, size)
        if m is None:
            continue
        g = Image.new("RGBA", m.size, tuple(colour) + (0,))
        g.putalpha(m)
        img.alpha_composite(g, (int(x + px + left), int(baseline + top)))


def pack(size):
    """Glyph table for the C pack: header u32 count, then per glyph
    (u32 code, i32 left, i32 top, u32 w, u32 h, i32 adv, u32 offset) and the L8 bitmaps;
    then u32 kerning count and (u32 left, u32 right, i32 px) for the non-zero pairs."""
    recs, bitmaps = [], b""
    for c in CHARSET:
        m, left, top, adv = glyph(c, size)
        if m is None:
            recs.append((c, 0, 0, 0, 0, adv, 0))
            continue
        recs.append((c, left, top, m.size[0], m.size[1], adv, len(bitmaps)))
        bitmaps += m.tobytes()
        bitmaps += b"\0" * (-len(bitmaps) % 4)
    head = struct.pack("<I", len(recs))
    table = b"".join(struct.pack("<IiiIIiI", *r) for r in recs)
    base = len(head) + len(table)
    table = b"".join(struct.pack("<IiiIIiI", r[0], r[1], r[2], r[3], r[4], r[5], r[6] + base) for r in recs)
    pairs = []
    for a in CHARSET:
        for b in CHARSET:
            k = kern_px(a, b, size)
            if k:
                pairs.append((a, b, k))
    kern = struct.pack("<I", len(pairs)) + b"".join(struct.pack("<IIi", *p) for p in pairs)
    return head + table + bitmaps, kern
