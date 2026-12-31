#!/usr/bin/env python3
"""NBT's pictures for the CIC's own picture numbers: part PICTURES of the skin pack (nbt_skinpack.py).

NBT kept the numbers of the CIC's pictures (CIC 0x1000NNNN = NBT 0x1700NNNN; NBT's views name them, e.g. slider2d takes d996..d99c, as the
CIC's sliders do). HmiMain asks for a picture by its number; core.so answers with ours, in the CIC's format and size, packed as in
ResDB.bitmap (HmiMain unpacks it itself). Sizes, and with them all places on the screen, stay the CIC's:
  same size       NBT's pixels
  STRIPS          left end, tile, right end: NBT's columns; the ends cut where only more of the tile would follow
  VIEWS           the CIC has no number for it in NBT, but NBT's view for the same element names a picture
  MOVED           not masks but pictures with colours of their own, the box of the mark where the CIC's is
  LABELS          labelbackground2d: its nine pieces f385..f38d put together at the height of the CIC's
  NOTHING, BLACK  boxes that NBT's view for the same element does not have; behind a gauge over a film COLOR_OVERLAY_FILL
  other size      NBT's drawing, not scaled, its middle where the middle of the CIC's drawing is; scaled down only if it does not fit
Kept as in the CIC: pictures without a counterpart, and those of KEEP.

Part: u32 n; n x {u16 number, u16 w, u16 h, u16 format, u32 offset, u32 size}, sorted; then the blocks {u32 size, NRV2D stream}.

  python tools/nbt_pictures.py [SHEET.png]        what is taken, and a picture of it
"""
import hashlib
import json
import struct
import sys
from multiprocessing import Pool
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import resdb  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
CIC = ROOT / "dumps/stick_v14/res/ResDB.bitmap"
NBT = ROOT / "nbt_src/catalog"
CACHE = ROOT / "build/skin/pictures"
# (left end, tile, right end). Sliders and gauges: slider2d, slider21gauge2d, progressbardyn2d
STRIPS = [(0xD987, 0xD988, 0xD98A), (0xD996, 0xD997, 0xD999), (0xEC8D, 0xEC8E, 0xEC8F), (0xEC94, 0xEC95, 0xEC96), (0xD990, 0xD991, 0xD992),
          (0xD99A, 0xD99B, 0xD99C), (0xEC90, 0xEC91, 0xEC92), (0xEC97, 0xEC98, 0xEC99), (0xD9A1, 0xD9A3, 0xD9A4), (0xD9A6, 0xD9A8, 0xD9AA),
          (0xD9AB, 0xD9AC, 0xD9AD), (0xD9AF, 0xD9B1, 0xD9B3),
          (0xE299, 0xE29A, 0xE29B), (0xE29C, 0xE29D, 0xE29E),           # spellerinputlabel2d: with the focus, without
          (0xE2A5, 0xE2A6, 0xE2A7), (0xE2A8, 0xE2A9, 0xE2AA)]           # formbutton2d; the buttons themselves: nbt_panel.c, hook_form
# CIC number: (NBT number, view, property). Lists: only the entry with the focus has the bright one, and there lies the bar
VIEWS = {0xE2A5: (0xE2A8, "formbutton2d", "Left"), 0xE2A6: (0xE2A9, "formbutton2d", "Middle"), 0xE2A7: (0xE2AA, "formbutton2d", "Right")}
# CIC number: (NBT number, how far to the right). checkablebutton2d: CheckIconActiveUnselected f514, CheckIconActiveSelected f517
MOVED = {0xDEC7: (0xDEC7, 14), 0xDEC8: (0xF514, 18), 0xDEC9: (0xF517, 18), 0xDECA: (0xDECA, 18)}
LABELS = [(0xE174, 0xE175, 0xE176), (0xE177, 0xE178, 0xE179), (0xE17A, 0xE17B, 0xE17C), (0xE17D, 0xE17E, 0xE17F), (0xE1C9, 0xE1CA, 0xE1CB),
          (0xE1CC, 0xE1D2, 0xE1D7), (0xE1CD, 0xE1D3, 0xE1D8), (0xE1CE, 0xE1D4, 0xE1D9), (0xE1D0, 0xE1D5, 0xE1DA), (0xE1DC, 0xE1DD, 0xE1DE),
          (0xE1E6, 0xE1E7, 0xE1E8), (0xE1E9, 0xE1EA, 0xE1EB)]
# The scale of the map (CPeerL6NaviMapGauge 0x8a2ac48): capsule with a small ball, tile, right end, for two looks; NBT has the same pieces 58 high and with a ball
# as high as the bar. Put together at the CIC's size: ends and tile of labelbackground2d, which are drawn alike, and NBT's ball where the CIC has its own
SCALE_ENDS = {0xEAB5: 1, 0xEAB8: 1, 0xEAB6: 2, 0xEAB9: 2, 0xE1CF: 0}
SCALE_BALLS = {0xEAB7: (0xEAB7, 17), 0xE1E2: (0xE1E2, 17)}               # its picture in NBT, and where the bar begins
SCALE_BALL, SCALE_BALL_AT = (2, 3, 55, 56), (0, 7, 32, 39)              # the ball in NBT's picture, and in the CIC's
# imagetextbutton2d and entertainment2d have no background: fields of a contact, station and drive information (e23c..e265); the lines
# at the right of a toolbar (e043.., e052..) belong to no view, the column has its own edge
BLACK = {*range(0xE248, 0xE24E)}
NOTHING = {*range(0xE23C, 0xE266), 0xE043, 0xE044, 0xE046, 0xE052, 0xE053, 0xE054} - BLACK
# the wheel for letters: NBT has no dial behind the letters and no ring around one of them, its wedge and the light of the controller show it
# (spellertable3d; nbt_panel.c draws them); the controller is spellertable3d's, in the six sizes in which the CIC lets its hub come and go:
# (radius, alpha) of the CIC's
HUBS = {0xE0E4: (108, 255), 0xE0E5: (97, 255), 0xE0E6: (87, 255), 0xE0E7: (78, 255), 0xE0E8: (69, 206), 0xE0E9: (60, 154)}
HUBS[0xE108] = (32, 255)                                                # the same on the map while it has the focus, 66 wide
NOTHING |= {0xE169, 0xE16D, 0xE05E, 0xE059, 0xE05D, 0xE058, 0xE0BE}
# controller3d: BID_L6_ARROW_A_L / _R; pushed the same (it has no other)
ARROWS = {0xE2BA: 0xE2EE, 0xE2BC: 0xE2EE, 0xE2BB: 0xE2EF, 0xE2BD: 0xE2EF}
# other things behind the same number, or drawn by a hook (nbt_panel.c: separators, input button)
# EC20 (a road) belongs to another view of the car in NBT; EABA is crossed out in the CIC only
KEEP = {0xDA9D, 0xDDCE, *range(0xE023, 0xE029), 0xEABA, 0xEC20}
# buttons that are on: NBT's picture leaves the place of the check mark free, which is a picture of its own (SmartIconCheckmarkActiveSelected); here both in one, a mask as the CIC's
TICK = 0xF511
TICKED = {0xDC5A, 0xDC62, 0xDD51, 0xDD9F, 0xDE3A, 0xDE48, 0xDE5F, 0xDE61, 0xDE63, 0xDE65, 0xDE67, 0xDE68, 0xDE6B, 0xDED8, 0xDEDE, 0xE5DF, 0xEA52, 0xEAD8, 0xEADA, 0xEC38, 0xEC44, 0xEC53, 0xEC71,
          0xECEC, 0xECEF, 0xECF1, 0xEDA8, 0xEDAA, 0xEEB0, 0xEEB1, 0xEEB3}


def speller_controller():
    """The controller of spellertable3d, 400 x 400 as on the screen: (at rest without its light, with the light at the right)."""
    from PIL import Image, ImageOps
    import nbt_render as R
    lit = [(n.replace("menu_", "speller_"), op) for n, op in R.MENU]
    still = [(n, (0,) * 5 if n in ("speller_glow", "speller_cursor") else (1, op[1], 0, 0, 0) if n == "speller_rim" else op) for n, op in lit]
    out = []
    for name, objects in (("still", still), ("lit", lit)):
        f = ROOT / f"nbt_src/render/speller_{name}.png"
        if not f.exists() or f.stat().st_mtime < (ROOT / "tools/nbt_render.py").stat().st_mtime: R.render_controller(str(f), 0.0, objects=objects)
        out.append(ImageOps.flip(Image.open(f).convert("RGBA")))         # nbt_frame.offscreen; TextureScale 1
    return out


def drawing(im):
    """The box of what can be seen."""
    return im.getchannel("A").point(lambda v: 255 if v > 24 else 0).getbbox() or (0, 0, *im.size)


def white(mask):
    from PIL import Image
    im = Image.new("RGBA", mask.size, (255, 255, 255, 255))
    im.putalpha(mask)
    return im


def nbt_table():
    return {int(x["id"], 16) & 0xFFFF: x["file"] for x in json.load(open(NBT / "catalog.json", encoding="utf-8")) if int(x["id"], 16) >> 16 == 0x1700 and not x["compressed"]}


def nbt_picture(name):
    """(RGBA, what a mask of the CIC would hold or None, has it colours)"""
    from PIL import Image
    im = Image.open(NBT / name)
    if im.mode == "L": return white(im), im, False
    im = im.convert("RGBA")
    seen = [p for p in im.getdata() if p[3] > 60]
    colours = max((max(p[:3]) - min(p[:3]) for p in seen), default=0) > 40
    grey = im.convert("L") if im.getchannel("A").getextrema()[0] > 200 else im.getchannel("A")       # e188, a mask of the parking aid: 217
    return im, None if colours else grey, colours


def place(im, w, h, box, like):
    """im (its drawing: box) on w x h, the middle of the drawing where that of the CIC's is."""
    from PIL import Image
    part = im.crop(box)
    k = min(1, w / part.width, h / part.height)
    if k < 1: part = part.resize((max(1, round(part.width * k)), max(1, round(part.height * k))), Image.LANCZOS)
    x = min(max(round((like[0] + like[2] - part.width) / 2), 0), w - part.width)
    y = min(max(round((like[1] + like[3] - part.height) / 2), 0), h - part.height)
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    out.paste(part, (x, y))
    return out


def columns(im, xs):
    from PIL import Image
    out = Image.new("RGBA", (len(xs), im.height))
    for i, x in enumerate(xs): out.paste(im.crop((x, 0, x + 1, im.height)), (i, 0))
    return out


def label(k, w, h):
    """Part k (0 left, 1 tile, 2 right) of labelbackground2d's background, h high."""
    from PIL import Image
    nbt = nbt_table()
    lb, lm, lt, mb, mm, mt, rb, rm, rt = (Image.open(NBT / nbt[0xF385 + i]).convert("RGBA") for i in range(9))
    top, middle, bottom = ((lt, lm, lb), (mt, mm, mb), (rt, rm, rb))[k]
    out = Image.new("RGBA", (16, h))
    for y in range(16, h - 16, 16): out.paste(middle, (0, y))
    out.paste(top, (0, 0)); out.paste(bottom, (0, h - 16))
    # the ends are 16 wide, those of the CIC 10: the outer 8 as they are, of the fade that follows every fourth
    return columns(out, [x % 16 for x in range(w)] if k == 1 else [*range(8), 10, 14] if k == 0 else [1, 5, *range(8, 16)][-w:])


def ball(number, w, h):
    from PIL import Image, ImageChops, ImageDraw
    name, x = SCALE_BALLS[number]
    out = Image.new("RGBA", (w, h))
    out.paste(label(0, 10, h), (x, 0))
    out.paste(label(1, w - x - 10, h), (x + 10, 0))
    x1, y1, x2, y2 = SCALE_BALL_AT
    one = Image.open(NBT / nbt_table()[name]).convert("RGBA").crop(SCALE_BALL)
    round_ = Image.new("L", (4 * one.width, 4 * one.height))
    ImageDraw.Draw(round_).ellipse((0, 0, *(v - 1 for v in round_.size)), fill=255)         # without the bar behind it
    one.putalpha(ImageChops.multiply(one.getchannel("A"), round_.resize(one.size, Image.LANCZOS)))
    out.alpha_composite(one.resize((x2 - x1, y2 - y1), Image.LANCZOS), (x1, y1))
    return out


def make(a):
    """One picture: None (stays), or (number, w, h, format, block, how)."""
    number, raw, name, strip, moved = a
    f = CACHE / hashlib.sha256(Path(__file__).read_bytes() + repr((a[2:], number in TICKED)).encode() + raw).hexdigest()[:32]
    if f.exists():
        d = f.read_bytes()
        return None if not d else (number, *struct.unpack_from("<3H", d), d[16:], d[6:16].decode().strip())
    from PIL import Image
    w, h = struct.unpack_from("<HH", raw, 2)
    fmt = raw[14]
    old = white(Image.frombytes("L", (w, h), raw[16:])) if fmt == 4 else Image.frombytes("RGBA", (w, h), raw[16:], "raw", "BGRA")
    if fmt == 8: old.putalpha(255)
    im, mask, colours = nbt_picture(name) if name[0] != "*" else (None, None, True)
    if number in TICKED:
        from PIL import ImageChops
        mask = ImageChops.lighter(mask, Image.open(NBT / nbt_table()[TICK]).convert("RGBA").getchannel("A"))
        im = white(mask)
    how = "same size"
    if name == "*hub":
        k, alpha = HUBS[number][0] / HUBS[0xE0E4][0], HUBS[number][1]
        im = speller_controller()[0].crop((73, 73, 327, 327))            # 254 wide, as the CIC's largest
        n = round(254 * k / 2) * 2
        if n != 254: im = im.resize((n, n), Image.LANCZOS)
        out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        out.paste(im, ((w - n) // 2, (h - n) // 2))
        out.putalpha(out.getchannel("A").point(lambda v: v * alpha // 255))
        im, how = out, "hub"
    elif name == "*label": im, how = label(strip, w, h), "label"
    elif name == "*ball": im, how = ball(number, w, h), "ball"
    elif name[0] == "*": im, how = Image.new("RGBA", (w, h), (0, 0, 0, 255 if name == "*black" else 0)), name[1:]
    elif moved:
        out = Image.new("RGBA", (w, h))
        out.paste(im.crop((0, 0, im.width, h)), (moved, 0))
        im, how, colours = out, "moved", True
    elif strip is not None and im.height == h:
        n = im.width
        im = columns(im, [x % n for x in range(w)] if strip == 1 else list(range(w)) if strip == 0 else list(range(n - w, n)))
        how = "strip"
    elif im.size != (w, h):
        solid = im.getchannel("A").getextrema()[0] == 255
        im = im.resize((w, h), Image.LANCZOS) if solid else place(im, w, h, drawing(im), drawing(old))
        how = "scaled" if solid else "placed"
        mask = None if colours else im.getchannel("A")
    if fmt == 4 and not colours: block = struct.pack("<2s6HBB", b"DM", w, h, 0, 0, w, h, 4, 1) + (mask if mask.size == (w, h) else im.getchannel("A")).tobytes()
    else:
        fmt = 8 if im.getchannel("A").getextrema()[0] == 255 and fmt == 8 else 9
        block = struct.pack("<2s6HBB", b"DM", w, h, 0, 0, w, h, fmt, 2 if fmt == 8 else 1) + im.tobytes("raw", "BGRA")
    CACHE.mkdir(parents=True, exist_ok=True)
    if block == raw:                            # the same in both; of a mask the plugin wants to know that it is one
        if fmt == 4: f.write_bytes(struct.pack("<3H", w, h, 4) + b"equal     "); return number, w, h, 4, b"", "equal"
        f.write_bytes(b""); return None
    packed = resdb.pack_block(block)
    f.write_bytes(struct.pack("<3H", w, h, fmt) + how.ljust(10).encode() + packed)
    return number, w, h, fmt, packed, how


# Numbers the CIC does not have: the scales of NBT's manual frequency (hmiradio_amfm.pba, image2d 24134) without their numbers, for the plugin's
# hook_frequency. CIC and NBT have the same angles: 288 degrees from the first frequency to the last. The CIC writes the numbers itself.
SCALES = {0xFF00: "1700f58c.png", 0xFF01: "1700f592.png", 0xFF02: "1700f590.png", 0xFF03: "*plain"}      # FM 87.5..108, 87.9..108.1, 76..90; no marks
SCALE, SCALE_X, SCALE_Y, SCALE_R = 400, 267, 213, 176                   # our size; the middle in NBT's; there the marks end and the numbers have not begun


def scales():
    import math
    from PIL import Image
    out = []
    for number, name in SCALES.items():
        f = CACHE / (hashlib.sha256(Path(__file__).read_bytes() + repr((number, name)).encode()).hexdigest()[:32] + ".scale")
        if not f.exists():
            im = Image.open(NBT / "img" / (name if name[0] != "*" else SCALES[0xFF00])).convert("RGBA")
            px, ring, polar = im.load(), {}, {}
            for y in range(SCALE):
                for x in range(SCALE):
                    dx, dy = x - SCALE // 2, y - SCALE // 2
                    r, a = round(math.hypot(dx, dy)), abs(math.degrees(math.atan2(dx, dy)))
                    polar[x, y] = r, a
                    u, v = SCALE_X + dx, SCALE_Y + dy
                    if a > 40 and 0 <= u < im.width and 0 <= v < im.height: ring.setdefault(r, []).append(px[u, v])
            for r in ring:                                              # between the marks; outside of them between the numbers
                k = sorted(ring[r], key=lambda p: p[3] * (1 + sum(p[:3])))
                ring[r] = k[len(k) // (2 if r >= SCALE_R else 10)]
            new = Image.new("RGBA", (SCALE, SCALE)); q = new.load()
            for (x, y), (r, a) in polar.items():
                u, v = SCALE_X + x - SCALE // 2, SCALE_Y + y - SCALE // 2
                there = 0 <= u < im.width and 0 <= v < im.height
                if a <= 33: q[x, y] = px[u, v] if there else (0, 0, 0, 0)            # the gap below, as far as NBT's picture goes
                elif there and r < SCALE_R and name[0] != "*": q[x, y] = px[u, v]
                elif r < SCALE // 2: q[x, y] = ring.get(r, (0, 0, 0, 0))
            CACHE.mkdir(parents=True, exist_ok=True)
            f.write_bytes(resdb.pack_block(struct.pack("<2s6HBB", b"DM", SCALE, SCALE, 0, 0, SCALE, SCALE, 9, 1) + new.tobytes("raw", "BGRA")))
        out.append((number, SCALE, SCALE, 9, f.read_bytes(), "scale"))
    return out


def dials():
    import nbt_dial
    f = CACHE / (hashlib.sha256(Path(nbt_dial.__file__).read_bytes()).hexdigest()[:32] + ".dials")
    if not f.exists():
        out = b""
        for im, x, y in nbt_dial.sprites():
            w, h = im.size; block = resdb.pack_block(struct.pack("<2s6HBB", b"DM", w, h, 0, 0, w, h, 9, 1) + im.tobytes("raw", "BGRA"))
            out += struct.pack("<2h2HI", x, y, w, h, len(block)) + block
        CACHE.mkdir(parents=True, exist_ok=True); f.write_bytes(out)
    d, at, out = f.read_bytes(), 0, []
    while at < len(d):
        *box, n = struct.unpack_from("<2h2HI", d, at); out.append((*box, d[at + 12:at + 12 + n])); at += 12 + n
    return out


def dial_places(): return b"".join(struct.pack("<2h", x, y) for x, y, *_ in dials())


def pictures():
    speller_controller()                        # before the processes want it
    d = CIC.read_bytes()
    nbt = nbt_table()
    strip = {n: k for s in STRIPS for k, n in enumerate(s)}
    part_of = {n: k for s in LABELS for k, n in enumerate(s)} | SCALE_ENDS
    jobs = []
    for kind, number, at, _ in resdb.index(d):
        source = VIEWS[number][0] if number in VIEWS else MOVED[number][0] if number in MOVED else ARROWS.get(number, number)
        own = "*ball" if number in SCALE_BALLS else "*label" if number in part_of else "*nothing" if number in NOTHING else "*black" if number in BLACK else "*hub" if number in HUBS else None
        if kind == 2 and own: jobs.append((number, at, own, part_of.get(number), 0))
        elif kind == 2 and source in nbt and number not in KEEP: jobs.append((number, at, nbt[source], strip.get(number), MOVED.get(number, (0, 0))[1]))
    with Pool(12, initializer=start, initargs=(str(CIC),)) as pool: got = [p for p in pool.imap_unordered(one, jobs, 8) if p]
    import nbt_dial
    dial = {n: (n, w, h, 9, block, "dial") for look in nbt_dial.LOOKS for n, (_, _, w, h, block) in zip(look, dials())}
    return sorted([p for p in got if p[0] not in dial] + list(dial.values())) + scales()


def start(path):
    global bitmap
    bitmap = Path(path).read_bytes()


def one(j): return make((j[0], resdb.block(bitmap, j[1])[0], *j[2:]))


def part():
    """The part for the pack."""
    all_ = pictures()
    head, blobs, base, there = b"", b"", 4 + 16 * len(all_), {}
    for n, w, h, fmt, block, _ in all_:
        if block not in there: there[block] = len(blobs); blobs += block + b"\0" * (-len(block) % 4)        # each once
        head += struct.pack("<4H2I", n, w, h, fmt, base + there[block], len(block))
    return struct.pack("<I", len(all_)) + head + blobs


if __name__ == "__main__":
    import collections
    import time
    t = time.time()
    got = pictures()
    print("%d pictures, %d kB, %.1f s" % (len(got), sum(len(p[4]) for p in got) >> 10, time.time() - t))
    print(collections.Counter((p[5], p[3]) for p in got))
