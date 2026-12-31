#!/usr/bin/env python3
"""PC prototype of the NBT controller renderer (pure Python software rasteriser).

Renders the main-menu controller (ControllerType 1: menu_* objects, NCAM "menu") into
its 400x400 render target, running the NBT GLSL shaders translated line by line.

Data sources (all from the NBT files, see docs/PROGRESS.md):
- meshes, textures, materials: bmw/scene/meshes/controller/controller.nfx
- object transform: the 3x3 matrix + translation in each NOBJ tail (column-major)
- camera "menu": view = (x, z, -y - 900), projection x 2.5, y 6.667 (1280x480 aspect),
  so 1 unit = 1600 / depth pixels; the 400x400 target is the centre of that view
- oparam values: defaults of the controller view in bmw/view/views.pbvs

Assumptions still to verify against real NBT frames are marked ASSUMPTION.

  python tools/nbt_render.py controller OUT.png [rotation_deg]
"""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from nbt_nfx import chunks, mesh, texture, unpack, material, material_state  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
MESHES = ROOT / "nbt_src/nbt/opt/hmi/data/ro/bmw/scene/meshes"


class Tex:
    def __init__(self, w, h, px):
        self.w, self.h = w, h
        self.px = [tuple(px[i:i + 4]) for i in range(0, len(px), 4)]

    def sample(self, u, v):
        """Bilinear; CLAMP_TO_EDGE (NTEX wrap value 1 -> GL_CLAMP_TO_EDGE, traced in HmiMain3D 0x8aa4969)."""
        w, h = self.w, self.h
        x = u * w - 0.5
        y = v * h - 0.5
        x0 = math.floor(x)
        y0 = math.floor(y)
        fx = x - x0
        fy = y - y0
        out = [0.0, 0.0, 0.0, 0.0]
        for dx, dy, wt in ((0, 0, (1 - fx) * (1 - fy)), (1, 0, fx * (1 - fy)),
                           (0, 1, (1 - fx) * fy), (1, 1, fx * fy)):
            if wt == 0:
                continue
            p = self.px[(min(max(y0 + dy, 0), h - 1)) * w + min(max(x0 + dx, 0), w - 1)] if CLAMP else self.px[((y0 + dy) % h) * w + ((x0 + dx) % w)]
            for k in range(4):
                out[k] += p[k] * wt
        return [c / 255.0 for c in out]


CLAMP = True
BLACK = Tex(1, 1, bytes(4))


def load(nfx):
    objs, mats, texs = {}, {}, {}
    for tag, name, body, an in chunks(unpack(nfx)):
        if tag == "NOBJ":
            objs[name] = mesh(body, an)
        elif tag == "NMTL":
            mats[name] = material(body, an)
            try:
                mats[name] = mats[name] + (material_state(body, an),)
            except struct.error:
                mats[name] = mats[name] + ({"blend": 1},)
        elif tag == "NTEX":
            w, h, px, _ = texture(body, an)
            texs[name] = Tex(w, h, px)
    return objs, mats, texs


def norm(v):
    l = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) or 1.0
    return (v[0] / l, v[1] / l, v[2] / l)


def mat3_mul(m, v):
    # column-major 3x3
    return (m[0] * v[0] + m[3] * v[1] + m[6] * v[2],
            m[1] * v[0] + m[4] * v[1] + m[7] * v[2],
            m[2] * v[0] + m[5] * v[1] + m[8] * v[2])


def reflect(i, n):
    d = 2 * (n[0] * i[0] + n[1] * i[1] + n[2] * i[2])
    return (i[0] - d * n[0], i[1] - d * n[1], i[2] - d * n[2])


# ---- shaders (translated from nbt_src/nfx_shaders/controller/*.vert|frag) -------------

def vs_rim(v, ctx, op):
    pos, uv, nrm = v
    eye = norm((pos[0] - ctx["eye"][0], pos[1] - ctx["eye"][1], pos[2] - ctx["eye"][2]))
    r = norm(mat3_mul(ctx["mw"], reflect(eye, nrm)))
    s, t = uv
    return [r[0] * 0.5 + 0.5, r[1] * 0.5 + 0.5,
            min(max(1 - t, 0), 1), s,      # varCoordColor
            1 - s, t,                      # varCoordOrange
            1 - t, s]                      # varCoordOrangePress


def fs_rim(a, tx, op):
    color = tx[0].sample(a[2], a[3])
    refl = tx[1].sample(a[0], a[1])
    orange = tx[2].sample(a[4], a[5])
    press = tx[3].sample(a[6], a[7])
    pm = (0.6 * op[0], op[2] * op[0], op[3] * op[0], op[1] * op[0])
    rgb = [color[k] * pm[0] + orange[k] * orange[3] * pm[1] + press[k] * pm[2] + refl[k] * pm[3]
           for k in range(3)]
    return rgb + [color[3] * op[0]]


def vs_inside(v, ctx, op):
    pos, uv, nrm = v
    eye = norm((pos[0] - ctx["eye"][0], pos[1] - ctx["eye"][1], pos[2] - ctx["eye"][2]))
    r = norm(mat3_mul(ctx["mw"], reflect(eye, nrm)))
    r = tuple(-c * c * c for c in r)
    s, t = uv
    return [r[0] * 0.5 + 0.5, r[1] * 0.5 + 0.5, s, t, t, op[2]]   # ReflectDir.xy, varCoord.xyzw


def fs_inside(a, tx, op):
    diffuse = tx[0].sample(a[4], a[5])
    refl = tx[3].sample(a[0], a[1])
    pre = op[0] * 0.5 * 10.0 * op[1]
    light = [0.98 * op[3] * op[0] * op[1], 0.23 * op[3] * op[0] * op[1], 0.0, op[3] * op[0] * op[1]]
    col = [light[k] + diffuse[k] * refl[k] * pre for k in range(4)]
    g = tx[2].sample(a[2], a[3]) if op[4] else [0, 0, 0, 0]
    out = [col[k] + op[4] * g[k] for k in range(4)]
    out[3] += col[3] * (1 - op[1])
    return out


def vs_cursor(v, ctx, op):
    _, uv, _ = v
    s, t = uv
    cx, cy = s - 0.5, t - 0.5
    c, sn = math.cos(op[4]), math.sin(op[4])
    rx = (cx * c - cy * sn + 0.5) / 3 + 1 / 3
    ry = cy * c + cx * sn + 0.5
    ix, iy = s / 3, 1 - t
    return [ix * op[1] + rx * op[2] + (ix + 2 / 3) * op[3],
            iy * op[1] + ry * op[2] + iy * op[3]]


def fs_cursor(a, tx, op):
    d = tx[0].sample(a[0], a[1])
    return [c * op[0] for c in d]


def vs_glow(v, ctx, op):
    _, uv, _ = v
    return [1 - uv[0], uv[1]]


def fs_glow(a, tx, op):
    return [c * op[0] for c in tx[0].sample(a[0], a[1])]


def vs_body(v, ctx, op):
    pos, uv, nrm = v
    eye = norm((pos[0] - ctx["eye"][0], pos[1] - ctx["eye"][1], pos[2] - ctx["eye"][2]))
    r = norm(mat3_mul(ctx["mw"], reflect(eye, nrm)))
    return [uv[0], uv[1], r[0], r[1]]


def fs_body(a, tx, op):
    base = tx[0].sample(a[1], a[0])
    refl = tx[1].sample(a[2], a[3])
    return [op[0] * (base[k] + refl[k]) for k in range(3)] + [op[0] * base[3]]


def vs_pill(v, ctx, op):
    pos, uv, nrm, colour = v
    eye = norm((pos[0] - ctx["eye"][0], pos[1] - ctx["eye"][1], pos[2] - ctx["eye"][2]))
    r = norm(mat3_mul(ctx["mw"], reflect(eye, nrm)))
    return [uv[0], uv[1], r[0] * 0.5 + 0.5, r[1] * 0.5 + 0.5, 1 - colour]


def fs_pill(a, tx, op):
    base = tx[0].sample(a[1], a[1])
    refl = tx[1].sample(a[2], a[3])
    return [base[k] + (1 + a[4]) * op[1] * refl[k] for k in range(3)] + [op[0] * tx[2].sample(a[1], a[0])[0]]


SHADERS = {"fx_pill": (vs_pill, fs_pill), "fx_rim": (vs_rim, fs_rim), "fx_inside": (vs_inside, fs_inside),
           "fx_cursor": (vs_cursor, fs_cursor), "fx_glow": (vs_glow, fs_glow),
           "fx_body_standard": (vs_body, fs_body)}

# Main menu (ControllerType 1) objects in NCAM "menu" order, with the controller view's
# default oparam0..4 (bmw/view/views.pbvs). menu_top is the "pill" element.
MENU = [
    ("menu_body", (1, 0, 0, 0, 0)),
    ("menu_inside", (1, 0.6, 0, 0, 0)),   # InsideObjectFade, InsideGrey, InsideOrange, InsideOrangeHighlight
    ("menu_cursor", (1, 1, 0, 0, 0)),     # CursorObjectFade, CursorElement, Loader, Browser, LoaderRotation
    ("menu_rim", (1, 1, 0.6, 0, 0)),      # RimObjectFade, RimReflection, RimOrangeLight, RimOrangeHighlight
    ("menu_top", (1, 1, 0, 0, 0)),        # PillObjectFade, PillReflection, PillOrangeLight, PillOrangeHighlight
    ("menu_glow", (1, 0, 0, 0, 0)),       # GlowObjectFade
]


# ControllerType 0 (standard) objects, HmiMain3D switch 0x80704b1 case 0; same controller3d
# property values as the menu set (one view), standard_rim has its own material mat_rim_standard.
STANDARD = [(n.replace("menu_", "standard_"), op) for n, op in MENU]


# The small pill of a page without the controller (controller3d element "GlobalPill"). The view gives oparam0 = GlobalPillObjectFade only; a
# field that is missing is not handed to the shader (0x8a2e11e: empty value -> next), so oparam1 stays what the mesh carries: 0.95.
PILL = [("pill_panel", (1, 0.95, 0, 0, 0))]
SPLIT_PILL = [("pill_splitscreen", (1, 0.95, 0, 0, 0))]     # ControllerType 5, the split screens


# controller3d view (bmw/view/views.pbvs #2), element "animation": field 76 view = translate(0, 0, -900),
# field 77 projection x/y = 4.4784612 -> pixels = (400/2) * 4.4784612 / depth
FOCAL = 200 * 4.4784612


# The controller pushed: controller3d (view #2) section 9, signals 1, 3, 5, 7 -> frames of anim_controller (nbt_as_scene.ssf): x, z, degrees
# about x and z at the end, ControllerRotationInternal; CursorObjectFade 0, GlowObjectFade 0, PillOrangeLight 1. 10 frames at 150 fps.
# The target is shown upside down (nbt_frame.sub_controller), so z -5 is up on the screen; with + ControllerRotationInternal the light of the
# rim lies on the side that is pushed for all four.
PUSH = {"left": (-5, 0, 0, -20, 180), "right": (5, 0, 0, 20, 0), "up": (0, -5, 20, 0, 90), "down": (0, 5, -20, 0, 270)}


def pressed(objects):
    """State 9: CursorObjectFade and GlowObjectFade 0: no mark and no gleam on the rim. Signal 9: RimOrangeHighlight and InsideOrange 1. The node goes 10 units away as well (frames 280 -> 290 of anim_controller, channel 1), at 90 fps."""
    return [(n, (op[0], op[1], 1, *op[3:]) if n.endswith("_inside") else (*op[:3], 1, op[4]) if n.endswith("_rim") else op) for n, op in objects if not n.endswith(("_cursor", "_glow"))]
PRESS_AWAY = 10


def pushed(objects):
    """The objects of a controller that is pushed."""
    out = []
    for name, op in objects:
        if name.endswith(("_cursor", "_glow")): continue
        out.append((name, (1, 1, 1, 0, 0) if name.endswith("_top") else op))
    return out


def render_controller(out, rot_deg=0.0, size=400, cam_dist=900.0, objects=None, tip=(0, 0, 0, 0)):
    """tip: x, z, degrees about x and z of the node anim_controller, which is above root_controller."""
    objs, mats, texs = load(MESHES / "controller/controller.nfx")
    W = H = size
    color = [[0.0, 0.0, 0.0, 0.0] for _ in range(W * H)]
    depth = [1e30] * (W * H)
    rz = math.radians(rot_deg)
    cr, sr = math.cos(rz), math.sin(rz)
    # ASSUMPTION: ControllerRotation turns the controller about the view (depth) axis, world y.
    rot = (cr, 0, -sr, 0, 1, 0, sr, 0, cr)   # column-major rotation about y
    if any(tip):
        ax, az = math.radians(tip[2]), math.radians(tip[3])
        rx = (1, 0, 0, 0, math.cos(ax), math.sin(ax), 0, -math.sin(ax), math.cos(ax))
        rz3 = (math.cos(az), math.sin(az), 0, -math.sin(az), math.cos(az), 0, 0, 0, 1)
        for q in (rx, rz3): rot = tuple(sum(q[r + 3 * k] * rot[k + 3 * c] for k in range(3)) for c in range(3) for r in range(3))
    for name, op in (objects or MENU):
        m = objs[name]
        texnames, shader, _, state = mats[m["material"]]
        tx = [texs.get(t, BLACK) for t in texnames] + [BLACK] * 4
        vs, fs = SHADERS[shader]
        model = m["matrix_tail"] if "matrix_tail" in m else None
        M3 = m["matrix"]
        T = m["translation"]
        full = [sum(rot[r + 3 * k] * M3[k + 3 * c] for k in range(3)) for c in range(3) for r in range(3)]
        # eye in model space: inverse(rot*M) * (eye - rot*T); rotation part may hold uniform scale
        ew = (0.0, -cam_dist, 0.0)
        rt = mat3_mul(rot, T)
        rt = (rt[0] + tip[0], rt[1], rt[2] + tip[1])
        d = (ew[0] - rt[0], ew[1] - rt[1], ew[2] - rt[2])
        sc2 = full[0] ** 2 + full[1] ** 2 + full[2] ** 2
        eye_model = tuple((full[3 * c] * d[0] + full[3 * c + 1] * d[1] + full[3 * c + 2] * d[2]) / sc2
                          for c in range(3))
        # ModelWorld = rotation model -> eye (sphere-map reflection: ReflectDir.xy*0.5+0.5 in eye space).
        # NCAM view maps world (x, y, z) -> eye (x, z, -y); column-major.
        V3 = (1, 0, 0, 0, 0, -1, 0, 1, 0)
        mv = [sum(V3[r + 3 * k] * full[k + 3 * c] for k in range(3)) for c in range(3) for r in range(3)]
        ctx = {"eye": eye_model, "mw": mv}
        u = m["uv_sets"]
        verts = []
        for v in m["verts"]:
            p = v[0:3]
            uv = v[3:5]
            n = v[3 + 2 * u:6 + 2 * u]
            wp = mat3_mul(full, p)
            wp = (wp[0] + rt[0], wp[1] + rt[1], wp[2] + rt[2])
            ez = wp[1] + cam_dist                     # distance along the view axis
            sx = W / 2 + wp[0] * FOCAL / ez   # controller3d "animation" field 77: projection 4.4784612 for the 400x400 target
            sy = H / 2 - wp[2] * FOCAL / ez
            verts.append((sx, sy, ez, vs((p, uv, n, v[-1]) if shader == "fx_pill" else (p, uv, n), ctx, op)))
        for i in range(0, len(verts), 3):
            raster(verts[i:i + 3], fs, tx, op, color, depth, W, H, state["blend"])
    from PIL import Image
    img = Image.new("RGBA", (W, H))
    img.putdata([tuple(max(0, min(255, int(c * 255 + 0.5))) for c in px) for px in color])
    img.save(out)
    return img


FRAG = [0.0, 0.0]   # (x, y) of the fragment being shaded, screen pixels from the top left


def raster(tri, fs, tx, op, color, depth, W, H, blend=1, quant=False):
    (x0, y0, z0, a0), (x1, y1, z1, a1), (x2, y2, z2, a2) = tri
    area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
    if abs(area) < 1e-9:
        return
    minx = max(int(math.floor(min(x0, x1, x2))), 0)
    maxx = min(int(math.ceil(max(x0, x1, x2))), W - 1)
    miny = max(int(math.floor(min(y0, y1, y2))), 0)
    maxy = min(int(math.ceil(max(y0, y1, y2))), H - 1)
    iz0, iz1, iz2 = 1 / z0, 1 / z1, 1 / z2
    n = len(a0)
    for py in range(miny, maxy + 1):
        cy = py + 0.5
        for px in range(minx, maxx + 1):
            cx = px + 0.5
            w0 = ((x1 - cx) * (y2 - cy) - (x2 - cx) * (y1 - cy)) / area
            w1 = ((x2 - cx) * (y0 - cy) - (x0 - cx) * (y2 - cy)) / area
            w2 = 1 - w0 - w1
            if w0 < 0 or w1 < 0 or w2 < 0:
                continue
            iz = w0 * iz0 + w1 * iz1 + w2 * iz2
            z = 1 / iz
            k = py * W + px
            # NMTL: no controller material writes depth, so layers are painted in draw order.
            p0, p1, p2 = w0 * iz0 * z, w1 * iz1 * z, w2 * iz2 * z
            att = [a0[j] * p0 + a1[j] * p1 + a2[j] * p2 for j in range(n)]
            FRAG[0], FRAG[1] = cx, cy      # pixel centre for shaders that read gl_FragCoord
            src = fs(att, tx, op)
            sa = max(0.0, min(1.0, src[3]))
            dst = color[k]
            # blend modes from the NBT material loader (see nbt_nfx.material_state)
            if blend == 5:      # SRC_ALPHA, ONE / SRC_ALPHA, ONE
                for c in range(3):
                    dst[c] = min(1.0, dst[c] + min(1.0, max(0.0, src[c])) * sa)
                dst[3] = min(1.0, dst[3] + sa * sa)
            else:               # 1: SRC_ALPHA, ONE_MINUS_SRC_ALPHA / ONE, ONE
                for c in range(3):
                    dst[c] = min(1.0, max(0.0, src[c])) * sa + dst[c] * (1 - sa)
                dst[3] = min(1.0, dst[3] + sa)
            if quant:           # RGBA8 framebuffer: every blended fragment is stored as round(c * 255)
                for c in range(4):
                    dst[c] = int(dst[c] * 255 + 0.5) / 255.0


if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "controller":
        render_controller(sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 0.0)
        print("written", sys.argv[2])
    else:
        print(__doc__)
