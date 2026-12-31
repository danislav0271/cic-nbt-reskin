#!/usr/bin/env python3
"""NBT's sport displays in M's red for the CIC's own (screen 23276, CPeerL6RoundGauge).

The CIC makes such a gauge of pictures: the dial, so many of 40 pieces of the ring as the value has, the marks above them, and one of 41 needles where the
highest value was. It keeps its data, its times and its order of painting; it gets NBT's mesh sportInstruments_m.nfx cut in the same way:
  dial     bg_ring, scale, outer_rim (view sportinstruments3d, back to front)
  pieces   scale_active, 6 degrees each; 240 degrees from 150, as the CIC's
  marks    nothing: the scale has them
  needles  prev_pointer, NBT's mark of the highest value (hmi_maximal(value, peak))
The shaders are ports of the GLSL in the mesh's file, by the owner's cic-m-info (tools/build_assets.py). NBT's gauge is 297 wide, the CIC's window 270 x 250: SCALE, the
middle where the CIC's is.
"""
import math
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nbt_nfx  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
MESH = ROOT / "nbt_src/nbt/opt/hmi/data/ro/bmw/scene/meshes/sportinstruments/sportInstruments_m.nfx"
W, H, CX, CY, SCALE, SS = 270, 250, 135, 138, 134 / 148.5, 3
STEPS, FIRST, STEP = 40, 150.0, 6.0
# The CIC's picture numbers for its two looks, in the order of its image objects (92 bytes each from object + 436 and + 8072): dial, marks, 40 pieces, 41 needles.
# The pieces are numbered as names are sorted: 1, 10, 11 .. 19, 2, 20 ..; the needles so from 0 on (read from a living gauge in the lab)
def sorted_names(first, n, start):
    order = sorted(range(start, start + n), key=str)
    return [first + order.index(k) for k in range(start, start + n)]


LOOKS = [[0xEE31, 0xEE33, *sorted_names(0xEDB7, 40, 1), *sorted_names(0xEDDF, 41, 0)],
         [0xEE32, 0xEE34, *sorted_names(0xEE35, 40, 1), *sorted_names(0xEE08, 41, 0)]]


def chunks():
    """{(tag, name): (body, where its data begins)}; this file has sizes of textures in 64 bits, which nbt_nfx.chunks does not know."""
    b, out = nbt_nfx.unpack(MESH), {}
    for m in re.finditer(rb"NTEX|NOBJ", b):
        p = m.start(); size, n = struct.unpack_from("<2I", b, p + 4)
        if size <= len(b) - p and n <= 64: out[m[0].decode(), b[p + 12:p + 12 + n].split(b"\0")[0].decode("latin-1")] = b[p + 8:p + 8 + size], 4 + n
    return out


class Texture:
    def __init__(self, body, at):
        n, = struct.unpack_from("<I", body, at)
        self.px, tail = body[at + 4:at + 4 + n], body[at + 4 + n:]
        for i, step in ((i, s) for s in (4, 8) for i in range(len(tail) - s - 4)):
            self.w, self.h = struct.unpack_from("<I", tail, i)[0], struct.unpack_from("<I", tail, i + step)[0]
            if self.w * self.h == n // 4 and self.w < 5000 and self.h < 5000: return
        raise ValueError("no size")

    def __call__(self, u, v):
        """bilinear, clamped to the edge"""
        x, y = min(max(u, 0), 1) * self.w - .5, min(max(v, 0), 1) * self.h - .5
        i, j = math.floor(x), math.floor(y); a, b = x - i, y - j; out = [0.0] * 4
        for p, q, k in ((i, j, (1 - a) * (1 - b)), (i + 1, j, a * (1 - b)), (i, j + 1, (1 - a) * b), (i + 1, j + 1, a * b)):
            o = 4 * (min(max(q, 0), self.h - 1) * self.w + min(max(p, 0), self.w - 1))
            for c in range(4): out[c] += k * self.px[o + c]
        return out


def shaders(tex):
    """u, v, the second u, edge alpha of the vertex -> colour 0..255"""
    unit = lambda x: min(max(x, 0.0), 1.0)
    def bg_ring(u, v, _, c): return 127.5, 127.5, 127.5, 255 * unit(c * (tex["tex_bg_ring"](v, u)[3] / 255 - u * .2))
    def scale(u, v, _, c): return *tex["tex_scale_inactive"]((u * 1.5 + .4975) % 1, v)[:3], 255 * c
    def outer_rim(u, v, _, c):
        glow, fade = tex["tex_outer_rim_glow"](v, u), tex["tex_outer_rim"](u, v)[3] / 255
        return *(x * fade for x in glow[:3]), glow[3] * fade * c
    def active(u, v, _, c): r, g, b, a = tex["tex_scale_active"](u, v); return r, g, b, a * c
    def pointer(u, v, _, c): return tex["tex_prev_pointer"](u, v)
    return dict(bg_ring=bg_ring, scale=scale, outer_rim=outer_rim, scale_active=active, prev_pointer=pointer)


def draw(objects, turn=0.0):
    """These objects of the mesh on W x H, turned clockwise about the middle."""
    from PIL import Image
    ch = chunks(); sh = shaders({n: Texture(*b) for (tag, n), b in ch.items() if tag == "NTEX"})
    w, h, k = W * SS, H * SS, SCALE * SS; buf = [(0.0,) * 4] * (w * h); ca, sa = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    for name in objects:
        o = nbt_nfx.mesh(*ch["NOBJ", name])
        vs = [(CX * SS + (v[0] * ca + v[2] * sa) * k, CY * SS + (v[0] * sa - v[2] * ca) * k, v[3], v[4], v[5] if o["uv_sets"] > 1 else 1.0, v[-1] if o["extra"] else 1.0) for v in o["verts"]]
        for (x0, y0, *a0), (x1, y1, *a1), (x2, y2, *a2) in (vs[i:i + 3] for i in range(0, len(vs), 3)):
            den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
            if abs(den) < 1e-9: continue
            for py in range(max(0, int(min(y0, y1, y2))), min(h - 1, int(max(y0, y1, y2)) + 1) + 1):
                for px in range(max(0, int(min(x0, x1, x2))), min(w - 1, int(max(x0, x1, x2)) + 1) + 1):
                    a = ((y1 - y2) * (px + .5 - x2) + (x2 - x1) * (py + .5 - y2)) / den; b = ((y2 - y0) * (px + .5 - x2) + (x0 - x2) * (py + .5 - y2)) / den; c = 1 - a - b
                    if min(a, b, c) < 0: continue
                    *rgb, alpha = sh[name](*(a * p + b * q + c * r for p, q, r in zip(a0, a1, a2))); alpha = min(max(alpha / 255, 0), 1)
                    if alpha > .002: buf[py * w + px] = tuple(n * alpha / 255 + (1 - alpha) * d for n, d in zip((*rgb, 255), buf[py * w + px]))
    im = Image.new("RGBa", (w, h)); im.putdata([tuple(min(255, round(v * 255)) for v in p) for p in buf])
    return im.resize((W, H), Image.BOX).convert("RGBA")


def turned(steps): return draw(["prev_pointer"], steps * STEP)


def sprites():
    """[(RGBA, x, y)] in the order of LOOKS, x and y in the window of the gauge."""
    from multiprocessing import Pool
    from PIL import Image
    with Pool(12) as pool:
        dial, ring = pool.map(draw, (["bg_ring", "scale", "outer_rim"], ["scale_active"]))
        needles = pool.map(turned, range(STEPS + 1))
    at = lambda x, y: ((math.degrees(math.atan2(y + .5 - CY, x + .5 - CX)) - FIRST) % 360) / STEP
    piece = [int(at(x, y)) for y in range(H) for x in range(W)]; px, out = list(ring.get_flattened_data()), []
    for k in range(STEPS):
        im = Image.new("RGBA", (W, H)); im.putdata([p if n == k or (k == 0 and n >= 50) or (k == STEPS - 1 and STEPS <= n < 50) else (0, 0, 0, 0) for p, n in zip(px, piece)]); out.append(im)
    all_ = [dial, Image.new("RGBA", (W, H)), *out, *needles]
    boxes = [im.getchannel("A").point(lambda v: 255 if v > 1 else 0).getbbox() or (0, 0, 8, 8) for im in all_]
    return [(im.crop(b), b[0], b[1]) for im, b in zip(all_, boxes)]


if __name__ == "__main__":
    import time
    from PIL import Image
    t = time.time(); s = sprites(); print("%d pictures, %.1f s, %d pixels" % (len(s), time.time() - t, sum(i.width * i.height for i, _, _ in s)))
    im = Image.new("RGBA", (3 * W, H), (0, 0, 0, 255))
    for n, (value, peak) in enumerate(((0, 0), (22, 31), (40, 40))):
        for k in (0, *range(2, 2 + value), 42 + peak): im.alpha_composite(s[k][0], (n * W + s[k][1], s[k][2]))
    im.save(sys.argv[1] if len(sys.argv) > 1 else "dial.png")
