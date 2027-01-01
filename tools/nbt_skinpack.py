#!/usr/bin/env python3
"""Build the picture pack of the in-place NBT skin (plugin/nbt): everything that does not depend on a text.

The pack goes to nbt_src/pack/ (gitignored).

The CPU of the CIC should only add what changes, so the pack holds, all taken from the proven reference tools/nbt_frame.py:
  HORIZON  760x480  the same without the panel: under a lineament the picture is ((horizon + lineament) + panel)
  PANEL    760x480  the panel as an overlay
  RIGHT    520x480  screen x 760..1279, the same for every menu item
  sprites: lineament per application, focus bar / cursor lines / link + controller per row, icon per application,
           stripline, title background + icon
  fonts 36 and 32, the CIC text ids of the menu items.
Submenus: SUB_HOLE the panel overlay where the ring of the smaller controller makes it differ from PANEL (w | x << 16, h | y << 16); per focus of the
CIC (foci) the bar with its lines (678 wide) and the link with the controller; per application the title glow; the two arrows of the controller;
SUB_LINE: the separator, one line of 96 px (left end, tile, right end), colour NOT premultiplied, in front and behind (w = its first
line in the picture, h = lines, all the same).
SUB_FORM: the button with a background of its own, 140 px (left end 54, tile 32, right end 54), colour NOT premultiplied, all lines
with the focus, then all without (w = 140, h = lines of one).
PICTURES: icons, sliders, gauges for the CIC's own picture numbers (nbt_pictures.py).
SUB_TABLE: 8 x u32 colour RRGGBB00, u32 n, n x {u16 title icon id, u16 application}, sorted.
A pixel is a 32-bit word RRGGBBAA, the order of Carmine's video memory (car log of cic-m-info, 2026-12-22), colour
premultiplied by alpha. An overlay's alpha comes from drawing the reference once on black and once on white.

File (little endian): "NBS1", u32 size, u32 sum of the words from 16 on, u32 count; count x {u32 id, u32 offset, u32 w, u32 h}.
Sprite: i16 x, y; u16 w, h; u32 row[h + 1] (offsets in words from the sprite); a row is runs {u16 skip, u16 n, n pixels}.
Font: u32 glyphs, u32 pairs; glyph {u16 code, i16 left, i16 top, u16 w, u16 h, i16 advance, u32 offset}; pair {u32 left << 16
| right, i32 px}, both sorted; then the 8-bit masks.

  python tools/nbt_skinpack.py [OUT]
"""
import hashlib
import pickle
import struct
import sys
from multiprocessing import Pool
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nbt_frame as F    # noqa: E402
import nbt_glyphs as G   # noqa: E402
import nbt_pictures      # noqa: E402
import nbt_render as R   # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "nbt_src/pack/nbtskin.pak"
W, H, LEFT = 1280, 480, 760
HORIZON, PANEL, RIGHT, STRIP, TITLE, FONT_ROW, FONT_TITLE, MENU = 2, 3, 4, 5, 6, 7, 8, 9
LINEAMENT, BAR, LINES, LINK, ICON = 0x10, 0x20, 0x30, 0x40, 0x50        # + application or row
MENU_HUB = 0x60                                 # the main menu's controller for a movement, 128 of 152 pixels of the screen: + row, + 8 + application its icon
# submenus (nbt_frame.submenu, at the CIC's places)
SUB_HOLE, SUB_TABLE, SUB_STATUS, SUB_LINE, SUB_FORM, PICTURES = 10, 11, 12, 13, 14, 15
SUB_PUSH = 0xC0                                 # + 3 * (0 left, 1 right, 2 up, 3 down) + third of the way
PACK_MAX = 29 << 20                             # nbt_core.c
SPLIT_BOX = 376, 192, 128, 168                  # x, y, w, h; nbt_panel.c SMALL_*, from its x 336
SPLIT_HOLE = 0xB1                               # SUB_HOLE of a panel beside a list without the focus
WHOLE_HOLE = 0xB2                               # and of one without any (spellertable3d)
WHEEL_HUB, WHEEL_LIGHT, WHEEL_WEDGE, WHEEL_POINTER, WHEEL_SIZE = 0xB3, 0xB4, 0xB5, 0xB6, 226     # the wheel for letters, part_wheel
SUB_PRESS = 0xE0                                # the controller pressed: + row 0..6 of a list, + 8 + row of the main menu, part_press
SPLIT_PANEL, SPLIT_BALL = 0xBB, 0xBC          # the line beside a split screen and its ball, part_split
SPLIT_X, SPLIT_FINE, SPLIT_W = 816, 64, 128    # its first column; so many as they are, the others for the rest of the screen
MENU_GLOW, MENU_PILL, DIAL = 0x88, 0x89, 0x8A    # the title glow of the main menu, alone; the icon of its pill; places of the parts of a sport display
OPTION_STRIP = 0xB9                          # the options menu while it waits at the right, part_option
LEFT_HOLE, SUB_PILL, SUB_PILL_ICON = 0xB7, 0xB8, 0xD0               # the first list at the left of the next one: its hole, the pill, + application
LEFT_BOX = 376, 192, 96, 152                    # x, y, w, h
LEFT_ENDS, END_ROWS, ENDS = 0xBA, 83, 64        # curved_panel is 645 high: each of its ends, beyond the screen while it lies flat, in so many rows
LEFT_COLUMNS = [*range(336, 464), *range(472, 1280, 16)]        # nbt_left_line()
WHOLE_BOX = 336, 192, 168, 168                  # x, y, w, h: SMALL of nbt_panel.c
SUB_TOOLS, SUB_BEHIND = 0xA0, 0xB0             # the edge of the page before (nbt_frame.panel_behind)
SUB_GLOW, SUB_ARROW, SUB_BAR, SUB_LINK = 0x80, 0x90, 0x100, 0x140   # + application, + 0 left 1 right, + focus of foci()
NO_ROW, SUB_SPLIT = 7, 480                                            # left of the split: link and controller
CODES = [*range(0x20, 0x7F), *range(0xA0, 0x250), *range(0x384, 0x3CF), *range(0x400, 0x460), *range(0x490, 0x492),
         0x2013, 0x2014, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E, 0x2022, 0x2026, 0x20AC, 0x2122]
TITLE_TEXT = "Hauptmenü"


def image(path):
    from PIL import Image
    return Image.open(path).convert("RGBA")


def solid(v):
    from PIL import Image
    return Image.new("RGBA", (W, H), (v, v, v, 255))


def premultiplied(img):
    """(r, g, b, a) bytes, straight alpha -> premultiplied."""
    out = bytearray(img.convert("RGBA").tobytes())
    for i in range(0, len(out), 4):
        a = out[i + 3]
        if a != 255:
            for k in range(3): out[i + k] = (out[i + k] * a + 127) // 255
    return bytes(out)


def overlay(draw):
    """Premultiplied overlay of what draw(image) -> image puts over any picture."""
    b, w = draw(solid(0)).tobytes(), draw(solid(255)).tobytes()
    out = bytearray(b)
    for i in range(0, len(b), 4):
        d = [w[i + k] - b[i + k] for k in range(3)]
        out[i + 3] = 255 - (sum(d) + 1) // 3
        if max(d) - min(d) > 3: raise SystemExit("overlay: the colours do not fade alike")
        for k in range(3): out[i + k] = min(out[i + k], out[i + 3])              # rounding; more than its alpha would overflow
    return bytes(out)


def words(rgba):
    """RRGGBBAA words, little endian: bytes A B G R."""
    out = bytearray(len(rgba))
    out[0::4], out[1::4], out[2::4], out[3::4] = rgba[3::4], rgba[2::4], rgba[1::4], rgba[0::4]
    return bytes(out)


def crop(rgba, x, y, w, h, width=W):
    return b"".join(rgba[((y + r) * width + x) * 4:((y + r) * width + x + w) * 4] for r in range(h))


def sprite(rgba, x0=0, y0=0, w=W, h=H, box=None):
    """rgba (w x h, premultiplied) placed at x0, y0; box = (x1, y1, x2, y2) keeps only that part. Empty rows are cut."""
    d = words(rgba)
    x1, y1, x2, y2 = box or (0, 0, w, h)
    rows = []
    for y in range(y1, y2):
        px = [d[(y * w + x) * 4:(y * w + x) * 4 + 4] for x in range(x1, x2)]
        rows.append([i for i, p in enumerate(px) if p != b"\0\0\0\0"] and px)
    used = [i for i, r in enumerate(rows) if r]
    first, last = (used[0], used[-1] + 1) if used else (0, 0)
    left = min((next(i for i, p in enumerate(r) if any(p)) for r in rows if r), default=0)
    right = max((max(i for i, p in enumerate(r) if any(p)) + 1 for r in rows if r), default=0)
    body, at, base = b"", [], 2 + last - first + 1
    for r in rows[first:last]:
        at.append(base + len(body) // 4)
        if not r: continue
        r, i, end = r[left:right], 0, 0
        while i < len(r):
            if not any(r[i]): i += 1; continue
            j = i
            while j < len(r) and (any(r[j]) or any(any(p) for p in r[j:j + 3])): j += 1     # a gap costs a word
            while not any(r[j - 1]): j -= 1
            body += struct.pack("<HH", i - end, j - i) + b"".join(r[i:j])
            i = end = j
    at.append(base + len(body) // 4)
    head = struct.pack("<hhHH", x0 + x1 + left, y0 + y1 + first, right - left, last - first)
    return head + struct.pack("<%dI" % len(at), *at) + body


# ---- the parts, each made by the reference code ----

def part_left(_):
    """HORIZON, PANEL and RIGHT."""
    from PIL import Image
    black = Image.new("RGBA", (800, 480), (0, 0, 0, 0))
    empty = ROOT / "nbt_src/catalog/img/_empty.png"
    black.save(empty)
    try: hz = F.background("_empty")
    finally: empty.unlink()

    def panel(img):
        cv = F.Canvas(img)
        F.curved_panel(cv)
        return cv.image()
    full, pan = panel(hz).tobytes(), overlay(panel)
    return [(HORIZON, LEFT, H, words(crop(hz.tobytes(), 0, 0, LEFT, H))),
            (PANEL, LEFT, H, words(crop(pan, 0, 0, LEFT, H))), (RIGHT, W - LEFT, H, words(crop(full, LEFT, 0, W - LEFT, H)))]


def part_app(k):
    from PIL import Image
    _, left_bg, icon_id = F.MENU_ENTRIES[k]
    lin = image(ROOT / f"nbt_src/catalog/img/{left_bg}.png")                    # premultiplied already (nbt_frame.background)
    icon = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    F.controller_icon(icon, icon_id)
    return [(LINEAMENT + k, 0, 0, sprite(lin.tobytes(), -40, 0, lin.width, lin.height, (40, 0, 800, 480))),
            (ICON + k, 0, 0, sprite(premultiplied(icon)))]


BAR_LESS = 1


def part_row(row):
    # One less than NBT's: its white lines lie on rows 69 and 119 then, both half a pixel below the place of the separators (68, 69 and 118, 119), which the row with the focus does not have.
    rect = (F.LIST_X, F.ROW_TOP + F.ROW_H * row, F.ROW_W, F.ROW_H - BAR_LESS)
    objs, mats, tex = R.load(R.MESHES / "controller/cursor_background.nfx")
    _, _, cur = R.load(R.MESHES / "controller/cursor.nfx")

    def bar(img):
        cv = F.Canvas(img)
        F.focus_bar(cv, rect, {"objs": objs, "mats": mats, "tex": tex})
        return cv.image()

    def lines(img):
        cv = F.Canvas(img)
        F.link_and_lines(cv, rect, cur["tex_cursor_link"])
        return cv.image()

    def link(img):
        img = lines(img)
        img.alpha_composite(F.offscreen(str(ROOT / f"nbt_src/render/ctrl_row{row}.png")),
                            (int(F.PANEL_X + F.CTRL[0]) - 90, int(F.CTRL[1]) - 90))
        return img
    split = int(F.PANEL_X + F.CURSOR_ABS_X) + 8                                 # right of it only the two lines
    return [(BAR + row, 0, 0, sprite(overlay(bar))), (LINES + row, 0, 0, sprite(overlay(lines), box=(split, 0, W, H))),
            (LINK + row, 0, 0, sprite(overlay(link), box=(0, 0, split, H)))]


def part_misc(_):
    from PIL import Image
    cat = ROOT / "nbt_src/catalog/img"
    strip = image(cat / f"{F.STRIPLINE}.png")
    title = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    glow = image(cat / f"{F.TITLE_BG}.png")
    icon = F._mask_image(F.TITLE_ICON, (255, 255, 255))
    title.alpha_composite(glow, (F.PANEL_X + F.TITLE_X, 56 - glow.height))      # as nbt_frame.text_layer
    title.alpha_composite(icon, (F.PANEL_X + F.TITLE_X, 56 - 18 + 10 - icon.height))
    alone = Image.new("RGBA", (W, H), (0, 0, 0, 0)); alone.alpha_composite(glow, (F.PANEL_X + F.TITLE_X, 56 - glow.height))
    F.status_back(title)                                # the CIC paints its clock, source and signs on it
    status = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    F.status_back(status)
    def behind(img):
        cv = F.Canvas(img)
        F.panel_behind(cv)
        return cv.image()
    return [(SUB_BEHIND, 0, 0, sprite(overlay(behind), box=(312, 0, 824, H))), (SUB_STATUS, 0, 0, sprite(premultiplied(status))), (STRIP, 0, 0, sprite(premultiplied(strip), F.PANEL_X + F.LIST_X + 50, F.ROW_TOP + F.ROW_H + 3 - strip.height,
                                 strip.width, strip.height)),
            (TITLE, 0, 0, sprite(premultiplied(title))), (MENU_GLOW, 0, 0, sprite(premultiplied(alone))), (FONT_ROW, 36, 0, font(36)), (FONT_TITLE, 32, 0, font(32)),
            (MENU, 0, 0, menu())]


# Title icon of a CIC panel (0x1000xxxx, the same numbers as NBT's 0x1700xxxx) -> application, by the application whose NBT pages
# use it (count over app/*/*.pba) or whose class returns it (nbt_frame.APPS). Side view, night vision and parking (de5b..de5d)
# have the vehicle's lineament and colour in NBT (their classes: f5f8, COLOR_APP_SETTINGS).
SUB_TITLES = {0: (0xDE8E, 0xDFF1, 0xDD09), 1: (0xDE91, 0xDFF8, 0xDD0B), 2: (0xDE96, 0xDFFD, 0xDD0F), 3: (0xDE90, 0xDFF5, 0xDD0A),
              4: (0xDE8A, 0xDFED, 0xDD07), 5: (0xDE93, 0xDFF9, 0xDD0C), 6: (0xDE8C, 0xDFEE, 0xDFF3, 0xDD08, 0xDE5B, 0xDE5C, 0xDE5D),
              7: (0xDE8F, 0xDE94, 0xDFF4, 0xDFF7, 0xDFFA, 0xDFFB, 0xF2E7, 0xF2E8, 0xDD0D)}


def sub_table():
    rows = sorted((i, k) for k, ids in SUB_TITLES.items() for i in ids)
    colours = [F.COLOR_APP[a[1]] for a in F.APPS.values()]
    return b"".join(struct.pack("<I", r << 24 | g << 16 | b << 8) for r, g, b in colours) + struct.pack("<I", len(rows)) + b"".join(struct.pack("<HH", *r) for r in rows)


def part_sub(k):
    """What belongs to application k: title glow."""
    from PIL import Image
    a = list(F.APPS.values())[k]
    if a[0] != F.MENU_ENTRIES[k][1]: raise SystemExit("submenu %d: another lineament than its menu item" % k)
    out = []
    glow = image(ROOT / f"nbt_src/catalog/img/{a[2]}.png")
    out.append((SUB_GLOW + k, 0, 0, sprite(premultiplied(glow), F.PANEL_X + F.TITLE_X, 56 - glow.height, glow.width, glow.height)))
    return out


def part_sub_arrow(k):
    return [(SUB_ARROW + k, 0, 0, sprite(overlay(lambda img: F.sub_arrow(img, k))))]


def foci():
    """{NbtSub.row: (NBT's focus rectangle, has it a bar)}, the frames of the CIC (docs/CIC_HMI.md): lists of 7 rows (y 70 + 58 n) and of
    8 (68 + 50 n), frames two and three rows high (98 and 142, of one row 54: NBT's 50), toolbars at window x 148 and, in the
    owner's manual, 92. The link of a button of a toolbar goes to its corner (photo of a real NBT:
    docs/PROGRESS.md 2026-12-23); NBT moves the one with the focus 5 to the right (hmi_toolbarFocusOffset), ours stays (owner, 2026-12-26)."""
    x, w, t = F.CIC_ROW_X, F.CIC_ROW_W, F.CIC_ROW_X
    out = {n: ((x, 72 + 58 * n, w, 50), 1) for n in range(7)}
    out.update({16 + n: ((x, 70 + 50 * n, w, 50), 1) for n in range(8)})
    out.update({32 + n: ((x, 72 + 58 * n, w, 94), 1) for n in range(6)})
    out.update({40 + n: ((x, 72 + 58 * n, w, 138), 1) for n in range(5)})
    out.update({8 + n: ((t, 68 + 50 * n, 66, 50), 0) for n in range(8)})
    out.update({24 + n: ((t - 56, 68 + 50 * n, 66, 50), 0) for n in (0, 1, 6, 7)})      # between them is the controller
    out.update({48 + n: ((t, 70 + 58 * n, 66, 50), 0) for n in range(7)})
    return out


def part_sub_focus(f):
    """Bar, lines, link and controller of one of foci(); NO_ROW: the controller only (rotation 0)."""
    if f == NO_ROW:
        ctrl = ROOT / "nbt_src/render/sub_rest.png"
        if not ctrl.exists(): R.render_controller(str(ctrl), 0, objects=R.STANDARD)
        return [(SUB_LINK + f, 0, 0, sprite(overlay(lambda img: F.sub_controller(img, ctrl)), box=(0, 0, SUB_SPLIT, H)))]
    rect, bar = foci()[f]
    if not bar:                                         # without the lines above and below the button, which part_tools has
        # 1 higher: the lower line of the button's picture is its line 49, and the link ended below it (car, 0.11.20)
        d, end = overlay(lambda img: F.sub_cursor(img, rect, (0, 0), 1)), F.PANEL_X + rect[0] + 1
        d = b"".join(d[y * W * 4:(y * W + end) * 4] + (d[(y * W + end) * 4:(y + 1) * W * 4] if 209 <= y < 329 and end < SUB_SPLIT else bytes((W - end) * 4)) for y in range(H))
        return [(SUB_LINK + f, 0, 0, sprite(d))]
    line = overlay(lambda img: F.sub_lines(F.sub_bar(img, rect), rect))
    link = overlay(lambda img: F.sub_cursor(F.sub_bar(img, rect), rect, (0, 0)))
    return [(SUB_BAR + f, 0, 0, sprite(line, box=(SUB_SPLIT, 0, W, H))), (SUB_LINK + f, 0, 0, sprite(link, box=(0, 0, SUB_SPLIT, H)))]


def part_push(k):
    """The controller pushed in a direction, one, two or three thirds of the way (the CIC does it in as many steps)."""
    name, f = list(R.PUSH)[k // 3], (k % 3 + 1) / 3
    x, z, rx, rz, turn = R.PUSH[name]
    p = ROOT / f"nbt_src/render/sub_push_{name}{k % 3 + 1}.png"
    if not p.exists() or p.stat().st_mtime < (ROOT / "tools/nbt_render.py").stat().st_mtime:
        R.render_controller(str(p), turn, objects=R.pushed(R.STANDARD), tip=(x * f, z * f, rx * f, rz * f))
    return [(SUB_PUSH + k, 0, 0, sprite(overlay(lambda img: F.sub_controller(img, p))))]


def part_menu_hub(k):
    from PIL import Image
    im = Image.new("RGBA", (180, 180))
    if k < 8: im.alpha_composite(F.offscreen(str(ROOT / f"nbt_src/render/ctrl_row{k}.png")))
    else: icon = F._mask_image(F.MENU_ENTRIES[k - 8][2], F.ICON_COLOUR); im.alpha_composite(icon, (90 - icon.width // 2, 90 - icon.height // 2))
    im = im.crop((14, 14, 166, 166)).convert("RGBa").resize((128, 128), Image.LANCZOS).convert("RGBA")
    return [(MENU_HUB + k, 0, 0, sprite(premultiplied(im), w=128, h=128))]


def part_press(k):
    """The controller while it is pressed, without arrows and icon: of a list with the focus on row k, from 8 on of the main menu."""
    p = ROOT / f"nbt_src/render/press_{k}.png"
    turn = F.controller_rotation(k - 8) if k > 7 else F.sub_rotation(foci()[k][0])
    if not p.exists() or p.stat().st_mtime < (ROOT / "tools/nbt_render.py").stat().st_mtime:
        R.render_controller(str(p), turn, cam_dist=900 + R.PRESS_AWAY, objects=R.pressed(R.MENU if k > 7 else R.STANDARD))
    if k < 8: return [(SUB_PRESS + k, 0, 0, sprite(overlay(lambda img: F.sub_controller(img, p))))]
    def put(img):
        c = F.offscreen(p); img.alpha_composite(c, (int(F.PANEL_X + F.CTRL[0]) - c.width // 2, int(F.CTRL[1]) - c.height // 2)); return img
    return [(SUB_PRESS + k, 0, 0, sprite(overlay(put)))]


def part_sub_line(_):
    """stripline2d: its three pictures side by side; one line is enough, the picture's lines are equal."""
    out, places = b"", set()
    for ids in F.STRIPLINES_ACTIVE, F.STRIPLINES:
        ims = [image(ROOT / f"nbt_src/catalog/img/{i}.png") for i in ids]
        if any(im.size != (32, 8) for im in ims): raise SystemExit("separator: another size")
        px = [[im.getpixel((x, y)) for im in ims for x in range(32)] for y in range(8)]
        full = [y for y in range(8) if any(p[3] for p in px[y])]
        if any(px[y] != px[full[0]] for y in full) or full != list(range(full[0], full[-1] + 1)): raise SystemExit("separator: its lines differ")
        places.add((full[0], len(full)))
        out += b"".join(struct.pack("<I", r << 24 | g << 16 | b << 8 | a) for r, g, b, a in px[full[0]])
    (y, n), = places
    return [(SUB_LINE, y, n, out)]


def part_sub_form(_):
    """formbutton2d: its three pictures side by side."""
    out = b""
    for ids in F.FORM_FOCUSED, F.FORM_DEFAULT:
        ims = [image(ROOT / f"nbt_src/catalog/img/{i}.png") for i in ids]
        if [im.size for im in ims] != [(54, 54), (32, 54), (54, 54)]: raise SystemExit("form button: another size")
        if any(ims[1].getpixel((x, y)) != ims[1].getpixel((0, y)) for y in range(54) for x in range(32)): raise SystemExit("form button: the middle is no tile")
        for y in range(54):
            out += b"".join(struct.pack("<I", r << 24 | g << 16 | b << 8 | a) for im in ims for x in range(im.width) for r, g, b, a in [im.getpixel((x, y))])
    return [(SUB_FORM, 140, 54, out)]


def part_tools(_):
    """toolbarlist2d (hmi_toolbarList2D.lua, controlbar.nfx) and tooltip2d, the label that CHmiControlBar::calculateTooltipRectangle
    (0x9321044) puts beside the button: y = 68 + 50 * row, 50 high. 198 x 132, colour NOT premultiplied:
    lines 0..81    the label: its shadow (16 px around it) and its nine pictures; left end 32, tile 16, right end 32
    lines 82..131  three buttons of 66 x 50: ActiveInternal 0 and 1 (tex_bg_atlas, fx_flat), and the one with the focus (fx_flat_focus:
                   tex_cursor from top to bottom), with the cursor's lines above and below it"""
    from PIL import Image
    _, _, tex = R.load(R.MESHES / "controlbar/controlbar.nfx")
    out = Image.new("RGBA", (198, 132))
    pic = lambda n: image(ROOT / f"nbt_src/catalog/img/1700{n:04x}.png")
    lb, lm, lt, mb, mm, mt, rb, rm, rt = (pic(0xF385 + i) for i in range(9))
    slb, slm, slt, smb, smt, srb, srm, srt = (pic(0xF777 + i) for i in range(8))
    label = Image.new("RGBA", (80, 82))
    def fill(im, x0, y0, x1, y1):
        if im.size != (16, 16): raise SystemExit("tooltip: another size")
        for y in range(y0, y1, 16):
            for x in range(x0, x1, 16): label.alpha_composite(im.crop((0, 0, min(16, x1 - x), min(16, y1 - y))), (x, y))
    for im, *box in ((slt, 0, 0, 16, 16), (slm, 0, 16, 16, 66), (slb, 0, 66, 16, 82), (smt, 16, 0, 64, 16), (smb, 16, 66, 64, 82), (srt, 64, 0, 80, 16),
                     (srm, 64, 16, 80, 66), (srb, 64, 66, 80, 82), (lt, 16, 16, 32, 32), (lm, 16, 32, 32, 50), (lb, 16, 50, 32, 66), (mt, 32, 16, 48, 32),
                     (mm, 32, 32, 48, 50), (mb, 32, 50, 48, 66), (rt, 48, 16, 64, 32), (rm, 48, 32, 64, 50), (rb, 48, 50, 64, 66)): fill(im, *box)
    out.paste(label, (0, 0))
    atlas = tex["tex_bg_atlas"]
    for k in 0, 1:
        for y in range(50):
            for i in range(66): out.putpixel((66 * k + i, 82 + y), tuple(round(255 * v) for v in atlas.sample((i + .5) / 66, ((y + .5) / 50 + k) / 4)[:3]) + (255,))
    for y in range(50):
        c = tuple(round(255 * v) for v in tex["tex_cursor"].sample((y + .5) / 50, .5)[:3]) + (255,)
        for i in range(66): out.putpixel((132 + i, 82 + y), c)
    rect = (F.CIC_ROW_X, 218, 66, 50)
    lines = F.sub_lines(Image.new("RGBA", (W, H), (0, 0, 0, 255)), rect)
    x = F.PANEL_X + rect[0]
    for edge, to in (rect[1], 0), (rect[1] + rect[3], 48):         # the two bright lines of each, inside of the button
        ys = sorted(range(edge - 4, edge + 4), key=lambda y: -sum(lines.getpixel((x + 40, y))[:3]))[:2]
        for n, y in enumerate(sorted(ys)):
            for i in range(66):
                a, b = lines.getpixel((x + i, y))[:3], out.getpixel((132 + i, 82 + to + n))[:3]
                out.putpixel((132 + i, 82 + to + n), tuple(max(p, q) for p, q in zip(a, b)) + (255,))
    return [(SUB_TOOLS, 198, 132, b"".join(struct.pack("<I", r << 24 | g << 16 | b << 8 | a) for r, g, b, a in out.getdata()))]


def part_sub_hole(_):
    def panel(img):
        cv = F.Canvas(img)
        F.curved_panel(cv)
        return cv.image()
    big = overlay(panel)
    F.HOLE, F.MOULD = F.SUB_MOULD              # as nbt_frame.sub_panel; a process of its own
    small = overlay(panel)
    F.HOLE, F.MOULD, F.MOULD_FADE = F.SPLIT_MOULD
    split = overlay(panel)
    def hole(part, pic):
        d = [i // 4 for i in range(0, len(big), 4) if big[i:i + 4] != pic[i:i + 4]]
        x1, x2, y1, y2 = min(i % W for i in d), max(i % W for i in d) + 1, d[0] // W, d[-1] // W + 1
        return part, x2 - x1 | x1 << 16, y2 - y1 | y1 << 16, words(crop(pic, x1, y1, x2 - x1, y2 - y1))
    x, y, w, h = SPLIT_BOX
    for i in range(0, len(small), 4):           # outside of it both panels are the same but for 2 of 255
        if max(abs(p - q) for p, q in zip(small[i:i + 4], split[i:i + 4])) > 2 and not (x <= i // 4 % W < x + w and y <= i // 4 // W < y + h): raise SystemExit("the split screen's hole is larger than its box")
    return [hole(SUB_HOLE, small), (SPLIT_HOLE, w | x << 16, h | y << 16, words(crop(split, x, y, w, h))), (SUB_TABLE, 0, 0, sub_table())]


def part_left_page(_):
    """The first list of an application at the left of the next one (nbt_frame.LEFT_PAGE), flat: the CPU of nbt_panel.c puts it together."""
    from PIL import Image
    def panel(img):
        cv = F.Canvas(img)
        F.curved_panel(cv)
        return cv.image()
    F.HOLE, F.MOULD = F.SMALL_MOULD
    pic = overlay(panel)
    F.HOLE, F.MOULD, F.MOULD_FADE = F.SPLIT_MOULD
    split = overlay(panel)
    x, y, w, h = LEFT_BOX
    for i in range(0, len(pic), 4):
        if max(abs(p - q) for p, q in zip(pic[i:i + 4], split[i:i + 4])) > 1 and not (x <= i // 4 % W < x + w and y <= i // 4 // W < y + h): raise SystemExit("the hole at the left is larger than its box")
    out = [(LEFT_HOLE, w | x << 16, h | y << 16, words(crop(pic, x, y, w, h)))]
    clear = lambda: Image.new("RGBA", (W, H))
    pill = F.sub_pill(clear(), None)
    out.append((SUB_PILL, 0, 0, sprite(premultiplied(pill))))
    icons = [(SUB_PILL_ICON + 8 * (kind - 4) + i, F.APPS[a][kind]) for kind in (4, 5) for i, a in enumerate(F.APPS)]      # + 8: of the options menu
    for part, icon in icons + [(MENU_PILL, F.MENU_PILL_ICON)]:
        with_icon, alone = F.sub_pill(clear(), icon), pill
        out.append((part, 0, 0, sprite(premultiplied(Image.composite(with_icon, clear(), diff(with_icon, alone))))))
    return out


def part_left_ends(_):
    """What a panel that is turned away shows above row 0 and below row 479 of the flat one: there it fades out (tex_curved_panel)."""
    mesh, _, texs = F.R.load(F.R.MESHES / "panels/panel.nfx")
    out = bytearray()
    def glow(cv, up):
        """PanelGlow (panel_add_glow, y -46..-9 and 489..526; fx_panel_glow; 0 in state 0x1004, the page behind): a thin line above the title and below the last row of a first list without the focus.
        Its shader darkens it by the height on the screen: this list has its ends at about 22 and 458. oparam7 moves it along x: not found in the data; from the owner's photo of an NBT
        (2026-12-31) the line stands around x 200 of the page (134..287 above, 75..300 below)."""
        verts = []
        for v in mesh["panel_add_glow"]["verts"]:
            wx, d = F._world(v[0], v[1]); verts.append((640 + wx * 1600.0 / d, 240 - (v[2] + up) * 1600.0 / d, d, [v[5], v[6]]))
        dark = (458 if up < 0 else 22) / 880.0 / 4.0
        def shade(a, tx, op):
            s, t = (1.0 - a[0] - 0.678) * 3.5, (1.0 - a[1]) * 2.0
            if not 0.0 < s < 1.0 or t > 1.0: return [0.0, 0.0, 0.0, 0.0]
            g = tx[0].sample(s, t); return [max(0.0, c - dark) for c in g]
        F.draw_tris(cv, verts, shade, [texs["tex_curved_panel_glow"]], (1, 0, 0, 0, 0, 0, 0, 0), blend=1)
    for up in (-END_ROWS, H):                                   # the page's row that is row 0 of the picture
        m = {**mesh["curved_panel"], "verts": [(*v[:2], v[2] + up, *v[3:]) for v in mesh["curved_panel"]["verts"]]}
        def draw(img):
            cv = F.Canvas(img.crop((0, 0, W, END_ROWS)))
            F._panel_mesh(cv, m, texs, 0.5, 1.0)
            glow(cv, up)
            return cv.image()
        end = overlay(draw)
        for i in range(ENDS):
            y = max(0.0, min(END_ROWS - 1.001, (i + 0.5) * END_ROWS / ENDS - 0.5)); n = int(y)
            for x in LEFT_COLUMNS:
                at = 4 * (n * W + x)
                out += bytes(round(end[at + c] * (n + 1 - y) + end[at + 4 * W + c] * (y - n)) for c in range(4))
    return [(LEFT_ENDS, len(LEFT_COLUMNS), 2 * ENDS, words(bytes(out)))]


def diff(a, b):
    """Where two pictures differ, as a mask."""
    from PIL import Image
    m = Image.new("L", a.size)
    m.putdata([255 * (p != q) for p, q in zip(a.getdata(), b.getdata())])
    return m


def part_wheel(_):
    """spellertable3d: its panel without a hole (every Hole*ObjectFade is 0) where it differs from SUB_HOLE's; the controller without its light and
    what the light adds, turned to the right; tex_cursor_speller, which lies at -204..-103 and shows its right end outside."""
    from PIL import Image
    def panel(img):
        cv = F.Canvas(img)
        F.curved_panel(cv)
        return cv.image()
    F.HOLE, F.MOULD = F.SUB_MOULD
    ring = overlay(panel)
    F.HOLE, F.MOULD_FADE = (0.0, 0.0, 0.0), 0.0
    whole = overlay(panel)
    x, y, w, h = WHOLE_BOX
    far = [i // 4 for i in range(0, len(ring), 4) if max(abs(p - q) for p, q in zip(ring[i:i + 4], whole[i:i + 4])) > 2]
    far = [i for i in far if not (x <= i % W < x + w and y <= i // W < y + h)]
    if far: raise SystemExit("the panel without a hole differs at x %d..%d y %d..%d" % (min(i % W for i in far), max(i % W for i in far), far[0] // W, far[-1] // W))
    still, lit = (im.crop((87, 87, 313, 313)) for im in nbt_pictures.speller_controller())
    a, b = still.tobytes(), lit.tobytes()
    light = bytearray(len(a))
    for i in range(len(a)): light[i] = max(0, b[i] - a[i]) if i % 4 < 3 else 0
    _, _, cur = R.load(R.MESHES / "controller/cursor.nfx")
    t = cur["tex_cursor_speller"]
    wedge = b"".join(bytes(int(v + 0.5) for v in p) if p[3] else b"\xfc\x34\0\0" for p in t.px)        # what is not seen: the colour of the rest
    # frequencyLink, 75 x 10 at -170, in twice that size; its right end lies outside, too (fx_frequency_link)
    t2 = cur["tex_cursor_frequency"]
    thin = Image.frombytes("RGBa", (t2.w, t2.h), bytes(v for p in t2.px for v in (*(int(p[k] * p[3] / 255 + 0.5) for k in range(3)), int(p[3] + 0.5))))
    thin = thin.resize((150, 20), Image.BILINEAR).convert("RGBA").tobytes()
    thin = b"".join(thin[i:i + 4] if thin[i + 3] else b"\xfc\x34\0\0" for i in range(0, len(thin), 4))
    return [(WHOLE_HOLE, w | x << 16, h | y << 16, words(crop(whole, x, y, w, h))), (WHEEL_HUB, *still.size, words(a)), (WHEEL_LIGHT, *still.size, words(bytes(light))),
            (WHEEL_WEDGE, t.w, t.h, words(wedge)), (WHEEL_POINTER, 150, 20, words(thin))]


def part_option(_):
    """optionentrytable3d: two flat pictures of 130 x 480 (optionPanel.nfx, no turn, no other scale): options_panel, and above it options_pill, which has
    its "OPT" in it. Shown at 640 + 516 (anim_options_001, frame 20), 640 + 66 with a split screen; here from column 34 on, left of it there is nothing."""
    import nbt_nfx as N
    from PIL import Image
    tex = {}
    for tag, name, body, at in N.chunks(N.unpack(R.MESHES / "panels/optionPanel.nfx")):
        if tag == "NTEX":
            w, h, px, _src = N.texture(body, at)
            tex[name] = Image.frombytes("RGBA", (w, h), bytes(px))
    im = tex["tex_panel"]; im.alpha_composite(tex["tex_pill"])
    im = im.crop((34, 0, 130, 480))
    px = im.tobytes()
    return [(OPTION_STRIP, *im.size, words(b"".join(px[i:i + 4] if px[i + 3] else b"\0\0\0\0" for i in range(0, len(px), 4))))]


def part_split(_):
    """nbt_frame.split_panel, not premultiplied: screen x 816..879 as it is, then 64 columns for 880..1279, where it only gets darker. Its ball where the pill of
    a list is."""
    from PIL import Image
    line = overlay(lambda img: F.split_glow(F.split_panel(img, ball=False)))
    if any(line[4 * (y * W + x) + 3] for y in range(H) for x in range(SPLIT_X)): raise SystemExit("the split screen's line begins further left")
    step = (W - SPLIT_X - SPLIT_FINE) / (SPLIT_W - SPLIT_FINE)
    columns = [SPLIT_X + i if i < SPLIT_FINE else SPLIT_X + SPLIT_FINE + int((i - SPLIT_FINE + .5) * step) for i in range(SPLIT_W)]
    out = bytearray()
    for y in range(H):
        for x in columns:
            r, g, b, a = line[4 * (y * W + x):4 * (y * W + x) + 4]
            out += bytes((*(min(255, (255 * c + a // 2) // a) if a else 0 for c in (r, g, b)), a))
    ball = F.split_ball(Image.new("RGBA", (W, H)), int(F.PANEL_X + F.CTRL[0]), int(F.CTRL[1]))
    return [(SPLIT_PANEL, SPLIT_W, H, words(bytes(out))), (SPLIT_BALL, 0, 0, sprite(premultiplied(ball)))]


def font(size):
    _, cmap, kern = G.font_data()
    codes = [c for c in CODES if cmap.get(c)]
    recs, masks = [], b""
    for c in codes:
        m, left, top, adv = G.glyph(c, size)
        w, h = m.size if m else (0, 0)
        recs.append((c, left, top, w, h, adv, len(masks)))
        masks += m.tobytes() if m else b""
    of = {}
    for c in codes: of.setdefault(cmap[c], []).append(c)
    pairs = sorted((a << 16 | b, G.kern_px(a, b, size)) for l, r in kern for a in of.get(l, ()) for b in of.get(r, ()))
    pairs = [p for p in pairs if p[1]]
    base = 8 + 16 * len(recs) + 8 * len(pairs)
    return (struct.pack("<II", len(recs), len(pairs)) + b"".join(struct.pack("<HhhHHhI", *r[:6], r[6] + base) for r in recs)
            + b"".join(struct.pack("<Ii", *p) for p in pairs) + masks)


# Names of the CIC for an application that NBT calls differently. Not from NBT data: the nearest application is taken.
ALIASES = {"Kontakte": 4, "ConnectedDrive": 5, "BMW Services": 5}


def menu():
    """u32 id of the title text, u32 n, n x {u16 text id, u16 application}, sorted."""
    import cic_menu_map as M
    import cic_text as C
    de = {i: C.decode(*e).strip() for i, e in C.table(1).items()}
    title = min(i for i, t in de.items() if t == TITLE_TEXT)
    rows = sorted({**{i: ALIASES[t] for i, t in de.items() if t in ALIASES}, **{i: row for i, row, _ in M.table()}}.items())
    return struct.pack("<II", title, len(rows)) + b"".join(struct.pack("<HH", *r) for r in rows)


def job(a):
    """A part, from build/skin/parts when nothing it could depend on has changed."""
    f = ROOT / "build/skin/parts" / f"{a[2]}_{a[0]}_{a[1]}"
    if f.exists(): return pickle.loads(f.read_bytes())
    import time
    t = time.time()
    try: out = globals()[a[0]](a[1])
    except SystemExit as e: raise RuntimeError(f"{a[0]} {a[1]}: {e}")      # a worker that ends leaves the pool waiting for ever
    print("%5.1f s  %s %s" % (time.time() - t, a[0], a[1]), file=sys.stderr, flush=True)
    f.parent.mkdir(parents=True, exist_ok=True)
    f.write_bytes(pickle.dumps(out))
    return out


def sources(part):
    """Hash of what this part comes from: the scripts, without the other parts; the pictures do not change."""
    import re
    names = "nbt_frame nbt_glyphs nbt_render nbt_nfx cic_menu_map cic_text".split()
    if part == "part_wheel": names.append("nbt_pictures")
    own = re.split(r"(?m)^(?=def |# ----)", Path(__file__).read_text(encoding="utf-8"))
    own = [t for t in own if not t.startswith(("def part_", "def job", "def sources", "def build")) or t.startswith(f"def {part}(")]
    return hashlib.sha256(b"".join((ROOT / "tools" / f"{n}.py").read_bytes() for n in names) + "".join(own[1:]).encode()).hexdigest()[:16]


def build():
    jobs = [("part_left", 0), ("part_misc", 0), ("part_sub_hole", 0), ("part_left_page", 0), ("part_left_ends", 0), ("part_wheel", 0), ("part_option", 0), ("part_split", 0), ("part_sub_line", 0), ("part_sub_form", 0), ("part_tools", 0), ("part_sub_arrow", 0), ("part_sub_arrow", 1)] + [("part_push", k) for k in range(12)] + [("part_menu_hub", k) for k in range(16)] + [("part_press", k) for k in (*range(7), *range(8, 16))] + [(n, k) for k in range(8) for n in ("part_sub",)] + [("part_sub_focus", f) for f in sorted([*foci(), NO_ROW])] + [("part_row", k) for k in range(8)] + [("part_app", k) for k in range(8)]
    key = {n: sources(n) for n in {j[0] for j in jobs}}
    with Pool(8, maxtasksperchild=1) as pool: parts = [e for p in pool.imap(job, [(*j, key[j[0]]) for j in jobs], 1) for e in p]
    places = nbt_pictures.dial_places()
    parts.append((DIAL, len(places) // 4, 1, places))
    parts.append((PICTURES, 0, 0, nbt_pictures.part()))
    parts.sort(key=lambda e: e[0])
    table, blobs, base, at, first = b"", b"", 16 + 16 * len(parts), {}, 0
    base += -base % 32
    words = lambda b: sum(struct.unpack("<%dI" % (len(b) // 4), b)) & 0xFFFFFFFF
    parts.sort(key=lambda e: e[0] == PICTURES)                                                  # last: the plugin reads them after the others, with a sum of their own
    for i, w, h, data in parts:
        if i == PICTURES:
            first = base + len(blobs)
            w = words(data + b"\0" * (-len(data) % 32))
        table += struct.pack("<4I", i, base + at.setdefault(data, len(blobs)), w, h)            # equal parts are stored once
        if at[data] == len(blobs): blobs += data + b"\0" * (-len(data) % 32)    # every part starts on a cache line
    body = table + b"\0" * (base - 16 - len(table)) + blobs
    total = words(body[:first - 16])
    return b"NBS1" + struct.pack("<3I", 16 + len(body), total, len(parts)) + body, parts


if __name__ == "__main__":
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else OUT
    data, parts = build()
    if len(data) > PACK_MAX: raise SystemExit(f"{len(data)} bytes: the plugin takes {PACK_MAX} at most")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    for i, w, h, d in parts: print("%#04x %7d bytes %s" % (i, len(d), struct.unpack_from("<hhHH", d) if 0 < i - 4 < 3 or i >= 16 else (w, h)))
    print(f"{out}: {len(parts)} parts, {len(data)} bytes")
