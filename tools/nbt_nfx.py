#!/usr/bin/env python3
"""Read NBT 3D asset files (*.nfx: controller, cursor, panels, controlbar ...).

File: "ME", u16, u32 checksum, u16, then a UCL NRV2D stream (8-bit) from offset 10
to the end (the same decoder as ResDB, tools/resdb.py).
Unpacked: u32 version (0x0f, 0x0d), then chunks to the end: 4-char tag, u32 size, data.
  SHDR shader (GLSL), NTEX texture, NMTL material, NOBJ mesh object, NCAM camera,
  NGRD generated gradient, NDMY dummy/anchor, NSTA state.
Every chunk starts with u32 len + name. NTEX: name, u32 data size, RGBA pixels,
then a trailer with the source file path and the width/height (found as the pair of
u32 in the trailer whose product is the pixel count).

  python tools/nbt_nfx.py list FILE.nfx
  python tools/nbt_nfx.py textures FILE.nfx OUTDIR
"""
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from resdb import nrv2d_8  # noqa: E402


def unpack(path):
    d = Path(path).read_bytes()
    if d[:2] != b"ME":
        raise ValueError("not an NFX file")
    out, end = nrv2d_8(d, 10, 64 << 20)
    if end != len(d):
        raise ValueError(f"stream ended at {end} of {len(d)}")
    return out


def chunks(b):
    p, out = 4, []
    while p + 8 <= len(b):
        tag = b[p:p + 4].decode("latin-1")
        size, = struct.unpack_from("<I", b, p + 4)
        body = b[p + 8:p + 8 + size]
        nl, = struct.unpack_from("<I", body, 0)
        name = body[4:4 + nl].split(b"\0")[0].decode("latin-1")
        out.append((tag, name, body, 4 + nl))
        p += 8 + size
    return out


def texture(body, after_name):
    """(width, height, RGBA bytes, source path) of an NTEX chunk."""
    ds, = struct.unpack_from("<I", body, after_name)
    px = body[after_name + 4:after_name + 4 + ds]
    tr = body[after_name + 4 + ds:]
    pl, = struct.unpack_from("<I", tr, 0)
    src = tr[4:4 + pl].split(b"\0")[0].decode("latin-1")
    # trailer end: ... u32 w, u32 0, u32 h, u32 0, 0x1908 (GL_RGBA), u32 0, 0x1401 (GL_UNSIGNED_BYTE), u32 len + name
    k = tr.rfind(b"\x08\x19\x00\x00")
    w, = struct.unpack_from("<I", tr, k - 16)
    h, = struct.unpack_from("<I", tr, k - 8)
    if w * h * 4 != ds:
        raise ValueError(f"texture size mismatch {w}x{h} vs {ds} bytes")
    return w, h, px, src


def mesh(body, after_name):
    """NOBJ: dict(tris, verts [(pos3, uv0_2, ...)], stride, flags, material, tail).
    Geometry block: u32 size, "iz\\0\\0", u32 triangles, u32 uv sets, u32 normals,
    u32 tangents (tangent+bitangent), u32 extra, 9 x u32 0 (80 bytes in all), then
    3 x triangles non-indexed vertices: pos 3f, uv 2f per set, normal 3f,
    tangent 3f + bitangent 3f, extra 1f; then 52 bytes (to be decoded).
    After the block: u32 len + source path, u32 len + material name, ..."""
    gsize, = struct.unpack_from("<I", body, after_name)
    g = after_name + 4
    tris, uvs, nrm, tan, extra = struct.unpack_from("<5I", body, g + 4)
    stride = 4 * (3 + 2 * uvs + 3 * nrm + 6 * tan + extra)
    v0 = g + 80
    n = tris * 3
    fl = (3 + 2 * uvs + 3 * nrm + 6 * tan + extra)
    verts = [struct.unpack_from(f"<{fl}f", body, v0 + i * stride) for i in range(n)]
    p = after_name + 4 + gsize
    pl, = struct.unpack_from("<I", body, p)
    src = body[p + 4:p + 4 + pl].split(b"\0")[0].decode("latin-1")
    p += 4 + pl
    ml, = struct.unpack_from("<I", body, p)
    mat = body[p + 4:p + 4 + ml].split(b"\0")[0].decode("latin-1")
    tail = body[p + 4 + ml:]
    # tail: u32 len + name ("none"), u32 0, u32 n, 3x3 matrix (column-major), translation 3f, ...
    tl, = struct.unpack_from("<I", tail, 0)
    q = 4 + tl + 8
    mat3 = struct.unpack_from("<9f", tail, q)
    trans = struct.unpack_from("<3f", tail, q + 36)
    return {"tris": tris, "uv_sets": uvs, "normals": nrm, "tangents": tan, "extra": extra,
            "stride": stride, "verts": verts, "material": mat, "source": src,
            "matrix": mat3, "translation": trans, "tail": tail}


def material(body, after_name):
    """NMTL: (texture slot names, shader name, floats after the shader name)."""
    p = after_name
    names = []
    while p + 4 <= len(body):
        ln, = struct.unpack_from("<I", body, p)
        if not 0 < ln < 80:
            p += 1
            continue
        s = body[p + 4:p + 4 + ln]
        if not s.endswith(b"\0") or not all(32 <= c < 127 for c in s[:-1]):
            p += 1
            continue
        names.append(s[:-1].decode())
        p += 4 + ln
        if names[-1].startswith("fx_") or names[-1] == "projection":
            break
    rest = body[p:]
    fl = [round(v, 4) for v in struct.unpack_from(f"<{len(rest) // 4}f", rest)] if len(rest) >= 4 else []
    return names[:-1], names[-1] if names else "", fl


def shader_sources(body):
    """SHDR holds compiled NVIDIA binaries ("NVuc") and, after them, the GLSL ES
    source text: vertex first, then fragment, each starting with "precision"."""
    srcs = []
    for m in re.finditer(rb"precision [a-z]+ float;", body):
        end = body.find(b"\0", m.start())
        srcs.append(body[m.start():end if end >= 0 else len(body)].decode("latin-1"))
    vs = srcs[0] if srcs else ""
    fs = srcs[1] if len(srcs) > 1 else ""
    return vs, fs


def material_state(body, after_name):
    """NMTL render state, decoded from the NBT HMI material loader (HmiMain3D 0x8aa34ec):
    after the shader name: 4 x (f32, u32 count, count x 8 bytes), then 6 x (u32 type, u32 value):
    blend mode, depth test, depth write, culling, two more.
    Blend modes (switch at 0x8aa3c79 -> gal3dMaterialSetBlending), as (srcRGB, dstRGB, srcA, dstA):
      0 off; 1 (SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ONE, ONE); 2 (ONE, ONE, ONE, ONE);
      3 (DST_COLOR, ZERO, DST_ALPHA, ZERO) multiply; 5 (SRC_ALPHA, ONE, SRC_ALPHA, ONE) additive.
    Depth test is mode 1 when the field is 0, else 2; depth write = field != 0; culling 0 = off."""
    texs, shader, _ = material(body, after_name)
    p = body.find(shader.encode() + b"\0") + len(shader) + 1
    for _ in range(4):
        n, = struct.unpack_from("<I", body, p + 4)
        p += 8 + 8 * n
    vals = [struct.unpack_from("<I", body, p + 8 * i + 4)[0] for i in range(6)]
    return {"blend": vals[0], "depth_test": vals[1], "depth_write": vals[2], "cull": vals[3],
            "extra": vals[4:]}


def main(argv):
    if len(argv) == 3 and argv[1] == "objects":
        for tag, name, body, an in chunks(unpack(argv[2])):
            if tag == "NOBJ":
                m = mesh(body, an)
                xs = [v[0] for v in m["verts"]]
                ys = [v[1] for v in m["verts"]]
                zs = [v[2] for v in m["verts"]]
                print(f"{name:28} tris {m['tris']:5} stride {m['stride']:2} mat {m['material']:24} "
                      f"x {min(xs):8.2f}..{max(xs):8.2f} y {min(ys):8.2f}..{max(ys):8.2f} "
                      f"z {min(zs):8.2f}..{max(zs):8.2f}")
            elif tag == "NMTL":
                tex, sh, fl = material(body, an)
                print(f"  material {name:26} shader {sh:24} textures {tex}")
        return 0
    if len(argv) == 4 and argv[1] == "shaders":
        out = Path(argv[3])
        out.mkdir(parents=True, exist_ok=True)
        for tag, name, body, an in chunks(unpack(argv[2])):
            if tag == "SHDR":
                vs, fs = shader_sources(body)
                (out / f"{name}.vert").write_text(vs, encoding="utf-8")
                (out / f"{name}.frag").write_text(fs, encoding="utf-8")
                print(f"{name:32} vert {len(vs):5}  frag {len(fs):5}")
        return 0
    if len(argv) == 3 and argv[1] == "list":
        for tag, name, body, _ in chunks(unpack(argv[2])):
            print(f"{tag} {len(body):9} {name}")
        return 0
    if len(argv) == 4 and argv[1] == "textures":
        from PIL import Image
        out = Path(argv[3])
        out.mkdir(parents=True, exist_ok=True)
        for tag, name, body, an in chunks(unpack(argv[2])):
            if tag != "NTEX":
                continue
            w, h, px, src = texture(body, an)
            Image.frombytes("RGBA", (w, h), px).save(out / f"{name}.png")
            print(f"{name:32} {w}x{h}  {src}")
        return 0
    return __doc__


if __name__ == "__main__":
    sys.exit(main(sys.argv))
