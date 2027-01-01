#!/usr/bin/env python3
"""Compose an NBT main-menu frame (1280x480) from the NBT data.

Layers drawn here:
- focus bar: cursor_background.nfx object "cursor" (740x51) scaled to the focus rect,
  shader fx_cursor (gradient tex_colors, alpha tex_edges_fadeout) with mainmenutable3d values
- link + cursor lines: geometry generated exactly as common/script/hmi_cursor.lua
  (hmi_cursor_update / generateCursorVertices, lineWidth 8), shader fx_cursor_link with
  LinkLength 500, CursorFadeLeft 100, CursorFadeRight 150, LinkEstablishing 1000
- controller: tools/nbt_render.py target (400x400), central 180 px (TextureScale 0.45)

Screen placement: panel origin x = 332 (measured on the BMW reference frame, see
docs/PROGRESS.md); panel y = screen y. Main scene camera: 1 unit = 1 px at the panel plane.

  python tools/nbt_frame.py OUT.png ROW [BASE.png]
      ROW 0..7 = focused main-menu row (rows 50 px apart, title 70 px: lines at 117 + 50k)
      BASE = image to draw on (default: the BMW reference frame "back")
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import nbt_render as R
import nbt_glyphs as G  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
PANEL_X = 330   # root_panel takes anim_panel_001's transform: x -310 in the shown main menu -> 640-310
CTRL = (66.0, 269.0)          # ControllerPositionX/Y (mainmenutable3d)
CURSOR_ABS_X = 162.0          # CursorAbsoluteX (mainmenutable3d)
LINE_W = 8                    # hmi_cursor.lua lineWidth
LINK = dict(length=500.0, fade_left=100.0, fade_right=150.0, establishing=1000.0)


# ---- hmi_cursor.lua, translated ----------------------------------------------------------

def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1])


def _add(a, b):
    return (a[0] + b[0], a[1] + b[1])


def _scale(a, s):
    return (a[0] * s, a[1] * s)


def _norm(a):
    l = math.hypot(a[0], a[1])
    return (a[0] / l, a[1] / l)


def generate_vertices(seg, height):
    n = len(seg)
    up_pts, lo_pts = [None] * n, [None] * n
    for i in range(1, n - 1):
        ab = _norm(_sub(seg[i - 1], seg[i]))
        cb = _norm(_sub(seg[i + 1], seg[i]))
        up = _add(ab, cb)
        if up[1] > 0:
            up = (-up[0], -up[1])
        if up == (0, 0):
            up = (-ab[1], ab[0])
        up = _scale(_norm(up), height)
        up_pts[i] = _add(seg[i], up)
        lo_pts[i] = _sub(seg[i], up)
    d = _norm(_sub(seg[1], seg[0]))
    d = (-d[1], d[0])
    if d[1] > 0:
        d = (-d[0], -d[1])
    d = _scale(d, height)
    up_pts[0], lo_pts[0] = _add(seg[0], d), _sub(seg[0], d)
    d = _norm(_sub(seg[n - 2], seg[n - 1]))
    d = _scale((-d[1], d[0]), height)
    up_pts[n - 1], lo_pts[n - 1] = _add(seg[n - 1], d), _sub(seg[n - 1], d)
    # the Lua returns (lower, upper) and the caller names them (upper, lower)
    return lo_pts, up_pts


def triangulate(upper, seg, lower, tc, yarea, out):
    """Vertices (x, y, s, t, fade) like hmi_cursor.lua triangulate()."""
    for i in range(len(seg) - 1):
        a = (upper[i], tc[i][0], yarea[1], tc[i][1])
        b = (lower[i], tc[i][0], yarea[0], tc[i][1])
        c = (lower[i + 1], tc[i + 1][0], yarea[0], tc[i + 1][1])
        d = (upper[i + 1], tc[i + 1][0], yarea[1], tc[i + 1][1])
        out += [a, b, c, a, c, d]


def cursor_mesh(rect, link=1):
    """rect in panel coords (x, y, w, h); returns vertices relative to the controller centre."""
    rx, ry, rw, rh = rect
    if CURSOR_ABS_X > 0:
        rw += rx - CURSOR_ABS_X
        rx = CURSOR_ABS_X
    rx -= CTRL[0]
    ry -= CTRL[1]
    bottom_x = rx
    out = []
    if link:
        link_len = math.hypot(bottom_x, ry + rh)
        x_pos = max(0.0, (250 - link_len) / 250) / 2.0
        seg = [(0, 0), (bottom_x, ry + rh), (bottom_x + 2, ry + rh)]
        up, lo = generate_vertices(seg, LINE_W)
        triangulate(up, seg, lo, [(x_pos, 0.15), (0.5, 0.15), (0.5, 0.15)], (0.0, 1.0), out)
    seg = [(bottom_x, ry + rh), (rx + rw, ry + rh)]
    up, lo = generate_vertices(seg, LINE_W)
    triangulate(up, seg, lo, [(0.5, 0.15 if link else 0.0), (1.0, 1.0)], (0.0, 1.0), out)
    seg = [(rx, ry), (rx + rw, ry)]
    up, lo = generate_vertices(seg, LINE_W)
    triangulate(up, seg, lo, [(0.5, 0.0), (1.0, 1.0)], (1.0, 0.0), out)
    return out


# ---- shaders ---------------------------------------------------------------------------

def fs_cursor_link(a, tx, op):
    s, t, z = a
    c = tx[0].sample(s, 1 - t)
    L = LINK
    x_dest = L["establishing"] - s * L["length"]
    hl = 1 - abs(max(-100.0, min(100.0, x_dest)) / 100.0)
    clip = max(0.0, min(1.0, x_dest))
    rgb = [min(1.0, c[k] + hl) for k in range(3)]
    al = c[3] * max(clip, hl)
    left = L["length"] / L["fade_left"]
    right = L["length"] / L["fade_right"]
    f = (1 - abs(z * 2 - 1))
    al *= max(0.0, min(1.0, f * (left if z < 0.5 else right)))
    return rgb + [al]


def fs_focus_bar(a, tx, op):
    u, v = a
    edges = tx[1].sample(u, v)
    grad = tx[0].sample(v + op[1], u)
    return grad[:3] + [edges[0] * op[0]]


# ---- compose ----------------------------------------------------------------------------

class Canvas:
    def __init__(self, img):
        self.W, self.H = img.size
        self.px = [[c / 255.0 for c in p] for p in img.convert("RGBA").getdata()]

    def image(self):
        from PIL import Image
        im = Image.new("RGBA", (self.W, self.H))
        im.putdata([tuple(max(0, min(255, int(c * 255 + 0.5))) for c in p) for p in self.px])
        return im


def draw_tris(cv, verts, fs, tx, op, blend=1):
    """The screen is an RGBA8 framebuffer: each fragment is blended and stored at 8 bits (quant)."""
    depth = [1e30] * (cv.W * cv.H)
    for i in range(0, len(verts), 3):
        R.raster(verts[i:i + 3], fs, tx, op, cv.px, depth, cv.W, cv.H, blend, quant=True)


def focus_bar(cv, rect, texs):
    """CursorBackground (mainmenutable3d): cursor_background.nfx "cursor" (x 0..740, z 0..51, fold y 0..78).
    Node transform from the BMW C++ script ports (HmiMain3D):
      scale x  = w / 740            hmi_background_calculate_x_scale 0x806d146 (w = TableModel[0][6], raw)
      scale z  = h / 50             hmi_background_calculate_y_scale 0x806d298 (+h/50; the bmwi Lua has -h/50)
      transl x = CursorAbsoluteX if > 0 else rect x       ..._x_translation 0x806d1a2 (not divided by the scale)
      transl z = 240 - (rect y + h) (y-up: the rect bottom) ..._y_translation 0x806d2f4
    fx_cursor vertex shader: pivot = oparam4 (not bound in the view: BAR_PIVOT, the mesh's own), s = oparam5 = h/50 (field 86);
      z >= pivot: z += 51 (s - 1); z /= s.  For one 50 px row s = 1 and the mesh keeps its 51 px."""
    verts, pivot, sz_ = focus_bar_mesh(texs["objs"]["cursor"], rect)
    tx_ = [texs["tex"]["tex_colors"], texs["tex"]["tex_edges_fadeout"]]
    # oparam0 on (1), oparam1 displace 0, oparam2 0.8, oparam3 0.5 (CursorBackground fields 62..65)
    draw_tris(cv, verts, fs_focus_bar, tx_, (1.0, 0.0, 0.8, 0.5, pivot, sz_), blend=1)


# oparam4 of the mesh itself ("cursor" in cursor_background.nfx). The views bind oparam0..3 and 5 only, and a value that is not bound
# leaves the mesh's own (HmiMain3D 0x8a2e73b, 0x8a2e11e, as with the pill): a higher bar is stretched in its middle.
BAR_PIVOT = 23.5


def focus_bar_mesh(m, rect):
    """Screen vertices of the focus bar (see focus_bar); returns (verts, pivot, oparam5)."""
    rx, ry, rw, rh = rect
    tx = CURSOR_ABS_X if CURSOR_ABS_X > 0 else rx
    sx_, sz_ = rw / 740.0, rh / 50.0
    pivot = BAR_PIVOT
    verts = []
    for v in m["verts"]:
        x, y, z = v[0:3]
        s, t = v[3:5]
        zz = (z + (51.0 * (sz_ - 1.0) if z >= pivot else 0.0)) / sz_
        wx = PANEL_X + tx + x * sx_
        wy = ry + rh - zz * sz_                 # y-up z from the rect bottom, screen y down
        depth = 1600.0 + y                      # the fold recedes into the screen
        sx = 640 + (wx - 640) * 1600.0 / depth
        sy = 240 + (wy - 240) * 1600.0 / depth
        verts.append((sx, sy, depth, [s, t]))
    return verts, pivot, sz_


def link_and_lines(cv, rect, link_tex):
    cx, cy = PANEL_X + CTRL[0], CTRL[1]
    verts = [(cx + p[0], cy + p[1], 1.0, [s, t, f]) for p, s, t, f in cursor_mesh(rect)]
    draw_tris(cv, verts, fs_cursor_link, [link_tex], (0,) * 6, blend=1)


def compose(out, row, base=None, ctrl_png=None):
    from PIL import Image
    ref = ROOT / "nbt_src/nfx_tex/cursor_background/back.png"
    cv = Canvas(Image.open(base or ref))
    cb_objs, cb_mats, cb_tex = R.load(R.MESHES / "controller/cursor_background.nfx")
    _, _, cur_tex = R.load(R.MESHES / "controller/cursor.nfx")
    rect = (LIST_X, ROW_TOP + ROW_H * row, ROW_W, ROW_H)
    focus_bar(cv, rect, {"objs": cb_objs, "mats": cb_mats, "tex": cb_tex})
    if lines:
        link_and_lines(cv, rect, cur_tex["tex_cursor_link"])
    img = cv.image()
    if ctrl_png:
        c = offscreen(ctrl_png)
        img.alpha_composite(c, (int(PANEL_X + CTRL[0]) - 90, int(CTRL[1]) - 90))
    img.save(out)
    return img


if __name__ == "__main__":
    if len(sys.argv) >= 3:
        compose(sys.argv[1], int(sys.argv[2]), sys.argv[3] if len(sys.argv) > 3 else None,
                sys.argv[4] if len(sys.argv) > 4 else None)
        print("written", sys.argv[1])
    else:
        print(__doc__)


# ---- background (bmw/view background2d + background.nfx shaders) -------------------------

BG_HORIZON = "1700f6b1"   # BackgroundModel[0][0], 680x240, drawn unscaled left-bottom in 1360x480
BG_RIGHT = "1700f5f7"     # BackgroundModel[0][3], 560x480


# background2d (bmw/view/views.pbvs #0) section 9: on a change BlendFactor 1 -> 0 (interpolator 0, linear),
# ImageX -20 -> 0 and ImageY -15 -> 0 (interpolator 2), all over 150 ms. HmiMain3D createInterpolator
# 0x8a9dd79: 0 = THmiLinearInterpolator (t), 2 = THmiHalfSineOutInterpolator (0x8a9e392: _FSin(t*pi/2)).
# Time is normalised by 0x8a9d208 (t <= start -> 0, t >= end -> 1). Value = from + (to - from) * f
# (standard lerp; the animation class itself is not traced).
BG_ANIM_MS = 150.0


def background_anim(t_ms):
    """(BlendFactor, ImageX, ImageY) t_ms after the focused application changed."""
    t = min(max(t_ms / BG_ANIM_MS, 0.0), 1.0)
    ease = math.sin(t * math.pi / 2)
    return 1.0 - t, -20.0 + 20.0 * ease, -15.0 + 15.0 * ease


def background(left_id="1700f5fa", old_id=None, blend=0.0, image_x=0.0, image_y=0.0):
    """fx_background_left / fx_background_right with BlendFactor 0 (premultiplied images):
    left quad 800x480 at world x -280 (screen -40..760), right quad 560x480 at x 400
    (screen 760..1320); colour = horizon * (1 - a) + lineament.
    During a change (BlendFactor > 0) the left quad is BackgroundLeftBlend, fx_background_left_blend:
    tex1 = BackgroundLeftImage1 (the new lineament) sampled at uv - (ImageX, ImageY) / 1360 and scaled
    by 1 - BlendFactor, tex2 = BackgroundLeftImage2 (the old one) scaled by BlendFactor;
    blend(dest, src) = dest.rgb * (1 - src.a) + src.rgb, horizon first, then new, then old."""
    from PIL import Image
    cat = ROOT / "nbt_src/catalog/img"
    # background2d BackgroundHorizonImage: 100% of the 1360x480 target, unscaled, left-bottom
    horizon = Image.new("RGBA", (1360, 480), (0, 0, 0, 255))
    hz = Image.open(cat / f"{BG_HORIZON}.png").convert("RGBA")
    horizon.paste(hz, (0, 480 - hz.height))
    left = Image.open(cat / f"{left_id}.png").convert("RGBA")
    right = Image.open(cat / f"{BG_RIGHT}.png").convert("RGBA")
    out = Image.new("RGBA", (1280, 480), (0, 0, 0, 255))
    hp, lp, rp = horizon.load(), left.load(), right.load()
    op = out.load()
    blending = blend > 0
    if blending:
        old_p = Image.open(cat / f"{old_id}.png").convert("RGBA").load()
        tex1 = R.Tex(left.width, left.height, left.tobytes())
        du, dv = -image_x / 1360.0, -image_y / 1360.0
    for y in range(480):
        for x in range(1280):
            hx = x + 40                      # screen x -> horizon target x (plane at -40)
            c0 = hp[hx, y]
            if hx < 800 and blending:
                c1 = tex1.sample((hx + 0.5) / left.width + du, (y + 0.5) / left.height + dv)
                c1 = [c * (1 - blend) for c in c1]
                c2 = [c / 255.0 * blend for c in old_p[hx, y]]
                r = [c0[k] / 255.0 * (1 - c1[3]) + c1[k] for k in range(3)]
                r = [r[k] * (1 - c2[3]) + c2[k] for k in range(3)]
                op[x, y] = tuple(min(255, int(v * 255 + 0.5)) for v in r) + (255,)
                continue
            if hx < 800:
                c1 = lp[hx, y]
            else:
                c1 = rp[hx - 800, y]
            a = c1[3] / 255.0
            op[x, y] = tuple(min(255, int(c0[k] * (1 - a) + c1[k] + 0.5)) for k in range(3)) + (255,)
    return out


# ---- curved panel (panel.nfx "curved_panel", fx_curved_panel) ------------------------------

def fs_curved_panel(a, tx, op):
    s, t = a
    t = 2 * t if t <= 0.5 else 2 * (1 - t)          # mirrored repeat (vertex shader)
    c = tx[0].sample(s, t)
    fade = op[0]
    # basic = color * (PanelColor*fade, fade); content (list text, oparam1) is drawn separately
    return [c[0] * op[6] * fade, c[1] * op[6] * fade, c[2] * op[6] * fade, c[3] * fade]


TILT = None                     # (x, inwards, degrees) of anim_panel_001 while a panel is not at rest in front; None: x -310, straight


def _world(x, y):
    """Panel-local (x, inwards) -> world x and distance: anim_panel_001 turns about its own vertical axis; at positive angles the
    right side goes inwards (scene track, nbt_scene.py)."""
    if TILT is None: return PANEL_X - 640 + x, 1600.0 + y
    tx, tz, deg = TILT
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return tx + x * c - y * s, 1600.0 + tz + x * s + y * c


def curved_panel(cv, panel_color=0.5, fade=1.0):
    objs, mats, texs = R.load(R.MESHES / "panels/panel.nfx")
    _panel_mesh(cv, objs["curved_panel"], texs, panel_color, fade)
    _panel_mesh(cv, objs["curved_panel_hole"], texs, panel_color, fade, hole=HOLE)
    # Hole*Geometry: mould for the active controller size, fx_moulds_curved, fade 1, PanelColor
    m = objs[MOULD]
    verts = []
    for v in m["verts"]:
        x, y, z = v[0:3]
        wx, d = _world(x, y)
        verts.append((640 + wx * 1600.0 / d, 240 - z * 1600.0 / d, d, [v[3], 1 - v[4]]))
    draw_tris(cv, verts, fs_mould, [texs["tex_moulds_curved"]], (MOULD_FADE, 0, 0, 0, 0, 0.05, panel_color, 0))


# Hole fades (Big, Medium, Small). The mainmenutable3d transitions pair HoleBigObjectFade 1 with
# ControllerSize 180 and HoleSmallObjectFade 1 with ControllerSize 80 (TextureScale 0.2).
# Ring radii on screen: small 35, medium 63, big 80 px; the 180 px controller's outer edge is 79 px.
HOLE = (1.0, 0.0, 0.0)
MOULD = "curved_mould_center_big"
MOULD_FADE = 1.0                # oparam0 of its geometry: the fade of its hole


def fs_mould(a, tx, op):
    c = tx[0].sample(a[0], a[1])
    return [c[0] * op[6] * op[0], c[1] * op[6] * op[0], c[2] * op[6] * op[0], c[3] * op[0]]


def fs_panel_hole(a, tx, op):
    s, t, s1, t1 = a
    t = 2 * t if t <= 0.5 else 2 * (1 - t)
    c = tx[0].sample(s, t)
    m = tx[1].sample(s1, t1)
    cut = op[1] * m[0] + op[2] * m[1] + op[3] * m[2]
    al = max(0.0, c[3] - cut) * op[0]
    return [c[0] * op[7] * op[0], c[1] * op[7] * op[0], c[2] * op[7] * op[0], al]


def _panel_mesh(cv, m, texs, panel_color, fade, hole=None):
    # curved_panel_hole uses fx_curved_panel_hole; with HoleBig/Medium/SmallObjectFade = 0
    # (mainmenutable3d defaults) its mould cut-out alpha is 0, so it shades like the panel.
    verts = []
    for v in m["verts"]:
        x, y, z = v[0:3]
        wx, d = _world(x, y)                        # root_standard.panel at the panel origin
        verts.append((640 + wx * 1600.0 / d, 240 - z * 1600.0 / d, d,
                      [v[3], v[4]] + ([v[5], v[6]] if hole else [])))
    if hole:
        # fx_curved_panel_hole: alpha -= dot((Big, Medium, Small), mould_mask.rgb), uv set 1
        tx = [texs["tex_curved_panel"], texs["tex_curved_panel_mould_mask"]]
        op = (fade, hole[0], hole[1], hole[2], 0, 1, 2, panel_color)
        draw_tris(cv, verts, fs_panel_hole, tx, op, blend=1)
        return
    tx = [texs["tex_curved_panel"]]
    op = (fade, 0, 1, 2, 0, 0, panel_color, 1)     # PanelObjectFade, contentAlpha, falloff 1..2, PanelColor
    draw_tris(cv, verts, fs_curved_panel, tx, op, blend=1)


# ---- panel glow (selectiontable3d "PanelGlow": panel.nfx object panel_add_glow, fx_panel_glow) ----
# Attached like the panel (root_standard.panel, panelScale 1); oparam0 = PanelGlowObjectFade
# (default 1), oparam7 (glow shift) unbound = 0. Unranked, so it is drawn after everything else.

def fs_panel_glow(a, tx, op):
    # vertex: glow_coords = (1 - uv1) + (oparam7, 0), scaled by (3.5, 2.0)
    s = (1.0 - a[0] + op[7]) * 3.5
    t = (1.0 - a[1]) * 2.0
    g = tx[0].sample(s, t)
    # fragment: darkener = (gl_FragCoord.y / 880) / 4, gl_FragCoord.y from the bottom of the 480 viewport
    dark = ((480.0 - R.FRAG[1]) / 880.0) / 4.0
    return [op[0] * (g[0] - dark), op[0] * (g[1] - dark), op[0] * (g[2] - dark), op[0] * (g[3] - dark)]


def panel_glow(cv, fade=1.0, shift=0.0):
    objs, mats, texs = R.load(R.MESHES / "panels/panel.nfx")
    m = objs["panel_add_glow"]
    verts = []
    for v in m["verts"]:
        x, y, z = v[0:3]
        wx, d = _world(x, y)
        verts.append((640 + wx * 1600.0 / d, 240 - z * 1600.0 / d, d, [v[5], v[6]]))
    draw_tris(cv, verts, fs_panel_glow, [texs["tex_curved_panel_glow"]], (fade, 0, 0, 0, 0, 0, 0, shift), blend=1)


NO_LINES = ()         # rows without the line below them: the skin has none at the row with the focus
BAR_LESS = 0          # the skin has the bar's lower line on the separator, a pixel higher than NBT (nbt_skinpack.part_row)


def full_frame(out, row=5, left_bg="1700f5fc", ctrl_png=None, text=True, lines=True, bg=None):
    """Everything from NBT data except the list text (reference text layer, optional).
    bg: (old_left_id, BlendFactor, ImageX, ImageY) during a background change."""
    from PIL import Image
    cv = Canvas(background(left_bg, *bg) if bg else background(left_bg))
    curved_panel(cv)
    cb_objs, cb_mats, cb_tex = R.load(R.MESHES / "controller/cursor_background.nfx")
    _, _, cur_tex = R.load(R.MESHES / "controller/cursor.nfx")
    rect = (LIST_X, ROW_TOP + ROW_H * row, ROW_W, ROW_H - BAR_LESS)
    focus_bar(cv, rect, {"objs": cb_objs, "mats": cb_mats, "tex": cb_tex})
    if lines:
        link_and_lines(cv, rect, cur_tex["tex_cursor_link"])
    img = cv.image()
    if ctrl_png:
        c = offscreen(ctrl_png)
        img.alpha_composite(c, (int(PANEL_X + CTRL[0]) - 90, int(CTRL[1]) - 90))
    if text:
        img.alpha_composite(Image.open(ROOT / "nbt_src/nfx_tex/cursor_background/tex_text.png").convert("RGBA"))
    img.save(out)
    return img


# ---- 2D layer: title, list rows, striplines, controller icon --------------------------------

FONT = ROOT / "nbt_src/nbt/opt/hmi/data/ro/common/font/Frutiger.ttf"   # NBT font (identical to the EVO file)
STRIPLINE = "1700f82d"        # mainmenulistrow2d StriplineImage, 353x8, at row x 50, y -3
TITLE_ICON = "1700dd8d"
TITLE_BG = "1700f38e"
TITLE_X = 32                  # hmicoremainmenubmw.pba: titlemainmenu2d at (32, 0) 800x56 in panel content       # main menu title icon (hmicoremainmenubmw.pba)
# main-menu entries: (label, background left lineament = app vtable slot 14, controller icon = slot 17)
# from the NBT HMI classes (HmiMain3D RTTI), in the NBT main-menu order
MENU_ENTRIES = [
    ("CD/Multimedia", "1700f5f9", "1700dd92"),   # CHmiMultimediaApplication
    ("Radio", "1700f5fb", "1700dd94"),           # CHmiRadioApplication
    ("Telefon", "1700f5fe", "1700dd97"),         # CHmiPhoneApplication
    ("Navigation", "1700f5fa", "1700dd93"),      # CHmiNaviApplication
    ("Office", "1700f5f6", "1700dd8e"),          # CHmiPimApplication
    ("BMW Dienste", "1700f5fc", "1700dd95"),     # CHmiOnlineApplication
    ("Fahrzeuginfo", "1700f5f8", "1700dd91"),    # CHmiVehicleApplication
    ("Einstellungen", "1700f5fd", "1700dd96"),   # CHmiSettingsApplication
]
LIST_X, ROW_TOP, ROW_H, ROW_W = 146, 70, 50, 702   # + mainmenulistrow2d default 702x50   # hmicoremainmenubmw.pba main list block (70, 146, 0, 50, 0)
# panel content -> screen: x = PANEL_X + content x (curved_panel uv1*1280 == local x), y = content y
# controller view "icon" element colour = hash 0x735fc401 = COLOR_WHITE (252,252,252)
# (the "Pfuschel" mock-up shows ~172, but the data says COLOR_WHITE)
ICON_COLOUR = (252, 252, 252)
ROW_TEXT = (252, 252, 252)    # mainmenulistrow2d: hmi_fadeColor(COLOR_WHITE ...) = COLOR_WHITE


def _mask_image(img_id, color):
    """NBT icons are luminance masks (opaque, white on black): colour * luminance as alpha."""
    from PIL import Image
    L = Image.open(ROOT / f"nbt_src/catalog/img/{img_id}.png").convert("RGB").convert("L")
    out = Image.new("RGBA", L.size, color + (0,))
    out.putalpha(L)
    return out


# ---- NBT text placement (HmiMain3D 0x8a8d152 + 0x8a8c438 / 0x8a8c474, y-up internally) ------
def _font_bbox_h(size):
    """Cascade line height default: max over the font chain of (bbox.yMax - bbox.yMin)*size/upem
    (CHmiFreetypeGlyphRenderer ctor 0x8ae7c2a, CHmiCascadingFontRenderer 0x8a8f733; Jetfont adds size,
    which never exceeds this for Latin text). Frutiger: (900 + 341) * size // 1000."""
    import struct as _s
    f = FONT.read_bytes()
    n, = _s.unpack_from(">H", f, 4)
    tabs = {f[12 + 16 * i:16 + 16 * i].decode(): _s.unpack_from(">I", f, 20 + 16 * i)[0] for i in range(n)}
    upem, = _s.unpack_from(">H", f, tabs["head"] + 18)
    _, ymin, _, ymax = _s.unpack_from(">hhhh", f, tabs["head"] + 36)
    return (ymax - ymin) * size // upem


def _cdiv(a, b):
    return int(a / b)            # C integer division (truncates toward zero)


def nbt_text(img, text, size, rect, halign="left", valign="middle", colour=(252, 252, 252), line_height=None):
    """rect = (x, y, w, h) in screen px (y down). Baseline above the rect bottom =
    2*size/7 + vertical offset; offset: bottom 0, middle (h - L)/2, top h - L (L = line height,
    view field 59, else the font bbox height). Horizontal: left 0, middle (w - len)/2, right w - len.
    Glyphs and pen steps: tools/nbt_glyphs.py (FreeType as in CHmiFreetypeGlyphRenderer)."""
    L = line_height or _font_bbox_h(size)
    x, y, w, h = rect
    off = {"bottom": 0, "middle": _cdiv(h - L, 2), "top": h - L}[valign]
    base = y + h - (2 * size // 7 + off)
    tw = G.layout(text, size)[1]
    dx = {"left": 0, "middle": _cdiv(w - tw, 2), "right": w - tw}[halign]
    G.draw(img, text, size, x + dx, base, colour)


def text_layer(img, labels, title="Hauptmenü"):
    from PIL import Image
    row_x = PANEL_X + LIST_X
    strip = Image.open(ROOT / f"nbt_src/catalog/img/{STRIPLINE}.png").convert("RGBA")
    for k, label in enumerate(labels):
        top = ROW_TOP + ROW_H * k
        # StriplineImage x 50, y -3, 353x8, left-bottom, y up: image spans row bottom +3 .. -5
        if k not in NO_LINES: img.alpha_composite(strip, (row_x + 50, top + ROW_H + 3 - strip.height))
        nbt_text(img, label, 36, (row_x + 70, top, ROW_W - 70, ROW_H), "left", "middle", ROW_TEXT)
    # title background: CHmiHomeApplication puts 0x1700f38e (white glow) into the title model
    # (HmiMain3D 0x81a342e), replacing the empty view default 0x1700f38f. Position fitted on the
    # BMW reference frame: glow band width 246 vs 252 px, bright line right end at x 623 in both.
    glow = Image.open(ROOT / f"nbt_src/catalog/img/{TITLE_BG}.png").convert("RGBA")
    tx = PANEL_X + TITLE_X
    # title grid: rows 18 | 38, columns 98 | fill. Images are unscaled; with no alignment given
    # the HMI uses left-bottom (string->enum lookups at HmiMain3D 0x8a8b869 / 0x8a8b8d3, default 5 / 0)
    img.alpha_composite(glow, (tx, 56 - glow.height))                     # ImageBackground, cells 0,0 span 2x2
    icon = _mask_image(TITLE_ICON, (255, 255, 255))
    # grid rows counted from the bottom (y up): row 0 = 0..18 from the bottom, row 1 = 18..56;
    # element y offsets are y up (negative = down)
    img.alpha_composite(icon, (tx, 56 - 18 + 10 - icon.height))          # IconTitle row 1, left-bottom, y -10
    nbt_text(img, title, 32, (tx + 98, 9, 800 - 98, 38), "left", "middle", ROW_TEXT)   # TextTitle row 1, col 1, y -9


def controller_icon(img, icon_id):
    icon = _mask_image(icon_id, ICON_COLOUR)
    cx, cy = int(PANEL_X + CTRL[0]), int(CTRL[1])
    img.alpha_composite(icon, (cx - icon.width // 2, cy - icon.height // 2))


def main_menu(out, row=5, ctrl_png=None, labels=None, status=None, transition=None):
    """Full main-menu frame from NBT data only. transition = (old_row, ms since the focus moved):
    only the background animates (background2d); the bar, link, controller rotation and icon
    take the new row at once (no interpolation of the cursor rect or ControllerRotation was found)."""
    labels = labels or [e[0] for e in MENU_ENTRIES]
    _, left_bg, icon_id = MENU_ENTRIES[row]
    # Draw order (mainmenutable3d): ranked elements first (TableGeometry/holes, rank 0/1: panel with
    # its content), then the unranked elements in reverse list order: CursorBackground (bar),
    # CursorBackgroundShadow (content redrawn inside the focus rect with a dark halo), Cursor (link and
    # lines, so the cursor's bottom line covers the row separator), ControllerOffscreen (controller over
    # the link start). Matches the real-car photo: halo, then the cursor line, no separator visible.
    from PIL import Image
    bg = None
    if transition is not None and transition[1] < BG_ANIM_MS:
        b, ix, iy = background_anim(transition[1])
        bg = (MENU_ENTRIES[transition[0]][1], b, ix, iy)
    img = full_frame(out, row, left_bg, None, text=False, lines=False, bg=bg)
    txt = Image.new("RGBA", img.size, (0, 0, 0, 0))
    text_layer(txt, labels)
    status_bar(txt, **(status or {}))
    rect = (LIST_X, ROW_TOP + ROW_H * row, ROW_W, ROW_H)
    img.alpha_composite(font_shadow(render_target(txt), rect))
    # inside the focus rect the content lies below the bar; what is seen of it there is what this pass draws again
    txt.paste((0, 0, 0, 0), (int(PANEL_X + CURSOR_ABS_X), int(rect[1]), int(PANEL_X + rect[0] + rect[2]), int(rect[1] + rect[3])))
    img.alpha_composite(txt)
    cv = Canvas(img)
    _, _, cur_tex = R.load(R.MESHES / "controller/cursor.nfx")
    link_and_lines(cv, (*rect[:3], ROW_H - BAR_LESS), cur_tex["tex_cursor_link"])
    img = cv.image()
    if ctrl_png:
        c = offscreen(ctrl_png)
        img.alpha_composite(c, (int(PANEL_X + CTRL[0]) - 90, int(CTRL[1]) - 90))
    controller_icon(img, icon_id)
    img.save(out)
    return img


def controller_rotation(row):
    """ControllerRotation for the main menu (ControllerType 0/1), from the BMW C++ port of the script,
    cppscript_common::hmi_controller_updateCursor (HmiMain3D 0x80786ba..0x8078761; property 0x40d =
    1037 ControllerRotation): angle = acos(vx / |v|) between +x and v = (bottom-left of the focus rect)
    - (controller centre), negated when vy < 0; ControllerRotation = angle / (-pi) * 180 = -angle.
    (The +90 in bmwi/script/hmi_controller.lua is the BMW i script, not used by the BMW HMI.)
    The value goes unchanged through hmi_selectRotation into field 49 (rotation about y)."""
    vx = CURSOR_ABS_X - CTRL[0]
    vy = ROW_TOP + ROW_H * row + ROW_H - CTRL[1]
    ang = math.degrees(math.acos(vx / math.hypot(vx, vy)))
    return -(ang if vy >= 0 else -ang)


def offscreen(ctrl_png):
    """ControllerOffscreen: the controller render target shown on pixelProjection_texScale.nfx.
    The quad has v = 0 at z = +0.5 (screen top after the RootNode -90 deg x rotation), and a GL
    texture starts with the bottom framebuffer row, so the target appears flipped vertically.
    fx_renderTarget samples the central TextureScale part: crop 180 of 400 px."""
    from PIL import Image, ImageOps
    return ImageOps.flip(Image.open(ctrl_png).convert("RGBA")).crop((110, 110, 290, 290))


def main_menu_row(out, row, labels=None, status=None):
    ctrl = ROOT / f"nbt_src/render/ctrl_row{row}.png"
    R.render_controller(str(ctrl), controller_rotation(row))
    return main_menu(out, row, str(ctrl), labels, status)


def render_target(txt):
    """The content as it is in NBT's render target, drawn over transparent black: colour times coverage. font_shadow takes its colour from there
    with an alpha of its own, up to 1 at the letters: with the plain white of a half covered pixel every edge became solid white (cic-m-info 0.4.8 in
    the car, core 0.7.1 in the lab: jagged text in the focused row)."""
    from PIL import Image, ImageChops
    r, g, b, a = txt.split()
    return Image.merge("RGBA", [ImageChops.multiply(c, a) for c in (r, g, b)] + [a])


def font_shadow(txt, rect):
    """CursorBackgroundShadow (cursor_font.nfx, fx_renderTarget, oparam0 0.5) over the focus rect:
    rgb = text rgb, alpha = (a + 4 axis samples at 2.5 px + 3 diagonal at 1.25 px + 1/9 of the 4th) * 0.5."""
    from PIL import Image
    W, H = txt.size
    A = txt.getchannel("A").load()
    P = txt.load()
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    o = out.load()
    rx, ry, rw, rh = rect
    rw += rx - CURSOR_ABS_X
    x0 = int(PANEL_X + CURSOR_ABS_X)

    def t(xi, yi):
        return A[xi, yi] / 255.0 if 0 <= xi < W and 0 <= yi < H else 0.0

    def a(x, y):
        # texture2D on the text render target, linear filter (GL_LINEAR, as for the NFX textures;
        # the render-target filter itself is not traced): sample point = pixel centre + offset
        fx, fy = x + 0.5 - 0.5, y + 0.5 - 0.5
        x0, y0 = math.floor(fx), math.floor(fy)
        ax, ay = fx - x0, fy - y0
        return ((1 - ax) * (1 - ay) * t(x0, y0) + ax * (1 - ay) * t(x0 + 1, y0)
                + (1 - ax) * ay * t(x0, y0 + 1) + ax * ay * t(x0 + 1, y0 + 1))
    for y in range(int(ry), int(ry + rh)):
        for x in range(x0, min(W, int(x0 + rw))):
            sh = (a(x, y) + a(x + 2.5, y) + a(x, y + 2.5) + a(x - 2.5, y) + a(x, y - 2.5)
                  + a(x + 1.25, y + 1.25) + a(x - 1.25, y - 1.25) + a(x - 1.25, y + 1.25)
                  + a(x + 1.25, y - 1.25) / 9.0) * 0.5
            if sh > 0:
                r, g, b, _ = P[x, y]
                o[x, y] = (r, g, b, int(min(1.0, sh) * 255))
    return out


# ---- status bar (statusbartable3d: 1280x60 plane at the top; hmicorestatusbar.pba) ---------

FONT_SCALE = 1.0   # FT_Set_Char_Size(face, 0, size*64, 72, 72) in HmiMain3D 0x8ae6e31: view size = em px
STATUS_WHITE = (172, 172, 172)   # COLOR_TEXT_STATUSBAR_WHITE (labelclock2d TextColor hash 1793291969)
CLOCK_X, PHONE_X, ENT_X = 419, 576, 652   # hmicorestatusbar.pba label positions (h 51)


# status bar plane: anim_statusbar_001 x -640 in the main state -> its 1280x60 content is screen x 0..1280, y 0..60


def _text_cell(img, text, x0, x1, align, colour, y0=0, h=51, line_height=None):
    nbt_text(img, text, 32, (x0, y0, x1 - x0, h), align, "middle", colour, line_height)


STATUS_BG = "1700f577"   # BID_L6_BACKGROUND_STATUS_ALL (images.db entry key = CRC32 of the BID name)


def status_back(img):
    from PIL import Image
    # statusbartable3d "background": x 678, y 0, 452x60, unscaled, left-bottom, COLOR_WHITE
    bg = Image.open(ROOT / f"nbt_src/catalog/img/{STATUS_BG}.png").convert("RGBA")
    bg = bg.crop((0, 0, 452, 60))                      # element is 452 wide; the image is 602
    r, g, b, a = bg.split()
    bg = Image.merge("RGBA", [c.point(lambda v: v * 252 // 255) for c in (r, g, b)] + [a])
    img.alpha_composite(bg, (678, 60 - bg.height))


def status_bar(img, hours="20", minutes="37", ampm="", source="", service=""):
    status_back(img)
    # labelclock2d grid: OffsetX 333 | Hours 51 right | Separator 8 middle | Minute 38 left | 10 | AmPm 44 left
    x = CLOCK_X + 333
    _text_cell(img, hours, x, x + 51, "right", STATUS_WHITE, line_height=44)   # labelclock2d field 59 = 44
    _text_cell(img, ":", x + 51, x + 59, "middle", STATUS_WHITE, line_height=44)
    _text_cell(img, minutes, x + 59, x + 97, "left", STATUS_WHITE, line_height=44)
    if ampm:
        _text_cell(img, ampm, x + 107, x + 151, "left", STATUS_WHITE, line_height=44)
    # labelstatusentertainment2d grid: OffsetX 333 | icon 42 (0 when no icon) | text 153 | service 44
    x = ENT_X + 333
    if source:
        _text_cell(img, source, x, x + 153, "left", STATUS_WHITE, line_height=44)   # SourceText field 59 = 44
    if service:
        _text_cell(img, service, x + 153, x + 197, "left", STATUS_WHITE)


# ---- submenus: selectiontable3d + title2d + stripline2d at the CIC's places -------------------
# What an application gives its screens, from its class in HmiMain3D: slot 14 lineament, slot 15 AppColor, slot 16
# AppColorInactive, slot 23 all of them. CHmiHomeApplication 0x81a39b6 asks slot 23 of the application that comes to the front
# and stores the values under the keys (names built at 0x8a8b4d0): AppColor, AppColorInactive, AppTitleBackgroundImage,
# AppPillIconHF / AF / OT, AppTitleIconHF / AF / OT. title2d takes IconColor and TextColor from AppColor and shows its
# ImageBackground = AppTitleBackgroundImage in the states 8..15 (bit 3 = active) only; BaseDisabledColor is an inactive one's.
COLOR_APP = {"NAVIGATION": (108, 224, 152), "MULTIMEDIA": (252, 212, 162), "PIM": (96, 188, 252), "SETTINGS": (164, 172, 180)}
COLOR_APP_INACTIVE = (174, 174, 174)            # COLOR_APP_INACTIVE_*: the same for all four
APPS = {    # lineament, colour, title glow, pill icons HF AF OT, title icons HF AF OT
    "multimedia": ("1700f5f9", "MULTIMEDIA", "1700f396", "1700de77", "1700dfe7", "1700dd03", "1700de8e", "1700dff1", "1700dd09"),  # 0x8424556
    "radio":      ("1700f5fb", "MULTIMEDIA", "1700f396", "1700de80", "1700dfe9", "1700dd03", "1700de91", "1700dff8", "1700dd0b"),  # 0x875b9de
    "phone":      ("1700f5fe", "PIM",        "1700f390", "1700de88", "1700dfec", "1700dcfd", "1700de96", "1700dffd", "1700dd0f"),  # 0x8663e44
    "navi":       ("1700f5fa", "NAVIGATION", "1700f392", "1700de7d", "1700dfe8", "1700dcff", "1700de90", "1700dff5", "1700dd0a"),  # 0x84ebce4
    "pim":        ("1700f5f6", "PIM",        "1700f390", "1700de71", "1700dfe5", "1700dcfd", "1700de8a", "1700dfed", "1700dd07"),  # 0x86b613c
    "online":     ("1700f5fc", "PIM",        "1700f390", "1700de83", "1700dfea", "1700dcfd", "1700de93", "1700dff9", "1700dd0c"),  # 0x85fa71c
    "vehicle":    ("1700f5f8", "SETTINGS",   "1700f394", "1700de74", "1700dfe6", "1700dd01", "1700de8c", "1700dfee", "1700dd08"),  # 0x8867904
    "settings":   ("1700f5fd", "SETTINGS",   "1700f394", "1700de85", "1700dfeb", "1700dd01", "1700de94", "1700dffa", "1700dd0d"),  # 0x87c0ada
}
# stripline2d ImageL, ImageM, ImageR: its default (states 0..7), and states 12..15 (bit 3 active, bit 2 enabled). The CIC's own
# CPeerL6Separator (paint 0x8a30e74) has the same numbers, 0x1000e026..28 and, on the panel in front, 0x1000e023..25.
STRIPLINES = ("1700e026", "1700e027", "1700e028")
STRIPLINES_ACTIVE = ("1700e023", "1700e024", "1700e025")
# The CIC's places (PC lab, its own CPrcL6VLayoutManager and paint): rows at x 148, y 70 + 58 k, 678 wide; its cursor frame covers
# y + 1 .. y + 51 of a row, separators y - 6. NBT's bar is 51 px high for one 50 px row, so it fits the CIC's frame unscaled.
CIC_ROW_X, CIC_ROW_Y, CIC_ROW_W, CIC_ROW_H = 148, 70, 678, 58
# The transitions of five table views (bmw/view/views.pbvs, field 8) go from ControllerSize 150, HoleMedium 1 to 80, HoleSmall 1, as
# those of mainmenutable3d from 180, HoleBig 1: the size of the controller decides, and the medium ring (63 px) fits the one of 150.
SUB_MOULD = ((0.0, 1.0, 0.0), "curved_mould_center_medium")
# controller3d, controllerRenderTarget (400 x 400, shown 1:1): arrows 12 x 14 centred at (175, 50 %) and (225, 50 %); ControllerType 0
# (selectiontable3d) shows them when the application can go there, and never an icon (hmi_controller 0x8070462, case 0: icon 0).
SUB_ARROWS = (("1700e2ee", 175), ("1700e2ef", 225))    # BID_L6_ARROW_A_L, BID_L6_ARROW_A_R
# formbutton2d: background of a button in the row with the focus (states 13, 15: active, enabled, focused) and of all others.
FORM_FOCUSED = ("1700e2a5", "1700e2a6", "1700e2a7")
FORM_DEFAULT = ("1700e2a8", "1700e2a9", "1700e2aa")
SUB_CTRL = 150                                  # selectiontable3d ControllerSize; TextureScale 0.375 of the 400 px target


def cic_rect(y, x=CIC_ROW_X, w=CIC_ROW_W):
    """NBT's focus rectangle for the CIC row whose window starts at y."""
    return (x, y + 2, w, 50)


def sub_rotation(rect):
    """controller_rotation for a focus rectangle; CursorAbsoluteX is 0 here, so its own x counts."""
    vx, vy = rect[0] - CTRL[0], rect[1] + rect[3] - CTRL[1]
    ang = math.degrees(math.acos(vx / math.hypot(vx, vy)))
    return -(ang if vy >= 0 else -ang)


# The page before stays behind: transition 0x100D -> 0x1004 of mainmenutable3d and table3d ends at frame 310 of anim_panel_001 with
# HoleSmall 1, PanelObjectFade 1, contentAlpha 0. Its small pill (80 px) lies below the controller of the panel in front.
BEHIND = (-350.0, 120.0, 27.0)
SMALL_MOULD = ((0.0, 0.0, 1.0), "curved_mould_center_small")
# splitscreentable3d without the focus (state 0x100C): HoleSmallObjectFade 0.5, no controller; with it (0x100D) as SUB_MOULD
SPLIT_MOULD = ((0.0, 0.0, 0.5), "curved_mould_center_small", 0.5)


def panel_behind(cv):
    global HOLE, MOULD, TILT
    keep = HOLE, MOULD, TILT
    (HOLE, MOULD), TILT = SMALL_MOULD, BEHIND
    try: curved_panel(cv)
    finally: HOLE, MOULD, TILT = keep


def sub_panel(app, active=True):
    """Background of the application with the panel; selectiontable3d at rest (state 0x100C) with the ring for its controller."""
    global HOLE, MOULD
    keep = HOLE, MOULD
    HOLE, MOULD = SUB_MOULD
    try:
        cv = Canvas(background(APPS[app][0]))
        panel_behind(cv)
        curved_panel(cv)
        img = cv.image()
    finally:
        HOLE, MOULD = keep
    if active: sub_title(img, app)
    status_back(img)                            # as on the main menu: the CIC paints its clock and signs on it
    return img


SUB_ICON = True                                 # False: the CIC paints its own title icon (the same picture), only the glow is ours


def sub_title(img, app, icon=None):
    """title2d of the active panel: glow and icon at titlemainmenu2d's places (same grids), the icon in AppColor."""
    from PIL import Image
    tx = PANEL_X + TITLE_X
    glow = Image.open(ROOT / f"nbt_src/catalog/img/{APPS[app][2]}.png").convert("RGBA")
    img.alpha_composite(glow, (tx, 56 - glow.height))
    if not SUB_ICON: return img
    ic = _mask_image(icon or APPS[app][6], COLOR_APP[APPS[app][1]])
    img.alpha_composite(ic, (tx, 56 - 18 + 10 - ic.height))
    return img


def sub_bar(img, rect):
    global CURSOR_ABS_X
    keep, CURSOR_ABS_X = CURSOR_ABS_X, 0.0
    try:
        objs, mats, tex = R.load(R.MESHES / "controller/cursor_background.nfx")
        cv = Canvas(img)
        focus_bar(cv, rect, {"objs": objs, "mats": mats, "tex": tex})
        return cv.image()
    finally:
        CURSOR_ABS_X = keep


def sub_lines(img, rect):
    """The lines above and below the bar, and the link."""
    global CURSOR_ABS_X
    keep, CURSOR_ABS_X = CURSOR_ABS_X, 0.0
    try:
        _, _, cur = R.load(R.MESHES / "controller/cursor.nfx")
        cv = Canvas(img)
        link_and_lines(cv, rect, cur["tex_cursor_link"])
        return cv.image()
    finally:
        CURSOR_ABS_X = keep


def sub_controller(img, ctrl_png):
    from PIL import Image, ImageOps
    a = (400 - SUB_CTRL) // 2
    c = ImageOps.flip(Image.open(ctrl_png).convert("RGBA")).crop((a, a, a + SUB_CTRL, a + SUB_CTRL))
    img.alpha_composite(c, (int(PANEL_X + CTRL[0]) - SUB_CTRL // 2, int(CTRL[1]) - SUB_CTRL // 2))
    return img


# The first list of an application stays in sight, turned, at the left of the next one: selectiontable3d, transition 0x100D -> 0x100C, frame
# 1130 of anim_panel_001 (nbt_as_scene.ssf); HoleSmall 1, contentAlpha 1, its contents fade out over panel x 371..550 (tex_step). It has no
# controller, but the small pill with the icon of its application (AppPillIconAF).
LEFT_PAGE = (-710.5, 223.9, 56.0)
PILL_PX = 80                                    # ControllerSize; TextureScale 0.2: one pixel of the target is one of the screen


MENU_PILL_ICON = "1700dd81"                     # AppPillIconMenu: CHmiHomeApplication::init 0x81a59d2, mainmenutable3d PillIcon


def sub_pill(img, icon):
    """The pill where the controller would be. Its icon: controller3d "PillIconTarget", 57 x 51 at 0.5, 0.5 from the middle,
    pixelProjection_luminance: colour = 0.4 r, alpha = r a. icon: of APPS, 4 AppPillIconAF, of a list; 5 AppPillIconOT, of the options menu."""
    from PIL import Image, ImageOps
    p = ROOT / "nbt_src/render/sub_pill.png"
    if not p.exists(): R.render_controller(str(p), 0, objects=R.PILL)
    a = (400 - PILL_PX) // 2
    c = ImageOps.flip(Image.open(p).convert("RGBA")).crop((a, a, a + PILL_PX, a + PILL_PX))
    if icon:
        icon = Image.open(ROOT / f"nbt_src/catalog/img/{icon}.png").convert("RGBA")
        px = [(round(.4 * r), round(.4 * r), round(.4 * r), r * k // 255) for r, _, _, k in icon.getdata()]
        icon.putdata(px)
        c.alpha_composite(icon, (12, 15))
    img.alpha_composite(c, (int(PANEL_X + CTRL[0]) - PILL_PX // 2, int(CTRL[1]) - PILL_PX // 2))
    return img


# The line between the main menu or a list and the split screen: splitscreentable3d and splitscreenlayertable3d, elements PanelRoot straight_panel, PanelHoleRoot
# straight_panel_hole, HoleSmallRoot straight_mould_bottom_pill; PanelColor 0.5, HoleSmallObjectFade 0.5 without the focus. The camera of all panels.
# Its ball: ControllerType 5, HmiMain3D 0x80704b1 case 5: GlobalPill = pill_splitscreen, without an icon; ControllerPositionY 443, on the line.
SPLIT_LINE, SPLIT_BALL_Y, SPLIT_BALL = 837, 443, 50    # x: the CIC's own line (its pictures da04..da07, d9f9 in a window at 700)


def split_panel(img, x=SPLIT_LINE, ball=True):
    objs, _, tex = R.load(R.MESHES / "panels/panel.nfx")
    fade = 0.5
    def points(name, uv):
        out = []
        for v in objs[name]["verts"]:
            d = 1600.0 + v[1]
            out.append((640 + (x - 640 + v[0]) * 1600 / d, 240 - v[2] * 1600 / d, d, uv(v)))
        return out
    cv = Canvas(img)
    draw_tris(cv, points("straight_panel", lambda v: [v[3], v[4]]), fs_curved_panel, [tex["tex_straight_panel"]], (1, 0, 0, 0, 0, 0, .5, 0), blend=1)
    draw_tris(cv, points("straight_panel_hole", lambda v: [v[3], v[4], v[5], v[6]]), fs_panel_hole,
              [tex["tex_straight_panel"], tex["tex_straight_panel_mould_mask"]], (1, 0, fade, 0, 0, 0, 0, .5), blend=1)
    draw_tris(cv, points("straight_mould_bottom_pill", lambda v: [v[3], 1 - v[4]]), fs_mould, [tex["tex_moulds_straight"]], (fade, 0, 0, 0, 0, 0, .5, 0), blend=1)
    img = cv.image()
    return split_ball(img, x) if ball else img


def split_glow(img, x=SPLIT_LINE):
    """titlesplitscreen2d without the focus (states 4..7): ImageBackground 0x1700f38e, 78 to the left of the page, which begins at the line; hmi_fadeColor with
    FadeValue 0 = InactiveColorInternal = BaseInactiveColor of splitscreentable3d, COLOR_TEXT_INACTIVE_SPLITSCREEN (160)."""
    from PIL import Image
    r, g, b, a = Image.open(ROOT / f"nbt_src/catalog/img/{TITLE_BG}.png").convert("RGBA").split()
    glow = Image.merge("RGBA", [c.point(lambda v: v * 160 // 255) for c in (r, g, b)] + [a])
    glow = glow.crop((78, 0, *glow.size))
    img.alpha_composite(glow, (x, 56 - glow.height))
    return img


def split_ball(img, x=SPLIT_LINE, y=SPLIT_BALL_Y):
    from PIL import Image, ImageOps
    p = ROOT / "nbt_src/render/split_ball.png"
    if not p.exists(): R.render_controller(str(p), 0, objects=R.SPLIT_PILL)
    a = (400 - SPLIT_BALL) // 2
    img.alpha_composite(ImageOps.flip(Image.open(p).convert("RGBA")).crop((a, a, a + SPLIT_BALL, a + SPLIT_BALL)), (x - SPLIT_BALL // 2, y - SPLIT_BALL // 2))
    return img

def sub_arrow(img, k):
    """k: 0 left, 1 right."""
    from PIL import Image
    im = Image.open(ROOT / f"nbt_src/catalog/img/{SUB_ARROWS[k][0]}.png").convert("RGBA")
    img.alpha_composite(im, (int(PANEL_X + CTRL[0]) - 200 + SUB_ARROWS[k][1] - im.width // 2, int(CTRL[1]) - im.height // 2))
    return img


def sub_cursor(img, rect, arrows=(1, 1), up=0):
    """Lines, link, controller and its arrows; up: the lines and the link so much higher."""
    ctrl = ROOT / ("nbt_src/render/sub_%s%d.png" % ("" if rect[0] == CIC_ROW_X else "%d_" % rect[0], rect[1] + rect[3]))
    if not ctrl.exists(): R.render_controller(str(ctrl), sub_rotation(rect), objects=R.STANDARD)
    img = sub_controller(sub_lines(img, (rect[0], rect[1] - up, *rect[2:])), ctrl)
    for k in 0, 1:
        if arrows[k]: sub_arrow(img, k)
    return img


def sub_separator(img, x, y, w, active=True):
    """stripline2d where the CIC has its separator: x and y of its window, the 8 px high pictures at its top as the CIC's own."""
    from PIL import Image
    a, m, b = (Image.open(ROOT / f"nbt_src/catalog/img/{i}.png").convert("RGBA") for i in (STRIPLINES_ACTIVE if active else STRIPLINES))
    strip = Image.new("RGBA", (w, 8))
    for i in range(32, w - 32, 32): strip.paste(m, (i, 0))
    strip.paste(a, (0, 0)); strip.paste(b, (w - 32, 0))
    img.alpha_composite(strip, (x, y))
    return img


def submenu(out, app, focus_y=70, w=CIC_ROW_W):
    """The picture under and over the CIC's own texts and icons."""
    img = sub_cursor(sub_bar(sub_panel(app), cic_rect(focus_y, w=w)), cic_rect(focus_y, w=w))
    img.save(out)
    return img
