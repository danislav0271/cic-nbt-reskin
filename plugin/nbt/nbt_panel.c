/*
 * The CIC's submenus in the look of NBT: the panel behind every list (CPeerL6TableBackground).
 *
 * The CIC keeps its windows, places, texts, icons and focus. Of its paint we leave out the pictures of the panel and of the
 * controller, and the focus frame, and we give it NBT's separators; everything else it paints itself, on ours: title icon and title
 * in the colour of the application (NBT: AppColor), rows, scroll bar.
 *
 * Load: the finished pictures lie in the video memory, and the graphics chip copies them from there (10 ns per pixel, car log of
 * cic-m-info 0.4.12; the CPU needs 89, the stock panel is 34 copies and more). The CPU draws a part once, when it is first needed:
 *   PUSH   the controller pushed, three steps of one direction, x 320..471 y 197..340
 *   SMALL  the small hole of a panel beside a list, x 336..503, seen through; or the place of the hole of a panel without one (letters)
 *   WHEEL  for the last two letters: what the light adds to the controller, the wedge
 *   CLEAN  the panel's top without the back of the status bar, x 672..1183 (it begins at 678), for a panel beside a list
 *   PLAIN  screen x 392..1279: background of the application, panel, back of the status bar
 *   LINKS  link and right half of the controller for a row (x 392..487; from 480 on only a toolbar's), four of them
 *   BANDS  focus bar for a row (x 480..1279), four of them; GLOW the glow below the title
 *   EDGE   the panel's edge, which the windows below shine through (x 336..395), and beside it that of a page behind (332..395); RINGS the same with the controller for each row
 *   LINES  the separators; FORMS the background of an input button; TOOLS the buttons of a toolbar and their label
 *   OPTION the options menu while it waits at the right (optionentrytable3d): its edge is not that of a panel, and nearly straight
 *   SPLIT  the line between a menu and a split screen without the focus (splitscreentable3d), made when it is first needed; with it
 *   BAR    the back of the status bar (statusbartable3d) alone, for its place on the title of a menu beside a split screen
 *   HUB    the controller without a link, for each kind of arrows; PAGE x 396..1279 of the page that goes behind or comes back, from the screen (nbt_tilt.c)
 * The first list of an application at the left of the next one has three of its own (l): its panel, its contents, its pill.
 * All from EDGE on may be mixed with what lies below: a power of two wide (nbt_chip.c). While no page moves, PAGE belongs to the main menu.
 * Left of x 396 (66 in the window) the CIC treats its panel as transparent and paints the windows below again when something
 * there changes (PC lab); right of it nothing shines through: PLAIN has the background in it.
 *
 * The CIC asks for the areas of its own frame when the focus moves. Ours reaches further (controller, link): what the buffer being
 * painted shows of it is remembered, and when it is not the focus of now, we ask for the rest in the same pass.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nbt_cic.h"
#include "nbt_core.h"
#include "nbt_int.h"

enum {
    PLAIN_X = 392,
    EDGE_X = 336, EDGE_W = 64, BACK_X = 332 /* beside it in its picture: that of a page behind, at rest */, SOLID_X = 396,           /* from here on nothing shines through */
    RING_Y = 209, RING_H = 120,                         /* the controller */
    LINK_X = 392, LINK_W = 96, LINK_Y = 64, LINK_H = NBT_H - LINK_Y,
    STRIP_W = 512, LINE_STEP = 8,                       /* a separator: left end, tiles, right end; below them the one of a panel behind */
    BAND_X = 480, BAND_W = NBT_W - BAND_X, BAND_N = 4, BAND_H = 56,               /* a bar takes one of them, two or three */
    GLOW_X = 416, GLOW_W = 456, GLOW_Y = 4, GLOW_H = 56, BANDS_H = BAND_N * BAND_H,
    STATUS_X = 736, STATUS_H = 60, SMALL_W = 168, SMALL_Y = 192, SMALL_H = 168, CLEAN_X = 672, CLEAN_W = 512, CLEAN_H = 64,                      /* the back of the status bar (statusbartable3d) does not move: its picture begins
                                                         * at 678, where the glow of the title still is, and shows something from here on */
    BEHIND_X = 288,                                     /* so far left the page behind is seen */
    HUB_X = 336, HUB_W = 128, HUB_H = 128, HUB_R = 60, VOID_W = 64, PUSH_X = 320, PUSH_Y = 197, PUSH_W = 152, PUSH_H = 144, PUSH_ROW = 3, BELOW_X = 480 /* free in PUSH */,
    PRESS_X = 316, PRESS_Y = 189, PRESS_W = 160, /* the main menu's, pressed, in the place of the first two */
    PUSHED = 1 << 28, SMALLER = 1 << 29, /* bits of panel_key */          /* the ring without a controller */
    SHEET_H = 512,            /* chip_scale wants a power of two */
    LEFT_LINES = SHEET_H + 2 * NBT_ENDS,
    SCENE = 1 << 30, /* a bit of panel_key */
    LEFT_X = 360, LEFT_W = 512, CLEAR_X = 192, BLACK_X = 184, PILL_W = 128, FINE = 4, COARSE = 12, SMOOTH = 32, HOLE_Y1 = 192, HOLE_Y2 = 344,     /* l.page holds columns 360..871 of a list at 330; in l.panel nothing, and black */
    LINES_X = NBT_W - 220, LINES_Y = NBT_H - 240,       /* the background's lines at the right are in here: they stand still below every page */
    FAR_X = 640,                                        /* a panel further left: from here on the background is that of its place on the screen */
    SLOTS = 4,                                          /* of RINGS and LINKS: the row with the focus, and those beside it */
    TOOL_X = NBT_SUB_X + 148, PAGE_X = NBT_SUB_X + 92,
    STUB_W = 8, STUB_H = 48, STUB_X = NBT_TOOLS_W + 2,  /* the end of the link, which lies on the column; in TOOLS beside the buttons */
    BACK_FROM = 679, BACK_W = 451 /* d.status */, BACK_EDGE = 56, BAR_ROWS = 64,
    NONE = -1, COVER_X = NBT_SUB_X, BESIDE_STEP = 40, GUARD_US = 5000000, LATER_US = 10000000, AHEAD = 64
};
enum { OPTIONS = 2 };                                   /* NbtSub.beside: the menu at the right, with a pill */
enum { OTHERS = 8 };
enum { FIRST = 3 };                                     /* p.slot of the first list of an application, which stands at x 0 */
enum { PLAIN, LINKS, BANDS, EDGE, RINGS, LINES, FORMS, TOOLS, GLOW, HUB, PAGE, VOID, CLEAN, SMALL, OPTION, PUSH, SHEETS, WHEEL = SHEETS, SPLIT, BAR, TAIL, ROWS, ALL_SHEETS };

enum { WAITS = 2 };                                     /* p.bare */
static struct {
    int ready, failed, sheets;          /* ready: the sheets are there, and what every panel has is in them */
    int tries;
    volatile int guarded;
    u32 guard_since, guard_beats;
    Sheet sheet[ALL_SHEETS];            /* WHEEL and SPLIT are made when they are needed first */
    /* what the sheets hold: application, for the controller its arrows, for the link both; NONE = nothing yet */
    int under;                          /* the first list with a split screen: the next one lies on it but for 40 pixels */
    int option;                         /* OPTION is made */
    int line;                           /* SPLIT is; NONE = there is no memory for it */
    int plain_lines, edge, clean[2], small, glow, lines, ring[SLOTS], link[SLOTS], band[BAND_N], band_w[BAND_N], stub[SLOTS], push[PUSH_ROW];
    u32 hubs;                           /* bits: these arrows are in HUB */
    /* the pass that runs */
    int side;                           /* it stands beside the list: split screen, options */
    int split;                          /* there is a split screen: the CIC has no clock then, and there is no back for one */
    u32 split_id, split_window;
    int split_front;                    /* it has the focus */
    int split_map;                      /* it shows the map, which another program paints below our picture */
    int painting, ours, weight;         /* weight: how much of the panel is seen, 256 = all */
    u32 window;
    int dx;                             /* how far from NBT_SUB_X it is */
    Buffer *to;
    NbtSub s, next;                     /* next: the last one in front with the focus on a row */
    u32 key;                            /* of the focus and the look, for Buffer.panel_key; 0 = stock */
    int out;                            /* paint_push() */
    int strip_y1, strip_y2;             /* the part with controller and link that was asked for last */
    int cursor_ours;                    /* the focus frame is one we draw */
    u32 tools, tools_id;                /* the panel with a toolbar, */
    int tools_y, tools_step;            /* and where that begins */
    int fade, grey;                     /* FadeValue of this panel, 0..256; the colour of its texts at 0 */
    int front, wide;                    /* wide: the bar of the last list */
    int letters;                        /* the panel of the wheel for letters, */
    u32 told_after;                     /* and its window: we have asked for event 5 */
    u32 told_after_id;
    int online, map, pages;                  /* the panel of the browser; and with its two buttons for the pages, which have no tile of their own */
    /* the panel in front */
    u32 top, top_id;
    int last_app;
    int colours;                        /* the import slot is as we know it */
    u32 made, made_us, passes, pass_us, all_at, all_in, shows;              /* shows: pictures of the CIC that were ready */
    int below;                          /* it stands behind an open options menu */
    int resting;                        /* rest_tick() is on its way */
    int behind;                         /* a list with an open options menu in front: without its title */
    int slot;                           /* which of Buffer.has: 0 the list, 1 beside it, 2 the options menu, there or in front of the list, FIRST */
    int all, covered;                   /* covered: another panel lies over all of this one */
    u32 told[4];
    u32 lead, lead_id;                  /* the panel whose application the background shows while one is open */
    int lead_app;
    int menu_up, edges;                 /* the main menu is seen; panel_edges() of the last pass */
    int bar;                            /* the status bar paints itself */
    int no_bar;                         /* the place of the status bar when there was no memory for its frame */
    int bare;                           /* paint the panel in front without link, lines and bar: they come when its movement is over. WAITS: with its pill, as one that has no focus */
    struct { u32 window, id, lost, gone, gone_id; int x, row, width; } had;      /* the last bar; lost: since when the CIC has none there; gone: this one has to lose it now */
} p = {0};

/* The first list of an application stands at x 0, and the next one at 630 until it has the focus; then it is at 330, and the first one stays.
 * NBT has the same places (selectiontable3d: x -640; table3d: -10 and -310), but turns the first one by 56 degrees to the left, with its
 * contents and a small pill in place of the controller (state 0x100C). The CIC paints its contents flat; before the windows above are painted
 * (event 5) we take them and paint them turned. What it paints below another panel ends 66 to the right of that one's place: what we took last
 * is kept, without the light that NBT takes away (alphaFalloff). */
enum { FLAT, LEFT, PILLS = 4 };
static struct {
    int no, lines, pill_of[PILLS];      /* no: there is no video memory; lines: of its panel; pill_of: whose pill lies there */
    u32 pill_at[PILLS], pill_clock;
    int mode, app;
    int have, blank, stale, tries;      /* have: page has its contents; blank: this rectangle has them alone, and page gets them */
    u32 window, id, at, saw[3];         /* at: since when page has them; saw: these windows let us through for a pass */
    int front;                          /* it had the focus when the picture was taken */
    Sheet panel, ends, page, pill;
} l;

/* ---- the CIC's focus: its own code for event 5 says whether, where and how wide; our objects take the place of its cursors ---- */
static struct { int link, frame, rows, width; u32 kind; } seen;
enum { HOLD_US = 600000 };
static u32 fake[4];
static u32 fake_table[12];
static u32 nothing(void) { return 0; }
static u32 see_link(u32 self, u32 row) { (void)self; seen.link = (int)row; return 0; }
static u32 see_frame(u32 self, u32 row, u32 rows, u32 width)
{
    seen.frame = (int)row; seen.rows = rows > 3 ? 3 : rows ? (int)rows : 1; seen.width = (int)width;      /* as 0x8ad7f44 */
    seen.kind = (self - (u32)fake) / sizeof *fake;
    return 0;
}
/* The overlay of a split screen has more than that: the picture of its application on the line, where NBT has the plain ball, or the CIC's line beside the map. */
static void look_for_focus(u32 object, u32 ctx)
{
    volatile u32 *const at = (volatile u32 *)(object + CIC_PANEL_CURSORS);
    const u32 part = p.slot == 1 ? object + (p.map ? CIC_SPLIT_MAP_LINE : CIC_SPLIT_ICON) + CIC_PART_SHOWN : 0, shown = part ? R32(part) : 0;
    u32 real[4], now;
    int i;
    seen.link = seen.frame = NONE; seen.width = 0; seen.kind = 0;
    for (i = 0; i < 4; ++i) { real[i] = at[i]; at[i] = (u32)&fake[i]; }
    if (part) R32(part) = 0;
    nbt_hmi(virtual_of(object, CIC_PANEL_OVERLAY), object, ctx, 0, 0);
    if (part) R32(part) = shown;
    now = (at[1] - (u32)fake) / sizeof *fake;           /* it may have chosen the other frame */
    for (i = 0; i < 4; ++i) at[i] = real[i];
    if (now < 4) at[1] = real[now];
    if (seen.frame >= 0) seen.kind = R32(real[seen.kind]);      /* its class: whether the panel has 7 rows or 8, and where */
}
/* the focus of the CIC as one of ours, NONE = a frame we do not know: it stays */
static int focus_of(int *width)
{
    int first, y, h;
    *width = seen.width;
    switch (seen.kind) {
    case CIC_VT_CURSOR_7:
        first = seen.width == NBT_TOOL_W ? NBT_TOOL_58 : seen.rows == 1 ? 0 : seen.rows == 2 ? NBT_ROW_TALL2 : NBT_ROW_TALL3;
        break;
    case CIC_VT_CURSOR_8: first = seen.width == NBT_TOOL_W ? NBT_TOOL_ROW : NBT_ROW_50; break;
    case CIC_VT_CURSOR_PAGE: first = NBT_TOOL_PAGE; break;
    default: return NONE;
    }
    if ((unsigned)seen.frame >= 8u || !nbt_sub_focus(first + seen.frame, &y, &h) || (seen.rows > 1 && first < NBT_ROW_TALL2)) return NONE;
    if (seen.width == CIC_CURSOR_ICON_W) *width = CIC_ADDRESS_W;        /* the icon of a line of an address: NBT marks the whole line
                                                                         * (hminavipoi 20434: imagetextbutton2d, "wide" 928 x 50) */
    return *width < 32 ? NONE : first + seen.frame;
}
static int is_row(int focus) { int y, h; return nbt_sub_focus(focus, &y, &h) == 1; }
static int is_tool(int focus) { int y, h; return nbt_sub_focus(focus, &y, &h) == 2; }

/* ---- the sheets ---- */
static void give_up(const char *why)
{
    if (!p.failed) say("submenus stay as they are: %s", why);
    p.failed = 1;
    house(100);
}
static void no_left(void) { chip_drop(&l.panel); chip_drop(&l.ends); chip_drop(&l.page); chip_drop(&l.pill); l.no = 1; }
/* The next picture that is missing: 1 = there was one, 0 = they are all there, -1 = no memory. While nothing is painted. */
static int open_sheets(void)
{
    static const struct { int w, h; } SIZE[SHEETS] = {{1024 /* it fades, too */, NBT_H}, {SLOTS * LINK_W, LINK_H}, {BAND_W, BANDS_H},
                                                      {2 * EDGE_W, SHEET_H}, {2 * EDGE_W, 256}, {STRIP_W, 2 * LINE_STEP}, {STRIP_W, 128},
                                                      {STRIP_W, NBT_LABEL_H + NBT_TOOL_H}, {STRIP_W, GLOW_H}, {4 * HUB_W, HUB_H}, {1024, SHEET_H}, {VOID_W, RING_H}, {CLEAN_W, 2 * CLEAN_H}, {256, 256}, {128, SHEET_H}, {512, 256}};       /* with alpha: a power of two */
    int i;
    for (i = 0; i < SHEETS; ++i) if (!p.sheet[i].surface && i != PAGE && i != PUSH) {       /* these come last: panel_take_back() */
        if (chip_sheet(&p.sheet[i], SIZE[i].w, SIZE[i].h, i >= EDGE) == 0) return 1;
        while (i >= 0) chip_drop(&p.sheet[i--]);
        return -1;
    }
    if (!l.panel.surface) return chip_sheet(&l.panel, 256, SHEET_H, 1) == 0 ? 1 : -1;
    if (!l.ends.surface) return chip_sheet(&l.ends, 256, 2 * NBT_ENDS, 1) == 0 ? 1 : -1;
    if (!l.page.surface) return chip_sheet(&l.page, LEFT_W, SHEET_H, 1) == 0 ? 1 : -1;
    if (!l.pill.surface) return chip_sheet(&l.pill, PILLS * PILL_W, PILL_W, 1) == 0 ? 1 : -1;
    l.lines = 0;
    for (i = 0; i < PILLS; ++i) l.pill_of[i] = NONE;
    p.plain_lines = p.option = p.line = 0;
    p.edge = p.clean[0] = p.clean[1] = p.small = p.glow = p.lines = NONE; p.hubs = 0;
    for (i = 0; i < SLOTS; ++i) p.ring[i] = p.link[i] = p.stub[i] = NONE;
    for (i = 0; i < BAND_N; ++i) p.band[i] = NONE;
    for (i = 0; i < PUSH_ROW; ++i) p.push[i] = NONE;
    return 0;
}
/* The CPU draws screen x1..x2-1, y1..y2-1 to (x, y) of a sheet; x1 and x differ by a multiple of 8 (cache lines). */
static u32 row_room[NBT_W + 8];
static void before_making(void)                         /* the chip may still copy from there */
{
    if (p.made) return;
    p.made = 1;
    p.made_us -= now_us();
    chip_wait();
}
static void made(void)                                  /* and may again */
{
    if (!p.made) return;
    __asm__ __volatile__("synco" : : : "memory");
    p.made = 0; p.made_us += now_us();
}
typedef char nbt_key_room[KEPT_KEY * 4 >= 6 * 4 + sizeof(NbtSub) ? 1 : -1];
static int only_kept;                                   /* only drawn, for later (nbt_kept.c) */
/* over: 0 = with the background, 1 = the panel alone, 2 = the controller alone, 3 = the pushed one alone, 4 = the page behind, at rest */
static void behind_line(const NbtDraw *n, const NbtSub *s, int y, int x1, int x2, u32 *line) { (void)s; nbt_sub_behind_line(n, 0, y, x1, x2, line); }
static void make(int sheet, int over, const NbtSub *s, int x1, int y1, int x2, int y2, int x, int y)
{
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u), *of, key[KEPT_KEY] = {'s'};
    const int w = x2 - x1;
    int there = 0;
    key[1] = (u32)over; key[2] = (u32)x1; key[3] = (u32)y1; key[4] = (u32)x2; key[5] = (u32)y2;
    memcpy(key + 6, s, sizeof *s);
    of = sheet == PLAIN ? 0 : kept(key, w, y2 - y1, &there);
    if (!only_kept) { before_making(); p.made += (u32)(w * (y2 - y1)); }
    for (; y1 < y2; ++y1, ++y) {
        if (!there) {
            (over == 4 ? behind_line : over == 3 ? nbt_sub_push_line : over == 2 ? nbt_sub_controller_line : over ? nbt_sub_over : nbt_sub_line)(&d, s, y1, x1, x2, line);
            if (of) memcpy(of, line + x1, (size_t)w * 4);
        }
        if (!only_kept) put_row(&p.sheet[sheet].b, y, x, x + w, (there ? of : line + x1) - x);
        if (of) of += w;
    }
}
/* Pictures of two ends and a tile, NBT's pixels as they are: the chip mixes them. */
static void make_strip(int sheet, const u32 *from, int n, int end, int y, int h, int one_line)
{
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    int x, k;
    for (k = 0; k < h; ++k) {
        const u32 *const row = from + (one_line ? 0 : k * n);
        for (x = 0; x < STRIP_W; ++x) {
            const int left = STRIP_W - x;
            line[x] = row[x < end ? x : left <= end ? n - left : end + (x - end) % (n - 2 * end)];
        }
        put_row(&p.sheet[sheet].b, y + k, 0, STRIP_W, line);
    }
}
static void make_lines(void)
{
    int k;
    for (k = 0; k < 2; ++k) {
        make_strip(LINES, d.line + k * NBT_LINE_W, NBT_LINE_W, NBT_LINE_END, k * LINE_STEP, d.line_h, 1);
        make_strip(FORMS, d.form + k * NBT_FORM_W * NBT_FORM_H, NBT_FORM_W, NBT_FORM_END, k * NBT_FORM_H, NBT_FORM_H, 0);
    }
    for (k = 0; k < NBT_LABEL_H + NBT_TOOL_H; ++k) {    /* the label: left end, tiles, right end; below it the three buttons side by side */
        u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
        const u32 *const from = d.tools + k * NBT_TOOLS_W;
        int x;
        for (x = 0; x < STRIP_W; ++x) {
            const int left = STRIP_W - x;
            line[x] = k >= NBT_LABEL_H ? x < NBT_TOOLS_W ? from[x] : 0 :
                      from[x < NBT_LABEL_END ? x : left <= NBT_LABEL_END ? NBT_LABEL_W - left : NBT_LABEL_END + (x - NBT_LABEL_END) % (NBT_LABEL_W - 2 * NBT_LABEL_END)];
        }
        put_row(&p.sheet[TOOLS].b, k, 0, STRIP_W, line);
    }
    p.lines = 0;
}
static int slot(int row) { return row % SLOTS; }        /* rows beside each other lie in different ones */
/* the options menu has wider bars (732): what the first rows of it need lies beside what those of the list behind it need, and all of it stays */
static int aside(int width) { return width > NBT_SUB_BAR ? 2 : 0; }
static int place_of(const NbtSub *s) { return s->row ^ (s->push ? 2 : 0) ^ aside(s->width); }       /* beside the one without: both stay */
static int ring_x(int row) { return slot(row) % 2 * EDGE_W; }
static int ring_y(int row) { return slot(row) / 2 * RING_H; }
static int link_x(int row) { return slot(row) * LINK_W; }
static int stub_x(int row) { return STUB_X + slot(row) * STUB_W; }
static int band(int row, int width) { return row >= NBT_ROW_TALL2 && row < NBT_TOOL_58 ? 0 : (row ^ aside(width)) % BAND_N; }     /* the tall ones take two or three */
static int band_y(int row) { int y = 0, h; nbt_sub_focus(row, &y, &h); return y; }
static int band_h(int row) { int y, h = 0; nbt_sub_focus(row, &y, &h); return h; }
/* The page stands further left and its bar ends on the screen, but would not at 330 (928 wide at 80: Check Control): its end is drawn for that place (NbtSub.moved). Between the two it is the same everywhere. */
static int tail_of(int width, int dx) { return dx < 0 && width > NBT_W - BAND_X && TOOL_X + width + dx < NBT_W ? dx : 0; }
/* is the bar of this row there? */
static int has_band(int row, int width) { return p.band[band(row, width)] == row && p.band_w[band(row, width)] == width - 4096 * tail_of(width, p.dx); }
static void hold_band(int row, int width)               /* and nothing else any more where it lies */
{
    const int first = band(row, width), end = first + (band_h(row) + BAND_H - 1) / BAND_H;
    int i;
    for (i = 0; i < BAND_N; ++i) if (p.band[i] != NONE && i < end && i + (band_h(p.band[i]) + BAND_H - 1) / BAND_H > first) p.band[i] = NONE;
    p.band[first] = row; p.band_w[first] = width - 4096 * tail_of(width, p.dx);
}

static int stub_at(int row) { return row >> 3 == NBT_TOOL_PAGE >> 3 ? PAGE_X : TOOL_X; }
static int stub_y(int row) { return band_y(row) + NBT_TOOL_H - STUB_H / 2; }       /* the link ends at the lower corner of the button */
static void make_stub(int row)
{
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    const int x = stub_at(row), to = stub_x(row);
    int k;
    for (k = 0; k < STUB_H; ++k) {
        nbt_link_line(&d, 0, row, stub_y(row) + k < NBT_H ? stub_y(row) + k : NBT_H, x, x + STUB_W, line + to - x);
        put_row(&p.sheet[TOOLS].b, NBT_LABEL_H + k, to, to + STUB_W, line);
    }
    p.stub[slot(row)] = row;
}
static int need_pill(int icon);
/* CLEAN, with the glow of a title or without: only the glow has a colour */
static void need_clean(int title, int app)
{
    NbtSub s;
    if (!title) app = 0;
    if (p.clean[title] == app) return;
    memset(&s, 0, sizeof s);
    s.app = app; s.row = NBT_SUB_NO_ROW; s.title = title; s.beside = 1;
    make(CLEAN, 0, &s, CLEAN_X, 0, CLEAN_X + CLEAN_W, STATUS_H, 0, title ? CLEAN_H : 0);
    p.clean[title] = app;
}
static void need_line(void);
static int is_line(const NbtSub *s) { return s->beside == 1 && !s->controller && !s->whole; }     /* a split screen without the focus */
static int is_small(const NbtSub *s) { return s->whole || s->pill || (s->beside == OPTIONS && !s->controller); }
static int small_of(const NbtSub *s) { return s->whole ? 1 : 2; }     /* which of the two SMALL has */
static int pill_icon(const NbtSub *s) { return s->beside == OPTIONS && !s->controller ? s->app + NBT_APPS : s->pill ? s->app : NONE; }
/* While the options are open the CIC has its clock 59 further right (GFXPOS 528 instead of 469, 0x8a58bb2): its frame goes with it (owner, 2027-01-02) */
static int is_aside(int bar) { return bar > 752 + 20 && bar < 752 + 150; }
static int bar_aside(void) { return !p.split && is_aside(status_bar_x()); }
static void need_bar(void);
static int is_far(const NbtSub *s) { return s->beside || s->far || p.split || bar_aside(); }     /* the back of the status bar is not above it */
/* The parts of a row, without the application: each half of the controller has one arrow. */
static NbtSub row_part(int row, int arrows, int push) { NbtSub s; memset(&s, 0, sizeof s); s.row = row; s.arrows = arrows; s.push = push; s.controller = 1; s.ring = push != 0; return s; }
static void make_ring(int row, int arrows, int push, int at)
{
    const NbtSub s = row_part(row, arrows, push);
    make(RINGS, 1, &s, EDGE_X, RING_Y, EDGE_X + EDGE_W, RING_Y + RING_H, ring_x(at), ring_y(at));
}
static void make_link(int row, int arrows, int push, int at)
{
    NbtSub s = row_part(row, arrows, push);
    s.width = NBT_SUB_BAR;                              /* only its first pixels are here, the same for every width */
    make(LINKS, 0, &s, LINK_X, LINK_Y, LINK_X + LINK_W, NBT_H, link_x(at), 0);
}
static void make_band(int row, int width)
{
    NbtSub s;
    memset(&s, 0, sizeof s);
    s.row = row; s.width = width; s.moved = tail_of(width, p.dx);
    make(BANDS, 0, &s, BAND_X, band_y(row), NBT_W, band_y(row) + band_h(row), 0, band(row, width) * BAND_H);
}
/* A controller that is pushed or pressed, as NbtSub.push; three of one direction at a time. 1 = there was something to do */
static int has_push(void) { return p.sheet[PUSH].surface != 0; }        /* HmiMain may have its memory: then as if it was not pushed */
static int make_push(int push, int arrows, int lines)
{
    const int k = (push - 1) % PUSH_ROW, holds = (push - 1) / PUSH_ROW * 4 + arrows;
    NbtSub s = row_part(NBT_SUB_NO_ROW, arrows, push);
    if (p.push[k] == holds || !has_push()) return 0;
    if (!lines) return 1;
    s.ring = 0;
    make(PUSH, 3, &s, PUSH_X, PUSH_Y, PUSH_X + PUSH_W, PUSH_Y + PUSH_H, k * PUSH_W, 0); p.push[k] = holds;
    return 1;
}
/* One thing this panel needs and that is not there yet; of the large picture not more than so many lines. 1 = there was one;
 * lines = 0: only look. */
static int step(const NbtSub *want, int lines)
{
    const int app = want->app, left = want->arrows & 1, right = want->arrows >> 1 & 1, row = want->row;     /* one arrow in each half */
    NbtSub s;
    memset(&s, 0, sizeof s);
    s.app = app; s.row = NBT_SUB_NO_ROW;
    if (p.plain_lines < NBT_H) {
        static u32 plain[NBT_H][NBT_PLAIN_W];           /* in the memory of the CPU too: every bar and every link is drawn over it */
        int to, y;
        if (!lines) return 1;
        to = p.plain_lines + lines < NBT_H ? p.plain_lines + lines : NBT_H;
        for (y = p.plain_lines; !d.plain && y < to; ++y) nbt_sub_line(&d, &s, y, NBT_PLAIN_X, NBT_LEFT, plain[y] - NBT_PLAIN_X);
        if (to == NBT_H) d.plain = plain[0];
        make(PLAIN, 0, &s, PLAIN_X, p.plain_lines, NBT_W, to, 0, p.plain_lines);
        p.plain_lines = to;
        return 1;
    }
    if (is_line(want)) { if (lines) { need_line(); need_pill(NBT_BALL); } return 0; }
    if (p.edge == NONE) {
        if (lines) { make(EDGE, 1, &s, EDGE_X, 0, EDGE_X + EDGE_W, NBT_H, 0, 0); make(EDGE, 4, &s, BACK_X, 0, BACK_X + EDGE_W, NBT_H, EDGE_W, 0); p.edge = 0;
                     s.ring = 1; make(VOID, 0, &s, SOLID_X, RING_Y, SOLID_X + VOID_W, RING_Y + RING_H, 0, 0); s.ring = 0; }
        return 1;
    }
    if (p.lines == NONE) {
        if (lines) { before_making(); make_lines(); }
        return 1;
    }
    if (want->title && p.glow != app) {
        if (!lines) return 1;
        s.title = 1;
        make(GLOW, 0, &s, GLOW_X, GLOW_Y, GLOW_X + GLOW_W, GLOW_Y + GLOW_H, 0, 0);
        p.glow = app;
        return 1;
    }
    if (is_small(want) && p.small != small_of(want)) {
        if (!lines) return 1;
        s.beside = s.pill = !want->whole; s.whole = want->whole;
        make(SMALL, 1, &s, EDGE_X, SMALL_Y, EDGE_X + SMALL_W, SMALL_Y + SMALL_H, 0, 0);
        if (want->whole) make(SMALL, 0, &s, SOLID_X, SMALL_Y, EDGE_X + SMALL_W, SMALL_Y + SMALL_H, SOLID_X - EDGE_X, 0);     /* nothing is seen through it */
        s.beside = s.whole = s.pill = 0;
        p.small = small_of(want);
        return 1;
    }
    if (pill_icon(want) != NONE && lines) need_pill(pill_icon(want));
    if (is_far(want) && p.clean[want->title != 0] != (want->title ? app : 0)) {      /* only the glow has a colour */
        if (lines) need_clean(want->title != 0, app);
        return 1;
    }
    if (!bar_aside()) p.no_bar = 0;
    else if (!p.sheet[BAR].surface && p.no_bar != status_bar_x()) {
        if (lines) { need_bar(); if (!p.sheet[BAR].surface) p.no_bar = status_bar_x(); }          /* no memory: it is asked for once each time the options open */
        return 1;
    }
    s.title = 0;
    if (want->controller) {
        const int at = place_of(want);
        const int ring = row * 4 + left + (want->push ? 2 : 0), link = row * 16 + right + (want->push ? 4096 : 0);
        if (p.ring[slot(at)] != ring) {
            if (lines) { make_ring(row, left, want->push, at); p.ring[slot(at)] = ring; }
            return 1;
        }
        if (p.link[slot(at)] != link) {
            if (lines) { make_link(row, right << 1, want->push, at); p.link[slot(at)] = link; }
            return 1;
        }
        s.controller = 1; s.arrows = want->arrows; s.row = row;
        if (want->push && make_push(want->push, want->arrows, lines)) return 1;
    }
    if (want->controller && !(p.hubs >> want->arrows & 1u)) {
        if (lines) { s.controller = 1; s.arrows = want->arrows; s.row = NBT_SUB_NO_ROW; make(HUB, 2, &s, HUB_X, RING_Y, HUB_X + HUB_W, RING_Y + RING_H, want->arrows * HUB_W, 0); p.hubs |= 1u << want->arrows; }
        return 1;
    }
    if (want->controller && is_tool(row) && p.stub[slot(row)] != row) {
        if (lines) { before_making(); make_stub(row); }
        return 1;
    }
    if (is_row(row) && !has_band(row, want->width)) {
        if (!lines) return 1;
        hold_band(row, want->width);
        make_band(row, want->width);
        return 1;
    }
    return 0;
}
/* the pill of a list (its application), of an options menu (+ NBT_APPS), of a split screen (NBT_BALL), or of the main menu (NBT_PILL_MENU): its place in l.pill, NONE = there is none */
static int need_pill(int icon)
{
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    const int alone = !p.made;
    int i, k = 0;
    if (l.no || !l.pill.surface || icon < 0 || icon > NBT_PILL_MENU) return NONE;
    for (i = 0; i < PILLS; ++i) {
        if (l.pill_of[i] == icon) { l.pill_at[i] = ++l.pill_clock; return i * PILL_W; }
        if (l.pill_at[i] < l.pill_at[k]) k = i;
    }
    before_making();
    for (i = 0; i < NBT_PILL; ++i) { nbt_left_pill_line(&d, icon, i, line + k * PILL_W); put_row(&l.pill.b, i, k * PILL_W, k * PILL_W + NBT_PILL, line); }
    p.made += NBT_PILL * NBT_PILL;
    if (alone) made();
    l.pill_of[k] = icon; l.pill_at[k] = ++l.pill_clock;
    return k * PILL_W;
}
/* The same for the first list at the left: its panel, with the small hole. */
static int left_step(int lines)
{
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    int i;
    if (l.no || l.lines >= LEFT_LINES) return 0;
    if (!lines) return 1;
    before_making();
    for (; lines > 0 && l.lines < LEFT_LINES; --lines, ++l.lines) {
        const int end = l.lines - SHEET_H;
        if (end >= 0) {
            memcpy(line, d.ends + end * NBT_LEFT_COLUMNS, NBT_LEFT_COLUMNS * 4);
            put_row(&l.ends.b, end, 0, 256, line);
            continue;
        }
        if (l.lines < NBT_H) nbt_left_line(&d, l.lines, line); else for (i = 0; i < 256; ++i) line[i] = i < 200 ? (u32)(i + 1) * 255u / 200u : 0;       /* below it: black, more and more (panel_horizon) */
        for (i = 0; i < 8; ++i) line[BLACK_X + i] = 0xffu;
        put_row(&l.panel.b, l.lines, 0, 256, line);
        p.made += 256u;
    }
    return 1;
}
/* everything this panel needs; most of the time it is all there */
static void prepare(const NbtSub *want)
{
    while (step(want, NBT_H)) { }
    made();
}
/* A step on the way to submenus of ours, while nothing is painted: the pictures, then what every panel has. 1 = there was one, -1 = no memory */
int panel_make(void)
{
    NbtSub s;
    int i;
    if (p.ready || p.failed) return 0;
    if (!p.sheets) {
        i = open_sheets();
        if (i < 0) return -1;
        if (!i) p.sheets = 1;
        return 1;
    }
    memset(&s, 0, sizeof s);
    s.app = d.app >= 0 ? d.app : NBT_APPS - 1; s.row = NBT_SUB_NO_ROW; s.title = s.controller = 1; s.arrows = 2;
    i = step(&s, AHEAD);
    if (!i) i = left_step(AHEAD);
    made();
    if (i) return 1;
    if (!p.next.width) { p.next.width = p.wide = NBT_SUB_BAR; p.next.controller = p.next.title = 1; p.next.arrows = 2; }       /* most lists of the CIC */
    p.ready = 1;
    return 0;
}
/* The same while nothing happens, so that it is there when it is needed: the panel that the wheel's button would open from the main menu,
 * or the rows beside the one with the focus. */
int panel_ahead(int app, int go)
{
    NbtSub s = p.next;
    int i, r = 0;
    if (!p.ready || p.failed || p.painting) return 0;
    if (app >= 0) {
        if (!s.width) return 0;                         /* no panel was seen yet */
        s.app = app; s.row = 0; s.width = p.wide;
        r = step(&s, go ? AHEAD : 0);
        if (!r) { s.row = 1; r = step(&s, go ? AHEAD : 0); }
    } else if (s.width && panel_covers(-1) != NBT_NO_APP) for (i = 1; i > -2 && !r; i -= 2) {
        s.row = p.next.row + i;
        if (s.row >= 0 && s.row >> 3 == p.next.row >> 3 && (is_row(s.row) || is_tool(s.row)) && band_h(s.row) <= BAND_H /* taller ones take each other's place */) r = step(&s, go ? AHEAD : 0);
    }
    made();
    return r;
}

int panel_draw_ahead(int go)
{
    enum { ROWS = 15, PARTS = 4 };                      /* 7 of 58 pixels, 8 of 50 */
    static int next;
    const int i = next / PARTS, row = i < NBT_SUB_ROWS ? i : NBT_ROW_50 + i - NBT_SUB_ROWS;
    if (!p.ready || p.failed || !d.plain || next >= ROWS * PARTS) return 0;
    if (!go) return 1;
    only_kept = 1;
    switch (next++ % PARTS) {
    case 0: make_ring(row, 1, 0, 0); break;             /* a list that has one before it */
    case 1: make_link(row, 0, 0, 0); break;
    case 2: make_link(row, 2, 0, 0); break;
    default: make_band(row, NBT_SUB_BAR);
    }
    only_kept = 0;
    return 1;
}
static int known(u32 object);
static int on_buttons(void);
static int all_below(const NbtRect *a, int edge);
static int is_letters(u32 object) { return R32(object) == CIC_VT_SPELLER + 8u; }
static void ask(int x1, int y1, int x2, int y2);
/* ---- copies by the chip ---- */
/* bad -1: the picture is gone in this pass, HmiMain needed the memory; it is painted again */
static void refuse(int bad)
{
    if (bad <= 0) return;
    if (chip_fails()) give_up("the chip does not copy"); else if (p.painting) nbt_hmi(CIC_INVALIDATE, p.window, 0, 0, 0);
}
/* the part of screen area {x1, y1, x2, y2} (at x 330) that lies in the dirty rectangle, moved by dx; from = where x1, y1 is in the sheet */
static void copy(int sheet, int how, const NbtRect *dirty, int dx, int x1, int y1, int x2, int y2, int from_x, int from_y)
{
    if (p.weight < 256 && how == SOLID) how = OVER;
    refuse(chip_copy(&p.sheet[sheet], how, p.weight, dirty, x1 + dx, y1, x2 + dx, y2, from_x, from_y));
}
static void paint_hub(const NbtRect *dirty, int dx, int arrows) { copy(HUB, OVER, dirty, dx, HUB_X, RING_Y, HUB_X + HUB_W, RING_Y + RING_H, arrows * HUB_W, 0); }
/* the end of the link over screen lines y1..y2-1 of the column */
static void paint_stub(const NbtRect *dirty, int dx, int y1, int y2)
{
    const int row = p.s.row, y = stub_y(row), x = stub_at(row);
    if (!p.s.controller || !is_tool(row) || p.stub[slot(row)] != row) return;
    if (y1 < y) y1 = y;
    if (y2 > y + STUB_H) y2 = y + STUB_H;
    if (y1 < y2) copy(TOOLS, OVER, dirty, dx, x, y1, x + STUB_W, y2, stub_x(row), NBT_LABEL_H + y1 - y);
}
/* the panel around SMALL, and SMALL */
static void paint_small(const NbtRect *dirty, int dx, int how, int far)
{
    const int end = dx < 0 && far ? FAR_X - dx : NBT_W;          /* as paint_plain() */
    copy(PLAIN, SOLID, dirty, dx, SOLID_X, 0, end, SMALL_Y, SOLID_X - PLAIN_X, 0);
    copy(PLAIN, SOLID, dirty, dx, EDGE_X + SMALL_W, SMALL_Y, end, SMALL_Y + SMALL_H, EDGE_X + SMALL_W - PLAIN_X, SMALL_Y);
    copy(PLAIN, SOLID, dirty, dx, SOLID_X, SMALL_Y + SMALL_H, end, NBT_H, SOLID_X - PLAIN_X, SMALL_Y + SMALL_H);
    if (dx < 0 && how == OVER_ANY) copy(PLAIN, SOLID, dirty, 0, end + dx, 0, NBT_W, NBT_H, end + dx - PLAIN_X, 0);         /* right of what it was made for */
    copy(EDGE, how, dirty, dx, EDGE_X, 0, SOLID_X, SMALL_Y, 0, 0);
    copy(SMALL, how, dirty, dx, EDGE_X, SMALL_Y, EDGE_X + SMALL_W, SMALL_Y + SMALL_H, 0, 0);
    copy(EDGE, how, dirty, dx, EDGE_X, SMALL_Y + SMALL_H, SOLID_X, NBT_H, 0, SMALL_Y + SMALL_H);
}
enum { OPTION_X = SOLID_X - NBT_OPTION_PILL };           /* the pill is where the CIC has its own */
static int has_tools(void) { return p.tools == p.window && p.tools_id == R32(p.window + CIC_WINDOW_ID); }      /* HmiMain may have a new window at the old address */
static int is_option(const NbtSub *s, int dx) { return s->beside == OPTIONS && OPTION_X + NBT_OPTION_W + dx >= NBT_W; }
static void need_option(void)
{
    int y;
    if (p.option) return;
    before_making();
    for (y = 0; y < NBT_H; ++y) { memcpy(row_room, d.option + y * NBT_OPTION_W, NBT_OPTION_W * 4); put_row(&p.sheet[OPTION].b, y, 0, NBT_OPTION_W, row_room); }
    p.made += NBT_OPTION_W * NBT_H; p.option = 1;
    made();
}
/* On the background of its place on the screen: right of its edge the CIC does not paint what is below it. */
static void paint_option(const NbtRect *dirty, int dx)
{
    if (p.weight == 256) copy(PLAIN, SOLID, dirty, 0, SOLID_X + dx, 0, NBT_W, NBT_H, SOLID_X + dx - PLAIN_X, 0);
    copy(OPTION, OVER_ANY /* a map may be below */, dirty, dx, OPTION_X, 0, OPTION_X + NBT_OPTION_W, NBT_H, 0, 0);
}
/* the back of the status bar alone, for its other places */
static void need_bar(void)
{
    int y;
    if (p.sheet[BAR].surface || chip_sheet(&p.sheet[BAR], STRIP_W, BAR_ROWS, 1) != 0) return;         /* without it the clock stands there as before */
    before_making();
    for (y = 0; y < BAR_ROWS; ++y) {
        nbt_draw_status(&d, y, BACK_FROM, BACK_FROM + STRIP_W, (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u) - BACK_FROM);
        put_row(&p.sheet[BAR].b, y, 0, STRIP_W, (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u));
    }
    p.made += STRIP_W * BAR_ROWS;
    made();
}
/* The line beside a split screen */
static void need_line(void)
{
    int y;
    if (p.line) return;
    if (chip_sheet(&p.sheet[SPLIT], NBT_SPLIT_W, SHEET_H, 1) != 0) { p.line = NONE; return; }          /* black only, until there is room: panel_take_back() */
    before_making();
    for (y = 0; y < NBT_H; ++y) { memcpy(row_room, d.split + y * NBT_SPLIT_W, NBT_SPLIT_W * 4); put_row(&p.sheet[SPLIT].b, y, 0, NBT_SPLIT_W, row_room); }
    p.made += NBT_SPLIT_W * NBT_H; p.line = 1;
    need_bar();
    made();
}
/* It stands as far left of the clock as in its usual place: 679 for a window at 752 (car's log). */
void panel_bar_back(const NbtRect *a)
{
    const int x = status_bar_x() - (752 - BACK_FROM);
    if (((p.split && bar_on_title()) || bar_aside()) && p.sheet[BAR].surface) refuse(chip_copy(&p.sheet[BAR], OVER, 256, a, x, 0, x + BACK_W, STATUS_H, 0, 0));
}
/* its ball: a pill at another place */
static void paint_ball(const NbtRect *dirty, int dx, int how)
{
    const int at = need_pill(NBT_BALL), x = NBT_SPLIT_LINE - NBT_PILL / 2 + dx, y = NBT_BALL_Y - NBT_PILL / 2;
    if (at != NONE) refuse(chip_copy(&l.pill, how, p.weight, dirty, x, y, x + NBT_PILL, y + NBT_PILL, at, 0));
}
/* The menu is seen up to the line; right of it nothing of what is below. dx: how far the window is from its place */
static void paint_line(const NbtRect *dirty, int dx)
{
    if (p.weight == 256) copy(PLAIN, SOLID, dirty, 0, NBT_SPLIT_SOLID + dx, 0, NBT_W, NBT_H, NBT_SPLIT_SOLID + dx - PLAIN_X, 0);
    if (p.line > 0) {
        copy(SPLIT, OVER, dirty, dx, NBT_SPLIT_X, 0, NBT_SPLIT_COARSE, NBT_H, 0, 0);
        chip_clip(dirty);
        if (NBT_SPLIT_COARSE + dx < NBT_W) refuse(chip_scale(&p.sheet[SPLIT], OVER, p.weight, NBT_SPLIT_FINE, 0, NBT_SPLIT_W, NBT_H, NBT_SPLIT_COARSE + dx, 0, NBT_W + dx, NBT_H));
        chip_begin();
    }
    paint_ball(dirty, dx, OVER_ANY);        /* half of it lies on the page beside it, which may be a map */
}
static void paint_pill(const NbtRect *dirty, int dx, int icon)
{
    const int at = need_pill(icon);
    if (at != NONE) refuse(chip_copy(&l.pill, OVER, p.weight, dirty, NBT_PILL_X + dx, NBT_PILL_Y, NBT_PILL_X + NBT_PILL + dx, NBT_PILL_Y + NBT_PILL, at, 0));
}
/* the panel's top without the back of the status bar, above title and glow */
static void paint_clean(const NbtSub *s, const NbtRect *dirty, int dx)
{
    NbtRect a = *dirty;
    if (p.split) {                                      /* no clock on all of the screen: right of the sheet it is all the same */
        if (dx < 0) copy(CLEAN, SOLID, dirty, 0, CLEAN_X + CLEAN_W + dx, 0, CLEAN_X + CLEAN_W, STATUS_H, CLEAN_W + dx, 0);
    } else if (s->far && a.x2 > FAR_X) {
        a.x2 = FAR_X;
        if (bar_aside()) copy(CLEAN, SOLID, dirty, 0, CLEAN_X, 0, CLEAN_X + CLEAN_W, STATUS_H, 0, 0);            /* the frame of its usual place is in PLAIN */
    }
    if (a.x1 < a.x2) copy(CLEAN, SOLID, &a, dx, CLEAN_X, 0, CLEAN_X + CLEAN_W, STATUS_H, 0, s->title ? CLEAN_H : 0);
}
/* PLAIN from x on. A panel at the left brings the background and the back of the status bar of another place: right of FAR_X it is that of its own. */
static void paint_plain(const NbtSub *s, const NbtRect *dirty, int dx, int x)
{
    const int end = dx < 0 ? (s->far ? FAR_X - dx : NBT_W) : NBT_W;
    copy(PLAIN, SOLID, dirty, dx, x, 0, end, NBT_H, x - PLAIN_X, 0);
    if (dx < 0) copy(PLAIN, SOLID, dirty, 0, end + dx, 0, NBT_W, NBT_H, end + dx - PLAIN_X, 0);
}
/* Pushed to the left the controller stands 3 pixels out of the window of its list, from 327 on. They are painted with what lies below them; p.out: so
 * often more, until both buffers are clean again. */
static void paint_push(const NbtSub *s, const NbtRect *dirty, int dx)
{
    static u32 kept;                                    /* the window whose piece of the screen lies in PUSH */
    const int left = s->push && s->push <= PUSH_ROW;
    NbtRect out = {PUSH_X + dx, dirty->y1 > PUSH_Y ? dirty->y1 : PUSH_Y, NBT_SUB_X + dx, dirty->y2 < PUSH_Y + PUSH_H ? dirty->y2 : PUSH_Y + PUSH_H}, all = *dirty;
    if ((left || p.out) && out.x2 > 0 && dirty->x1 == out.x2 && out.y1 < out.y2) {
        const int weight = p.weight;
        if (!on_buttons()) all_below(&out, panel_edges());
        else if (p.out && kept == p.window) refuse(chip_copy(&p.sheet[PUSH], SOLID, 256, &out, out.x1, PUSH_Y, out.x2, PUSH_Y + PUSH_H, BELOW_X, 0));
        else refuse(chip_take(&p.sheet[PUSH], out.x1, PUSH_Y, out.x2, PUSH_Y + PUSH_H, BELOW_X, 0));        /* a map's buttons, before the controller comes over them */
        kept = p.window;
        p.weight = weight; all.x1 = out.x1;
        if (left) p.out = 4; else --p.out;
    }
    if (s->push) copy(PUSH, OVER_ANY /* the ring below it has no controller: a map was seen through its left half (car, 0.11.8) */, &all, dx, PUSH_X, PUSH_Y, PUSH_X + PUSH_W, PUSH_Y + PUSH_H, (s->push - 1) % PUSH_ROW * PUSH_W, 0);
}
static void paint(const NbtSub *s, const NbtRect *dirty, int dx)
{
    const int row = s->row, small = is_small(s), controller = s->controller && !p.bare;
    if (!is_option(s, dx)) ground_until(dirty->x2);
    chip_begin();
    if (is_line(s)) { paint_line(dirty, dx + NBT_SUB_X - CIC_SPLIT_X); return; }
    if (p.weight < 256) {                               /* it comes or goes above something that is not ours: without bar and link */
        if (is_option(s, dx)) { paint_option(dirty, dx); return; }
        else if (small) { paint_small(dirty, dx, OVER, s->far); if (pill_icon(s) != NONE) paint_pill(dirty, dx, pill_icon(s)); }
        else {
            paint_plain(s, dirty, dx, SOLID_X);
            copy(EDGE, OVER, dirty, dx, EDGE_X, 0, SOLID_X, NBT_H, 0, 0);
        }
        if (s->controller) paint_hub(dirty, dx, s->arrows);
        if (s->title) copy(GLOW, SOLID, dirty, dx, GLOW_X, GLOW_Y, GLOW_X + GLOW_W, GLOW_Y + GLOW_H, 0, 0);
        if (s->far || p.split) paint_clean(s, dirty, dx);
        return;
    }
    if (is_option(s, dx)) { paint_option(dirty, dx); return; }
    if (small)                                          /* right of its edge the CIC does not paint what is below it */
    {
        const int from = SOLID_X + dx > PLAIN_X ? SOLID_X + dx : PLAIN_X;
        copy(PLAIN, SOLID, dirty, 0, from, SMALL_Y, EDGE_X + SMALL_W + dx, SMALL_Y + SMALL_H, from - PLAIN_X, SMALL_Y);
    }
    if (small) {                                        /* the list is seen through its hole */
        paint_small(dirty, dx, OVER_ANY, s->far);
        if (pill_icon(s) != NONE) paint_pill(dirty, dx, pill_icon(s));
    } else paint_plain(s, dirty, dx, SOLID_X);
    if (controller) {
        copy(EDGE, OVER_ANY, dirty, dx, EDGE_X, 0, SOLID_X, RING_Y, 0, 0);
        copy(RINGS, OVER_ANY, dirty, dx, EDGE_X, RING_Y, SOLID_X, RING_Y + RING_H, ring_x(place_of(s)), ring_y(place_of(s)));
        copy(EDGE, OVER_ANY, dirty, dx, EDGE_X, RING_Y + RING_H, SOLID_X, NBT_H, 0, RING_Y + RING_H);
        copy(LINKS, SOLID, dirty, dx, SOLID_X, LINK_Y, LINK_X + LINK_W, NBT_H, link_x(place_of(s)) + SOLID_X - LINK_X, 0);
    } else if (!small) {
        copy(EDGE, OVER_ANY, dirty, dx, EDGE_X, 0, SOLID_X, NBT_H, 0, 0);
        if (!dx || p.bare) copy(VOID, SOLID, dirty, dx, SOLID_X, RING_Y, SOLID_X + VOID_W, RING_Y + RING_H, 0, 0);
    }
    if (controller) paint_push(s, dirty, dx);
    if (s->title) copy(GLOW, SOLID, dirty, dx, GLOW_X, GLOW_Y, GLOW_X + GLOW_W, GLOW_Y + GLOW_H, 0, 0);
    if (is_far(s)) paint_clean(s, dirty, dx);
    if (!s->beside) panel_bar_back(dirty);
    if (is_row(row) && !p.bare) {
        const int y = band_y(row), h = band_h(row), at = band(row, s->width) * BAND_H, wide = s->far && dx < 0 && s->width > NBT_W - BAND_X, tail = wide && tail_of(s->width, dx), end = tail ? NBT_SUB_TAIL : wide || (dx < 0 && BAND_X + s->width <= LINES_X) ? LINES_X : NBT_W;        /* else the lines of the background go left with a short bar */
        copy(BANDS, SOLID, dirty, dx, BAND_X, y, end, y + h, 0, at);
        if (wide) copy(BANDS, SOLID, dirty, 0, end + dx, y, NBT_W, y + h, end + dx - BAND_X, at);        /* with the lines of the background that are there */
    }
    if (has_tools()) {                          /* EmptyElementVisible: the column goes on where there is no button */
        const int x = TOOL_X + dx, step = p.tools_step;
        int y;
        if (dirty->x1 < x + NBT_TOOL_W && dirty->x2 > x) for (y = p.tools_y; y < NBT_H; y += step) {
            copy(TOOLS, SOLID, dirty, dx, TOOL_X, y, TOOL_X + NBT_TOOL_W, y + NBT_TOOL_H < NBT_H ? y + NBT_TOOL_H : NBT_H, 0, NBT_LABEL_H);
            if (step > NBT_TOOL_H && y + step < NBT_H) copy(TOOLS, SOLID, dirty, dx, TOOL_X, y + NBT_TOOL_H, TOOL_X + NBT_TOOL_W, y + step, 0, NBT_LABEL_H + 8);
        }
        if (!p.bare) paint_stub(dirty, dx, 0, NBT_H);
    }
    if (p.pages) {
        int k;
        for (k = 0; k < 8; k += 7) {
            const int in = row == NBT_TOOL_PAGE + k, y = band_y(NBT_TOOL_PAGE + k);
            copy(TOOLS, SOLID, dirty, dx, PAGE_X, y, PAGE_X + NBT_TOOL_W, y + NBT_TOOL_H, (in ? 2 : p.front) * NBT_TOOL_W, NBT_LABEL_H);
        }
    }
}

/* ---- the first list of an application, at the left of the next one ---- */
static int in_front(u32 window);
/* HmiMain's own answer, the one its movements go by; "in front" of the window follows only with event 8, at the end */
static int is_focused(u32 window)
{
    const u32 owner = R32(window - CIC_PANEL_WINDOW + CIC_PANEL_OWNER), f = owner && !(owner & 3u) ? virtual_of(owner, CIC_OWNER_FOCUSED) : 0;
    return f && nbt_hmi(f, owner, 0, 0, 0) != 0;
}
static int is_covered(u32 id, u32 window);
static int is_panel(u32 window);
static int is_ours(u32 window);
static int alpha_of(u32 object)                         /* 0..256: the CIC fades what comes and what goes */
{
    const int a = R8(object + CIC_PANEL_ALPHA), most = R8(object + (is_letters(object) ? CIC_SPELLER_ALPHA_MAX : CIC_PANEL_ALPHA_MAX)), now = a < most ? a : most;
    return now >= 250 ? 256 : now + (now >> 7);          /* a movement of its own ends at 253 as well as at 255 */
}
/* FadeValue (listd_coldyn, title2d, labelcolor2d: hmi_fadeColor(InactiveColorInternal, .., .., FadeValue)): the texts of a menu without the focus are
 * COLOR_STATE_DEFAULT 100. */
enum { GREY = 100, GREY_SPLIT = 160 };

/* What is on the screen, read from the CIC's own windows each time: nothing of it is remembered from one pass to the next. */
typedef struct {
    enum { NOTHING, MENU, LISTS, BESIDE } kind;         /* MENU: the main menu, LISTS: an application, BESIDE: with a split screen */
    int menu, pages, open, half, focus, option_x, waits, over, under; /* under: a list is there, but the CIC has not put it above the main menu yet: it would be seen for a sixth of the screen; over: bar_on_title(); menu: the main menu is seen; open: the options menu is at 330; half: something is half seen, it comes or goes; waits: a list at 630 */
    u32 first, page[4], option, front;                  /* front: the panel with the focus, for a split screen */
    int bar, page_x;                                    /* the place of the status bar, of page[0] */
    NbtRect hole;                                       /* there the page in front shows what another program paints: a map, a film; x1 NBT_W = nowhere */
} Look;
typedef struct { Sheet *half[3]; int from; } Leaf;      /* a page as a picture, 1024 columns in two halves and, of a wider one, the tail; from: the column of the screen that its first one was */
static struct {
    int head;                           /* own_header() */
    int stood;                          /* the movement came to its end: what is seen is the page that comes, without its controller. Another key cuts it short: then the new one is mixed in without it, before it grows: half */
    int half;
    int on, mine, own, off, gone, timing, held, stopped;      /* mine: a pass of ours paints what the CIC has now; own: what is shown is ours; stopped: let_paint() */
    int stage, kind, begun, q, edge, sub, n, frames, news, waits, known, blind, watching, learnt;     /* learnt: painted so often for menus that were not known */    /* n: pictures of this step so far */
    u32 lock_us, show_us;                               /* of draw_us: until the chip was ours, and until the picture was taken */
    u32 strange;                                        /* a menu that stays unknown */
    NbtLink link;                       /* of the page that goes: link_goes(); in linked from link_x on */
    Sheet *linked;
    int link_x;
    u32 key_at, since, start, draw_us, worst_us, new_us, wait_ms, missed, bar_off, films, mixed;        /* films, mixed: movements, and those that only went over into the other picture; draw_us, worst_us: of our pictures, new_us: of paint_new(); bar_off: since when the CIC has its status bar off the screen, 0 = it is there */
    unsigned seen;                                      /* the number of the buffer that is seen */
    Look now, next;                                     /* what is seen, and what comes */
    NbtRect hole;                                       /* what is seen now shows a map there: Look.hole */
    int kept;                                           /* aims have the picture that comes */
    int over;                                           /* the status bar stands over their title, before and after */
    int wide;                                           /* a split screen comes with it, or goes */
    u32 menu;                                           /* menu_look() of what is seen */
    int at, low_at;                                     /* so far right of 330 stands the page that slides or lies flat, and the one that turns: beside a split screen -290, Vehicle status -250 .. */
    int split, away;                                    /* pages beside a split screen that stays; a page that has a place of its own (is_odd): its header goes with it */
    NbtRect room;                                       /* a movement is in here */
    NbtSub up, low;
    Leaf flat;                                          /* the page that is not turned */
    Leaf white, still;                                  /* the first list, its texts without their white; what lies below the pages */
    Sheet *rest;                                        /* right of white */
    Sheet *base;                                        /* what lies below the page that turns */
    Sheet *part;                                        /* the split screen */
    int bare;                                           /* the page that gets the focus comes with its pill alone (ControllerVisible 0): grow() */
    u32 others[OTHERS];                                 /* windows that are none of the menus: others() */
} e;
static void no_films(void) { if (!e.off) say("the chip does not do it: no movements"); e.off = 1; }
/* What the chip says to a copy: -1 = the picture is gone, HmiMain needed the memory; else it did not do it */
static void off(int bad) { if (bad > 0 && !e.gone && chip_fails()) no_films(); if (bad) e.gone = 1; }
static int split_is_there(void), split_is_on(void), split_stands(void), split_is_hidden(void);
static void split_above(void);
/* the panels of the application, from the front to the back */
typedef struct { u32 window; int x, under; } Panel;     /* under: the main menu still lies above it */
enum { PANELS = 16, SMALL_ONE = 40 };
static u32 windows_from_front(u32 *menu)                 /* the first node of the list that has the menus */
{
    u32 id = 0, record, list;
    *menu = menu_window(&id);
    record = *menu ? record_of(id, *menu) : 0;
    if (!record && p.lead) record = record_of(p.lead_id, p.lead);
    if (!record && l.window) record = record_of(l.id, l.window);
    record = record ? R32(record + CIC_REC_PARENT) : 0; list = record ? R32(record + CIC_REC_CHILDREN) : 0;
    return list ? R32(list) : 0;
}
static int panels(Panel *list)
{
    u32 menu, window, node = windows_from_front(&menu);
    int i, n = 0, under = 0;
    for (i = 0; node && i < 48 && n < PANELS; ++i, node = R32(node)) {
        const u32 r = R32(node + 8), listener = r ? R32(r + CIC_REC_LISTENER) : 0;
        window = listener - CIC_WINDOW_LISTENER;
        if (window == menu && is_visible(menu)) under = 1;
        if (!listener || (listener & 3u) || !is_panel(window)) continue;
        list[n].window = window; list[n].under = under; list[n++].x = (int)R32(r + CIC_REC_X);
    }
    return n;
}
/* Where a panel lets something through, down to the lower edge of the screen (its list of places): all of a map from 216 on, or a small one of 420 x 410 at (736, 70) */
static const NbtRect NO_HOLE = {NBT_W, NBT_H, NBT_W, NBT_H};
/* The menu of a plugin that waits, or one that is not seen any more: it has its place for the plugin's picture, but there is none. It counted as a map (car, 0.11.15): Vehicle Info with M Info
 * only faded over, and the main menu was black there until the CIC had closed it. */
static int has_no_picture(u32 window, int x) { return !alpha_of(window - CIC_PANEL_WINDOW) || (x > NBT_SUB_X && virtual_of(window, CIC_PEER_PAINT) == (u32)hook_tui); }
static NbtRect hole_of(u32 window, int x)
{
    const u32 list = R32(window - CIC_PANEL_WINDOW + CIC_PANEL_HOLES);
    u32 node = list && !is_letters(window - CIC_PANEL_WINDOW) ? R32(list) : 0;
    NbtRect h = NO_HOLE;
    int i;
    if (has_no_picture(window, x)) return h;
    for (i = 0; node && i < 8; ++i, node = R32(node)) {
        const u32 place = R32(node + 4);
        const int left = place ? x + (int)R32(place) : NBT_W, end = place ? left + (int)R32(place + 8) : 0, y = place ? (int)R32(place + 4) : 0;
        if (left >= NBT_W || end <= 0 || end <= left || y + (int)R32(place + 12) < NBT_H) continue;
        if (h.x1 == NBT_W) h.x2 = 0;
        if (left < h.x1) h.x1 = left > 0 ? left : 0;
        if (end > h.x2) h.x2 = end < NBT_W ? end : NBT_W;
        if (y < h.y1) h.y1 = y > 0 ? y : 0;
    }
    return h;
}
static int has_focus(u32 window) { return is_focused(window) || (is_letters(window - CIC_PANEL_WINDOW) && in_front(window)); }
static u32 menu_seen(void) { u32 id = 0; const u32 window = menu_window(&id); return window && record_of(id, window) && is_visible(window) ? window : 0; }
static void look_at(Look *k)
{
    Panel list[PANELS];
    const u32 menu = menu_seen();
    const int n = panels(list);
    int i;
    memset(k, 0, sizeof *k);
    k->hole = NO_HOLE;
    for (i = 0; i < n; ++i) {
        const u32 window = list[i].window;
        const int a = alpha_of(window - CIC_PANEL_WINDOW), x = list[i].x;
        if (!a) continue;
        if (a < 256) k->half = 1;
        if (list[i].under) k->under = 1;
        if (has_focus(window)) { k->focus = 1; k->front = window; }
        if (R32(window) == CIC_VT_OPTION_WINDOW) { k->option = window; k->option_x = x; k->open = x > 0 && x <= COVER_X; }
        else if (x == 0) { if (!k->first) k->first = window; }
        else if (x <= NBT_SUB_X) { if (!k->pages) { k->page_x = x; if (!k->open) k->hole = hole_of(window, x); } if (k->pages < 4) k->page[k->pages++] = window; }
        else if (x < NBT_W) { k->waits = 1; if (!k->pages && !k->open) k->hole = hole_of(window, x); }
    }
    if (k->first || k->pages) k->kind = LISTS;
    else if (menu && menu_opacity(menu)) { k->kind = MENU; k->menu = k->focus = 1; k->waits = 0; if (menu_opacity(menu) < 255) k->half = 1; }
    if (split_is_there()) {
        k->kind = BESIDE;
        if (k->hole.x2 > NBT_SPLIT_SOLID) k->hole.x2 = NBT_SPLIT_SOLID;         /* there the split screen is seen */
        if (k->hole.x1 >= k->hole.x2) k->hole = NO_HOLE;
        if (is_focused(p.split_window)) { k->focus = 1; k->front = p.split_window; }
    } else k->front = 0;
    k->bar = status_bar_x(); k->over = bar_on_title();
    if (k->bar < NBT_W) e.bar_off = 0; else if (!e.bar_off) e.bar_off = now_us();
}
/* A page that is wider than others stands elsewhere, and its options, too; our movements end at 330. Behind options at 330 all pages look the same: behind_options() */
static int is_odd(const Look *k) { return k->kind == LISTS && (k->open ? k->option_x != NBT_SUB_X : k->pages && k->page_x < NBT_SUB_X - BESIDE_STEP); }
static int is_same(const Look *a, const Look *b)
{
    int i;
    if (is_odd(a) != is_odd(b) || (is_odd(a) && a->page_x != b->page_x)) return 0;
    if (a->kind != b->kind || a->menu != b->menu || a->first != b->first || a->pages != b->pages || a->open != b->open || a->front != b->front || (a->open && a->option != b->option)) return 0;
    for (i = 0; i < a->pages; ++i) if (a->page[i] != b->page[i]) return 0;
    return 1;
}
/* The CIC moves its status bar to the menu that is to come before anything else of that one is there. With the menus as they were it stands in the header of
 * the last of them (0x8a58aa0): only a list that waits, or no longer does, moves it. */
static int bar_leaves(const Look *k, const Look *was)
{
    enum { STEP = 300 };                                /* from one list to the next one; less is no other header */
    const int by = k->bar - was->bar;
    return k->kind != BESIDE && was->bar && k->bar && (by >= STEP || by <= -STEP) && k->waits == was->waits && is_same(k, was);
}
static int has_page(const Look *k, u32 window) { int i; for (i = 0; i < k->pages; ++i) if (k->page[i] == window) return 1; return 0; }
static int has_menu(const Look *k) { return k->menu || k->first || k->pages; }
static u32 front_of(const Look *k) { return k->open ? k->option : k->pages ? k->page[0] : k->first; }

/* how each panel looked when it was painted last */
static struct { u32 window; NbtSub s; } subs[8], shown_subs[8];          /* shown: what is seen, while the CIC paints what comes */
static void remember(u32 window, int x)
{
    static unsigned next;
    unsigned i;
    Panel list[PANELS];
    const int n = panels(list);
    int k;
    for (k = 0; k < n && list[k].window != window; ++k) { }
    if (k == n) for (k = 0; k < n; ++k) if (list[k].x == x && virtual_of(list[k].window, CIC_PEER_PAINT) == CIC_PAINT_VIRTUAL) window = list[k].window;        /* it lies in that one, which has the movements */
    for (i = 0; i < sizeof subs / sizeof *subs && subs[i].window != window; ++i) { }
    if (i == sizeof subs / sizeof *subs) i = next++ % i;
    subs[i].window = window; subs[i].s = p.s;
}
static NbtSub sub_of(u32 window, int shown)
{
    unsigned i;
    NbtSub s;
    for (i = 0; i < sizeof subs / sizeof *subs; ++i) if ((shown ? shown_subs : subs)[i].window == window) return (shown ? shown_subs : subs)[i].s;
    s = p.next; s.row = NBT_SUB_NO_ROW;
    return s;
}

static int is_menu(const NbtSub *s) { return s->app == NBT_PILL_MENU; }       /* menu_sub() */
static void need_left(void) { if (l.no || l.lines >= LEFT_LINES) return; while (left_step(LEFT_LINES)) { } made(); }
static void need_hub(int arrows)                        /* the controller alone, with the arrows of this panel */
{
    NbtSub s = p.s;
    if (p.hubs >> arrows & 1u) return;
    s.arrows = arrows;
    s.controller = 1;
    while (!(p.hubs >> s.arrows & 1u) && step(&s, NBT_H)) { }
    made();
}
/* On a page that goes its light points to the row it had (ControllerRotation stays): the same picture with that row, but round, without the link. In the place of the one that points nowhere. */
static void need_hub_of(const NbtSub *s)
{
    enum { MIDDLE = NBT_PILL_Y + NBT_PILL / 2, CENTRE = NBT_PILL_X + NBT_PILL / 2, ROUND = 59 /* the link comes out of it beyond that */ };
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u), key[KEPT_KEY] = {'h'}, *of;
    NbtSub one = row_part(s->row, s->arrows, 0);
    int y, x, there = 0;
    if (s->row == NBT_SUB_NO_ROW || is_menu(s)) { need_hub(s->arrows); return; }
    memcpy(key + 6, &one, sizeof one);
    of = kept(key, HUB_W, RING_H, &there);
    before_making();
    for (y = 0; y < RING_H; ++y) {
        if (!there) {
            const int v = RING_Y + y - MIDDLE;
            nbt_sub_controller_line(&d, &one, RING_Y + y, HUB_X, HUB_X + HUB_W, line);
            for (x = HUB_X; x < HUB_X + HUB_W; ++x) if ((x - CENTRE) * (x - CENTRE) + v * v > ROUND * ROUND) line[x] = 0;
            if (of) memcpy(of + y * HUB_W, line + HUB_X, HUB_W * 4);
        }
        put_row(&p.sheet[HUB].b, y, s->arrows * HUB_W, (s->arrows + 1) * HUB_W, (there ? of + y * HUB_W : line + HUB_X) - s->arrows * HUB_W);
    }
    p.made += HUB_W * RING_H; p.hubs &= ~(1u << s->arrows);
    made();
}
/* The controller hangs on its page (root_controller.panel) and goes with it. On a page that goes it shrinks to a half of its size (ControllerScale
 * 1 -> 0.5 by frame 8 of 30 a second, half sine in), then the pill takes its place at frames 8 to 9 (ControllerVisible, PillObjectFade). On the page
 * that gets the focus it is there from frame 1 on and grows from a half in 5 frames (on entering 0x100D). ControllerSize 150 -> 80, a switch in the
 * middle, would cut a square out of it: left out. */
enum { CHANGE, SWITCH, FORWARD, BACK, DEEPER, UP, OPEN, CLOSE };          /* e.kind */
enum { AWAY_MS = 167 /* the main menu's controller */, HOLE_MS = 133 /* HoleMedium 1 -> 0, HoleSmall 0 -> 1 at frames 3 to 5 */, HOLE_BACK_MS = 150 /* back: at frames 4 to 5 */, PILL_MS = 267, PILL_IN_MS = 33, GROW_MS = 167 };
/* The main menu goes behind its options like any page (mainmenutable3d 0x100D -> 0x1004), but its controller is gone at frame 5, and the pill there at 6. */
static int gone_ms(void) { return is_menu(&e.low) && (e.kind == OPEN || e.kind == CHANGE) ? AWAY_MS : PILL_MS; }
/* how much of the pill is there: it comes on the last of the controller, or there would be a hole in between (owner's video 7495); NBT changes the one for the other within a frame */
static int pill_in(int ms, int gone) { const int in = (ms - gone + PILL_IN_MS) * 256 / PILL_IN_MS; return in < 0 ? 0 : in < 256 ? in : 256; }
static float hub_scale(int goes, int ms) { return goes ? 0.5f + 0.5f * tilt_ease(gone_ms() - ms, gone_ms()) : ms >= GROW_MS ? 1.0f : 0.5f + 0.5f * (float)(ms < 0 ? 0 : ms) / (float)GROW_MS; }
/* While the controller is held to a side its ring and glass are tipped, the arrows are not (controller3d, signals 1 to 8: 20 degrees in 67 ms): the middle of
 * that picture in PUSH, NONE = it is not */
static int tipped(int arrows)
{
    int way, n = key_tips(&way);
    if (!n) return NONE;
    n += PUSH_ROW * way;
    while (make_push(n, arrows, NBT_H)) { }
    made();
    chip_begin();
    return has_push() ? (n - 1) % PUSH_ROW * PUSH_W + PUSH_W / 2 : NONE;
}
enum { MENU_HUB = 4 };                                  /* with the place of its picture in arrows: the main menu's */
static int menu_hub(const NbtRect *a, int left, float u, float scale, int weight, int at)
{
    return card_paint(&p.sheet[HUB], OVER, weight, a, left, u, NBT_MENU_HUB / 2, scale * (float)NBT_MENU_HUB_ALL / (float)NBT_MENU_HUB, at * HUB_W + NBT_MENU_HUB / 2, NBT_MENU_HUB / 2);
}
static void page_pill(const NbtRect *a, int left, float u, int ms, int app, int weight);
static const NbtSub *comer(void) { return e.kind == BACK || e.kind == UP || e.kind == CLOSE ? &e.low : &e.up; }        /* the page that gets the focus */
static void page_hub(const NbtRect *a, int left, float u, int goes, int ms, int weight, int arrows)
{
    if (!goes && e.bare) { page_pill(a, left, u, PILL_MS, comer()->app, weight); return; }
    const int large = arrows & MENU_HUB, at = goes && ms < gone_ms() && !large ? tipped(arrows) : NONE;
    if (large) { if (!goes || ms < gone_ms()) off(menu_hub(a, left, u, hub_scale(goes, ms), weight, arrows - MENU_HUB)); return; }
    if (at != NONE) off(card_paint(&p.sheet[PUSH], OVER, weight, a, left, u, PUSH_H / 2, hub_scale(goes, ms), at, PUSH_H / 2));
    else if (!goes || ms < gone_ms()) off(card_paint(&p.sheet[HUB], OVER, weight, a, left, u, HUB_R, hub_scale(goes, ms), arrows * HUB_W + HUB_R, HUB_R));
}
static void page_pill(const NbtRect *a, int left, float u, int ms, int app, int weight)
{
    const int in = pill_in(ms, gone_ms()), w = in < weight ? in : weight, at = w > 0 ? need_pill(app) : NONE;
    if (at != NONE) off(card_paint(&l.pill, OVER, w, a, left, u, NBT_PILL / 2, 1.0f, at + NBT_PILL / 2, NBT_PILL / 2));
}
/* Beside a map that is seen through our picture yet, what is painted has to cover it: part_paint() */
static int over_map(void) { return e.wide && p.split_map ? OVER_ANY : OVER; }
/* the same on a page that slides: dx from its place */
static void slide_hub(const NbtRect *a, int dx, int goes, int ms, int arrows, int app)
{
    const int tip = goes && ms < PILL_MS ? tipped(arrows) : NONE, r = tip != NONE ? PUSH_H / 2 : HUB_R, from = tip != NONE ? tip - r : arrows * HUB_W;
    const int half = (int)((float)r * hub_scale(goes, ms) + 0.5f), x = NBT_PILL_X + NBT_PILL / 2 + dx, y = NBT_PILL_Y + NBT_PILL / 2, in = goes ? pill_in(ms, PILL_MS) : e.bare ? 256 : 0;
    if (x - half >= NBT_W) return;
    if (goes ? ms < PILL_MS : !e.bare) {
        NbtRect b = *a;
        chip_clip(&b);
        if (x + half <= NBT_W) off(chip_scale(&p.sheet[tip != NONE ? PUSH : HUB], over_map(), 256, from, 0, from + 2 * r, 2 * r, x - half, y - half, x + half, y + half));
        chip_begin();
    }
    if (in > 0) { const int at = need_pill(app); if (at != NONE) chip_copy(&l.pill, over_map(), in, a, x - NBT_PILL / 2, y - NBT_PILL / 2, x + NBT_PILL / 2, y + NBT_PILL / 2, at, 0); }
}

enum { SCREEN_X = LEFT_X - NBT_SUB_X, SCREEN_END = SCREEN_X + LEFT_W, FRONT_END = 600 /* the next list waits at 630 */ };
/* the panel of the next one: x of its window is beyond 0 and not yet at 630 */
static int lives(u32 window)                            /* HmiMain has it still */
{
    Panel list[PANELS];
    int n = panels(list);
    while (n-- > 0) if (list[n].window == window) return 1;
    return 0;
}
static void first_through(u32 window)                   /* a panel above it: what lies below is to be painted, too */
{
    unsigned i;
    if (R32(window + CIC_WINDOW_SEE)) return;
    /* the CIC takes it back with every opacity it sets: such a place is free again */
    for (i = 0; i < sizeof l.saw / sizeof *l.saw && l.saw[i] && lives(l.saw[i]) && is_visible(l.saw[i]) && R32(l.saw[i] + CIC_WINDOW_SEE); ++i) { }
    if (i < sizeof l.saw / sizeof *l.saw) { l.saw[i] = window; nbt_hmi(CIC_SEE_THROUGH, window, 1, 0, 0); }
}
/* A page over the first list, 0 = none. through: all of them are to let us see it */
static u32 first_over(u32 id, u32 window, int through)
{
    u32 over = 0;
    const u32 record = record_of(id, window), parent = record ? R32(record + CIC_REC_PARENT) : 0, list = parent ? R32(parent + CIC_REC_CHILDREN) : 0;
    u32 node = list ? R32(list) : 0;
    int i;
    for (i = 0; node && i < 48; ++i, node = R32(node)) {
        const u32 r = R32(node + 8), listener = r ? R32(r + CIC_REC_LISTENER) : 0, other = listener - CIC_WINDOW_LISTENER;
        if (!r || r == record) return over;
        if (listener && !(listener & 3u) && (int)R32(r + CIC_REC_X) > 0 && (int)R32(r + CIC_REC_X) < FRONT_END && is_panel(other) && alpha_of(other - CIC_PANEL_WINDOW)) {
            if (!through) return other;
            over = other; first_through(other);
        }
    }
    return over;
}
static int first_there(void) { return l.window && l.mode == LEFT && record_of(l.id, l.window) && is_visible(l.window); }
/* Only its strip lets the main menu's background through. */
int panel_lets_through(void)
{
    if (!l.window || p.under || !record_of(l.id, l.window) || !is_visible(l.window) || alpha_of(l.window - CIC_PANEL_WINDOW) != 256 || R32(l.window + CIC_WINDOW_SEE)) return NBT_W;
    return SOLID_X - NBT_SUB_X;
}
/* A pass of it begins. Its contents, turned, are a picture that is taken when all of it is painted flat: so the list above lets it through once a
 * second, and in the pass after any change of the menus; what the picture shows is never older. */
enum { OLD_US = 1000000 };
static void first_begin(u32 window, u32 ctx, int app)
{
    const u32 id = R32(ctx + CIC_CTX_ID), over = l.no ? 0 : first_over(id, window, 0);
    l.blank = 0;
    if (e.on && !e.mine) return;                        /* the CIC paints while a movement shows this picture */
    if (l.window != window || l.id != id) {
        static int told;                                /* after a direct key it comes into the picture late (car, 0.11.4), not so in the lab: when does the CIC show it? */
        if (e.now.pages && told < 12) { ++told; say("another first list %u ms after the last movement began, kind %d, %s", (unsigned)((now_us() - e.start) / 1000u), e.kind, e.on ? "still on" : "over"); }
        l.window = window; l.id = id; l.have = l.tries = 0; l.stale = 1;
    }
    l.app = app;
    l.mode = over ? LEFT : FLAT;
    if (!over) { l.stale = 1; return; }
    if (now_us() - l.at > OLD_US || l.front != p.front) l.stale = 1;            /* the CIC gives and takes its colours a little later than the place */
    p.fade = 0; p.s.title = 0;                          /* another one is in front of it: title2d and the list are grey, without the glow, from the start */
    need_left();
    need_pill(app);
}
static void first_let(void);
/* Before its contents are painted: what the picture of them needs below it. */
static void first_below_contents(u32 window, const NbtRect *a)
{
    if ((l.have && !l.stale) || (e.on && !e.mine)) return;
    if (a->x1 > SCREEN_X || a->y1 > 0 || a->x2 < SCREEN_END || a->y2 < NBT_H) {          /* below another panel it is not painted: once with it */
        if (l.tries < 3) { ++l.tries; if (first_over(l.id, window, 1)) nbt_hmi(CIC_INVALIDATE, window, 0, 0, 0); }
        else { first_let(); if (l.have) { l.stale = 0; l.at = now_us(); l.tries = 0; } }         /* the one we have stays */
        return;
    }
    chip_clip(a);
    off(chip_scale(&l.panel, SOLID, 256, CLEAR_X, 0, 256, NBT_H, SCREEN_X, 0, SCREEN_END, NBT_H));
    chip_begin();
    l.blank = 1;
}
static void first_let(void)                             /* the panel above hides it again */
{
    unsigned i;
    for (i = 0; i < sizeof l.saw / sizeof *l.saw; ++i) {
        if (l.saw[i] && lives(l.saw[i]) && is_visible(l.saw[i])) nbt_hmi(CIC_SEE_THROUGH, l.saw[i], 0, 0, 0);
        l.saw[i] = 0;
    }
}
static void first_take(void)
{
    int x;
    l.blank = 0;
    first_let();
    if (chip_take(&l.page, SCREEN_X, 0, SCREEN_END, NBT_H, 0, 0) != 0) { if (chip_fails()) no_left(); return; }
    for (x = NBT_SUB_X + 371; x < LEFT_X + LEFT_W; x += 8) {                    /* alphaFalloff 0.22, 0.5 through tex_step: all of it up to 371, nothing from 550 on */
        const int w = (x + 4 - NBT_SUB_X - 371) * 256 / (550 - 371);
        chip_dim(&l.panel, BLACK_X, &l.page, x - LEFT_X, x + 8 <= LEFT_X + LEFT_W ? 8 : LEFT_X + LEFT_W - x, NBT_H, w < 256 ? w : 256);
    }
    l.have = 1; l.stale = 0; l.at = now_us(); l.tries = 0; l.front = p.front;
}
/* It is going to be at the left: painted for its picture together with all else, not in a pass of its own */
static void first_early(void)
{
    if (!l.no && !e.off && l.window && (!l.have || l.stale) && record_of(l.id, l.window) && is_visible(l.window)) first_over(l.id, l.window, 1);
}
static int first_missing(void) { return !l.no && !e.off && first_there() && first_over(l.id, l.window, 0) && (!p.split || e.mine) && !l.have; }
static void left_panel(const NbtRect *a, float u, int wide, int weight)
{
    enum { COARSE_X = NBT_FINE_X + NBT_FINE_W, END_X = COARSE_X + NBT_COARSE_N * NBT_COARSE };
    const int rest = wide == FINE;                      /* the filter only where it stands: with it a movement had fewer pictures (car, 0.11.16). And only where it is seen: the CIC paints all of the screen for
                                                         * each step of the wheel, so not for the dark rest of the panel */
    if (rest) chip_smooth(1);
    off(left_strips(&l.panel, &l.ends, OVER, weight, a, u, NBT_FINE_X, COARSE_X, 0, 1, wide));
    if (rest) off(left_strips(0, &l.ends, OVER, weight, a, u, COARSE_X, END_X, NBT_FINE_W, NBT_COARSE, 2 * FINE));       /* the thin lines above and below */
    chip_smooth(0);
    off(left_strips(&l.panel, rest ? 0 : &l.ends, OVER, weight, a, u, COARSE_X, END_X, NBT_FINE_W, NBT_COARSE, SMOOTH));
}
/* The picture of the horizon (BackgroundHorizonImage) ends hard at x 640. In NBT the panel of the next page always lies there; the CIC has times without
 * one, while a menu comes or goes: then the lines run out. Ours, not NBT's. */
void panel_horizon(const NbtRect *a)
{
    enum { FROM = 440, END = 640, LAST = END + 24 /* the lineaments are 18 wider */, TOP = 240 };
    int x;
    if (l.no || e.off || l.lines < LEFT_LINES || !l.panel.surface || a->x2 <= FROM || a->x1 >= LAST || a->y2 <= TOP) return;
    for (x = END; x < LAST; x += 8) off(chip_copy(&l.panel, SOLID, 256, a, x, TOP, x + 8, NBT_H, BLACK_X, 0));
    chip_clip(a);
    off(chip_scale(&l.panel, OVER, 256, 0, NBT_H, END - FROM, SHEET_H, FROM, TOP, END, NBT_H));
    chip_begin();
}
/* It, turned by u, on the background that is there. large: with the ring of the controller, on a panel that lies flat */
static void first_draw(const NbtRect *a, float u, int large, int wide)
{
    if (large) {
        NbtRect b = *a;
        if (b.x2 > FAR_X) b.x2 = FAR_X;
        chip_begin();
        copy(PLAIN, SOLID, &b, -NBT_SUB_X, SOLID_X, 0, NBT_W, NBT_H, SOLID_X - PLAIN_X, 0);
        copy(CLEAN, SOLID, &b, -NBT_SUB_X, CLEAN_X, 0, CLEAN_X + CLEAN_W, STATUS_H, 0, 0);
        copy(EDGE, OVER, &b, -NBT_SUB_X, EDGE_X, 0, SOLID_X, NBT_H, 0, 0);
    } else left_panel(a, u, wide, 256);
    if (!l.have) return;
    if (wide == FINE) chip_smooth(1);
    off(left_strips(&l.page, 0, MIXED, 256, a, u, LEFT_X, LEFT_X + LEFT_W, 0, 1, wide));
    chip_smooth(0);
}
enum { TITLE_LOW = 78 };                                /* the title of a page that is turned ends above it */
static void first_at_rest(const NbtRect *a)
{
    Look k;
    if (!first_there()) return;
    look_at(&k);
    if (is_odd(&k)) {                                   /* a wide page leaves nothing of its title but the first letter */
        NbtRect low = *a;
        const int have = l.have;
        if (low.y2 > TITLE_LOW) low.y2 = TITLE_LOW;
        l.have = 0;
        if (low.y1 < low.y2) first_draw(&low, 1.0f, 0, FINE);
        l.have = have; low = *a;
        if (low.y1 < TITLE_LOW) low.y1 = TITLE_LOW;
        if (low.y1 < low.y2) first_draw(&low, 1.0f, 0, FINE);
    } else first_draw(a, 1.0f, 0, FINE);
    chip_smooth(1); page_pill(a, 1, 1.0f, 10000, l.app, 256); chip_smooth(0);
}
static int has_small(void) { return !l.no && l.lines >= LEFT_LINES; }
/* Beside a split screen the next list stands 40 to the right of the first one: of that its edge and its small button are seen, where the movement has left them. */
enum { NEXT_X = SOLID_X + CIC_BESIDE_X - NBT_SUB_X };
static void first_behind(const NbtRect *a)
{
    NbtRect left = *a;
    if (left.x2 > NEXT_X) left.x2 = NEXT_X;             /* the next list lies on the rest */
    if (left.x1 >= left.x2 || !has_small()) return;
    left_panel(&left, 1.0f, FINE, 256);
    chip_smooth(1); page_pill(&left, 1, 1.0f, 10000, l.app, 256); chip_smooth(0);
    chip_begin();
}
static int is_first_behind(const Look *k) { return k->kind == BESIDE && k->first && k->pages; }
/* The background, and below the status bar its back, if there is one: not with a split screen. */
static int ground_with(const NbtRect *a, int status)
{
    NbtRect left = *a;
    if (left.x2 > NBT_LEFT) left.x2 = NBT_LEFT;
    if (left.x1 < left.x2 && !menu_under(&left)) return 0;
    ground_until(a->x2);
    chip_begin();
    p.weight = 256;
    copy(PLAIN, SOLID, a, 0, NBT_LEFT, 0, NBT_W, NBT_H, NBT_LEFT - PLAIN_X, 0);
    if (!status) { need_clean(0, 0); made(); copy(CLEAN, SOLID, a, 0, NBT_LEFT, 0, CLEAN_X + CLEAN_W, STATUS_H, NBT_LEFT - CLEAN_X, 0); }
    else copy(PLAIN, SOLID, a, 0, STATUS_X, 0, NBT_LEFT, STATUS_H, STATUS_X - PLAIN_X, 0);
    return 1;
}
static int ground(const NbtRect *a) { return ground_with(a, !p.split); }
static int all_below(const NbtRect *a, int edge);
/* Its contents have been painted (event 5, for each area once more). */
static void first_after(u32 window, u32 ctx)
{
    NbtRect a;
    if (p.slot != FIRST || window != l.window || l.mode != LEFT) return;
    update_area(ctx, &a);
    if (a.x1 >= a.x2 || a.y1 >= a.y2) return;
    if (l.blank) first_take();
    all_below(&a, panel_edges());
}

/* ---- movements ----
 * The CIC paints; what of it is shown is up to us (hook_show, in place of its one call of lmgrUpdateVfb). When its menus change, it moves them in its own
 * time, 700 ms, and nothing of that is seen. The old picture stays on the screen until the CIC has all of the new menu. Then that one is painted hidden, with the
 * menus where the CIC is going to have them (look_ahead), and from the two a film of ours is made. The chip puts every picture of it together in the hidden
 * buffer, and it is shown when it is complete; so nothing is ever empty, and nothing is seen twice. While it runs the CIC does not paint (hold_loop, let_paint).
 * What a picture costs is what is painted of it (nbt_chip.c), and the car shows 60 in a second: nothing lies below what is opaque, and what does not move is
 * painted into the two buffers only (e.n).
 *   FILM   the movement; LAST: the CIC paints it as it is now; CROSS: over to that picture; END: until the CIC has finished, too */
enum { FILM = 1, LAST, CROSS, END, VEIL /* before the film: a map in the page that is seen goes dark, and the film has none */ };
enum { VEIL_MS = 117 };
enum { WIDE_MS = 200 /* a page of another width, a map: ours */,
       OUT_MS = 167, IN_MS = 500, IN_TEXT_MS = 600, IN_END_MS = 933, IN_LIST_MS = 750 /* the first list, and all beside a split screen: 54 of 72 frames a second */, CROSS_MS = 117, TURN_MS = 232 /* until then nothing moves: left_at() */,
       BEHIND_MS = 500, FLAT_AGAIN_MS = 667,       /* as in nbt_tilt.c */
       MENU_MS = 600, MENU_FRAMES = 30, MENU_WAIT = 20, MENU_IN_FROM = 183, MENU_OUT_MS = 300, MENU_FAR = 1350 /* 710 + 640 */, SIDE_END = 504,
       /* NBT's movements begin with a delay in which nothing moves; by then the CIC has painted for 100 to 150 ms */
       TURN_FROM = 133, DEEPER_FROM = 133, UP_FROM = 217, OPEN_FROM = 133, CLOSE_FROM = 200,
       COME_MS = 167, HOLD_MS = 450, PAGE_MS = 40 /* the menus that go and the page that comes are not always in one message */, KEY_MS = 600, HOLD_MOST_MS = 2500, BACK_AGAIN_MS = 50, FILM_MOST_MS = 5000, LOOK_MS = 25 /* so often while there is nothing to paint */,
       WAIT_X = 300 /* a list waits so far right of its place */, OPTION_FAR = 860, STRIP_X = SOLID_X - NBT_OPTION_PILL + OPTION_FAR, BIG_Y1 = 172, BIG_Y2 = 366 /* the large ring */,
       MENU_END = 1200 /* of the main menu's bar */, TEXTS_END = NBT_SUB_X + WAIT_X /* of what is seen of the first list beside the next one */,
       MAP_X = 840 /* CPeerL6NaviMapGauge of screen 9020: 140 in the split screen */,
       HUB_Y1 = RING_Y, HUB_Y2 = RING_Y + RING_H /* the link comes from above or below */, HUB_END = PUSH_X + PUSH_W - NBT_SUB_X /* of the first list */,
       REST_X = 1024,
       KEEP_X = 752 /* the status bar's texts begin here; left of it the title of a page may end */, HALF_W = 512, AIM_X = 256, BAND = 16 /* lines_from() */ };
static const NbtRect ALL = {0, 0, NBT_W, NBT_H};
int panel_moves(void) { return e.on || e.held; }
int panel_bare(void) { return p.bare; }
/* CPeer's movements of menus: kinds 5 to 17 (0x8963960, 0x8965a94). The others are the controller that gives way when it is pushed (0..3, 20..23), and small
 * things. 0 = none is on its way. */
static u32 switching(void)
{
    const u32 list = R32(CIC_ANIMATIONS), at = list ? R32(list) : 0, n = list ? R32(list + 4u) : 0;
    u32 i;
    for (i = 0; at && i < n && i < 32u; ++i) { const u32 kind = R32(at + 20u * i + 4u); if (kind >= 5u && kind <= 17u) return kind; }
    return 0;
}
/* The desktop's record of a menu: where it is on its way to, and how much of it will be seen (0x89af9b8, 0x89afb00). */
static u32 menu_of(u32 desktop, u32 owner)
{
    u32 node = R32(desktop + CIC_DESKTOP_MENUS);
    int i;
    for (i = 0; node && i < 24; ++i, node = R32(node)) if (R32(node + CIC_MENU_OWNER) == owner) return node;
    return 0;
}
static int has_controller(u32 window) { const u32 object = window - CIC_PANEL_WINDOW; return is_ours(window) && !is_letters(object) && R32(object + CIC_PANEL_CONTROLLER + CIC_PART_SHOWN) != 0; }
/* The last values of a menu, by the functions the CIC gives them with at each of its steps: place, opacity, and whether it is the one in front. */
static void put(u32 window, int x_now, int x, int opacity, int front)
{
    const u32 tell = virtual_of(window, CIC_WINDOW_EVENT);
    if (x_now != x) nbt_hmi(tell, window, 6, (u32)x, 0);
    if (alpha_of(window - CIC_PANEL_WINDOW) != (opacity ? 256 : 0)) {
        nbt_hmi(tell, window, 7, (u32)opacity, 0);
        nbt_hmi(virtual_of(window, CIC_WINDOW_OPACITY), window, (u32)opacity, 0, 0);
    }
    if (front || in_front(window) || has_controller(window)) nbt_hmi(tell, window, 8, front ? 0 : 10, 0);      /* its steps take the cursor and the controller away */
}
/* The menus as they will be when the CIC's movement has ended, for a picture of ours. Nobody sees it, and the CIC goes on in its own time: its next step gives
 * them its own values again. */
static void look_ahead(Look *k)
{
    const u32 desktop = switching() ? nbt_hmi(CIC_DESKTOP, 0, 0, 0, 0) : 0;
    if (desktop) {
        const u32 menu = menu_seen();
        Panel list[PANELS];
        const int n = panels(list);
        int i, lists = 0;
        for (i = 0; i < n; ++i) {
            const u32 window = list[i].window, node = menu_of(desktop, R32(window - CIC_PANEL_WINDOW + CIC_PANEL_OWNER));
            const int goes = !node || R32(node + CIC_MENU_CLOSES) || R32(node + CIC_MENU_APP) != R32(desktop + CIC_DESKTOP_APP);
            const int opacity = goes ? 0 : (int)R32(node + CIC_MENU_TO_OPACITY), x = goes ? list[i].x : (int)R32(node + CIC_MENU_TO_X);
            if (window == p.split_window) continue;
            if (opacity && R32(window) != CIC_VT_OPTION_WINDOW) lists = 1;
            put(window, list[i].x, x, opacity, !goes && has_focus(window));
        }
        if (split_stands()) nbt_hmi(virtual_of(p.split_window, CIC_WINDOW_EVENT), p.split_window, 8, is_focused(p.split_window) ? 0 : 10, 0);        /* the CIC does not move it, but tells it in ten steps that it has the focus, or has lost it */
        if (menu) {
            const u32 main = R32(menu - CIC_BG_WINDOW + CIC_BG_OWNER), node = main ? menu_of(desktop, main) : 0;
            R8(menu + CIC_MENU_ALPHA) = lists ? 0 : 255;
            if (node && !lists && (int)R32(node + CIC_MENU_TO_X) != menu_dx() + NBT_SUB_X) nbt_hmi(virtual_of(menu, CIC_WINDOW_EVENT), menu, 6, R32(node + CIC_MENU_TO_X), 0);
        }
    }
    look_at(k);
}
static int active(void) { return skin_on() && p.ready && !p.failed; }
static void hold_loop(void) { R32(CIC_LOOP_AT) = R32(CIC_LOOP_AT_2) = nbt_hmi(CIC_MS, 0, 0, 0, 0); }       /* its main loop paints 100 ms after the last time */
/* Nothing of what the CIC paints while a movement of ours runs would be seen: 16 times all of the screen. Its window manager counts who wants no
 * painting (0x8ae8ed4, 0x8ae8f64); we are one of them. */
static void let_paint(int yes)
{
    const u32 stopped = nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0) + CIC_MGR_STOPPED;
    if (e.stopped == !yes) return;
    e.stopped = !yes;
    R32(stopped) += yes ? (u32)-1 : 1u;
}
static void hold(void) { beat(); e.held = 1; e.since = now_us(); e.learnt = 0; let_paint(0); }
static void whole_pass(void)                            /* as the main loop does it (0x8204550), but hidden */
{
    const u32 windows = nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0), was = R32(windows + CIC_MGR_LOCKED);
    static const int xywh[4] = {0, 0, NBT_W, NBT_H};
    beat();
    areas_forget();
    nbt_hmi(CIC_WINDOWS_LOCK, windows, 0, 0, 0);
    nbt_hmi(CIC_ASK_WINDOW, windows, 0, (u32)xywh, 0);
    nbt_hmi(CIC_WISHES_CLEAR, windows, 0, 0, 0);
    nbt_hmi(CIC_WINDOWS_LOCK, windows, 1, 0, 0);
    nbt_hmi(CIC_UPDATE, 3, 0, 0, 0);
    nbt_hmi(CIC_WINDOWS_LOCK, windows, was, 0, 0);
}
/* What stands in the place of a split screen that is not seen: it was turned off, or the options cover it. Its window stays for 700 ms more, and in the car it does not paint any longer: the CIC
 * paints nothing below it, and what was there before stayed (0.9.2 to 0.11.1). So it is left out as long as we paint. */
enum { SPLITS = 4 };
static int split_out(u32 *out)
{
    u32 menu, node = windows_from_front(&menu);
    int i, n = 0;
    if (!split_is_hidden()) return 0;
    for (i = 0; node && i < 48 && n < SPLITS; ++i, node = R32(node)) {
        const u32 r = R32(node + 8);
        if (r && (int)R32(r + CIC_REC_X) == CIC_SPLIT_X && (int)R32(r + CIC_REC_W + 4u) == NBT_H && R32(r + CIC_REC_SHOWN)) { R32(r + CIC_REC_SHOWN) = 0; out[n++] = r; }
    }
    return n;
}
static void paint_new(Look *k)                          /* all of what comes, into the hidden buffer */
{
    const int stopped = e.stopped;
    const u32 t0 = now_us();
    Panel list[PANELS];
    u32 out[SPLITS];
    int i, there, n;
    look_ahead(k); there = panels(list); n = split_out(out);
    if (k->menu) menu_room();
    e.mine = 1; let_paint(1);
    if (!l.have) l.tries = 0;
    for (i = 0; i < 3; ++i) {
        const int was = there, split = p.split, over = bar_on_title();
        const Look before = *k;
        first_early();
        whole_pass(); there = panels(list); look_at(k);
        /* A window is known only when it has been painted once: a list, the options menu, the split screen, or the status bar on a title. The others have
         * been painted without it in front of them then. */
        if (!is_same(k, &before) || there != was || p.split != split || (p.split && bar_on_title() != over)) look_ahead(k);
        else if (!first_missing()) break;
    }
    while (n > 0) R32(out[--n] + CIC_REC_SHOWN) = 1;
    e.mine = 0; let_paint(!stopped);
    look_at(k);                                         /* a list may be there only now */
    if (i == 3 && !e.blind && first_missing()) { e.blind = 1; say("the first list was not painted"); }
    hold_loop();
    ++e.news; e.new_us += now_us() - t0;
}
static void show_new(void)
{
    const int stopped = e.stopped;
    e.own = 1; let_paint(1);
    nbt_hmi(CIC_UPDATE, 2, 0, 0, 0);
    e.own = 0; let_paint(!stopped);
}
/* The hidden buffer for copies of ours; HmiMain gets it from the layer manager in the same way (0x8ae70c0). */
static int frame_open(void)
{
    u32 t0;
    int bad;
    if (chip_screens(e.seen) != 0) { say("movements: surface %u cannot be read", e.seen); return -1; }
    nbt_hmi(CIC_FRAME_BEGIN, idraw(), 0, 0, 0); nbt_hmi(CIC_FRAME_END, idraw(), 0, 0, 0);
    if (!screen_buffer()) { say("movements: no buffer"); return -1; }
    t0 = now_us(); bad = chip_open(); e.lock_us += now_us() - t0;
    if (bad) { say("movements: the chip says %d", bad); return -1; }
    chip_begin();
    p.weight = 256;
    return 0;
}

/* ---- a page as a picture: 1024 columns in two halves, in PAGE, or in two sheets of the main menu, which are not seen while an application is open ---- */
static int at_half(const Leaf *f, int k) { return k < 2 && f->half[0] == f->half[1] ? k * HALF_W : 0; }
static Leaf page_leaf(void) { Leaf f; menu_leave_page(); f.half[0] = f.half[1] = &p.sheet[PAGE]; f.half[2] = 0; f.from = SOLID_X; return f; }
static Leaf lent_leaf(void) { Leaf f; f.half[0] = menu_lend(0); f.half[1] = menu_lend(1); f.half[2] = 0; f.from = SOLID_X; if (!f.half[0] || !f.half[1]) { e.gone = 1; f = page_leaf(); } return f; }
static Leaf with_tail(Leaf f)                           /* a page at 80 is 1134 wide; without the memory for it its last columns come at the end */
{
    Sheet *const s = &p.sheet[TAIL];
    if (e.away && (s->surface || chip_sheet(s, 256, SHEET_H, 1) == 0)) f.half[2] = s;
    return f;
}
static void leaf_take(Leaf *f, int seen, int from, int end)     /* columns from .. end - 1 of what is seen, or of the hidden buffer */
{
    int k;
    f->from = from = from > 0 ? from : 0;
    for (k = 0; k < 3 && f->half[k]; ++k) {
        const int x1 = from + k * HALF_W, x2 = x1 + HALF_W < end ? x1 + HALF_W : end;
        if (x1 < x2) off(seen ? chip_take_seen(e.seen, f->half[k], x1, 0, x2, NBT_H, at_half(f, k), 0) : chip_take(f->half[k], x1, 0, x2, NBT_H, at_half(f, k), 0));
    }
}
/* (x1, y1).. of a sheet into it, to the places of screen column x and line y */
static void leaf_put(const Leaf *f, const Sheet *s, int x1, int y1, int x2, int y2, int x, int y)
{
    int k;
    for (k = 0; k < 3 && f->half[k]; ++k) {
        const int a = f->from + k * HALF_W, from = x > a ? x : a, to = x + x2 - x1 < a + HALF_W ? x + x2 - x1 : a + HALF_W;
        if (from < to) off(chip_between(s, f->half[k], x1 + from - x, y1, x1 + to - x, y2, at_half(f, k) + from - a, y));
    }
}
static void leaf_clear(const Leaf *f, int x1, int y1, int x2, int y2)     /* nothing there, not even black */
{
    for (; x1 < x2; x1 += 256 - CLEAR_X) leaf_put(f, &l.panel, CLEAR_X, y1, x1 + 256 - CLEAR_X < x2 ? 256 : CLEAR_X + x2 - x1, y2, x1, y1);
}
/* its columns x1..x2-1 of the screen, lines y1..y2-1, painted dx further right */
static void leaf_copy(const Leaf *f, int how, int weight, const NbtRect *clip, int dx, int x1, int y1, int x2, int y2)
{
    int k;
    for (k = 0; k < 3 && f->half[k]; ++k) {
        const int a = f->from + k * HALF_W, from = x1 > a ? x1 : a, to = x2 < a + HALF_W ? x2 : a + HALF_W;
        if (from < to) off(chip_copy(f->half[k], how, weight, clip, from + dx, y1, to + dx, y2, at_half(f, k) + from - a, y1));
    }
}
/* The link of a page that goes, without its controller, where the main menu has that of a row beside the focus: it goes with the bar, not before it */
static void link_goes(const NbtSub *s)
{
    const int menu = is_menu(s), row = menu ? d.focus : s->row, w = menu ? (NBT_MENU_LINK_END - LINK_X + 7) & ~7 : LINK_W;
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    int y;
    e.linked = 0;
    if (row < 0 || (!menu && row == NBT_SUB_NO_ROW)) return;
    e.linked = menu_link_room(&e.link_x);
    if (!e.linked) return;
    nbt_draw_link_open(&d, menu, row, &e.link);
    before_making();
    for (y = e.link.y1; y < e.link.y2; ++y) {
        nbt_draw_link_alone(&e.link, y, LINK_X, LINK_X + w, line - LINK_X);
        put_row(&e.linked->b, y - e.link.y1, e.link_x, e.link_x + w, line - e.link_x);
    }
    p.made += w * (e.link.y2 - e.link.y1);
    made();
}
enum { HOLE_W = NBT_FINE_X + NBT_FINE_W - SOLID_X };     /* so much of the small hole lies right of the edge */
/* In the place of its controller the ring around it; or up to column small the small one of a page that goes, with the link of goes alone */
static void leaf_no_hub(const Leaf *f, int small, const NbtSub *goes, int link)
{
    enum { MIDDLE = NBT_PILL_Y + NBT_PILL / 2, STEP = 4, REACH = RING_Y + RING_H - MIDDLE < MIDDLE - RING_Y ? RING_Y + RING_H - MIDDLE : MIDDLE - RING_Y };
    const int x = SOLID_X + e.at, cut = x < f->from ? f->from - x : 0;         /* a page that begins left of the screen */
    int half = VOID_W, y;
    if (small) {                                        /* above and below the link stays as it is, and what else lies there (the buttons of the handbook's pages) */
        const int large = is_menu(goes), top = large ? BIG_Y1 : HOLE_Y1, end = large ? BIG_Y2 : HOLE_Y2;
        leaf_put(f, &p.sheet[PLAIN], SOLID_X - PLAIN_X, top, small - PLAIN_X, end, x, top);
        if (cut < HOLE_W) off(chip_onto(&l.panel, f->half[0], 256, SOLID_X - NBT_FINE_X + cut, HOLE_Y1, NBT_FINE_W, HOLE_Y2, at_half(f, 0) + x + cut - f->from, HOLE_Y1));
        if (link) link_goes(goes);
        if (link && e.linked) {
            const int from = top > e.link.y1 ? top : e.link.y1, to = end < e.link.y2 ? end : e.link.y2;
            if (from < to && cut < small - SOLID_X) off(chip_onto(e.linked, f->half[0], 256, e.link_x + SOLID_X + cut - LINK_X, from - e.link.y1, e.link_x + small - LINK_X, to - e.link.y1, at_half(f, 0) + x + cut - f->from, from));
        }
    } else for (y = 0; y + STEP <= REACH; y += STEP) {         /* round: the link goes up to it */
        while (half * half + y * y > VOID_W * VOID_W) --half;
        leaf_put(f, &p.sheet[VOID], 0, MIDDLE + y - RING_Y, half, MIDDLE + y + STEP - RING_Y, x, MIDDLE + y);
        leaf_put(f, &p.sheet[VOID], 0, MIDDLE - y - STEP - RING_Y, half, MIDDLE - y - RING_Y, x, MIDDLE - y - STEP);
    }
}
/* The lines at the right belong to the background, which stands still; the picture of the page has them, too. They are taken out of it right of what the
 * page has there, and round its scroll bar. */
typedef struct { int from, bar, bar_end; } Free;        /* from .. bar and from bar_end on there are only lines */
static Free free_lines(const Leaf *f, int y, int end)   /* for BAND lines from y on */
{
    enum { STEP = 8, BAR = 6, BAR_X = 1172 };           /* CPeerL6ScrollBar: at 1180 or 1212, its picture is less than 40 wide */
    const Buffer *const b = &f->half[1]->b;             /* LINES_X is in the second half */
    unsigned there = 0;                                 /* a bit for each column that has something of the page */
    Free r = {LINES_X, NBT_W, NBT_W};
    int i, k, last;
    for (k = 0; k < BAND; k += 2) {                     /* the CPU reads the video memory slowly: every eighth pixel; no word is as narrow as that */
        const volatile u32 *const a = (const volatile u32 *)(const void *)(b->vram + (size_t)(y + k) * b->stride) + at_half(f, 1) - f->from - HALF_W;
        const u32 *const c = d.right + (y + k) * (NBT_W - NBT_LEFT) - NBT_LEFT;         /* as PLAIN has it (nbt_sub_line) */
        for (i = 0; LINES_X + i * STEP < end; ++i) if (a[LINES_X + i * STEP] != c[LINES_X + i * STEP]) there |= 1u << i;
    }
    for (last = 31; last >= 0 && !(there >> last & 1u); --last) { }
    if (LINES_X + last * STEP >= BAR_X && !(there >> (last - BAR - 1) & 3u)) {         /* free left of it: no row reaches that far */
        r.bar = LINES_X + (last - BAR + 1) * STEP; r.bar_end = LINES_X + (last + 1) * STEP;
        for (last -= BAR; last >= 0 && !(there >> last & 1u); --last) { }
    }
    r.from = LINES_X + (last + 1) * STEP;
    return r;
}
static void leaf_no_lines(const Leaf *f, int end)
{
    Free was = {0, 0, 0};
    int y, top = LINES_Y;
    if (e.gone || !f->half[1]->b.vram) return;
    chip_wait();
    for (y = LINES_Y; y <= NBT_H; y += BAND) {
        const Free now = y < NBT_H ? free_lines(f, y, end) : was;
        if (y == LINES_Y) was = now;
        if (y < NBT_H && !memcmp(&now, &was, sizeof now)) continue;
        leaf_clear(f, was.from, top, was.bar, y); leaf_clear(f, was.bar_end, top, NBT_W, y);
        top = y; was = now;
    }
}
/* the options menu waits at the right */
static int has_strip(const Look *k) { return k->kind != BESIDE && k->option && k->option_x > NBT_SUB_X + WAIT_X; }
enum { LEAD_X = 684 };                                  /* a split screen with the focus begins here: the light of its button */
static int split_leads(int next) { const u32 front = next ? e.next.front : e.now.front; return front && front == p.split_window; }
static int is_options(const NbtSub *s) { return s->app >= NBT_APPS && s->app < 2 * NBT_APPS; }         /* draw_options(), draw_turn() */
/* ---- the bar, its lines and the link are gone with the first picture ----
 * No state of NBT but 0x100D has them, and nothing takes them away slowly. The row without them: the CIC's texts and pictures on it are what differs from the bar as we have drawn it (nbt_kept.c has that), and they
 * come on the background that is below. */
enum { GONE_PARTS = 6 };
static struct { int on, n, h, dx, x[GONE_PARTS + 1]; NbtRect at, link; } gone;      /* x: where its parts begin, of 256 columns at most */
static u32 mixed(u32 seen, u32 bar, u32 below, int rest)        /* the bar that is seen through it, 0..256, for what is below */
{
    u32 out = 255u;
    int i;
    for (i = 8; i < 32; i += 8) {
        const int c = (int)(seen >> i & 255u) + ((int)(below >> i & 255u) - (int)(bar >> i & 255u)) * rest / 256;
        out |= (u32)(c < 0 ? 0 : c > 255 ? 255 : c) << i;
    }
    return out;
}
static u32 on_ground(u32 seen, u32 bar, u32 below, int edge)     /* edge: beside it the bar alone is seen */
{
    const int red = (int)(bar >> 24) - (int)(bar >> 8 & 255u), is = (int)(seen >> 24) - (int)(seen >> 8 & 255u);
    int i;
    if (red >= 16) {                                    /* the bar is red, all that the CIC writes is grey, black or white: what is red in it is the bar that shines through */
        const int rest = is * 256 / red, green = (int)(seen >> 16 & 255u) - (int)(seen >> 8 & 255u) - ((int)(bar >> 16 & 255u) - (int)(bar >> 8 & 255u)) * rest / 256;
        if (rest >= -12 && rest <= 256 && green <= 4 && green >= -4) return mixed(seen, bar, below, rest < 0 ? 0 : rest);
    }
    if (edge) {                                         /* as much of the bar as this colour allows */
        int a = 0;
        for (i = 8; i < 32; i += 8) {
            const int b = (int)(bar >> i & 255u), c = (int)(seen >> i & 255u), part = c > b ? (c - b) * 256 / (255 - b) : c < b ? (b - c) * 256 / b : 0;
            if (part > a) a = part;
        }
        return mixed(seen, bar, below, 256 - a);
    }
    return seen;
}
static void gone_open(const NbtSub *s, int dx, int hidden)       /* of the page that is seen, or of the one in the hidden buffer, dx from 330 */
{
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u), key[KEPT_KEY] = {'s'}, *bar;
    Sheet *const t = &p.sheet[ROWS];
    NbtSub only;
    /* a long bar on a page that stands further left is painted in two pieces: paint_page() */
    const int wide = dx < 0 && s->width > NBT_W - BAND_X, cut = wide ? (tail_of(s->width, dx) ? NBT_SUB_TAIL : LINES_X) + dx : NBT_W;
    int y, k, there, x1 = BAND_X + dx, x2 = BAND_X + s->width + dx;
    static u32 rows[3][256 + 8];                        /* this line, and those above and below it */
    u32 *row[3], below[256];
    memset(&gone, 0, sizeof gone);
    if (!s->controller || !(is_row(s->row) || is_tool(s->row))) return;
    gone.dx = dx;
    gone.link.x1 = SOLID_X + dx; gone.link.x2 = (is_row(s->row) ? BAND_X : stub_at(s->row)) + dx;
    gone.link.y1 = LINK_Y; gone.link.y2 = NBT_H; gone.on = 1;
    if (!is_row(s->row)) return;
    /* the bar as make_band() had it drawn: BAND_X .. NBT_W - 1 of a page at 330 */
    memset(&only, 0, sizeof only);
    only.row = s->row; only.width = s->width; only.moved = tail_of(s->width, dx);
    gone.h = band_h(s->row);
    key[2] = BAND_X; key[3] = (u32)band_y(s->row); key[4] = NBT_W; key[5] = key[3] + (u32)gone.h;
    memcpy(key + 6, &only, sizeof only);
    bar = kept(key, NBT_W - BAND_X, gone.h, &there);
    if (!bar || !there || (!t->surface && chip_sheet(t, 256, SHEET_H, 1) != 0)) { gone.on = 0; return; }
    if (x1 < 0) { gone.on = 0; return; }
    if (x2 > e.room.x2) x2 = e.room.x2;
    x2 = (x2 + 7) & ~7;
    if (!wide && x2 > NBT_W + dx) x2 = NBT_W + dx;     /* the kept bar has no more columns */
    gone.at.x1 = x1; gone.at.x2 = x2; gone.at.y1 = band_y(s->row); gone.at.y2 = gone.at.y1 + gone.h < NBT_H ? gone.at.y1 + gone.h : NBT_H;
    for (gone.x[0] = x1; gone.x[gone.n] < gone.at.x2; ++gone.n) {
        const int from = gone.x[gone.n], to = from + 256 < gone.at.x2 ? from + 256 : gone.at.x2;
        if (gone.n == GONE_PARTS || (gone.n + 1) * gone.h > SHEET_H) { gone.on = gone.n = 0; return; }          /* no room for all of it: it goes with its page */
        gone.x[gone.n + 1] = from < cut && to > cut ? cut : to;
    }
    for (k = 0; k < gone.n; ++k) {
        const int from = gone.x[k], to = gone.x[k + 1];
        off(hidden ? chip_take(t, from, gone.at.y1, to, gone.at.y2, 0, k * gone.h) : chip_take_seen(e.seen, t, from, gone.at.y1, to, gone.at.y2, 0, k * gone.h));
    }
    before_making();
    only.row = NBT_SUB_NO_ROW; only.width = only.moved = 0;
    for (k = 0; k < 3; ++k) row[k] = (u32 *)(((size_t)rows[k] + 31u) & ~(size_t)31u);
    for (k = 0; k < gone.n; ++k) {
        const int w = gone.x[k + 1] - gone.x[k], from = gone.x[k] - (gone.x[k] < cut ? dx : 0) - BAND_X, high = gone.at.y2 - gone.at.y1;
        u32 *const out = line + 0;
        int i;
        get_row(&t->b, k * gone.h, 0, w, row[1]); memcpy(row[0], row[1], (size_t)w * 4);
        for (y = 0; y < high; ++y) {
            const u32 *const b = bar + y * (NBT_W - BAND_X) + from, *const over_ = y ? b - (NBT_W - BAND_X) : b, *const under = y + 1 < high ? b + (NBT_W - BAND_X) : b;
            u32 *const turn = row[0];
            if (y + 1 < high) get_row(&t->b, k * gone.h + y + 1, 0, w, row[2]); else memcpy(row[2], row[1], (size_t)w * 4);
            nbt_sub_line(&d, &only, gone.at.y1 + y, BAND_X + from, BAND_X + from + w, below - BAND_X - from);
#define BARE(line_, bar_, x_) (!(((line_)[x_] ^ (bar_)[x_]) & 0xffffff00u))
            {
                const u32 *const now = row[1], *const above = row[0], *const next = row[2];
                memcpy(out, below, (size_t)w * 4);      /* nearly all of it */
                for (i = 0; i < w; ++i) if ((now[i] ^ b[i]) & 0xffffff00u) out[i] = on_ground(now[i], b[i], below[i], (i && BARE(now, b, i - 1)) || (i + 1 < w && BARE(now, b, i + 1)) || BARE(above, over_, i) || BARE(next, under, i));
            }
#undef BARE
            put_row(&t->b, k * gone.h + y, 0, w, out);
            row[0] = row[1]; row[1] = row[2]; row[2] = turn;
        }
    }
    p.made += (u32)((gone.at.x2 - x1) * gone.h);
    made();
}
static void gone_paint(int weight, int link)                      /* over the page that is seen, in its place; the link is gone at once */
{
    int k;
    if (!gone.on) return;
    chip_begin();
    if (link) {
        enum { MIDDLE = NBT_PILL_Y + NBT_PILL / 2, ROUND = 66, STEP = 4 };
        NbtRect r = gone.link;
        int y, half = 0;
        r.y2 = MIDDLE - ROUND; copy(PLAIN, SOLID, &r, gone.dx, SOLID_X, 0, NBT_W, NBT_H, SOLID_X - PLAIN_X, 0);
        r.y1 = MIDDLE + ROUND; r.y2 = NBT_H; copy(PLAIN, SOLID, &r, gone.dx, SOLID_X, 0, NBT_W, NBT_H, SOLID_X - PLAIN_X, 0);
        for (y = 1 - ROUND; y < ROUND; y += STEP) {     /* round it */
            const int far = y < 0 ? -y - STEP : y;
            for (half = far < 0 ? ROUND : half; half * half + (far > 0 ? far * far : 0) < ROUND * ROUND; ++half) { }
            while (half && (half - 1) * (half - 1) + (far > 0 ? far * far : 0) >= ROUND * ROUND) --half;
            r.x1 = gone.link.x1 + half; r.y1 = MIDDLE + y; r.y2 = r.y1 + STEP;
            if (r.x1 < r.x2) copy(PLAIN, SOLID, &r, gone.dx, SOLID_X, 0, NBT_W, NBT_H, SOLID_X - PLAIN_X, 0);
        }
    }
    for (k = 0; k < gone.n; ++k) off(chip_copy(&p.sheet[ROWS], weight == 256 ? SOLID : OVER, weight, &gone.at, gone.x[k], gone.at.y1, gone.x[k + 1], gone.at.y2, 0, k * gone.h));
}
/* An options menu comes with its own header and clock, which the CIC has further right, over the header that is there, and goes with them (owner, 2027-01-02): 0 = not so,
 * 1 = there is no header below it in the same place, 2 = there is one: it lies still, under_take() */
static int own_header(const Look *menu, const Look *other)
{
    if (!menu->open || other->open || p.split || e.wide || e.away || !menu->hole.y1 || !other->hole.y1 || !is_aside(menu->bar) || is_aside(other->bar)) return 0;
    return other->bar > 0 && other->bar <= 752 + 20 ? 2 : 1;
}
static int clock_aside(void) { return !e.head && is_aside(e.now.bar); }
static int head_end(void) { return clock_aside() ? e.now.bar : STATUS_X; }       /* of the header that goes with a page, when the clock stays */
/* A page out of the picture that is seen, or the hidden one. small: it goes; status: the back of the status bar goes with it */
static void leaf_page(Leaf *f, int seen, const NbtSub *s, int small, int status)
{
    const Look *const k = seen ? &e.now : &e.next;
    const int beside = k->kind == BESIDE;
    leaf_take(f, seen, SOLID_X + e.at, NBT_W);
    if (seen && s->controller && !is_menu(s)) {
        int k;
        gone_open(s, e.at, 0);
        if (gone.on) leaf_put(f, &p.sheet[PLAIN], SOLID_X - PLAIN_X, gone.link.y1, gone.link.x2 - e.at - PLAIN_X, gone.link.y2, SOLID_X + e.at, gone.link.y1);
        for (k = 0; gone.on && k < gone.n; ++k) leaf_put(f, &p.sheet[ROWS], 0, k * gone.h, gone.x[k + 1] - gone.x[k], k * gone.h + gone.at.y2 - gone.at.y1, gone.x[k], gone.at.y1);
    }
    if (!status && clock_aside()) {               /* the glow of its title shines up to the frame of the clock; that one is painted above it: bar_on_top() */
        const int from = BACK_FROM - 3 + (seen ? e.now.bar - 752 : 0);
        need_clean(1, is_menu(s) ? NBT_APPS : s->app % NBT_APPS); made();
        leaf_put(f, &p.sheet[CLEAN], from - CLEAN_X, CLEAN_H, e.now.bar - CLEAN_X, CLEAN_H + STATUS_H, from, 0);
    }
    if (e.over || (beside && k->over)) {         /* the status bar stands on its title, and does not go with the page */
        need_clean(0, 0); made();
        leaf_put(f, &p.sheet[PLAIN], SOLID_X - PLAIN_X, 0, CLEAN_X - PLAIN_X, STATUS_H, SOLID_X + e.at, 0);
        leaf_put(f, &p.sheet[CLEAN], 0, 0, CLEAN_W, STATUS_H, CLEAN_X + e.at, 0);
    }
    if (has_strip(seen ? &e.now : &e.next)) {           /* it stands still */
        leaf_clear(f, STRIP_X, STATUS_H, NBT_W, NBT_H);
        if (e.away || (!beside && s == &e.up && e.kind != DEEPER && e.kind != UP)) leaf_put(f, &p.sheet[PLAIN], STRIP_X - PLAIN_X, STATUS_H, NBT_W - PLAIN_X, e.away ? NBT_H : LINES_Y, STRIP_X, STATUS_H);     /* slide() does not mix there */
    }
    if (beside) leaf_clear(f, split_leads(!seen) ? LEAD_X : NBT_SPLIT_BALL_X, 0, f->from + 2 * HALF_W, NBT_H);
    else if (is_options(s) || e.away) { if (!status) leaf_clear(f, head_end(), 0, NBT_W, STATUS_H); }          /* it takes its lines with it: a page of its own that comes over the other one */
    else {
        if (!status) leaf_clear(f, head_end(), 0, NBT_W, STATUS_H);
        leaf_no_lines(f, has_strip(seen ? &e.now : &e.next) ? STRIP_X : NBT_W);
    }
    if (s->controller) leaf_no_hub(f, is_menu(s) ? NBT_MENU_LINK_END : small || (e.bare && !seen) ? TOOL_X : 0, s, (!e.bare || seen) && (is_menu(s) || !gone.on));
    chip_begin();
}
static int come(int ms) { return ms <= 0 ? 0 : ms >= COME_MS ? 256 : ms * 256 / COME_MS; }      /* contentAlpha 0 -> 1, nbt_tilt.c */
static void need_hubs(void)
{
    const NbtSub *const in = comer(), *const out = in == &e.up ? &e.low : &e.up;
    if (in->controller && !e.bare) need_hub(in->arrows);
    if (out != in && out->controller && (e.bare || out->arrows != in->arrows)) need_hub_of(out); else if (out->controller) need_hub(out->arrows);
    need_pill(e.low.app); need_pill(e.up.app);
}
static void keep(int x1, int y1, int x2, int y2) { NbtRect a; a.x1 = x1; a.y1 = y1; a.x2 = x2; a.y2 = y2; off(chip_keep(e.seen, &a)); chip_begin(); }

/* ---- windows of the CIC that are none of its menus: a call, a warning, the parking pictures ----
 * A movement shows what was there when it began. When one of them comes or goes meanwhile, it ends at once; and one that covers the screen when the menus
 * are gone does not wait for others to come. */
static int others(u32 *list)                            /* those that are seen, in front of the menus; list[OTHERS] */
{
    u32 menu, node = windows_from_front(&menu);
    int i, n = 0;
    for (i = 0; node && i < 48 && n < OTHERS; ++i, node = R32(node)) {
        const u32 r = R32(node + 8), listener = r ? R32(r + CIC_REC_LISTENER) : 0, window = listener - CIC_WINDOW_LISTENER;
        if (!listener || (listener & 3u) || !R32(r + CIC_REC_SHOWN) || window == p.split_window || bar_is_in(r)) continue;
        if (window == menu ? menu_opacity(menu) != 0 : is_panel(window) || is_ours(window)) break;        /* is_ours: one that was never painted yet */
        if (window != menu && (int)R32(r + CIC_REC_W) >= SMALL_ONE && (int)R32(r + CIC_REC_W + 4u) >= SMALL_ONE) list[n++] = window;
    }
    for (i = n; i < OTHERS; ++i) list[i] = 0;
    return n;
}
static int is_in(u32 window, const u32 *list) { int i; for (i = 0; i < OTHERS; ++i) if (list[i] == window) return 1; return 0; }
static int others_changed(void)
{
    u32 now[OTHERS];
    int i;
    others(now);
    for (i = 0; i < OTHERS; ++i) if (!is_in(now[i], e.others) || !is_in(e.others[i], now)) return 1;
    return 0;
}
static int other_page(void)                             /* a new one, as large as the screen */
{
    u32 now[OTHERS], menu, node = windows_from_front(&menu);
    int i;
    others(now);
    for (i = 0; node && i < 48; ++i, node = R32(node)) {
        const u32 r = R32(node + 8), listener = r ? R32(r + CIC_REC_LISTENER) : 0, window = listener - CIC_WINDOW_LISTENER;
        if (listener && is_in(window, now) && !is_in(window, e.others) && (int)R32(r + CIC_REC_W) >= NBT_W && (int)R32(r + CIC_REC_W + 4u) >= NBT_H) return 1;
    }
    return 0;
}

/* The status bar stands where it is. Else it lies in the header of a list that waits, before or after: it goes and comes with the menus. */
static int bar_stays(void) { return !p.split && e.now.hole.y1 /* over a map it went dark with it */ && e.now.bar == e.next.bar && !(e.now.waits && e.next.waits && e.now.first != e.next.first) /* another list's header */; }
/* The options that wait at the right reach up beside it. They go or come: from there on the header is not what it was; else NBT_W. The CIC has its bar 59 further
 * right while the options are open (0x8a58bb2), so it does not stay then; not where a map has its own bar, or while it stands at the right itself. */
static int bar_end(void)
{
    return has_strip(&e.now) != has_strip(&e.next) && !p.split && e.now.hole.y1 && e.next.hole.y1 && e.now.bar < KEEP_X + WAIT_X / 2 ? STRIP_X : NBT_W;
}
/* Then it is above all that moves, and the title of a page that ended below it is gone. Right of it: as it is seen, or the background, with the options that stand there */
static void under_take(int seen)                        /* the header without the options: of the picture that is seen, or of the hidden one */
{
    Sheet *const t = &p.sheet[TAIL];
    int x, i;
    if (e.head != 2) return;
    if (!t->surface && chip_sheet(t, 256, SHEET_H, 1) != 0) { e.head = 1; return; }
    for (i = 0, x = KEEP_X; x < NBT_W; x += 256, ++i) {
        const int end = x + 256 < NBT_W ? x + 256 : NBT_W;
        off(seen ? chip_take_seen(e.seen, t, x, 0, end, STATUS_H, 0, i * STATUS_H) : chip_take(t, x, 0, end, STATUS_H, 0, i * STATUS_H));
    }
    chip_begin();
}
static void under_paint(int dx)                         /* as far as the options at dx leave it free */
{
    const int end = dx == OPTION_FAR ? STRIP_X : SOLID_X + dx < NBT_W ? SOLID_X + dx : NBT_W;
    NbtRect a;
    int x, i;
    if (e.head != 2 || end <= STATUS_X) return;
    a.x1 = STATUS_X; a.y1 = 0; a.x2 = end; a.y2 = STATUS_H;
    copy(PLAIN, SOLID, &a, 0, STATUS_X, 0, KEEP_X, STATUS_H, STATUS_X - PLAIN_X, 0);
    for (i = 0, x = KEEP_X; x < end; x += 256, ++i) off(chip_copy(&p.sheet[TAIL], SOLID, 256, &a, x, 0, x + 256 < NBT_W ? x + 256 : NBT_W, STATUS_H, 0, i * STATUS_H));
}
enum { AS_SEEN, EMPTY, WAITING };
static void bar_on_top(int right)
{
    const int end = right != AS_SEEN ? bar_end() : NBT_W;
    const NbtRect top = {STRIP_X, 0, NBT_W, STATUS_H};
    if (clock_aside()) {                          /* its frame stands further right, and the glow of a title that goes shines up to it */
        if (p.sheet[BAR].surface) off(chip_copy(&p.sheet[BAR], OVER, 256, &ALL, e.now.bar - (752 - BACK_FROM), 0, e.now.bar, STATUS_H, 0, 0));
        keep(e.now.bar, 0, end, STATUS_H);
    } else {
        copy(PLAIN, SOLID, &ALL, 0, STATUS_X, 0, KEEP_X, STATUS_H, STATUS_X - PLAIN_X, 0);
        keep(KEEP_X, 0, end, STATUS_H);
        if (is_aside(e.next.bar) && p.sheet[BAR].surface) off(chip_copy(&p.sheet[BAR], OVER, 256, &ALL, BACK_FROM, 0, STATUS_X, STATUS_H, 0, 0));       /* the page that comes has none there */
    }
    if (end == NBT_W) return;
    copy(PLAIN, SOLID, &ALL, 0, end, 0, NBT_W, STATUS_H, end - PLAIN_X, 0);
    if (right == WAITING) { need_option(); copy(OPTION, OVER, &top, OPTION_FAR, OPTION_X, 0, OPTION_X + NBT_OPTION_W, NBT_H, 0, 0); }
}
/* ---- from the picture that is seen to another one ----
 * That one is taken from the hidden buffer. Then each of the two buffers goes there by itself: a little more of it over what the buffer shows already. */
static struct { Leaf right; Sheet *left; unsigned sid[2]; int q[2], seen; } aims;
/* page: PAGE is free */
static void aim(int page)
{
    const int menu = e.next.kind == MENU;               /* its own pictures are needed */
    aims.right = page || menu ? page_leaf() : lent_leaf();
    leaf_take(&aims.right, 0, AIM_X, NBT_W);
    aims.left = menu ? &l.page : menu_lend_links();
    if (menu) l.have = 0;
    off(aims.left ? chip_take(aims.left, 0, 0, AIM_X, NBT_H, 0, 0) : -1);
    aims.sid[0] = aims.sid[1] = 0; aims.seen = 0;
}
/* So much of our picture over a map or a film, below what is new there; left of end */
static void veil(const NbtRect *hole, int end, int weight)
{
    enum { STEPS = 200 };                               /* the lowest rows of l.panel: so many of 255 parts, left to right, but for BLACK_X; nothing from here on (left_step) */
    const int part = weight * STEPS / 256 - 1;
    NbtRect a = *hole;
    if (a.x2 > end) a.x2 = end;
    off(chip_alpha(&l.panel, part >= BLACK_X ? BLACK_X : part < 0 ? STEPS : part, NBT_H, &a));
}
/* columns x1..x2-1 of the picture that comes */
static void aims_part(int how, int w, int x1, int y1, int x2, int y2)
{
    leaf_copy(&aims.right, how, w, &ALL, 0, x1 > AIM_X ? x1 : AIM_X, y1, x2, y2);
    if (aims.left && x1 < AIM_X) off(chip_copy(aims.left, how, w, &ALL, x1, y1, x2 < AIM_X ? x2 : AIM_X, y2, x1, y1));
}
/* ---- the controller, the link and the bar come when the movement is over ----
 * On entering 0x100D (selectiontable3d, mainmenutable3d, table3d, optiontable3d: the same), hung on the end of the movement (HmiMain3D 0x8a6616a), frames of 30 a second: the pill goes at 1 and the controller
 * is there, growing from a half by 5; the bar after 150 ms, at once; LinkEstablishing 0 at 5 -> 1000 at 23: a white head draws the link and both lines of the bar (fx_cursor_link). LinkLength 500, the corner
 * of the link at 250 of these, a line is 250 long whatever its width; the head reaches 100 to each side. A small button has the link alone. */
enum { BAR_MS = 150, LINK_MS = 600, CORNER_AT = 250, LINE_END = 500, HEAD = 100, GROW_TOP = 4, GROW_LOW = 4 /* the rows of the lines; what shines between them is the bar's */, KEPT_LINES = 336, KEPT_HEAD = 400, HEAD_W = 64, HEAD_H = 8, MENU_RIM = 92, RIM = 77, MENU_DISC = 82, DISC = 63 /* nbt_draw_link_open() */, PILL_Y = NBT_PILL_Y + NBT_PILL / 2 };
static struct {
    int on, poked, settled, focus, at_row, band, row, len;      /* poked: a key, or the wheel (the CIC has another row): all of it is there at once; settled: its own steps are over; focus: row of the main menu; at_row: of the list; row: there is a link; len: from the middle of the controller to its corner */
    int cx, rim, disc, x, y;                            /* its middle, its radius with the edge of the hole and without; the corner */
    int menu, line, dx, hub, linked;                         /* whose link it is, at a page so far from 330; hub: the place of its controller in HUB; linked: 1 = link_open() has it, -1 = no room */
    int grey;                                           /* the row that is seen has no focus yet: gone has it as it will be */
    NbtRect spare[2], link;                             /* around controller and link, and the bar: change() leaves them alone; of the link outside of the controller */
} g;
static void aims_less(int k, int how, int w, int x1, int y1, int x2, int y2)
{
    const NbtRect *const r = &g.spare[k];
    if (x1 >= x2 || y1 >= y2) return;
    if (k > 1) { aims_part(how, w, x1, y1, x2, y2); return; }
    if (r->x1 >= x2 || r->x2 <= x1 || r->y1 >= y2 || r->y2 <= y1) { aims_less(k + 1, how, w, x1, y1, x2, y2); return; }
    aims_less(k + 1, how, w, x1, y1, x2, r->y1);
    aims_less(k + 1, how, w, x1, r->y2, x2, y2);
    if (y1 < r->y1) y1 = r->y1;
    if (y2 > r->y2) y2 = r->y2;
    aims_less(k + 1, how, w, x1, y1, r->x1, y2);
    aims_less(k + 1, how, w, r->x2, y1, x2, y2);
}
static void aims_copy(int how, int w, int x1, int y1, int x2, int y2) { aims_less(g.on ? 0 : 2, how, w, x1, y1, x2, y2); }
/* What is seen has the pill yet: where does the other picture have its controller, its link and its bar? */
static void gone_open(const NbtSub *s, int dx, int hidden);
static void gone_paint(int weight, int link);
static int at_of(const Look *k);
static int at_rest(const Look *k) { return (k->kind == LISTS || k->kind == BESIDE) && !k->pages && !k->open ? -NBT_SUB_X : at_of(k); }        /* an application's first list stands at 0 */
static NbtSub menu_sub(int at);
static int panel_row(void) { return p.lead && record_of(p.lead_id, p.lead) ? (int)(R32(p.lead - CIC_PANEL_WINDOW + CIC_PANEL_ROW) & 255u) : NONE; }
static int grow_open(void)
{
    const int menu = e.next.menu && !e.next.open, dx = menu ? menu_dx() : at_rest(&e.next);
    const NbtSub s = menu ? e.up : sub_of(front_of(&e.next), 0);
    Sheet *const t = &p.sheet[TAIL];
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    NbtRect *const u = &g.spare[0], *const b = &g.spare[1];
    int i, x, y;
    memset(&g, 0, sizeof g);
    if ((!menu && !s.controller) || (!t->surface && chip_sheet(t, 256, SHEET_H, 1) != 0)) return 0;
    g.menu = menu; g.line = menu ? d.focus : s.row; g.dx = dx;
    g.focus = d.focus; g.at_row = panel_row(); g.cx = NBT_PILL_X + NBT_PILL / 2 + dx; g.rim = menu ? MENU_RIM : RIM; g.disc = menu ? MENU_DISC : DISC;
    if (g.cx <= 0) return 0;                            /* a page over a map: it has none on the screen */
    if (menu) {
        const NbtRect band = menu_band();
        g.band = g.row = d.focus >= 0;
        *b = band; b->x1 = NBT_MENU_LINK_END + dx; b->x2 = MENU_END + dx; b->y2 = b->y1 + 53; g.x = b->x1; g.y = b->y2 - 2;
    } else {
        g.band = is_row(s.row); g.row = g.band || is_tool(s.row);
        y = band_y(s.row);
        b->x1 = NBT_SUB_SPLIT - 1 + dx; b->x2 = BAND_X + s.width + dx; b->y1 = y; b->y2 = y + band_h(s.row) - 2;
        g.x = b->x1; g.y = b->y2 - 2;
        if (!g.band && g.row) { g.x = stub_at(s.row) + dx; g.y = y + NBT_TOOL_H; }
    }
    if (b->x2 > e.room.x2) b->x2 = e.room.x2;
    if (b->y2 > NBT_H) b->y2 = NBT_H;
    if (!g.band) memset(b, 0, sizeof *b);
    u->x1 = g.cx - g.rim; u->x2 = g.cx + g.rim; u->y1 = PILL_Y - g.rim; u->y2 = PILL_Y + g.rim;
    if (g.row) {
        const int ax = g.x - g.cx, ay = g.y - PILL_Y, far = ay < 0 ? -ay : ay;
        NbtRect *const k = &g.link;
        for (g.len = ax; g.len * g.len < ax * ax + ay * ay; ++g.len) { }
        if (g.len > CORNER_AT) g.len = CORNER_AT;
        k->x1 = g.cx + (g.rim - 14) * ax / g.len - 10; k->x2 = g.x + 4;            /* its width, and its tip */
        x = (g.rim - 14) * far / g.len;
        k->y1 = ay < 0 ? g.y - 8 : PILL_Y + x - 8; k->y2 = ay < 0 ? PILL_Y - x + 8 : g.y + 8;
        if (k->y2 > NBT_H) k->y2 = NBT_H;
        if (u->x2 < k->x2) u->x2 = k->x2;
        if (u->y1 > k->y1) u->y1 = k->y1;
        if (u->y2 < k->y2) u->y2 = k->y2;
        if (g.band && u->x2 > b->x1 + 4) u->x2 = b->x1 + 4;
        if (k->x2 > u->x2) k->x2 = u->x2;
    }
    if (u->x1 < 0) u->x1 = 0;
    if (b->x1 < 0) b->x1 = 0;
    if (u->x2 - u->x1 > 256 || u->y2 - u->y1 > KEPT_LINES) return 0;
    /* what it grows out of: the picture that is seen there, and the lines of the row without the bar's */
    off(chip_take_seen(e.seen, t, u->x1, u->y1, u->x2, u->y2, 0, 0));
    for (i = 0, x = b->x1; x < b->x2; x += 256, ++i) {
        const int end = x + 256 < b->x2 ? x + 256 : b->x2;
        off(chip_take_seen(e.seen, t, x, b->y1, end, b->y1 + GROW_TOP, 0, KEPT_LINES + i * GROW_TOP));
        off(chip_take_seen(e.seen, t, x, b->y2 - GROW_LOW, end, b->y2, 0, KEPT_LINES + 4 * GROW_TOP + i * GROW_LOW));
    }
    /* the head for the lines of the bar: white */
    before_making();
    for (y = 0; y < HEAD_H; ++y) {
        static const unsigned char LINE[HEAD_H] = {0, 53, 255, 255, 53, 0, 0, 0};      /* as the shader draws a line of the bar */
        for (x = 0; x < HEAD_W; ++x) {
            int a = x < HEAD_W / 2 ? x : HEAD_W - 1 - x;
            a = a * 255 / (HEAD_W / 2 - 1);
            a = a * LINE[y] / 255;
            line[x] = 0xffffff00u | (u32)a;
        }
        put_row(&t->b, KEPT_HEAD + y, 0, HEAD_W, line);
    }
    p.made += HEAD_W * HEAD_H;
    made();
    if (menu) { const NbtSub hub = menu_sub(0); g.hub = hub.arrows - MENU_HUB; } else { need_hub_of(&s); g.hub = s.arrows; }
    if (e.kind == BACK && g.band) { gone_open(&s, dx, 1); g.grey = gone.on; }
    g.on = 1;
    return 1;
}
static void before(const NbtRect *r) { const NbtRect *const u = &g.spare[0]; off(chip_copy(&p.sheet[TAIL], SOLID, 256, r, u->x1, u->y1, u->x2, u->y2, 0, 0)); }
static void there(int x1, int y1, int x2, int y2) { if (x1 < x2 && y1 < y2) aims_part(SOLID, 256, x1, y1, x2, y2); }
/* The controller as it will be, so large: as on a page that goes */
static void grow_hub(float scale)
{
    const int from = g.hub * HUB_W, size = g.menu ? NBT_MENU_HUB : 2 * HUB_R, half = (int)(scale * (float)(g.menu ? NBT_MENU_HUB_ALL / 2 : HUB_R) + 0.5f);
    if (half > g.cx) return;
    chip_clip(&ALL);
    off(chip_scale(&p.sheet[HUB], OVER, 256, from, 0, from + size, size, g.cx - half, PILL_Y - half, g.cx + half, PILL_Y + half));
    chip_begin();
}
/* The link while it is drawn. fx_cursor_link: it is seen up to the place "at" along it, and around that, HEAD to each side, it is whiter the nearer: what lies ahead is seen as much as it is white.
 * So the head has the form of the link itself. Kept of the last picture, in the sheet of the row without its bar: what is below the link, and the link three times: with its colour, with half of the white added to it,
 * and with all of it. The chip cannot add, it goes from the one to the next. */
enum { LINK_W_MOST = 128, LINK_H_MOST = 256 };
static void link_open(void)
{
    const NbtRect *const k = &g.link;
    const int w = k->x2 - k->x1, h = k->y2 - k->y1, ax = g.x - g.cx, ay = g.y - PILL_Y, from = k->x1 - g.dx;
    u32 *const link = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    static u32 last[LINK_W_MOST + 8], low[LINK_W_MOST + 8], white[LINK_W_MOST + 8], middle[LINK_W_MOST + 8];
    u32 *const is = (u32 *)(((size_t)last + 31u) & ~(size_t)31u), *const below = (u32 *)(((size_t)low + 31u) & ~(size_t)31u), *const bright = (u32 *)(((size_t)white + 31u) & ~(size_t)31u), *const half = (u32 *)(((size_t)middle + 31u) & ~(size_t)31u);
    Sheet *const t = &p.sheet[ROWS];
    int x, y, c;
    g.linked = -1;
    if (w <= 0 || h <= 0 || w > LINK_W_MOST || h > LINK_H_MOST || (!t->surface && chip_sheet(t, 256, SHEET_H, 1) != 0)) return;
    off(chip_take(t, k->x1, k->y1, k->x2, k->y2, 0, 0));
    before_making();
    for (y = 0; y < h; ++y) {
        const int v = k->y1 + y - PILL_Y;
        int good = -1;
        get_row(&t->b, y, 0, w, is);
        nbt_link_line(&d, g.menu, g.line, k->y1 + y, from, from + w, link - from);
        for (x = 0; x < w; ++x) {
            const int u = k->x1 + x - g.cx, tip = u > ax - 6 && v > ay - 6 && v < ay + 6;          /* there the line of the bar begins */
            int a = (int)(link[x] & 255u);
            u32 out = is[x] | 255u;
            if (a) {                                    /* the controller is in this picture, too: the link comes out of it */
                const int far = u * u + v * v, off_ = u * ay - v * ax;
                if (far < (g.disc - 3) * (g.disc - 3) || (far < (g.disc + 2) * (g.disc + 2) && (off_ > 5 * g.len || off_ < -5 * g.len))) a = 0;
            }
            bright[x] = half[x] = 0;
            if (!a) link[x] = 0;
            else {
                bright[x] = 0xffffff00u | (u32)a;
                for (half[x] = (u32)a, c = 8; c < 32; c += 8) { const u32 b = (link[x] >> c & 255u) + 128u; half[x] |= (b < 255u ? b : 255u) << c; }
                if (a > 160) continue;                  /* too little is seen of what is below */
                for (out = 255u, c = 8; c < 32; c += 8) {
                    const int b = ((int)(is[x] >> c & 255u) * 255 - (int)(link[x] >> c & 255u) * a) / (255 - a);
                    out |= (u32)(b < 0 ? 0 : b > 255 ? 255 : b) << c;
                }
            }
            if (tip) continue;
            below[x] = out;
            if (x - good > 1) {                         /* between what is at its two sides */
                int i;
                for (i = good + 1; i < x; ++i) for (below[i] = 255u, c = 8; c < 32; c += 8) {
                    const int n = (int)(out >> c & 255u), m = good < 0 ? n : (int)(below[good] >> c & 255u);
                    below[i] |= (u32)(m + (n - m) * (i - good) / (x - good)) << c;
                }
            }
            good = x;
        }
        for (x = good + 1; x < w; ++x) below[x] = good < 0 ? is[x] : below[good];
        put_row(&t->b, y, 0, w, below);
        put_row(&t->b, y, LINK_W_MOST, LINK_W_MOST + w, link - LINK_W_MOST);
        put_row(&t->b, LINK_H_MOST + y, 0, w, bright);
        put_row(&t->b, LINK_H_MOST + y, LINK_W_MOST, LINK_W_MOST + w, half - LINK_W_MOST);
    }
    p.made += (u32)(w * h * 4);
    made();
    g.linked = 1;
}
static void link_piece(int white /* halves of it */, int weight, int from, int to, int high)       /* its columns or its lines from .. to - 1 */
{
    const NbtRect *const k = &g.link;
    const int x = high ? 0 : from - k->x1, y = high ? from - k->y1 : 0;
    if (weight > 0 && from < to) off(chip_copy(&p.sheet[ROWS], OVER, weight, &ALL, k->x1 + x, k->y1 + y, high ? k->x2 : to, high ? to : k->y2, x + (white < 2 ? LINK_W_MOST : 0), y + (white ? LINK_H_MOST : 0)));
}
static void link_paint(int at)
{
    enum { STEP = 4 };
    const NbtRect *const k = &g.link;
    const int ax = g.x - g.cx, ay = g.y - PILL_Y, high = ay * ay >= ax * ax, way = high ? ay : ax, zero = high ? PILL_Y : g.cx, begin = high ? k->y1 : k->x1, end = high ? k->y2 : k->x2;
    int i, whole = end, until = begin;                  /* where the head is not any more: in one piece */
    if (!g.linked) link_open();
    if (g.linked < 0 || at >= CORNER_AT + HEAD) return;                /* the last picture has it */
    off(chip_copy(&p.sheet[ROWS], SOLID, 256, &ALL, k->x1, k->y1, k->x2, k->y2, 0, 0));
    for (i = begin; i < end; i += STEP) {
        const int to = i + STEP < end ? i + STEP : end, t = CORNER_AT - g.len + (2 * i + STEP - 2 * zero) * g.len / (2 * way), far = t < at ? at - t : t - at, hl = far < HEAD ? 256 - far * 256 / HEAD : 0;
        const int more = hl > 128, next = more ? 2 * hl - 256 : 2 * hl, all = t <= at ? 256 : hl;            /* so much of the next one over this one; all: how much is seen of both */
        if (!hl) { if (t <= at) { if (i < whole) whole = i; until = to; } continue; }
        link_piece(more, all == 256 ? 256 : all * (256 - next) / (256 - all * next / 256), i, to, high); link_piece(more + 1, all * next / 256, i, to, high);
    }
    link_piece(0, 256, whole, until, high);
}
/* What is left of its circle changes with all that is around it: change() */
static void corners(const NbtRect *u)
{
    enum { STEP = 8 };
    int y, half;
    if (aims.seen > 0) for (y = u->y1; y < u->y2; y += STEP) {
        const int a = y - PILL_Y, b = a + STEP, far = a >= 0 ? a : b <= 0 ? -b : 0;
        for (half = 0; half * half + far * far < g.rim * g.rim; ++half) { }
        if (u->x1 < g.cx - half) aims_part(aims.seen < 256 ? OVER : SOLID, aims.seen, u->x1, y, g.cx - half, y + STEP < u->y2 ? y + STEP : u->y2);
    }
}
static int grow(int ms)                                 /* 0 = all of it is there */
{
    const NbtRect *const u = &g.spare[0], *const b = &g.spare[1];
    const int at = ms <= GROW_MS ? 0 : (ms - GROW_MS) * 1000 / LINK_MS, wide = b->x2 - b->x1, middle = b->x1 + wide * (at - CORNER_AT) / CORNER_AT;
    int i, x;
    /* The CIC's own movement may go on a little longer than ours, and its steps ask for everything: these are forgotten, all is painted once more at the end. */
    if (switching() || !g.settled) { areas_forget(); g.settled = !switching(); }
    if (g.focus != d.focus || g.at_row != panel_row()) g.poked = 1;
    if (g.poked || (at >= (g.band ? LINE_END + HEAD : CORNER_AT + HEAD)) || (!g.row && ms >= GROW_MS)) {
        there(u->x1, u->y1, u->x2, u->y2); there(b->x1, b->y1, b->x2, b->y2);
        return 0;
    }
    before(u);
    if (ms < GROW_MS) corners(u);
    if (ms >= GROW_MS) {
        there(u->x1, u->y1, u->x2, u->y2);
        if (g.row) link_paint(at);
    } else if (ms >= PILL_IN_MS) grow_hub(hub_scale(0, ms));
    if (g.band) {
        const int end = at <= CORNER_AT ? b->x1 : middle < b->x2 ? middle : b->x2, half = wide * HEAD / CORNER_AT;
        if (ms >= BAR_MS) there(b->x1, b->y1 + GROW_TOP, b->x2, b->y2 - GROW_LOW);
        else if (g.grey) gone_paint(ms >= CROSS_MS ? 256 : 80, 0);
        there(b->x1, b->y1, end, b->y1 + GROW_TOP); there(b->x1, b->y2 - GROW_LOW, end, b->y2);
        for (i = 0, x = b->x1; x < b->x2; x += 256, ++i) {
            const int from = x > end ? x : end, to = x + 256 < b->x2 ? x + 256 : b->x2;
            if (from >= to) continue;
            off(chip_copy(&p.sheet[TAIL], SOLID, 256, b, from, b->y1, to, b->y1 + GROW_TOP, from - x, KEPT_LINES + i * GROW_TOP));
            off(chip_copy(&p.sheet[TAIL], SOLID, 256, b, from, b->y2 - GROW_LOW, to, b->y2, from - x, KEPT_LINES + 4 * GROW_TOP + i * GROW_LOW));
        }
        if (at > CORNER_AT - HEAD) {
            chip_clip(b);
            off(chip_scale(&p.sheet[TAIL], OVER, 256, 0, KEPT_HEAD, HEAD_W, KEPT_HEAD + HEAD_H, middle - half, g.y - 3, middle + half, g.y - 3 + HEAD_H));
            for (i = 0; i <= 8; ++i) {                  /* the upper one comes out of nothing in its first 64 pixels */
                NbtRect part = *b;
                part.x1 += 8 * i; if (i < 8) part.x2 = part.x1 + 8;
                if (part.x1 >= middle + half || part.x2 <= middle - half || part.x1 >= b->x2) continue;
                chip_clip(&part);
                off(chip_scale(&p.sheet[TAIL], OVER, i < 8 ? 32 * i + 16 : 256, 0, KEPT_HEAD, HEAD_W, KEPT_HEAD + HEAD_H, middle - half, b->y1 - 1, middle + half, b->y1 - 1 + HEAD_H));
            }
            chip_begin();
        }
    }
    return 1;
}
/* The map in the page that is seen goes dark. The hidden buffer is needed for that: what it had is kept until the film begins. */
static int go_dark(int ms)
{
    const unsigned sid = screen_buffer()->sid;
    const int q = ms >= VEIL_MS ? 256 : ms * 256 / VEIL_MS;
    if (!e.begun) { aim(1); e.kept = 1; }
    if (aims.sid[0] != sid && aims.sid[1] != sid) { const int i = aims.sid[0] != 0; aims.sid[i] = sid; aims.q[i] = 0; keep(0, 0, NBT_W, NBT_H); }
    if (!e.begun && e.now.kind == LISTS) { const NbtSub s = sub_of(front_of(&e.now), 1); gone_open(&s, at_rest(&e.now), 0); gone_paint(256, 1); }
    if (e.hole.y1) veil(&e.hole, NBT_W, q);
    else {                                              /* with the clock and the scale that lie on it */
        const int i = aims.sid[0] == sid ? 0 : 1, w = aims.q[i] >= 256 ? 256 : (q - aims.q[i]) * 256 / (256 - aims.q[i]);
        chip_clip(&e.hole);
        if (w > 0) off(chip_scale(&l.panel, w >= 256 ? SOLID : OVER_ANY, w, BLACK_X, 0, BLACK_X + 8, NBT_H, e.hole.x1, 0, e.hole.x2, NBT_H));
        chip_begin();
        aims.q[i] = q;
    }
    return q < 256;
}
static int change(int ms, int whole)                    /* 0 = it is there */
{
    const unsigned sid = screen_buffer()->sid;
    const int q = ms >= whole ? 256 : ms <= 0 ? 0 : ms * 256 / whole, i = aims.sid[0] == sid || !aims.sid[0] ? 0 : 1;
    const int still = e.stage == FILM && bar_stays();  /* the status bar is not mixed with itself: it would get darker */
    const NbtRect was = e.stage == CROSS ? e.hole : NO_HOLE, is = e.stage == CROSS ? e.next.hole : NO_HOLE;
    const int side = has_strip(&e.next) && e.next.option_x < NBT_W ? STRIP_X : NBT_W;         /* side: where the options wait nothing is seen through; beside a small map the CIC has them off the screen */
    int w, how;
    if (aims.sid[i] != sid) {
        aims.sid[i] = sid; aims.q[i] = aims.seen; keep(0, 0, NBT_W, NBT_H);
        if (still) bar_on_top(AS_SEEN);
        const int end = was.x2 < is.x2 ? was.x2 : is.x2;
        if (was.x1 < side && is.x1 < side) aims_copy(SOLID, 256, was.x1 > is.x1 ? was.x1 : is.x1, was.y1 > is.y1 ? was.y1 : is.y1, end < side ? end : side, NBT_H);        /* the map before and after: what lies on it does not go over the map to another place */
    }
    w = aims.q[i] >= 256 ? 0 : (q - aims.q[i]) * 256 / (256 - aims.q[i]); how = w >= 256 ? SOLID : was.x1 < NBT_W || is.x1 < NBT_W ? OVER_ANY : OVER;
    if (w > 0) {
        const int map = how != SOLID && e.next.kind == BESIDE && p.split_map, end = map ? MAP_X : NBT_W;       /* there our picture is transparent: no mixing; black comes over a menu that was there, the map's own scale stays */
        if (how != SOLID && is.x1 < was.x1 && is.x1 < side) veil(&is, was.x1 < side ? was.x1 : side, 256 - q);
        aims_copy(how, w, 0, 0, still ? STATUS_X : end, STATUS_H);
        if (still && bar_end() < NBT_W) aims_copy(how, w, bar_end(), 0, end, STATUS_H);
        aims_copy(how, w, 0, STATUS_H, end, NBT_H);
        if (map && e.now.kind != BESIDE && !e.wide) { chip_begin(); off(chip_scale(&l.panel, OVER, w, BLACK_X, 0, BLACK_X + 8, NBT_H, MAP_X, 0, NBT_W, NBT_H)); }
        aims.q[i] = q;
    }
    aims.seen = q;
    return q < 256;
}

/* before and after */
static int strip_stays(void) { return has_strip(&e.now) && has_strip(&e.next); }
/* The options menu at the right, below the header; with its top when the clock goes with the menus: not where a map has its own bar up there */
static int strip_top(void) { return bar_stays() || !e.now.hole.y1 || !e.next.hole.y1 ? STATUS_H : 0; }
static void paint_strip(void)
{
    const NbtRect below = {STRIP_X, strip_top(), NBT_W, NBT_H};
    need_option();
    copy(OPTION, OVER, &below, OPTION_FAR, OPTION_X, 0, OPTION_X + NBT_OPTION_W, NBT_H, 0, 0);
}
static int fresh(void) { return e.n < 2; }              /* this buffer has nothing of the movement yet */
/* The background with what stands still on it, at the first two pictures; then where something moves: r[0..n-1] */
static void grounds(const NbtRect *r, int n)
{
    const int bar = bar_stays();
    if (fresh()) { ground_with(&ALL, bar); if (strip_stays()) paint_strip(); return; }
    for (; n > 0; --n, ++r) if (r->x1 < r->x2 && r->y1 < r->y2) {
        ground_with(r, bar);
        if (r->x2 > STRIP_X && r->y2 > strip_top() && strip_stays()) paint_strip();
    }
}

/* ---- another application, or the main menu ----
 * NBT (mainmenutable3d, table3d): 0x100D -> 0x200, contents and panel go in 167 ms, in their place. The controller of the main menu shrinks to a half by frame 5
 * before that and is gone (ControllerScale, ControllerVisible): it needs a picture of its own, in the place of the one without arrows; below it is the panel with
 * the small mould. Then 0x100 -> 0x100D: what comes swings in from the left, its contents from frame 15 to 18 of 30 a second (nbt_tilt.c). NBT has nothing
 * but the background for 333 ms in between, while it loads; we have it already. */
static NbtSub menu_sub(int at)                          /* the main menu as a page; its controller in the place of the one with these arrows */
{
    NbtSub s;
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    int i;
    before_making();
    for (i = 0; i < NBT_MENU_HUB; ++i) {
        nbt_menu_hub_line(&d, i, line);
        put_row(&p.sheet[HUB].b, i, at * HUB_W, (at + 1) * HUB_W, line - at * HUB_W);
    }
    p.made += HUB_W * NBT_MENU_HUB; p.hubs &= ~(1u << at);
    made();
    memset(&s, 0, sizeof s);
    s.app = NBT_PILL_MENU; s.row = NBT_SUB_NO_ROW; s.arrows = at + MENU_HUB; s.controller = 1;
    return s;
}
static void draw_ring(int ms)
{
    enum { X = NBT_PILL_X + NBT_PILL / 2, Y = NBT_PILL_Y + NBT_PILL / 2, R = NBT_MENU_HUB_ALL / 2 };
    const int fine = NBT_FINE_X + e.at, coarse = fine + NBT_FINE_W, left = 0;
    NbtRect ring = {PRESS_X + e.at, BIG_Y1, SIDE_END + e.at, BIG_Y2}, band = menu_band();
    int y1, y2;
    menu_link_rows(&y1, &y2);
    if (y1 < ring.y1) ring.y1 = y1;
    if (y2 > ring.y2) ring.y2 = y2;
    if (band.x2 > e.room.x2) band.x2 = e.room.x2;
    if (has_strip(&e.now) && band.x2 > STRIP_X) band.x2 = STRIP_X;         /* the options wait there */
    if (fresh()) keep(0, 0, NBT_W, NBT_H);
    ground(&ring);                                      /* on the panel with the small mould: a little darker (HoleBig 1 -> 0) */
    off(chip_copy(&l.panel, OVER, 256, &ring, fine, 0, coarse, NBT_H, 0, 0));
    chip_clip(&ring);
    off(chip_scale(&l.panel, OVER, 256, NBT_FINE_W, ring.y1, NBT_FINE_W + 3, ring.y2, coarse, ring.y1, coarse + 3 * NBT_COARSE, ring.y2));
    chip_begin();
    /* bar and link go together while the controller shrinks to the small button (owner; in NBT they go with the menu) */
    if (left) { off(menu_bar_start(&ring, left)); if (e.linked) off(chip_copy(e.linked, OVER, left, &ring, LINK_X + e.at, e.link.y1, NBT_MENU_LINK_END + e.at, e.link.y2, e.link_x, 0)); }
    page_hub(&ring, 0, 0.0f, 1, ms, 256, e.low.arrows);
    page_pill(&ring, 0, 0.0f, ms, e.low.app, 256);
    if (band.x1 < band.x2) { ground(&band); off(menu_bar_goes(&band, left)); }
}
/* The dark of a panel and its lines, turned; not right of end: elsewhere the background is black, and there is nothing to darken */
static void panel_turned(const NbtRect *a, float behind, int weight, int end)
{
    const int fine = NBT_FINE_X + NBT_FINE_W, last = fine + NBT_COARSE_N * NBT_COARSE;
    NbtRect left = *a, lines = *a;
    if (left.x2 > end) left.x2 = end;
    if (lines.x1 < LINES_X) lines.x1 = LINES_X;
    if (lines.y1 < LINES_Y) lines.y1 = LINES_Y;
    off(tilt_strips(&l.panel, &l.ends, OVER, weight, &left, behind, SOLID_X, fine, SOLID_X - NBT_FINE_X, 1, 16));
    off(tilt_strips(&l.panel, &l.ends, OVER, weight, &left, behind, fine, last, NBT_FINE_W, NBT_COARSE, SMOOTH));
    if (lines.x1 < lines.x2 && lines.y1 < lines.y2) off(tilt_strips(&l.panel, 0, OVER, weight, &lines, behind, fine, last, NBT_FINE_W, NBT_COARSE, SMOOTH));
}
/* the edge of a page that is turned, with the large hole or with the small one */
static void edge_turned(const NbtRect *a, int left, float u, int weight, int small)
{
    if (small && has_small()) {
        off(card_box(&p.sheet[EDGE], OVER, weight, a, left, u, EDGE_X, 0, SOLID_X, HOLE_Y1, 0, 0));
        off(card_box(&l.panel, OVER, weight, a, left, u, EDGE_X, HOLE_Y1, SOLID_X, HOLE_Y2, EDGE_X - NBT_FINE_X, HOLE_Y1));
        off(card_box(&p.sheet[EDGE], OVER, weight, a, left, u, EDGE_X, HOLE_Y2, SOLID_X, NBT_H, 0, HOLE_Y2));
    } else if (left) off(left_strips(&p.sheet[EDGE], 0, OVER, weight, a, u, EDGE_X, SOLID_X, 0, 1, COARSE));
    else off(tilt_paint(&p.sheet[EDGE], OVER, weight, a, u, EDGE_X, SOLID_X, 0));
}
static void draw_in(int ms)
{
    const int clock = ms - IN_MS, seen = clock <= 0 ? 0 : ms >= IN_TEXT_MS ? 256 : clock * 256 / (IN_TEXT_MS - IN_MS), list = !e.next.menu && !e.next.pages;
    const NbtRect lines = {LINES_X - 8, LINES_Y - 8, NBT_W, NBT_H}, status = {STATUS_X - 8, 0, NBT_W, STATUS_H + 8};
    NbtRect r[6];
    float u = 0.0f, at = 0.0f;
    int i;
    if (e.next.menu && !e.at) {
        swing_at(0, ms, &at);
        r[0] = ALL; r[0].x2 = MENU_END;
        grounds(r, 1);
        if (e.bare && seen > 0) {                       /* a page like all others: with the small hole and its pill */
            panel_turned(&ALL, at, seen, NBT_LEFT);
            edge_turned(&ALL, 0, at, seen, 1);
            off(menu_turned(&ALL, at, seen, -1));
            page_pill(&ALL, 0, at, PILL_MS, NBT_PILL_MENU, seen);
        } else off(menu_turned(&ALL, at, seen, 1));
        return;
    }
    swing_at(list || e.at, ms, list ? &u : &at);
    if (seen < 256) { r[0] = e.room; grounds(r, 1); }
    else {
        tilt_around(list, list ? u : at, SOLID_X, list ? FAR_X + NBT_SUB_X : NBT_W, r);
        r[4] = lines; r[5] = status;
        if (e.at) for (i = 0; i < 6; ++i) if (r[i].x2 > e.room.x2) r[i].x2 = e.room.x2;
        grounds(r, list ? 4 : 6);
    }
    if (seen <= 0) return;
    if (list) {
        off(left_strips(&p.sheet[PAGE], 0, OVER, seen, &ALL, u, SOLID_X, FAR_X + NBT_SUB_X, 0, 1, COARSE));
        edge_turned(&ALL, 1, u, seen, e.bare && e.up.controller);
        if (e.up.controller) page_hub(&ALL, 1, u, 0, clock, seen, e.up.arrows);
        return;
    }
    if (e.next.first && first_there()) {
        swing_at(2, ms, &u);
        left_panel(&ALL, u, COARSE, seen);
        if (seen == 256 && l.have) off(left_strips(&l.page, 0, MIXED, 256, &ALL, u, LEFT_X, LEFT_X + LEFT_W, 0, 1, COARSE));
        page_pill(&ALL, 1, u, 10000, l.app, seen);
    }
    off(tilt_paint(&p.sheet[PAGE], OVER, seen, &e.room, at, SOLID_X, NBT_W, 0));
    edge_turned(&e.room, 0, at, seen, e.bare && e.up.controller);
    if (e.up.controller) page_hub(&e.room, 0, at, 0, clock, seen, e.up.arrows);
}
static int draw_change(int ms)
{
    enum { RING, OUT, IN };
    if (!e.begun) {                                     /* the hidden buffer has the new picture */
        e.sub = OUT;
        if (!e.next.menu || e.at) {
            Leaf f = page_leaf();
            if (e.next.menu) e.up = menu_sub(0); else { e.up = sub_of(front_of(&e.next), 0); e.low = e.up; need_hubs(); }
            if (e.next.menu || e.next.pages) { leaf_page(&f, 0, &e.up, 0, 0); if (!e.at) leaf_clear(&f, STRIP_X, 0, NBT_W, NBT_H); chip_begin(); }
            else { const int at = e.at; e.at = -NBT_SUB_X; leaf_take(&f, 0, SOLID_X - NBT_SUB_X, FAR_X); if (e.up.controller) leaf_no_hub(&f, e.bare ? TOOL_X : 0, &e.up, 0); e.at = at; chip_begin(); }
        }
        if (e.now.menu && !e.now.open && e.menu == menu_look()) { e.low = menu_sub(!e.up.arrows); link_goes(&e.low); need_pill(e.low.app); e.sub = RING; }        /* else a direct key: the CIC has gone to the row of its application, and the button that is seen is another one */
    }
    if (e.sub == RING) {
        draw_ring(ms);
        if (ms >= AWAY_MS) { e.sub = OUT; e.n = -1; }
        return 1;
    }
    if (e.sub == OUT) {
        const int first = e.n <= 0;
        int more;
        if (first) {                                 /* where it goes: the background, and what does not go with the menu */
            grounds(&ALL, 1);
            if (bar_stays()) bar_on_top(EMPTY);
            if (e.at) split_above();
            aim(0); e.start = now_us() - 16000u; ms = 16; e.n = 0;
        }
        more = change(ms, OUT_MS);
        if (first && !e.now.menu) { const NbtSub s = sub_of(front_of(&e.now), 1); gone_open(&s, at_rest(&e.now), 0); gone_paint(256, 1); }
        if (!more) { e.sub = IN; e.n = -1; e.start = now_us() - (u32)IN_MS * 1000u; }
        return 1;
    }
    draw_in(ms);
    if (bar_stays()) bar_on_top(EMPTY);
    return ms < ((!e.next.menu && !e.next.pages) || e.at ? IN_LIST_MS : IN_END_MS);
}

/* ---- a split screen that comes or goes with the options menu ----
 * NBT (table3d 0x200D -> 0x100D: anim_panel_001 1720 -> 1730 after 5 of 15 frames, 60 fps, half sine out; 0x100D -> 0x200D: at once) and the CIC (its layout moves it both
 * ways) have the page beside it 290 to the left: it goes from the one place to the other (tilt_beside(2)). The split screen comes by contentAlpha 0 -> 1 in 8 frames of 30 a second, and goes
 * in 13 (splitscreentable3d 0x200 <-> 0x100C). */
enum { PART_X = NBT_SPLIT_SOLID, PART_IN_MS = 267, PART_OUT_MS = 433 };
static void split_line(void)                            /* the part of it that lies over the page */
{
    if (split_leads(!(e.kind == OPEN))) {               /* it has the focus: its edge and its button */
        const NbtRect a = {LEAD_X, 0, NBT_SPLIT_SOLID, NBT_H};
        const NbtSub s = sub_of(p.split_window, e.kind == OPEN);
        paint(&s, &a, CIC_SPLIT_X - NBT_SUB_X);
        return;
    }
    static const NbtRect edge = {NBT_SPLIT_BALL_X, 0, NBT_SPLIT_SOLID, NBT_H};
    if (p.line > 0) copy(SPLIT, OVER, &edge, 0, NBT_SPLIT_X, 0, NBT_SPLIT_SOLID, NBT_H, 0, 0);
    paint_ball(&edge, 0, OVER);
}
static void part_take(int comes, Sheet *to)             /* out of the picture that has it */
{
    e.part = to;
    off(!to ? -1 : comes ? chip_take(to, PART_X, 0, NBT_W, NBT_H, 0, 0) : chip_take_seen(e.seen, to, PART_X, 0, NBT_W, NBT_H, 0, 0));
    chip_begin();
}
static void part_paint(int comes, int ms)               /* above all but the options menu */
{
    const int q = ms * 256 / (comes ? PART_IN_MS : PART_OUT_MS), in = q < 0 ? 0 : q > 256 ? 256 : q, w = comes ? in : 256 - in;
    if (w <= 0 || !e.part) return;                      /* its memory was needed: the movement ends */
    off(chip_copy(e.part, OVER, w, &ALL, PART_X, 0, p.split_map ? MAP_X : NBT_W, NBT_H, 0, 0));
    if (p.split_map) {                                  /* there it is transparent, and the map lies below our picture: black, more and more, then the map */
        static const NbtRect map = {MAP_X, 0, NBT_W, NBT_H};
        if (w < 256) veil(&map, NBT_W, 256 - w);
        else off(chip_copy(e.part, SOLID, 256, &ALL, MAP_X, 0, NBT_W, NBT_H, MAP_X - PART_X, 0));
        chip_begin();
    }
    p.weight = w; split_line(); p.weight = 256;
}

/* ---- pages ---- */
/* A page that slides, dx from its place, on the background that is there left of it. goes: it loses the focus; status: the back of the status bar goes with it,
 * else it stands above */
static void leaf_solid(const Leaf *f, int dx, int end, int top)         /* nothing lies below it but the lines of the background */
{
    leaf_copy(f, SOLID, 256, &e.room, dx, SOLID_X, top, end, LINES_Y);
    leaf_copy(f, SOLID, 256, &e.room, dx, SOLID_X, LINES_Y, LINES_X, NBT_H);
    leaf_copy(f, OVER, 256, &e.room, dx, LINES_X, LINES_Y, end, NBT_H);
}
static void slide(const Leaf *f, int dx, int ms, int goes, const NbtSub *s, int status)
{
    const int small = s->controller && (goes ? ms >= HOLE_MS : e.bare) && has_small(), x = SOLID_X + e.at, move = dx - e.at, top = status ? 0 : STATUS_H, how = over_map();
    const NbtRect *const a = &e.room;
    NbtRect head = *a;                                  /* beside a status bar that stays nothing of it */
    head.y2 = STATUS_H;
    if (!status) head.x2 = head_end();
    if (e.split) leaf_copy(f, OVER, 256, a, move, x, 0, x + 2 * HALF_W, NBT_H);        /* its end is transparent, for the ball of the split screen */
    else {
        if (!status) leaf_copy(f, OVER, 256, &head, move, x, 0, head_end() - move, STATUS_H);
        if (is_options(s) || e.away) leaf_copy(f, SOLID, 256, a, move, x, top, NBT_W, NBT_H); else leaf_solid(f, move, NBT_W, top);
    }
    if (s->whole || small) {
        copy(EDGE, how, &head, dx, EDGE_X, 0, SOLID_X, STATUS_H, 0, 0);
        copy(EDGE, how, a, dx, EDGE_X, STATUS_H, SOLID_X, HOLE_Y1, 0, STATUS_H);
        if (small) off(chip_copy(&l.panel, how, 256, a, EDGE_X + dx, HOLE_Y1, SOLID_X + dx, HOLE_Y2, EDGE_X - NBT_FINE_X, HOLE_Y1));
        else copy(SMALL, how, a, dx, EDGE_X, SMALL_Y, SOLID_X, SMALL_Y + SMALL_H, 0, 0);
        copy(EDGE, how, a, dx, EDGE_X, small ? HOLE_Y2 : SMALL_Y + SMALL_H, SOLID_X, NBT_H, 0, small ? HOLE_Y2 : SMALL_Y + SMALL_H);
    } else { copy(EDGE, how, &head, dx, EDGE_X, 0, SOLID_X, STATUS_H, 0, 0); copy(EDGE, how, a, dx, EDGE_X, STATUS_H, SOLID_X, NBT_H, 0, STATUS_H); }
    if (s->controller) slide_hub(a, dx, goes, ms, s->arrows, s->app);
}
/* An options menu: while it waits at the edge it is the strip there, with its button; near to it the one becomes the other */
static void slide_option(int dx, int ms, int goes, int status)
{
    enum { NEAR = 128 };
    const NbtRect below = {0, STATUS_H, NBT_W, NBT_H};
    if (dx == OPTION_FAR && !e.wide) { paint_strip(); return; }
    slide(&e.flat, dx, ms, goes, &e.up, status);
    if (e.wide || dx <= OPTION_FAR - NEAR) return;
    p.weight = (dx - OPTION_FAR + NEAR) * 256 / NEAR;
    copy(OPTION, OVER, &below, dx, OPTION_X, 0, OPTION_X + NBT_OPTION_W, NBT_H, 0, 0);
    p.weight = 256;
}
/* what a page at dx leaves free of the background: left of it, and where its lines are */
static int free_of(int dx, NbtRect r[2])
{
    r[0] = e.room; r[0].x2 = e.split ? e.room.x2 : SOLID_X + dx < NBT_W ? SOLID_X + dx : NBT_W;
    r[1] = e.room; r[1].x1 = LINES_X + dx; r[1].y1 = LINES_Y;
    return e.split || e.away ? 1 : 2;
}
/* optiontable3d: anim_panel_001 1500 -> 1510 after 20 frames, 50 fps, half sine out; back 1520 -> 1530, 50 fps, linear, from and to a place outside of the screen. The CIC has it at the edge
 * already, as a strip: cut to that way it jumped a sixth of the screen with its first picture (car, 0.11.6). So from strip to page it begins and ends slowly, in the same time. */
static int menu_at(int back, int ms)
{
    float u;
    int x;
    if (!e.wide) {
        const int from = back ? 0 : MENU_IN_FROM, whole = back ? MENU_OUT_MS : MENU_MS - MENU_IN_FROM;
        u = ms <= from ? 0.0f : ms >= from + whole ? 1.0f : (float)(ms - from) / (float)whole;
        u = u * u * (3.0f - 2.0f * u);
        return e.at + (int)((back ? u : 1.0f - u) * (float)(OPTION_FAR - e.at) + 0.5f);
    }
    if (back) u = ms <= 0 ? 0.0f : ms >= MENU_OUT_MS ? 1.0f : (float)ms / (float)MENU_OUT_MS;
    else { u = 1.0f - (tilt_ease(ms, MENU_MS) * (float)MENU_FRAMES - (float)MENU_WAIT) / (float)(MENU_FRAMES - MENU_WAIT); u = u > 1.0f ? 1.0f : u < 0.0f ? 0.0f : u; }
    x = e.at + (int)(u * (float)(MENU_FAR - NBT_SUB_X - e.at) + 0.5f);
    return x;                                           /* with a split screen it has no strip at the edge */
}
/* The next list gets the focus and comes from the right, and the first one turns to the left (table3d 0x100C -> 0x100D 220 -> 230, selectiontable3d
 * 1120 -> 1130, both delay 20 of 30 frames at 60 fps), or back. Until it moves its texts lose their white (FadeValue 1 -> 0 at frame 10 of 30 a second). */
static int draw_turn(int ms)
{
    const int back = e.kind == BACK, menu = back ? e.now.open : e.next.open, clock = ms - TURN_FROM;
    const int alone = !back && menu && (e.now.waits || e.wide);     /* the list that waits goes with the white, and the status bar in its header */
    const int status = !menu || p.split || e.wide || alone || e.away || e.head, below = !p.split && !e.wide && !alone && !e.away && e.head != 1;          /* it comes and goes with the page; it lies below it */
    NbtRect r[2], left;
    float u;
    int goes, dx;
    if (!e.begun) {
        e.up = sub_of(front_of(back ? &e.now : &e.next), back); e.low = sub_of(back ? e.next.first : e.now.first, !back);
        if (menu) e.up.app += NBT_APPS;                 /* its button has the icon of an options menu */
        need_hubs();
        under_take(!back);
        e.flat = with_tail(page_leaf()); leaf_page(&e.flat, back, &e.up, back, status);
        if (e.wide && back) part_take(1, menu_lend_links());
        e.sub = 0;
        if (!back) {                                    /* the list without its white: what its texts go to */
            ground_with(&e.room, below); first_draw(&e.room, 0.0f, 1, COARSE);
            if (alone && has_strip(&e.now)) paint_strip();
            e.white = lent_leaf();
            leaf_take(&e.white, 0, 0, alone ? REST_X : TEXTS_END);
            if (alone) { e.rest = menu_lend_links(); off(e.rest ? chip_take(e.rest, REST_X, 0, NBT_W, NBT_H, 0, 0) : -1); }
            chip_begin();
        }
    }
    goes = left_at(back, ms, &u);
    if (menu) { dx = menu_at(back, back ? clock : ms); goes |= ms < (back ? MENU_OUT_MS + TURN_FROM : MENU_MS); }
    else dx = e.at + (int)((1.0f - u) * (float)(WAIT_X - e.at) + 0.5f);
    if (!back && ms < TURN_MS) {                        /* the list alone, in its place */
        const int q = clock <= 0 ? 0 : clock * 256 / (TURN_MS - TURN_FROM), w = (q - e.q) * 256 / (256 - e.q), end = alone ? NBT_W : TEXTS_END;
        keep(0, 0, e.n ? end : NBT_W, NBT_H);
        if (!e.n && e.low.controller) { gone_open(&e.low, -NBT_SUB_X, 0); gone_paint(256, 1); }
        if (w > 0) { leaf_copy(&e.white, OVER, w, &e.room, 0, 0, 0, alone ? REST_X : end, NBT_H); if (alone) off(chip_copy(e.rest, OVER, w, &e.room, REST_X, 0, NBT_W, NBT_H, 0, 0)); e.q = q; }
        if (e.low.controller) { leaf_copy(&e.white, SOLID, 256, &e.room, 0, 0, HUB_Y1, HUB_END, HUB_Y2); page_hub(&e.room, 1, 0.0f, 1, 0, 256, e.low.arrows); }
        return 1;
    }
    if (!back && !e.sub) { e.sub = 1; e.n = 0; }      /* from here on all of it moves */
    if (!e.n) { ground_with(&e.room, below); e.still = lent_leaf(); leaf_take(&e.still, 0, 0, NBT_LEFT); chip_begin(); }          /* what lies below does not move: in one piece from now on */
    if (!status || fresh()) { r[0] = e.room; if (e.n) ground_with(r, below); }
    else {
        const int n = free_of(dx, r);
        leaf_copy(&e.still, SOLID, 256, r, 0, 0, 0, NBT_LEFT, NBT_H);
        r[0].x1 = NBT_LEFT;
        if (r[0].x1 < r[0].x2) ground_with(r, below);
        if (n > 1 && r[1].x1 < r[1].x2) ground_with(r + 1, below);
    }
    left = e.room; if (!e.split && SOLID_X + dx < left.x2) left.x2 = SOLID_X + dx;
    first_draw(&left, u, u == 0.0f && (back ? clock >= HOLE_BACK_MS && !e.bare : clock < HOLE_MS), COARSE);
    if (e.low.controller) page_hub(&left, 1, u, !back, clock, 256, e.low.arrows);
    if (!back) page_pill(&left, 1, u, e.low.controller ? clock : 10000, l.app, 256);
    /* a page takes the status bar with it, as the CIC does (0x8a58aa0); it does not go with the options menu, whose header comes from below it */
    if (e.part) { part_paint(1, clock); goes |= clock < PART_IN_MS; }
    under_paint(dx);
    if (menu) slide_option(dx, clock, back, status); else slide(&e.flat, dx, clock, back, &e.up, status);
    if (strip_stays()) paint_strip();
    if (!status) bar_on_top(dx == OPTION_FAR ? WAITING : EMPTY);
    return goes;
}
/* The dark of a page and its edge, so far behind, on what is there; small: with the ring of a page that has gone (HoleMedium 1 -> 0, HoleSmall 0 -> 1). */
static void shell(const NbtRect *a, float behind, int contents, int end, int small)
{
    if (contents < 256 && has_small()) panel_turned(a, behind, 256, NBT_LEFT);         /* it stays (PanelObjectFade does not change 0x100D <-> 0x1004, 0x100C); PAGE has it, too, and goes */
    if (contents > 0) {                                 /* PAGE begins with the page, or with the screen, and has 1024 columns of it */
        const int x = SOLID_X + e.low_at > 0 ? SOLID_X : -e.low_at;
        off(tilt_strips(&p.sheet[PAGE], 0, OVER, contents, a, behind, x, e.away ? x + 2 * HALF_W : end, 0, 1, 24));
    }
    if (small && has_small()) {
        off(card_box(&p.sheet[EDGE], OVER, 256, a, 0, behind, EDGE_X, 0, SOLID_X, HOLE_Y1, 0, 0));
        off(card_box(&l.panel, OVER, 256, a, 0, behind, EDGE_X, HOLE_Y1, SOLID_X, HOLE_Y2, EDGE_X - NBT_FINE_X, HOLE_Y1));
        off(card_box(&p.sheet[EDGE], OVER, 256, a, 0, behind, EDGE_X, HOLE_Y2, SOLID_X, NBT_H, 0, HOLE_Y2));
    } else off(tilt_paint(&p.sheet[EDGE], OVER, 256, a, behind, EDGE_X, SOLID_X, 0));
}
/* All below the page in front. NBT's scenes by their distance: the first list is 223.9 inwards, a page behind 120 (0x100C, 0x1004): its edge and its dark
 * lie on the list. */
static int all_below(const NbtRect *a, int edge)
{
    if (!ground(a)) return 0;
    if (!p.split) first_at_rest(a);
    else { Look k; look_at(&k); if (is_first_behind(&k)) first_behind(a); }
    if (edge) shell(a, 1.0f, 0, NBT_W, 1);
    chip_begin();
    return 1;
}
/* at rest: a list with an open options menu in front, NBT's state 1004 */
static void behind_paint(const NbtRect *dirty)
{
    NbtRect a = *dirty;
    if (a.x1 <= NBT_SUB_X) a.x1 = BEHIND_X;
    if (!all_below(&a, 0)) return;
    shell(&a, 1.0f, 0, NBT_W, 0);
}
/* A page goes behind the next one (table3d 0x100D -> 0x1004, tilt_at), or comes back from there. Its own contents go with it; those of the other one
 * come and go in their place. Left of BEHIND_X nothing changes. */
static void pages_below(void)
{
    const int from = e.split || e.wide || e.away ? 0 : BEHIND_X;
    NbtRect a = e.room;
    if (e.n && e.base) {
        if (fresh() && from) keep(0, 0, from, NBT_H);
        off(chip_copy(e.base, SOLID, 256, &a, from, 0, from + HALF_W, NBT_H, 0, 0));
        a.x1 = from + HALF_W;
    }
    ground_with(&a, !p.split && !e.wide && !e.away && !clock_aside());
    if (a.x1 < HALF_W && (!p.split || e.wide)) first_at_rest(&a);         /* it ends far left of there */
    else if (e.split && is_first_behind(&e.next)) first_behind(&a);
    if (e.edge && !e.split && !e.away) shell(&a, 1.0f, 0, NBT_W, 1);
    if (!e.n) {                                         /* it does not move: in one piece from now on */
        e.base = e.part ? &l.page : menu_lend_links();
        if (e.part) l.have = 0;
        off(e.base ? chip_take(e.base, from, 0, from + HALF_W, NBT_H, 0, 0) : -1);
        chip_begin();
    }
    if (strip_stays()) paint_strip();
}
static void lower(int back, int ms, int from, int gone)      /* back: from is when its contents begin to come; else they are gone at gone */
{
    const int clock = ms - from, contents = back ? come(clock) : ms >= gone ? 0 : clock <= 0 ? 256 : 256 - clock * 256 / (gone - from);
    NbtRect a = e.room;
    float behind;
    int unused;
    if (e.wide && back) a.x2 = NBT_SPLIT_SOLID;         /* there it will end */
    tilt_at(back, ms, &behind, &unused);
    shell(&a, behind, contents, strip_stays() ? STRIP_X : NBT_W, is_menu(&e.low) || (e.low.controller && (back ? e.bare : clock >= HOLE_MS)));
    if (e.low.controller) { page_hub(&e.room, 0, behind, !back, clock, 256, e.low.arrows); if (!back) page_pill(&e.room, 0, behind, clock, e.low.app, 256); }
}
/* A page in its place, so much of it; goes: it loses the focus */
static void flat_page(int weight, int ms, const NbtSub *s, int goes)
{
    const int small = s->controller && (goes ? ms >= HOLE_MS : e.bare) && has_small();
    const int end = strip_stays() ? STRIP_X : NBT_W;
    if (weight <= 0) return;
    if (weight > 256) weight = 256;
    if (weight == 256 && !e.split && !e.away && has_strip(&e.now) == has_strip(&e.next)) { leaf_copy(&e.flat, OVER, 256, &e.room, 0, SOLID_X, 0, end, STATUS_H); leaf_solid(&e.flat, 0, end, STATUS_H); }
    else leaf_copy(&e.flat, OVER, weight, &e.room, 0, SOLID_X + e.at, 0, end, NBT_H);
    p.weight = weight;
    copy(EDGE, OVER, &e.room, e.at, EDGE_X, 0, SOLID_X, small ? HOLE_Y1 : NBT_H, 0, 0);
    if (small) {
        off(chip_copy(&l.panel, OVER, weight, &e.room, EDGE_X + e.at, HOLE_Y1, SOLID_X + e.at, HOLE_Y2, EDGE_X - NBT_FINE_X, HOLE_Y1));
        copy(EDGE, OVER, &e.room, e.at, EDGE_X, HOLE_Y2, SOLID_X, NBT_H, 0, HOLE_Y2);
    }
    p.weight = 256;
    tilt_beside(e.at, e.at, e.split);
    if (s->controller) { page_hub(&e.room, 0, 0.0f, goes, ms, weight, s->arrows); if (goes) page_pill(&e.room, 0, 0.0f, ms, s->app, weight); }
    tilt_beside(e.low_at, e.at, e.split);
}
/* The split screen lies above the pages: they are seen up to its line, all of the rest is as it was. */
static void split_above(void)
{
    if (fresh()) keep(NBT_SPLIT_SOLID, 0, NBT_W, NBT_H);
    if (e.over) keep(e.now.bar - (752 - BACK_FROM) + BACK_EDGE, 0, e.now.bar + BAR_W, STATUS_H);        /* with its back, from its line on */
    split_line();
}
/* two pages: the one that is turned in PAGE, the other one in the main menu's sheets */
static void two_pages(const NbtSub *turned, int turned_seen, const NbtSub *other_, int other_seen, int small)
{
    Leaf f = page_leaf();
    const int at = e.at;
    e.at = e.low_at;
    leaf_page(&f, turned_seen, turned, turned_seen, e.away);
    e.at = at;
    e.flat = with_tail(lent_leaf());
    leaf_page(&e.flat, other_seen, other_, small, e.wide || e.away || e.head);
}
static int draw_deeper(int ms)
{
    enum { COMES_MS = 233, THERE = 400, GONE = 367 };
    if (!e.begun) {
        e.low = sub_of(front_of(&e.now), 1); e.up = sub_of(front_of(&e.next), 0); e.edge = e.now.pages > 1;
        need_hubs();
        two_pages(&e.low, 1, &e.up, 0, 0);
    }
    pages_below();
    lower(0, ms, DEEPER_FROM, GONE);
    flat_page((ms - COMES_MS) * 256 / (THERE - COMES_MS), ms - COMES_MS, &e.up, 0);
    if (!p.split && !e.away) bar_on_top(EMPTY);
    return ms < BEHIND_MS;
}
static int draw_up(int ms)
{
    enum { GONE_MS = 150 };
    if (!e.begun) {
        e.low = sub_of(front_of(&e.next), 0); e.up = sub_of(front_of(&e.now), 1); e.edge = e.next.pages > 1;
        need_hubs();
        two_pages(&e.low, 0, &e.up, 1, 1);
    }
    pages_below();
    lower(1, ms, UP_FROM + GONE_MS / 2, 0);
    flat_page(256 - (ms - UP_FROM) * 256 / GONE_MS, ms, &e.up, 1);
    if (!p.split && !e.away) bar_on_top(EMPTY);
    return ms < FLAT_AGAIN_MS;
}
/* The options menu, which slides over the list or the main menu, or away from it; that one goes behind it like any other page (optiontable3d). */
static int draw_options(int ms)
{
    const int back = e.kind == CLOSE, from = back ? CLOSE_FROM : OPEN_FROM, dx = menu_at(back, back ? ms - from : ms);
    if (!e.begun) {
        e.up = sub_of(back ? e.now.option : e.next.option, back);
        e.up.app += NBT_APPS;                           /* as in draw_turn() */
        e.low = e.next.pages ? sub_of(e.next.page[0], !back) : e.up;
        e.edge = e.next.pages > 1;
        need_hubs();
        if (!e.next.pages) {
            const u32 front = back ? e.next.front : e.now.front;
            if (front && front == p.split_window) { memset(&e.low, 0, sizeof e.low); e.low.app = NBT_PILL_MENU; e.low.row = NBT_SUB_NO_ROW; e.low.pill = 1; }     /* panel_menu_back() */
            else e.low = menu_sub(!e.up.arrows);
            need_pill(e.low.app);
        }
        if (clock_aside()) { need_clean(0, 0); made(); }
        under_take(!back);
        two_pages(&e.low, !back, &e.up, back, back);
        if (e.wide) part_take(back, menu_lend_links());         /* after link_goes(), which has its picture there */
    }
    if (e.wide && back && ms - from >= PART_IN_MS) e.room.x2 = NBT_SPLIT_SOLID;      /* the split screen hides the rest */
    pages_below();
    lower(back, ms, back ? CLOSE_FROM + MENU_OUT_MS / 2 : from, BEHIND_MS);
    if (e.wide) part_paint(back, ms - from);
    under_paint(dx);
    slide_option(dx, ms - from, back, p.split || e.wide || e.away || e.head);
    if (!p.split && !e.wide && !e.away && !e.head) bar_on_top(dx == OPTION_FAR ? WAITING : EMPTY);
    return ms < (back ? FLAT_AGAIN_MS : MENU_MS);
}

/* ---- the order of it all ---- */
static void move_tick(void *unused, u32 a, u32 b, u32 c);
static int tick_in(unsigned ms) { if (!e.timing) e.timing = timer_set(move_tick, ms); return e.timing; }
static int ms_since(u32 us) { return (int)((now_us() - us) / 1000u); }
/* The CIC takes its status bar off the screen until the menu of a new application is there (0x8a58aa0): a picture from that time has its frame alone.
 * Worth waiting for, but not for ever. */
static int bar_is_awaited(const Look *k) { return (k->kind == MENU || k->kind == LISTS) && k->bar >= NBT_W && ms_since(e.bar_off) < HOLD_MS; }
/* A menu that opens for the first time is not known before it has been painted once (known()), and nothing is painted while we wait. */
enum { LEARN_MOST = 3 };
static u32 new_node(void)                               /* of the desktop's list, or 0 */
{
    const u32 desktop = nbt_hmi(CIC_DESKTOP, 0, 0, 0, 0);
    u32 node = R32(desktop + CIC_DESKTOP_MENUS);
    int i;
    for (i = 0; node && i < 24; ++i, node = R32(node)) {
        const u32 owner = R32(node + CIC_MENU_OWNER), window = owner ? nbt_hmi(virtual_of(owner, CIC_OWNER_WINDOW), owner, 0, 0, 0) : 0;
        if (window && R32(window) == CIC_VT_OPTION_WINDOW && (int)R32(node + CIC_MENU_TO_X) > COVER_X) continue;       /* it waits at the right, where a split screen hides it */
        if (window && window != e.strange && !R32(node + CIC_MENU_CLOSES) && R32(node + CIC_MENU_APP) == R32(desktop + CIC_DESKTOP_APP) && R32(node + CIC_MENU_TO_OPACITY) &&
            is_ours(window) && is_visible(window) && !known(window - CIC_PANEL_WINDOW)) return node;
    }
    return 0;
}
static u32 window_of(u32 node) { const u32 owner = node ? R32(node + CIC_MENU_OWNER) : 0; return owner ? nbt_hmi(virtual_of(owner, CIC_OWNER_WINDOW), owner, 0, 0, 0) : 0; }
static u32 is_new(void) { return window_of(new_node()); }
/* Painted before the CIC begins with its movement it would be seen through yet, and stay unknown. 1 = the hidden buffer has all of k now */
static int learn(Look *k)
{
    const u32 node = switching() ? new_node() : 0, window = window_of(node);
    if (!window) return 0;
    /* beside a split screen the options wait outside of the screen, where nobody paints them: to their place, as look_ahead() does with those it knows */
    put(window, -1, (int)R32(node + CIC_MENU_TO_X), (int)R32(node + CIC_MENU_TO_OPACITY), has_focus(window));
    paint_new(k);
    if (++e.learnt == LEARN_MOST && is_new() == window) e.strange = window;     /* it lies behind another one, or is of another kind */
    return 1;
}
/* Has the CIC all of the new menu? While it works on one there may be nothing, or lists without a focus; and what is seen already is not the new one,
 * as long as its movement goes on. */
static int is_ready(const Look *k, int waited)
{
    if (is_same(k, &e.now) && (switching() || bar_leaves(k, &e.now))) return waited > (e.on && e.stage == LAST ? BACK_AGAIN_MS : HOLD_MOST_MS);       /* LAST: a movement is seen, and a key has turned it round */
    if (k->kind == NOTHING) return waited > (other_page() ? PAGE_MS : HOLD_MS);
    if (bar_is_awaited(k)) return 0;
    if (k->under) return waited > HOLD_MOST_MS;
    if (k->kind == BESIDE && k->open) return waited > HOLD_MS;           /* one of them goes in a moment: the CIC never has both, but shows the split screen first */
    return (!k->half && k->focus) || waited > HOLD_MS;
}
static int kind_of(const Look *a, const Look *b)
{
    const int was = a->kind == BESIDE, is = b->kind == BESIDE;
    if (a->kind == NOTHING || b->kind == NOTHING) return SWITCH;
    if ((was && a->open) || (is && b->open) || (was != is && a->open == b->open && !is_odd(a) && !is_odd(b))) return SWITCH;          /* the CIC has none while its options menu is open: they come and go together */
    if (was && is && (a->front == p.split_window || b->front == p.split_window)) return SWITCH;       /* it has the controller */
    if ((is_odd(a) || is_odd(b) || !a->hole.y1 || !b->hole.y1) && (a->menu || b->menu || a->first != b->first) && (!b->menu || a->open || b->open)) return SWITCH;     /* to the main menu: what goes only fades (draw_change) */
    if (a->menu && b->menu) return a->open == b->open ? SWITCH : b->open ? OPEN : CLOSE;
    if (a->pages && b->pages && a->page[0] == b->page[0] && a->open == b->open) return SWITCH;        /* after a direct key the first list comes a second or two later, behind the page (car, 0.11.6) */
    if (a->menu != b->menu || a->first != b->first) return a->open || b->open || !has_menu(a) || !has_menu(b) ? SWITCH : CHANGE;
    if (!a->pages && !a->open && (b->pages || b->open)) return b->first && l.have ? FORWARD : SWITCH;
    if ((a->pages || a->open) && !b->pages && !b->open) return b->first && l.have ? BACK : SWITCH;
    if (a->open != b->open) return a->pages && a->pages == b->pages && a->page[0] == b->page[0] ? b->open ? OPEN : CLOSE : SWITCH;
    if (a->open || !a->pages || !b->pages || a->page[0] == b->page[0]) return SWITCH;
    return !has_page(b, a->page[0]) && has_page(a, b->page[0]) ? UP : DEEPER;     /* or in the place of the other one */
}
static void stage(int what, int from) { e.stage = what; e.begun = e.q = e.sub = e.n = 0; e.start = now_us() - (u32)from * 1000u; }
static void accept(const Look *k) { e.now = *k; e.known = 1; others(e.others); memcpy(shown_subs, subs, sizeof subs); }
/* What is seen is the picture of the menus as they are; the hidden buffer gets it, too: a step of the CIC may show it as it is. */
static void film_over(void)
{
    e.bare = p.bare = g.on = 0;
    static const int xywh[4] = {0, 0, NBT_W, NBT_H};
    const u32 windows = nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0);
    e.on = e.held = 0; let_paint(1);
    areas_forget();
    if (R32(windows + CIC_MGR_LOCKED)) nbt_hmi(CIC_ASK_WINDOW, windows, 0, (u32)xywh, 0);        /* a wish: the main loop paints all of it when it has the time */
    if (e.known && !frame_open()) { keep(0, 0, NBT_W, NBT_H); chip_shut(); screens_same(); } else screens_forget();
    chip_screens_end();
    menus_changed();
    idle();
}
static void film_show(const Look *k) { show_new(); accept(k); film_over(); }        /* the hidden buffer has the CIC's picture of it */
static void film_cut(void) { Look k; paint_new(&k); film_show(&k); }
/* What HmiMain has taken for a page comes back for the time of a movement: all of the new picture is painted by now, and it loads its own again when it needs them. */
static int need_page(void) { return chip_sheet(&p.sheet[PAGE], 1024, SHEET_H, 1) != 0; }
static int film_sheets(void) { return need_page() || menu_open(); }
static int film_sheets_missing(void) { return !p.sheet[PAGE].surface || menu_lacks(); }
static void film_room(const Look *k)
{
    static u32 failed;                                  /* then there is not enough of it: HmiMain does not load its pictures again for each key */
    int quiet, bad;
    if (e.off || !active() || !film_sheets_missing()) return;
    if (failed && now_us() - failed < 10000000u) return;
    if (!make_room(film_sheets)) return;
    /* there may be enough, but in pieces: the main menu's texts lie side by side, and are found again in nbt_kept.c */
    quiet = chip_quiet(1); menu_drop(1); chip_quiet(quiet);
    bad = make_room(film_sheets);
    failed = bad ? now_or_1() : 0;
    if (bad) menu_room();
    if (!k->menu) return;
    quiet = chip_quiet(1); menu_prepare(0); chip_quiet(quiet);
}
static const short FROM[] = {0, 0, TURN_FROM, TURN_FROM, DEEPER_FROM, UP_FROM, OPEN_FROM, CLOSE_FROM};         /* of a kind */
static int at_of(const Look *k) { return k->open ? k->option_x - NBT_SUB_X : k->pages ? k->page_x - NBT_SUB_X : k->kind == BESIDE ? CIC_BESIDE_X - NBT_SUB_X : 0; }
/* Does what comes have a controller that was not there? Then its page is painted without it: grow(). */
static int comes_bare(const Look *k)
{
    if (!e.known || e.off || e.now.kind == NOTHING) return 0;
    return (switching() && is_new()) || kind_of(&e.now, k) != SWITCH || (k->kind >= LISTS && e.now.kind == k->kind && front_of(k) != front_of(&e.now));        /* what comes may not be known before it is painted: all_of_it() when that was wrong */
}
static void all_of_it(Look *k) { if (e.bare) { e.bare = 0; paint_new(k); } }
static void film_begin(const Look *k)                   /* the hidden buffer has the new picture */
{
    e.held = 0;
    film_room(k);
    if (e.off || !e.seen || !p.sheet[PAGE].surface || !has_small() || chip_screens(e.seen) != 0) { Look whole = *k; all_of_it(&whole); film_show(&whole); return; }
    e.gone = 0; others(e.others);
    e.next = *k; e.on = 1; e.stood = e.half = 0; e.since = now_us(); e.edge = 0; e.base = e.part = 0;
    e.kind = kind_of(&e.now, k);
    if (e.kind == OPEN && e.now.menu && e.menu != menu_look()) e.kind = SWITCH;         /* its button that is seen is not the one we have */
    e.wide = e.kind > SWITCH && (e.now.kind == BESIDE) != (k->kind == BESIDE);
    ++e.films; e.mixed += e.kind == SWITCH;
    e.split = k->kind == BESIDE && e.kind != SWITCH && !e.wide;
    e.at = e.low_at = 0;
    if (e.kind > SWITCH) { const int goes = e.kind == BACK || e.kind == UP || e.kind == CLOSE; e.at = at_of(goes ? &e.now : k); e.low_at = at_of(goes ? k : &e.now); }
    else if (e.split) e.at = e.low_at = CIC_BESIDE_X - NBT_SUB_X;
    e.away = !e.split && (e.at || (e.low_at && !e.wide && e.kind > BACK));
    e.head = e.kind <= SWITCH ? 0 : e.now.open ? own_header(&e.now, k) : own_header(k, &e.now);
    e.over = e.now.over && k->over;
    e.room = ALL;
    if (e.split) e.room.x2 = NBT_SPLIT_SOLID;
    e.hole = e.now.hole; e.kept = 0;
    if (e.kind == SWITCH && e.bare) { Look whole = *k; all_of_it(&whole); e.next = whole; }
    if (e.kind == SWITCH) stage(CROSS, 0); else if (e.hole.x1 < NBT_W) stage(VEIL, 0); else stage(FILM, FROM[e.kind]);
}
static void film_step(void)
{
    u32 t0;
    Look k;
    int more = 0, ms;
    if (ms_since(e.since) > FILM_MOST_MS) { say("a movement did not end: kind %d, step %d", e.kind, e.stage); film_cut(); return; }
    if (others_changed()) { film_cut(); return; }
    look_ahead(&k);
    if (e.stage == END) {                               /* its last picture stands */
        const int fresh_ones = switching() && is_new();
        if (!fresh_ones && ((switching() && is_same(&k, &e.next)) || bar_is_awaited(&k))) { tick_in(LOOK_MS); return; }
        accept(&e.next);
        if (!fresh_ones && is_same(&k, &e.next)) { film_over(); return; }          /* the CIC paints it once more by itself */
        e.on = 0; hold(); tick_in(LOOK_MS);             /* it went on: the next film */
        return;
    }
    if (e.stage == LAST) {
        const int painted = learn(&k);
        if (!is_ready(&k, ms_since(e.start))) { tick_in(LOOK_MS); return; }
        if (!is_same(&k, &e.next)) e.stood = 0;
        e.half = e.bare && !e.stood && (!k.menu || k.open) && comes_bare(&k);             /* to its page without the controller first, then that grows */
        if (e.half) { p.bare = WAITS; paint_new(&k); p.bare = 0; }
        else if (!painted) paint_new(&k);
        /* a page that needs the memory itself would load all of its pictures once more for these 117 ms, and the last picture of the film is the same */
        if (!k.menu && film_sheets_missing() && make_room_softly(film_sheets)) { if (e.half) all_of_it(&k); film_show(&k); return; }
        film_room(&k);
        e.next = k;
        stage(CROSS, 0);
    } else if (e.stage == FILM && e.begun && (!is_same(&k, &e.next) || (switching() && is_new()))) { stage(LAST, 0); tick_in(LOOK_MS); return; }        /* another key came: over to what it brings */
    tick_in(1);                                         /* the next one, while the chip works: the CIC's timer has steps of 10 ms */
    t0 = now_us();
    if (frame_open() != 0) { say("no picture of our own"); if (chip_fails()) no_films(); film_cut(); return; }
    ms = ms_since(e.start);
    tilt_beside(e.low_at, e.at, e.split || e.wide);
    if (e.stage == FILM && !e.begun) {
        if (e.kept) aims_copy(SOLID, 256, 0, 0, NBT_W, NBT_H);
        e.kept = 0; e.hole = NO_HOLE;
        if (e.next.hole.x1 < NBT_W) veil(&e.next.hole, NBT_W, 256);          /* dark until all stands again */
        chip_begin();
    }
    if (e.stage == VEIL) more = go_dark(ms);
    else if (e.stage == CROSS) { if (!e.begun) { if (e.half || !e.bare || !e.stood || !grow_open()) g.on = 0; if (!e.half) e.bare = 0; aim(1); } more = change(ms, e.next.hole.x1 < NBT_W || (e.kind == SWITCH && (is_odd(&e.now) || is_odd(&e.next))) ? WIDE_MS : e.kind != SWITCH ? CROSS_MS : e.now.front != e.next.front ? OUT_MS : CROSS_MS); if (g.on) more |= grow(ms); }         /* the focus goes into the split screen: as contents and panel do in NBT */
    else {
        more = e.kind == CHANGE ? draw_change(ms) : e.kind == FORWARD || e.kind == BACK ? draw_turn(ms) : e.kind == DEEPER ? draw_deeper(ms) : e.kind == UP ? draw_up(ms) : draw_options(ms);
        if (e.split) split_above();
    }
    tilt_beside(0, 0, 0);
    chip_shut();
    if (!e.begun && e.key_at && ms_since(e.key_at) < 1000) { ++e.waits; e.wait_ms += (u32)ms_since(e.key_at); e.key_at = 0; }
    if (!e.begun) { e.begun = 1; if (e.stage == FILM && e.kind != CHANGE) e.start = now_us() - (u32)ms * 1000u; }       /* the first picture took longer: nothing is left out */
    ++e.n;
    if (e.gone) { film_cut(); return; }
    { const u32 t1 = now_us(); show_new(); e.show_us += now_us() - t1; }
    if (!more) { if (e.stage == FILM || (e.stage == CROSS && e.half)) e.stood = 1; if (e.stage == VEIL) stage(FILM, FROM[e.kind]); else stage(e.stage == CROSS && !e.half ? END : LAST, 0); if (e.stage == END) g.on = 0; }
    t0 = now_us() - t0; ++e.frames; e.draw_us += t0;
    if (t0 > e.worst_us) e.worst_us = t0;
    if (e.frames >= 200) {
        say("movements: %u us for a picture (%u for the chip to be free, %u to show it), at most %u; %u us for all that is new; the first one %u ms after the key; %u of %u only mixed",
            (unsigned)(e.draw_us / (u32)e.frames), (unsigned)(e.lock_us / (u32)e.frames), (unsigned)(e.show_us / (u32)e.frames), (unsigned)e.worst_us,
            (unsigned)(e.new_us / (u32)(e.news ? e.news : 1)), (unsigned)(e.wait_ms / (u32)(e.waits ? e.waits : 1)), (unsigned)e.mixed, (unsigned)e.films);
        e.frames = e.news = e.waits = 0; e.films = e.mixed = 0; e.draw_us = e.worst_us = e.new_us = e.wait_ms = e.lock_us = e.show_us = 0;
    }
}
static void held_step(void)
{
    Look k;
    int painted;
    look_ahead(&k);
    p.bare = comes_bare(&k);
    painted = learn(&k);
    if (!is_ready(&k, ms_since(e.since))) { p.bare = 0; tick_in(LOOK_MS / 2); return; }
    if (!painted) paint_new(&k);
    e.bare = p.bare; p.bare = 0;
    if ((e.known && is_same(&k, &e.now)) || (k.kind == NOTHING && other_page())) { all_of_it(&k); film_show(&k); return; }
    film_begin(&k);
    if (e.on) film_step();
}
/* After a key the CIC has the places of its new menus at once, but paints them 50 ms later, and shows that after 100: so we look ourselves. */
static void key_tick(void *unused, u32 a, u32 b, u32 c)
{
    (void)unused; (void)a; (void)b; (void)c;
    e.watching = 0;
    if (!active() || panel_moves()) return;
    if (e.known && !p.painting && switching()) { hold(); held_step(); }
    else if (ms_since(e.key_at) < KEY_MS) e.watching = timer_set(key_tick, 10);
}
void panel_key(void)
{
    e.key_at = now_us(); g.poked = 1;
    if (active() && !e.watching && !panel_moves()) e.watching = timer_set(key_tick, 10);
}
static void move_tick(void *unused, u32 a, u32 b, u32 c)
{
    (void)unused; (void)a; (void)b; (void)c;
    e.timing = 0;
    if (!e.on && !e.held) return;
    if (!active()) { film_over(); screens_forget(); whole_pass(); show_new(); return; }
    if (p.painting) { tick_in(1); return; }
    hold_loop();
    if (e.on) film_step(); else held_step();
}
int panel_watch(void)
{
    if (!panel_moves()) return 0;
    if (ms_since(e.since) < FILM_MOST_MS + 1000) return 1;
    say("a movement hangs: the CIC paints again");
    e.timing = 0;                                       /* its timer is lost, or this would not have happened */
    film_over(); screens_forget(); whole_pass(); show_new();
    return 0;
}
/* In place of lmgrUpdateVfb, which HmiMain calls when it wants to have its picture seen (0x8aecb9e). 0 = as if it had been. */
static u32 (*show_theirs)(u32 layer, u32 b, u32 c, u32 d);
static u32 show_slot;
/* The split screen came or went. As long as its window is there the CIC paints the menus up to column 850 only, and in the car a piece of the options stayed right of that (0.11.0): when all
 * stands still, all of it is painted once more, and again for the other buffer. */
static struct { int known, on, timing, times; } turned;
static void turned_tick(void *unused, u32 a, u32 b, u32 c)
{
    u32 id = 0;
    const u32 bg = menu_window(&id);
    const int leaves = p.split_window && !split_is_on() && record_of(p.split_id, p.split_window) && is_visible(p.split_window);
    (void)unused; (void)a; (void)b; (void)c;
    turned.timing = 0;
    if (!skin_on()) return;
    if (panel_moves() || leaves) turned.timing = timer_set(turned_tick, 300);
    else if (bg && record_of(id, bg)) { nbt_hmi(CIC_INVALIDATE, bg, 0, 0, 0); if (--turned.times > 0) turned.timing = timer_set(turned_tick, 1000); }
}
static void turned_look(void)
{
    const int on = p.split_window && split_is_on();
    if (turned.known && on != turned.on) { turned.times = 2; if (!turned.timing) turned.timing = timer_set(turned_tick, 300); }
    turned.known = 1; turned.on = on;
}
u32 panel_shows(void) { return show_slot ? p.shows : now_us() / 200000u; }
/* The picture of the rear camera lies below ours, and its signal has an edge: 6 columns dark at the left, 4 lines at the top, the first of them white (owner's photo, 0.11.15). NBT shows none of it:
 * they are covered. The page of the parking aid (22102, icon de5d) has the place for it. */
static void camera_edge(void)
{
    enum { PARKING = 0x1000de5d, SIDE = 7, TOP = 4 };
    Panel list[PANELS];
    int n = panels(list);
    if (e.own || l.no || !l.panel.surface || l.lines < LEFT_LINES) return;
    while (n-- > 0) {
        const u32 object = list[n].window - CIC_PANEL_WINDOW;
        const NbtRect at = hole_of(list[n].window, list[n].x);
        if (is_letters(object) || R32(object + CIC_PANEL_ICON_ID) != PARKING || at.x1 >= NBT_W || at.y1) continue;
        if (chip_open() != 0) return;
        chip_begin();
        off(chip_scale(&l.panel, SOLID, 256, BLACK_X, 0, BLACK_X + 8, NBT_H, at.x1, 0, at.x1 + SIDE, NBT_H));
        off(chip_scale(&l.panel, SOLID, 256, BLACK_X, 0, BLACK_X + 8, NBT_H, at.x1, 0, at.x2, TOP));
        chip_shut();
        return;
    }
}
/* The edge of a page that stands at 40 over a map or a film was transparent in the car, whoever painted it last (0.11.9 to 0.11.13; not so in the lab). So it is made opaque here, where all of the
 * picture is ready and the chip has finished. The log tells what was there. */
static void edge_over_map(const Buffer *b)
{
    static const NbtRect edge = {CIC_BESIDE_X, 0, SOLID_X + CIC_BESIDE_X - NBT_SUB_X, NBT_H};
    static int told;
    Look k;
    if (e.own && (e.stage == VEIL || e.stage == FILM)) return;
    if (e.on) k = e.next; else look_at(&k);
    if (l.no || !k.pages || k.open || k.page_x != CIC_BESIDE_X || !on_buttons()) return;
    if (told < 6 && b->vram) {
        const volatile u32 *const line = (const volatile u32 *)(const void *)(b->vram + (size_t)100 * b->stride);
        ++told; say("beside the edge over a map: %08x %08x %08x", (unsigned)line[72], (unsigned)line[84], (unsigned)line[96]);
    }
    if (chip_open() != 0) return;
    chip_clip(&edge); off(chip_scale(&l.panel, COVER, 256, BLACK_X, 0, BLACK_X + 8, NBT_H, edge.x1, edge.y1, edge.x2, edge.y2)); chip_begin();        /* not veil(): the chip takes the weight of the last mixing for that (car, 0.11.14) */
    chip_shut();
}
static u32 hook_show(u32 layer, u32 b, u32 c, u32 d)
{
    const Buffer *const now = active() ? screen_buffer() : 0;
    const unsigned sid = now ? now->sid : 0;
    Look k;
    u32 r;
    ++p.shows;
    if (!e.own) {
        if (active() && (e.on || e.held)) return 0;           /* also when it has painted nothing: the other buffer has an old picture */
        if (!now) e.known = 0;
        else {
            look_at(&k);
            if (e.known && (switching() || !is_same(&k, &e.now) || bar_leaves(&k, &e.now) || (first_missing() && now_us() - e.missed > 3000000u))) {
                if (first_missing()) e.missed = now_us();
                if (tick_in(1)) { hold(); return 0; }         /* else no timer: as the CIC does it */
            }
            if (!switching()) accept(&k);
        }
    }
    if (skin_on()) { chip_quiet(1); chip_wait(); chip_quiet(0); }        /* HmiMain only sends the chip its last commands (gf_draw_flush, 0x8aecb6e); ours keep it busy for longer, and nothing says that the layer manager waits */
    if (now && skin_on()) { edge_over_map(now); camera_edge(); }
    r = show_theirs(layer, b, c, d);
    if (sid) e.seen = sid;
    e.menu = menu_look();
    turned_look();
    return r;
}
static void show_start(void *process)
{
    show_slot = R32(CIC_IMPORT_SHOW);
    if (show_slot != CIC_IMPORT_SHOW_LAZY) memcpy(&show_theirs, &show_slot, sizeof show_theirs);        /* bound: to liblmgr, or to another plugin's */
    else if (find(process, "lmgrUpdateVfb", &show_theirs) != 0) { say("the menus change as the CIC does it"); show_slot = 0; return; }
    R32(CIC_IMPORT_SHOW) = (u32)hook_show;
}
static void show_end(void)
{
    if (show_slot && R32(CIC_IMPORT_SHOW) == (u32)hook_show) R32(CIC_IMPORT_SHOW) = show_slot;
}

/* ---- separators and buttons with a background: at the CIC's places, NBT's pictures ---- */
static void strip(int sheet, int how, const NbtRect *a, int x, int y, int w, int h, int end, int tile, int from)
{
    const int tiles = (STRIP_W - 2 * end) / tile * tile;
    int at;
    if (p.weight <= 0) return;
    chip_begin();
    copy(sheet, how, a, 0, x, y, x + end, y + h, 0, from);
    for (at = end; at < w - end; at += tiles)
        copy(sheet, how, a, 0, x + at, y, x + (at + tiles < w - end ? at + tiles : w - end), y + h, end, from);
    copy(sheet, how, a, 0, x + w - end, y, x + w, y + h, STRIP_W - end, from);
}
static int strips(u32 ctx, u32 event, int end)
{
    return p.painting && p.ours && !p.failed && p.lines != NONE && (int)R32(ctx + CIC_CTX_W) >= 2 * end && R8(event + CIC_EVENT_KIND) == 2;
}
u32 hook_separator(u32 window, u32 ctx, u32 event, u32 more)
{
    NbtRect a;
    if (!strips(ctx, event, NBT_LINE_END)) return nbt_hmi(CIC_SEPARATOR_PAINT, window, ctx, event, more);
    update_area(ctx, &a);
    strip(LINES, OVER, &a, (int)R32(ctx + CIC_CTX_X), (int)R32(ctx + CIC_CTX_Y) + d.line_y, (int)R32(ctx + CIC_CTX_W), d.line_h, NBT_LINE_END, NBT_LINE_W - 2 * NBT_LINE_END,
          (nbt_hmi(virtual_of(window, CIC_WINDOW_FRONT), window, 0, 0, 0) ? 0 : LINE_STEP));
    return 0;
}
/* NBT's background lets the bar through; formbutton2d takes the bright one for the row with the focus only. */
static u32 paint_form(u32 fn, const u32 *HIDE, u32 window, u32 ctx, u32 event, u32 more)
{
    const int y = (int)R32(ctx + CIC_CTX_Y);
    u32 was[2], r;
    NbtRect a;
    int i;
    if (!strips(ctx, event, NBT_FORM_END)) return nbt_hmi(fn, window, ctx, event, more);
    update_area(ctx, &a);
    strip(FORMS, OVER, &a, (int)R32(ctx + CIC_CTX_X), y, (int)R32(ctx + CIC_CTX_W), NBT_FORM_H, NBT_FORM_END, NBT_FORM_W - 2 * NBT_FORM_END,
          (is_row(p.s.row) && y == band_y(p.s.row) ? 0 : NBT_FORM_H));
    for (i = 0; i < 2; ++i) { was[i] = R32(window + HIDE[i]); R32(window + HIDE[i]) = 0; }
    r = nbt_hmi(fn, window, ctx, event, more);
    for (i = 0; i < 2; ++i) R32(window + HIDE[i]) = was[i];
    return r;
}
u32 hook_form(u32 window, u32 ctx, u32 event, u32 more)
{
    static const u32 HIDE[2] = {CIC_FORM_REST + CIC_PART_SHOWN, CIC_FORM_FRONT + CIC_PART_SHOWN};
    return paint_form(CIC_FORM_PAINT, HIDE, window, ctx, event, more);
}
u32 hook_field(u32 window, u32 ctx, u32 event, u32 more)
{
    static const u32 HIDE[2] = {CIC_FIELD_REST + CIC_PART_SHOWN, CIC_FIELD_FRONT + CIC_PART_SHOWN};
    return paint_form(CIC_FIELD_PAINT, HIDE, window, ctx, event, more);
}

/* A box behind texts. NBT has none (entertainment2d, imagetextbutton2d), but the CIC hides with it what lies below, e.g. on screen 15317 the
 * messages of the satellite radio: in its place comes our panel. */
static u32 paint_box(u32 fn, u32 window, u32 ctx, u32 event, u32 more)
{
    const u32 strip = window + (nbt_hmi(virtual_of(window, CIC_WINDOW_FRONT), window, 0, 0, 0) ? CIC_BOX_FRONT : CIC_BOX_REST);
    const u32 first = R32(strip + CIC_STRIP_LEFT + CIC_PART_NUMBER), shown = R32(strip + CIC_PART_SHOWN);
    const int kind = (int)(first - CIC_BOX_FIRST) / 6, x = (int)R32(ctx + CIC_CTX_X), y = (int)R32(ctx + CIC_CTX_Y);
    NbtRect a, box;
    u32 r;
    if (!shown || first < CIC_BOX_FIRST || first > CIC_BOX_LAST || !strips(ctx, event, 0)) return nbt_hmi(fn, window, ctx, event, more);
    update_area(ctx, &a);
    box.x1 = x; box.y1 = y; box.x2 = x + (int)R32(ctx + CIC_CTX_W); box.y2 = y + (kind ? 52 + 58 * kind : 52);
    if (a.x1 < box.x1) a.x1 = box.x1;
    if (a.y1 < box.y1) a.y1 = box.y1;
    if (a.x2 > box.x2) a.x2 = box.x2;
    if (a.y2 > box.y2) a.y2 = box.y2;
    if (a.x1 < a.x2 && a.y1 < a.y2) paint(&p.s, &a, p.dx);
    R32(strip + CIC_PART_SHOWN) = 0;
    r = nbt_hmi(fn, window, ctx, event, more);
    R32(strip + CIC_PART_SHOWN) = shown;
    return r;
}
u32 hook_static(u32 window, u32 ctx, u32 event, u32 more) { return paint_box(CIC_STATIC_PAINT, window, ctx, event, more); }
u32 hook_led(u32 window, u32 ctx, u32 event, u32 more) { return paint_box(CIC_LED_PAINT, window, ctx, event, more); }
u32 hook_seat(u32 window, u32 ctx, u32 event, u32 more) { return paint_box(CIC_SEAT_PAINT, window, ctx, event, more); }

/* ---- toolbars ---- */
/* NBT: toolbarlist2d, tooltip2d. The CIC paints icon, gauge and text; the tile, the background of the label and what shows the focus
 * are ours. Of the label's three pictures the left one is the first to be painted, by its table: for this time it gets another one. */
enum { OUR_BLACK = (int)0xff010101u };                      /* hook_colour makes the texts of the CIC in its black white */
static u32 look_table[16];
static u32 label_back(u32 part, u32 ctx, u32 more)
{
    const int x = (int)(R32(ctx + CIC_CTX_X) + R32(part + CIC_PART_X)) - NBT_LABEL_SHADOW, y = (int)R32(ctx + CIC_CTX_Y) - NBT_LABEL_SHADOW;
    const int w = *(volatile uint16_t *)(part - CIC_STRIP_LEFT + CIC_STRIP_WIDTH) + 2 * NBT_LABEL_SHADOW, free_from = (int)R32(ctx + CIC_CTX_X) + NBT_TOOL_W;
    NbtRect a;
    (void)more;
    update_area(ctx, &a);
    if (a.x1 < free_from) a.x1 = free_from;             /* no shadow on the buttons: the CIC paints each of them by itself */
    if (w >= 2 * NBT_LABEL_END) strip(TOOLS, OVER_ANY /* the picture of the camera may be below */, &a, x, y, w, NBT_LABEL_H, NBT_LABEL_END, NBT_LABEL_W - 2 * NBT_LABEL_END, 0);
    return 0;
}
static void colours_of(u32 part, u32 *was, u32 colour)  /* its four states; colour 0: those of before */
{
    int i;
    for (i = 0; i < 4; ++i) {
        const u32 at = part + CIC_PART_COLOUR_REST + 4u * (u32)i;
        if (colour) { was[i] = R32(at); R32(at) = colour; } else R32(at) = was[i];
    }
}
static u32 paint_label(u32 fn, u32 object, u32 label, u32 ctx, u32 event, u32 more)     /* fn paints object, and with it perhaps the label */
{
    const u32 left = label + CIC_LABEL_STRIP + CIC_STRIP_LEFT, middle = label + CIC_LABEL_STRIP + CIC_STRIP_MIDDLE + CIC_PART_SHOWN,
              right = label + CIC_LABEL_STRIP + CIC_STRIP_RIGHT + CIC_PART_SHOWN;
    const u32 table = R32(left), m = R32(middle), r = R32(right);
    u32 colour[4], result;
    unsigned i;
    for (i = 0; i < sizeof look_table / sizeof *look_table; ++i) look_table[i] = R32(table + 4u * i);
    look_table[CIC_PART_PAINT] = (u32)label_back;
    colours_of(label + CIC_LABEL_TEXT, colour, 0xfffcfcfcu);                             /* COLOR_STATE_ACTIVE */
    R32(left) = (u32)look_table; R32(middle) = 0; R32(right) = 0;
    result = nbt_hmi(fn, object, ctx, event, more);
    R32(left) = table; R32(middle) = m; R32(right) = r;
    colours_of(label + CIC_LABEL_TEXT, colour, 0);
    return result;
}
static u32 paint_button(u32 fn, u32 window, u32 further, u32 ctx, u32 event, u32 more)
{
    const u32 rest = window + further + CIC_BUTTON_REST + CIC_PART_SHOWN, front = window + further + CIC_BUTTON_FRONT + CIC_PART_SHOWN,
              icon = window + further + CIC_BUTTON_ICON;
    const int x = (int)R32(ctx + CIC_CTX_X), y = (int)R32(ctx + CIC_CTX_Y);
    const int front_now = nbt_hmi(virtual_of(window, CIC_WINDOW_FRONT), window, 0, 0, 0) != 0;      /* of the panel, not of the button */
    const int focus = front_now && is_tool(p.s.row) && y > band_y(p.s.row) - 5 && y < band_y(p.s.row) + 5;
    u32 was[2], r;
    NbtRect a;
    if (!p.painting || !p.ours || p.failed || p.lines == NONE || R8(event + CIC_EVENT_KIND) != 2) return nbt_hmi(fn, window, ctx, event, more);
    if (x == TOOL_X && !has_tools() && p.front) {        /* a toolbar: from now on the panel paints its column */
        const int eight = seen.kind == CIC_VT_CURSOR_8;
        p.tools = p.window; p.tools_id = R32(p.window + CIC_WINDOW_ID); p.tools_y = eight ? 68 : 70; p.tools_step = eight ? NBT_TOOL_H : 58;
        ask(TOOL_X, p.tools_y, TOOL_X + NBT_TOOL_W, NBT_H);
    }
    was[0] = R32(rest); was[1] = R32(front);
    if (was[front_now]) {
        update_area(ctx, &a);
        chip_begin();
        copy(TOOLS, SOLID, &a, 0, x, y, x + NBT_TOOL_W, y + NBT_TOOL_H, (focus ? 2 : front_now) * NBT_TOOL_W, NBT_LABEL_H);
        if (front_now && !focus && x == stub_at(p.s.row)) paint_stub(&a, 0, y, y + NBT_TOOL_H);      /* the button below the one with the focus */
        if (focus && picture_is_mask(R32(icon + CIC_PART_NUMBER)) && R32(icon + CIC_PART_SHOWN)) {     /* fx_flat_focus: a dark edge around the icon */
            static const signed char AT[4][2] = {{-1, 0}, {0, -1}, {1, 0}, {0, 1}};
            u32 colour[4];
            int i;
            colours_of(icon, colour, OUR_BLACK);
            for (i = 0; i < 4; ++i) {
                R32(ctx + CIC_CTX_X) = (u32)(x + AT[i][0]); R32(ctx + CIC_CTX_Y) = (u32)(y + AT[i][1]);
                nbt_hmi(virtual_of(icon, CIC_PART_PAINT), icon, ctx, 0, 0);
            }
            R32(ctx + CIC_CTX_X) = (u32)x; R32(ctx + CIC_CTX_Y) = (u32)y;
            colours_of(icon, colour, 0);
        }
    }
    R32(rest) = 0; R32(front) = 0;
    r = front_now ? paint_label(fn, window, window + further + CIC_BUTTON_LABEL, ctx, event, more) : nbt_hmi(fn, window, ctx, event, more);
    R32(rest) = was[0]; R32(front) = was[1];
    return r;
}
u32 hook_button(u32 window, u32 ctx, u32 event, u32 more) { return paint_button(CIC_BUTTON_PAINT, window, 0, ctx, event, more); }
u32 hook_gauge(u32 window, u32 ctx, u32 event, u32 more) { return paint_button(CIC_GAUGE_PAINT, window, 4, ctx, event, more); }
/* NBT has no other row for a controller that is held down (controller3d alone changes, signal 9): the one who paints is told that it is not. */
u32 hook_row_held(u32 list) { return p.painting && p.ours ? 0 : nbt_hmi(CIC_ROW_HELD, list, 0, 0, 0); }
u32 hook_button_held(u32 button) { return p.painting && p.ours ? 0 : nbt_hmi(CIC_BUTTON_HELD, button, 0, 0, 0); }
u32 hook_label(u32 label, u32 ctx, u32 event, u32 more)  /* by the window manager, after all windows */
{
    if (!p.ready || !p.ours || p.failed || p.lines == NONE || !skin_on()) return nbt_hmi(CIC_LABEL_PAINT, label, ctx, event, more);
    return paint_label(CIC_LABEL_PAINT, label, label, ctx, event, more);
}

/* ---- colours ---- */
/* The CIC has a colour for every application, too (ResDB.colors 50..70, 123..129, 157..159), and gives it to its headings. NBT's labels
 * with a colour (labelcolor2d) take AppColor. White 252 and grey 100 of the other texts are the same numbers in both. */
static int (*set_colour)(void *ctx, u32 argb);          /* what the import slot had */
static int hook_colour(void *ctx, u32 argb)
{
    if (p.bar) {                                        /* clock, source, telephone: COLOR_TEXT_STATUSBAR_WHITE, whatever the application (labelclock2d and its like) */
        switch (argb & 0xffffffu) {
        case 0x646464u:                                     /* its menu has no focus yet: the clock went dark and came back (car, 0.11.15) */
        case 0xccb484u: case 0xbea766u: case 0x7cd09cu: case 0x82d2a6u: case 0x80b0dcu: case 0x7d9bc5u: case 0x8cc8fcu: case 0xb0bcc0u: case 0xfcfcfcu:
            argb = (argb & 0xff000000u) | 0xacacacu;
        }
    } else if (p.painting && p.ours) {
        int app = NONE;
        switch (argb & 0xffffffu) {
        case 0: if (argb >= 0xfe000000u) argb |= 0xfcfcfcu; break;          /* text on its grey labels; labelbackground2d: COLOR_STATE_ACTIVE */
        case 0x0c0c0cu: case 0x202020u: argb &= 0xff000000u; break;         /* the colour of its panel: ends of a list, box of a slider */
        case 0xccb484u: case 0xbea766u: app = 0; break;                     /* multimedia, radio */
        case 0x7cd09cu: case 0x82d2a6u: app = 3; break;                     /* navigation */
        case 0x80b0dcu: case 0x7d9bc5u: case 0x8cc8fcu: app = 4; break;     /* telephone, office, online */
        case 0xb0bcc0u: app = p.online ? p.s.app : 7; break;                    /* vehicle, settings; the browser sets it for itself */
        }
        if (app >= 0) argb = (argb & 0xff000000u) | nbt_sub_colour(&d, app) >> 8;
        if (p.fade < 256 && ((argb >> 16 & 255u) > 64u || (argb >> 8 & 255u) > 64u || (argb & 255u) > 64u)) {      /* not its black */
            const u32 f = (u32)p.fade, g = (256u - f) * (u32)p.grey;
            argb = (argb & 0xff000000u) | ((argb >> 16 & 255u) * f + g) >> 8 << 16 | ((argb >> 8 & 255u) * f + g) >> 8 << 8 | ((argb & 255u) * f + g) >> 8;
        }
    }
    return set_colour(ctx, argb);
}

/* ---- the hook ---- */
/* a panel of the kind we know; the others stay stock */
static int known(u32 object)
{
    if (is_letters(object)) return 1;
    switch (R32(object + CIC_PANEL_PICTURE)) {
    case 0x1000da4fu: case 0x1000da43u: case 0x1000da49u: case 0x1000da55u:       /* grey, blue, green, brown: 0x8ad073c */
    case 0x1000da3bu: case 0x1000da37u: case 0x1000da39u: case 0x1000da3du:       /* the same function for a part with 0 at + 928, and ... */
    case 0x1000da11u: case 0x1000da0bu: case 0x1000da0eu: case 0x1000da14u:       /* ... 0x8ad1db4: the same edge without the ring (the map of a split screen while it has the focus) */
    case 0x1000da52u: return 1;                         /* without an edge: tools beside a picture on the whole screen (27948); NBT has its panel there, too (hmimultimediatv.pba) */
    default: return 0;
    }
}
static void ask(int x1, int y1, int x2, int y2)         /* places on the panel in front */
{
    int xywh[4];
    xywh[0] = x1 - NBT_SUB_X; xywh[1] = y1; xywh[2] = x2 - x1; xywh[3] = y2 - y1;
    nbt_hmi(CIC_INVALIDATE_RECT, p.window, (u32)xywh, 0, 0);
}
/* The same without what this pass paints anyway: after a step of the wheel the CIC asks for its whole list, and what is asked for
 * again is painted twice, with all of its texts. */
static void ask_rest(u32 ctx, int x1, int y1, int x2, int y2)
{
    const u32 record = p.dx ? 0 : record_of(R32(ctx + CIC_CTX_ID), p.window), mgr = nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0);
    u32 node = record && mgr ? R32(record + CIC_REC_AREAS + 24u * (R8(mgr + CIC_MGR_AREAS) & 1u)) : 0;
    int i;
    for (i = 0; node && i < 16 && x1 < x2; ++i, node = R32(node)) {
        const int x = (int)R32(node + 8), y = (int)R32(node + 12), right = x + (int)R32(node + 16), bottom = y + (int)R32(node + 20);
        if (y > y1 || bottom < y2) continue;
        if (x <= x1 && right > x1) x1 = right;
        else if (right >= x2 && x < x2) x2 = x;
    }
    if (x1 < x2) ask(x1, y1, x2, y2);
}
static void ask_row(u32 ctx, int row, int width)        /* its bar: 478 + width is the first pixel without it */
{
    const int right = TOOL_X + width < NBT_W ? TOOL_X + width : NBT_W;
    if (is_row(row)) ask_rest(ctx, BAND_X, band_y(row), right, band_y(row) + band_h(row));
}

/* All of a panel. What is asked for in a pass is painted before the pass ends: two panels in one buffer, one below the other, could ask in
 * turns for ever (seen in the PC lab), so there is an end to it. */
static void ask_all(u32 window)
{
    const u32 now = now_us();
    if (now - p.all_at > 200000 && p.all_in != panel_shows()) p.all = 0;    /* also when one pass takes that long */
    p.all_at = now; p.all_in = panel_shows();
    if (++p.all <= 4) nbt_hmi(CIC_INVALIDATE, window, 0, 0, 0);
}
static int is_ours(u32 window)                         /* of the classes we paint */
{
    const u32 paint = virtual_of(window, CIC_PEER_PAINT);
    return paint == (u32)hook_panel || paint == (u32)hook_tui || paint == (u32)hook_option || paint == (u32)hook_online || paint == (u32)hook_speller || paint == CIC_PAINT_VIRTUAL;
}
static int is_panel(u32 window) { return is_ours(window) && is_visible(window) && known(window - CIC_PANEL_WINDOW); }
/* Is there another of our panels above this one, at the same place and opaque? The windows of a parent lie in its list from the front to the back. */
static int is_covered(u32 id, u32 window)
{
    const u32 record = record_of(id, window), parent = record ? R32(record + CIC_REC_PARENT) : 0, list = parent ? R32(parent + CIC_REC_CHILDREN) : 0;
    const int x = record ? (int)R32(record + CIC_REC_X) : 0;
    u32 node = list ? R32(list) : 0;
    int i;
    for (i = 0; node && i < 40; ++i, node = R32(node)) {
        const u32 r = R32(node + 8), listener = r ? R32(r + CIC_REC_LISTENER) : 0, other = listener - CIC_WINDOW_LISTENER;
        if (!r || r == record) return 0;
        const int by = (int)R32(r + CIC_REC_X) - x;     /* an options menu stands 40 to the right of its list, 20 beside a split screen */
        if (!listener || (listener & 3u) || by < 0 || by > (x < NBT_SUB_X ? BESIDE_STEP : 0)) continue;
        if (is_panel(other) && alpha_of(other - CIC_PANEL_WINDOW) == 256) return 1;
    }
    return 0;
}

/* the log names every menu once: two that are on the screen together would fill it, and the disk would write at every frame */
static int first_time(u32 icon)
{
    static u32 seen[24];
    unsigned i;
    for (i = 0; i < sizeof seen / sizeof *seen; ++i) {
        if (seen[i] == icon) return 0;
        if (!seen[i]) { seen[i] = icon; return 1; }
    }
    return 0;
}
/* Is this the one with the focus? While an application opens, more than one says that it is in front. */
static int leads(u32 window)
{
    return window == p.top || is_focused(window) || !p.top || !record_of(p.top_id, p.top) || !is_visible(p.top) || !in_front(p.top) || !is_focused(p.top);
}
/* On a press the CIC takes the focus away, paints the row alone, and works for 200 to 300 ms: of the bar only its two lines were left (seen in the
 * car). NBT's goes with the movement (CursorVisibleInternal, 0x100D -> 0x100C): it stays until then, or for HOLD_US. */
static void rest_tick(void *unused, u32 a, u32 b, u32 c);
static void rest_in(unsigned ms) { if (!p.resting) p.resting = timer_set(rest_tick, ms); }
static void rest_tick(void *unused, u32 a, u32 b, u32 c)
{
    const u32 was = step_begin();
    (void)unused; (void)a; (void)b; (void)c;
    p.resting = 0;
    if (p.painting || panel_moves()) { if (p.had.lost || p.had.gone) rest_in(100); }        /* a movement ends with all of it painted again */
    else {
        if (p.had.lost && (int)(now_us() - p.had.lost) >= HOLD_US) { p.had.gone = p.had.window; p.had.gone_id = p.had.id; p.had.window = p.had.lost = 0; }
        if (p.had.gone && record_of(p.had.gone_id, p.had.gone) && is_visible(p.had.gone)) { nbt_hmi(CIC_INVALIDATE, p.had.gone, 0, 0, 0); paint_now(); }
        p.had.gone = 0;
        if (p.had.lost) rest_in(100);
    }
    step_end(was);
}
static void hold_focus(u32 window, u32 id, int x)
{
    const int still = p.had.window == window && p.had.id == id && p.had.x == x && p.s.controller && !p.menu_up && alpha_of(window - CIC_PANEL_WINDOW) == 256 && !panel_moves() && !(p.slot == FIRST && l.mode == LEFT);
    if (p.s.row != NBT_SUB_NO_ROW) {
        if (p.had.lost && p.had.window != window) { p.had.gone = p.had.window; p.had.gone_id = p.had.id; rest_in(10); }        /* the focus is here: the other one's goes */
        p.had.window = window; p.had.id = id; p.had.lost = 0; p.had.x = x; p.had.row = p.s.row; p.had.width = p.s.width;
        return;
    }
    if (p.had.window != window) return;
    if (!still) { p.had.window = p.had.lost = 0; return; }
    if (!p.had.lost) { p.had.lost = now_or_1(); rest_in(100); }
    if ((int)(now_us() - p.had.lost) >= HOLD_US) { p.had.window = p.had.lost = 0; return; }
    p.s.row = p.had.row; p.s.width = p.had.width;
}
static void look_at_edges(void);
/* What this pass paints of the panel. 1 = ours. */
static int begin(u32 window, u32 ctx)
{
    const u32 object = window - CIC_PANEL_WINDOW, icon = R32(object + (p.letters ? CIC_SPELLER_ICON_ID : CIC_PANEL_ICON_ID));
    const int x = (int)R32(ctx + CIC_CTX_X), y = (int)R32(ctx + CIC_CTX_Y);
    const int front = nbt_hmi(virtual_of(window, CIC_WINDOW_FRONT), window, 0, 0, 0) != 0;
    int app, focus, width;
    u32 key;
    Buffer *to;
    if (!skin_on() || p.failed || (p.slot != 1 && !known(object)) || y != 0 || R32(ctx + CIC_CTX_H) != NBT_H) return 0;
    if (!p.guarded) {                                   /* the first one since the start: remember it, in case it is the last one */
        if (guard_file("guard_panel", p.tries) != 0) { give_up("no guard file"); return 0; }
        p.guard_since = now_us(); p.guard_beats = beats(); p.guarded = 1;
        house(GUARD_US / 1000);
    }
    if (!p.ready) return 0;            /* until then it stays as it is */
    app = nbt_sub_app(&d, p.online ? CIC_ICON_ONLINE : icon);
    p.pages = p.online && icon == CIC_ICON_PAGES;
    if (app < 0) app = p.last_app >= 0 ? p.last_app : d.app;                /* no title icon: it belongs to what was there before */
    if (app < 0) app = NBT_APPS - 1;
    if (p.told[p.slot] != icon && first_time(icon)) {
        say("submenu: icon %08x controller %08x application %d at %d,%d %ux%u front %d kind %08x", (unsigned)icon, p.letters ? 0u : (unsigned)R32(object + CIC_PANEL_PILL_ID),
            app, x, y, (unsigned)R32(ctx + CIC_CTX_W), (unsigned)R32(ctx + CIC_CTX_H), front, (unsigned)R32(object + CIC_PANEL_PICTURE));
        house(500);
    }
    p.told[p.slot] = icon;
    p.last_app = app;
    if (is_focused(window) || !p.lead || !record_of(p.lead_id, p.lead) || !is_visible(p.lead)) { p.lead = window; p.lead_id = R32(ctx + CIC_CTX_ID); p.lead_app = app; }
    memset(&p.s, 0, sizeof p.s);
    p.s.app = app; p.s.row = NBT_SUB_NO_ROW; p.s.title = front && (x >= 0 || hole_of(window, x).y1);           /* a map cuts its glow; where it has all of the screen there is the icon alone (owner, 2026-12-31) */ p.s.beside = !p.side ? 0 : p.slot == 2 ? OPTIONS : 1;
    if (p.letters) p.s.whole = 1;
    else p.s.controller = !(R32(object + CIC_PANEL_FLAGS) & CIC_PANEL_NO_CONTROLLER) && R32(object + CIC_PANEL_CONTROLLER + CIC_PART_SHOWN);
    if (p.map && p.s.controller) { p.s.controller = 0; p.s.whole = 1; }          /* with the focus its paint has the edge alone */
    p.s.far = !p.side && x < NBT_SUB_X;
    p.s.pill = !p.side && !p.letters && !p.map && !p.s.controller && (x > NBT_SUB_X || p.slot == FIRST || R32(object + CIC_PANEL_PILL + CIC_PART_SHOWN));
    p.s.arrows = p.letters ? 0 : (int)(R32(object + CIC_PANEL_ARROWS) >> 16 & 3u);
    if (p.s.controller && has_push()) {                 /* pushed: 3, 6 and 10 of its 10 pixels, back 10, 7 and 4 */
        const int to = (int)(R32(object + CIC_PANEL_ARROWS) >> 20 & 15u), way = (int)R32(object + CIC_PANEL_PUSHED);
        if (to && way > 0) p.s.push = 1 + 3 * (to & 1 ? 0 : to & 2 ? 1 : to & 4 ? 2 : 3) + (way < 5 ? 0 : way < 9 ? 1 : 2);
    }
    if (!p.letters) look_for_focus(object, ctx);
    focus = p.letters || seen.frame < 0 ? NBT_SUB_NO_ROW : focus_of(&width);
    p.cursor_ours = focus != NONE;
    if (focus != NONE && focus != NBT_SUB_NO_ROW) { p.s.row = focus; p.s.width = width; }
    if (p.bare == WAITS && p.s.controller) { p.s.controller = 0; p.s.pill = 1; p.s.row = NBT_SUB_NO_ROW; }
    hold_focus(window, R32(ctx + CIC_CTX_ID), x);
    if (p.s.controller && !p.s.push && has_push() && p.had.window == window && !panel_moves() && pressed_now()) p.s.push = nbt_sub_press(p.s.row);
    p.front = front;
    p.fade = p.online || p.map || front ? 256 : 0;
    p.grey = p.side && p.slot != 2 ? GREY_SPLIT : GREY;
    p.dx = x - NBT_SUB_X;
    remember(window, x);
    p.behind = p.dx < 0 && is_covered(R32(ctx + CIC_CTX_ID), window);
    if (p.behind && x >= COVER_X - BESIDE_STEP) { p.covered = p.below = 1; return 1; }
    if (p.behind && p.slot == FIRST && !e.mine) { l.app = app; p.covered = p.under = 1; return 1; }     /* with a split screen the next list stands 40 to the right of it: only its edge is seen; its picture is for the movements */
    /* nothing of it is seen; before prepare(): the background of another application would be drawn, and then this one again */
    p.covered = p.dx == 0 && is_covered(R32(ctx + CIC_CTX_ID), window);
    if (!alpha_of(object)) p.covered = 1;               /* nothing is seen of it yet, or any more: its pictures can wait */
    if (p.slot == FIRST) first_begin(window, ctx, app);
    p.weight = alpha_of(object);                        /* the separators and fields in it, too */
    if (p.covered) return 1;
    if (is_option(&p.s, p.dx)) need_option();
    if (p.slot != FIRST || l.mode == FLAT) prepare(&p.s);
    look_at_edges();
    if (p.failed || !skin_on()) return 0;
    /* controller, link and bar where the buffer still shows another focus */
    to = p.to;
    if (!to) return 0;
    key = 1u | (u32)p.s.row << 1 | (u32)p.s.controller << 8 | (u32)p.s.title << 9 | (u32)p.s.arrows << 10 | (u32)app << 12 | (u32)p.s.width << 16;
    if (p.s.push) key |= PUSHED;
    if (p.s.pill) key |= SMALLER;
    if (p.slot == FIRST && l.mode == LEFT) key |= SCENE;
    p.weight = alpha_of(object);
    if (all_is_painted()) { }
    else if (key & SCENE) { }
    else if (to->has[p.slot].panel == window && to->has[p.slot].key && to->has[p.slot].key != key) {
        if ((to->has[p.slot].key ^ key) & (0xf301u | SCENE | PUSHED | SMALLER)) ask_all(window);     /* more than the row */
        else {
            /* few areas: for each of them the CIC goes through all of its windows */
            const int a = (int)(to->has[p.slot].key >> 1 & 63u), b = p.s.row, wide = (int)(to->has[p.slot].key >> 16);
            const int up = band_y(a) < band_y(b) ? a : b, down = up == a ? b : a;
            int i;
            p.strip_y1 = RING_Y; p.strip_y2 = RING_Y + RING_H;          /* controller and both links, not more: beside them are the texts */
            for (i = 0; i < 2; ++i) {
                const int row = i ? b : a, out = is_tool(row) ? 2 : 0, y = band_y(row) - out, end = band_y(row) + band_h(row) + out;
                if (!band_h(row)) continue;
                if (y < p.strip_y1) p.strip_y1 = y;
                if (end > p.strip_y2) p.strip_y2 = end < NBT_H ? end : NBT_H;
            }
            ask_rest(ctx, EDGE_X, p.strip_y1, is_tool(a) || is_tool(b) ? TOOL_X + STUB_W : BAND_X, p.strip_y2);
            if (is_tool(a) || is_tool(b)) {             /* the shadow of the label is outside of the button's window */
                const int one = is_tool(a) ? is_tool(b) ? up : a : b, two = is_tool(a) && is_tool(b) ? down : one;
                ask_rest(ctx, TOOL_X + NBT_TOOL_W, band_y(one) - NBT_LABEL_SHADOW, TOOL_X + NBT_SUB_BAR, band_y(two) + NBT_TOOL_H + NBT_LABEL_SHADOW + 2);
            }
            ask_row(ctx, a, wide);
            if (b != a || wide != p.s.width) ask_row(ctx, b, p.s.width);
        }
    }
    else if (to->has[p.slot].panel != window || !to->has[p.slot].key) ask_all(window);       /* a buffer that never got this panel */
    p.key = key;
    if (p.slot == 1 || p.slot == 2) {
        if (front) menu_below(panel_covers(-1));
    } else if (front && leads(window)) {
        p.top = window; p.top_id = R32(ctx + CIC_CTX_ID);
        if (p.s.row != NBT_SUB_NO_ROW) { p.next = p.s; p.next.push = 0; }
        else p.next.app = app;                          /* or panel_ahead() would make the glow of another application, and this panel its own again */
        if (is_row(p.s.row)) p.wide = p.s.width;
        menu_below(panel_covers(-1));
    }
    return 1;
}
void panel_pressed(void)
{
    const u32 window = p.had.window;
    if (!p.ready || p.failed || !window || !record_of(p.had.id, window) || !is_visible(window) || p.painting || panel_moves()) return;
    nbt_hmi(CIC_INVALIDATE, window, 0, 0, 0);
    paint_now();
}
int panel_press_make(void)
{
    u32 *const line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    const int holds = 4096 + (d.focus & 7) * 16 + d.icon_app;
    int i;
    if (!p.ready || p.failed || !has_push() || d.focus < 0) return 0;
    if (p.push[0] == holds) return 1;
    before_making();
    for (i = 0; i < PRESS_W; ++i) {
        nbt_menu_press_line(&d, PRESS_Y + i, PRESS_X, PRESS_X + PRESS_W, line);
        memmove(line, line + PRESS_X, PRESS_W * 4);
        put_row(&p.sheet[PUSH].b, i, 0, PRESS_W, line);
    }
    p.made += PRESS_W * PRESS_W;
    made();
    p.push[0] = holds; p.push[1] = NONE;
    return 1;
}
NbtRect panel_press_box(int dx) { const NbtRect r = {PRESS_X + dx, PRESS_Y, PRESS_X + dx + PRESS_W, PRESS_Y + PRESS_W}; return r; }
int panel_press_paint(const NbtRect *r, int x, int y) { return chip_copy(&p.sheet[PUSH], OVER, 256, r, x + PRESS_X, y + PRESS_Y, x + PRESS_X + PRESS_W, y + PRESS_Y + PRESS_W, 0, 0); }
/* The main menu's background right of its own picture: black but for its lines. The first rows of PLAIN have the back of the status bar: some of the next ones instead. */
void panel_right(const NbtRect *r)
{
    p.weight = 256;
    copy(PLAIN, SOLID, r, 0, NBT_LEFT, 0, NBT_W, STATUS_H, NBT_LEFT - PLAIN_X, STATUS_H);
    copy(PLAIN, SOLID, r, 0, NBT_LEFT, STATUS_H, NBT_W, NBT_H, NBT_LEFT - PLAIN_X, STATUS_H);
}
void panel_dark(const NbtRect *r, int dx, int x1, int y1, int x2, int y2)
{
    enum { FROM = NBT_FINE_X + NBT_FINE_W };            /* one column for 16 from here on */
    const int a = (x1 - FROM) / NBT_COARSE, b = (x2 - FROM + NBT_COARSE - 1) / NBT_COARSE;
    NbtRect in = *r;
    if (in.x1 < x1 + dx) in.x1 = x1 + dx;
    if (in.x2 > x2 + dx) in.x2 = x2 + dx;
    if (!has_small() || in.x1 >= in.x2 || in.y1 >= y2 || in.y2 <= y1) return;
    chip_clip(&in);
    off(chip_scale(&l.panel, OVER, 256, NBT_FINE_W + a, y1, NBT_FINE_W + b, y2, FROM + a * NBT_COARSE + dx, y1, FROM + b * NBT_COARSE + dx, y2));
    chip_begin();
}
/* At rest the edge of the page behind the one in front, which hides the rest of it. */
void panel_behind(const NbtRect *r) { p.weight = 256; copy(EDGE, OVER, r, 0, BACK_X, 0, SOLID_X, NBT_H, EDGE_W, 0); }
Sheet *panel_sheet(void) { return p.sheet[PAGE].surface ? &p.sheet[PAGE] : 0; }
Sheet *panel_page(void) { return p.ready && !p.failed && !e.on ? panel_sheet() : 0; }
void panel_drop(int much)
{
    int i;
    menu_lose_page();
    if (much == 1) { chip_drop(&p.sheet[PAGE]); chip_drop(&p.sheet[PUSH]); for (i = 0; i < PUSH_ROW; ++i) p.push[i] = NONE; return; }        /* 2 MB in one piece and 512 kB, and only movements need them */
    chip_drop(&l.panel); chip_drop(&l.ends); chip_drop(&l.page); chip_drop(&l.pill);
    for (i = 0; i < ALL_SHEETS; ++i) chip_drop(&p.sheet[i]);
    l.no = 0; l.mode = FLAT; l.have = 0;
    e.off = p.ready = p.sheets = 0;
}
static int no_line(void) { return p.line && (p.line == NONE || !p.sheet[BAR].surface) && split_is_there(); }
int panel_lacks(void) { return p.ready && !p.failed && (!p.sheet[PAGE].surface || !has_push() || no_line()); }
/* PAGE, PUSH and the line beside a split screen: 0 = they are there, 1 = there is no room */
int panel_take_back(void)
{
    if (!panel_lacks()) return 0;
    if (need_page() || chip_sheet(&p.sheet[PUSH], 512, 256, 1) != 0) return 1;
    if (!no_line()) return 0;
    p.line = 0; need_line();
    if (no_line()) return 1;
    nbt_hmi(CIC_INVALIDATE, p.split_window, 0, 0, 0);
    return 0;
}
int panel_is_seen(void) { Look k; look_at(&k); return k.kind != NOTHING; }          /* a menu of ours, the main menu, too */
void panel_bar(int paints) { p.bar = paints; }
int panel_strip(int x1, int y1, int y2) { return x1 == EDGE_X && y1 == p.strip_y1 && y2 == p.strip_y2; }
int panel_stock(void) { return p.failed; }
int panel_refused(void) { return p.failed && p.tries >= 2 ? p.tries : 0; }
static int in_front(u32 window) { return nbt_hmi(virtual_of(window, CIC_WINDOW_FRONT), window, 0, 0, 0) != 0; }
int menu_opacity(u32 window) { return R8(window + CIC_MENU_ALPHA); }
/* Does a page stand behind the one in front? NBT's state 0x1004, nbt_menu.c BEHIND. The main menu does it below a menu of its own only: when an
 * application opens it goes (0x200), however long the CIC keeps its window. */
int panel_edges(void)
{
    Look k;
    look_at(&k);
    return k.kind == MENU ? k.open : k.pages + (k.pages && k.open) > 1;
}
/* A page lets nothing through right of its edge. While an application has none yet, or something of its own, all of the background is seen. */
int panel_hides(void)
{
    const int first = panel_lets_through();
    Look k;
    look_at(&k);
    return (k.pages || k.open) && first > SOLID_X ? SOLID_X : first;
}
static void look_at_edges(void)
{
    const int now = panel_edges();
    if (now != p.edges) { p.edges = now; menu_again(); }
}
/* The background is painted before the page in front of it: its application has to be known before that page is painted. */
static void lead_by(u32 window)
{
    const u32 object = window - CIC_PANEL_WINDOW;
    int app;
    if (!window || window == p.lead) return;
    app = nbt_sub_app(&d, virtual_of(window, CIC_PEER_PAINT) == (u32)hook_online ? CIC_ICON_ONLINE : R32(object + (is_letters(object) ? CIC_SPELLER_ICON_ID : CIC_PANEL_ICON_ID)));
    if (app >= 0) { p.lead = window; p.lead_id = R32(window + CIC_WINDOW_ID); p.lead_app = app; }
}
/* Whose background is to be seen, NBT_NO_APP = the main menu with all of its rows. That one is what the CIC paints below everything else, and its window
 * keeps its opacity until long after a list has come: only when none of our panels is there it is what one sees. */
int panel_covers(int opacity)
{
    Look k;
    if (p.failed || !skin_on()) return NBT_NO_APP;
    if (opacity >= 0) p.menu_up = opacity > 0;
    look_at(&k);
    if (k.kind == MENU || (k.kind != LISTS && !k.first && !k.pages && p.menu_up)) return k.open ? menu_app() : NBT_NO_APP;
    if (!k.open && !(k.front && k.front == p.split_window)) lead_by(front_of(&k));
    return p.lead ? p.lead_app : NBT_APPS - 1;
}
/* The panel of the wheel for letters does not want event 5: its record has no second listener (0x8ae77a2). It gets one from its first paint on. */
static void tell_after(u32 id, u32 window, int yes)
{
    const u32 record = record_of(id, window);
    if (!record) return;
    R32(record + CIC_REC_AFTER) = yes ? R32(record + CIC_REC_LISTENER) : 0;
    p.told_after = yes ? window : 0; p.told_after_id = id;
}
/* The CIC does not paint what lies below the first list when the next one stands on it. */
static void under_ground(const NbtRect *a)
{
    NbtRect r = *a;
    const int weight = p.weight;
    if (r.x2 > NEXT_X) r.x2 = NEXT_X;
    if (r.x1 < r.x2) { ground(&r); first_behind(&r); }
    p.weight = weight;
}
/* The split screen beside the main menu has the focus: that one is there as a list without it, with the small button. 0 = the menu has the focus, or it cannot be done */
int panel_menu_waits(void) { return p.split && p.ready && !p.failed && !l.no && split_is_there() && is_focused(p.split_window); }
void panel_menu_back(const NbtRect *a, int dx)
{
    NbtSub s;
    memset(&s, 0, sizeof s);
    s.app = d.app; s.row = NBT_SUB_NO_ROW; s.pill = 1;
    prepare(&s);
    p.weight = 256;
    chip_begin();
    paint_small(a, dx, OVER_ANY, 0);
    paint_pill(a, dx, NBT_PILL_MENU);
    paint_clean(&s, a, dx);
}
/* When it is turned off the CIC lays out its menus without it at once, but hides its window only when they have stopped, 700 ms later. */
static int split_is_on(void)
{
    const u32 desktop = nbt_hmi(CIC_DESKTOP, 0, 0, 0, 0), state = desktop ? R32(desktop + CIC_DESKTOP_SPLIT) : 0;
    return !state || nbt_hmi(CIC_SPLIT_ON, state, 0, 0, 0) != 0;
}
/* The CIC leaves it as it is while the options are open, and those lie in front of it (0x89e24bc): it is not seen then. */
static int options_x(void)                              /* where they stand open, 0 = they do not */
{
    Panel list[PANELS];
    const int n = panels(list);
    int i;
    for (i = 0; i < n; ++i)
        if (R32(list[i].window) == CIC_VT_OPTION_WINDOW && list[i].x > 0 && list[i].x <= COVER_X && alpha_of(list[i].window - CIC_PANEL_WINDOW)) return list[i].x;
    return 0;
}
static int options_cover(void) { return options_x() != 0; }
static int split_stands(void)                           /* covered or not */
{
    const u32 r = p.split_window ? record_of(p.split_id, p.split_window) : 0;
    return r && is_visible(p.split_window) && (int)R32(r + CIC_REC_X) < NBT_W && split_is_on();
}
static int split_is_there(void) { return split_stands() && !options_cover(); }
/* turned off, or below the options: not one that we have not seen yet */
static int split_is_hidden(void) { return !split_is_on() || options_cover(); }
int panel_all_wide(void) { return e.mine && split_is_hidden(); }
int panel_split_x(void) { return p.split && split_is_there() ? NBT_SPLIT_SOLID : NBT_W; }
static int split(u32 fn) { return fn == CIC_SPLIT_PAINT || fn == CIC_SPLIT_TEXT_PAINT || fn == CIC_SPLIT_MAP_PAINT; }
/* The window has cut the map's place out of ours by now, and with it half of the ball. */
static void ball_on_map(u32 ctx)
{
    NbtRect a;
    if (!p.map || !is_line(&p.s) || p.covered) return;
    update_area(ctx, &a);
    chip_begin();
    paint_ball(&a, p.dx + NBT_SUB_X - CIC_SPLIT_X, OVER_ANY);
}
/* The place of a map or a film, where our picture is transparent: only the area that is painted. The CIC clears all of it each time (CIC_MAP_CLEAR), and with it
 * what lies there and is not painted again. */
static int map_clear(const NbtRect *a, const NbtRect *hole)
{
    NbtRect in = *a;
    need_left();
    if (l.no || l.lines < LEFT_LINES) return 0;
    if (in.x1 < hole->x1) in.x1 = hole->x1;
    if (in.x2 > hole->x2) in.x2 = hole->x2;
    if (in.y1 < hole->y1) in.y1 = hole->y1;
    if (in.x1 >= in.x2 || in.y1 >= in.y2) return 1;
    chip_clip(&in);
    off(chip_scale(&l.panel, SOLID, 256, CLEAR_X, 0, 256, NBT_H, hole->x1, 0, hole->x2, NBT_H));
    chip_begin();
    return 1;
}
/* A map on all of the screen has its buttons at x 0..66; above them NBT has the icon of its title (owner's photo of an NBT, 2026-12-31). The CIC's lies left of the screen with the rest of the title. */
static void map_icon(u32 object, u32 ctx, int x)
{
    enum { MIDDLE = 20, HALF = 43 };                    /* of the buttons, but the drawing lies right in its picture; of the icon, 86 x 48 */
    const u32 part = object + CIC_PANEL_ICON, place = R32(part + CIC_PART_X), shown = R32(part + CIC_PART_SHOWN);
    if (!(R32(object + CIC_PANEL_FLAGS) & CIC_PANEL_HAS_ICON)) return;
    R32(part + CIC_PART_X) = (u32)(MIDDLE - HALF - x); R32(part + CIC_PART_SHOWN) = 1;
    nbt_hmi(CIC_ICON_PART_PAINT, part, ctx, 0, 0);
    R32(part + CIC_PART_X) = place; R32(part + CIC_PART_SHOWN) = shown;
}
/* Left of the page that is painted are the buttons of a map or a film (it stands at -148, -216): all_below() does not know them */
static int on_buttons(void)
{
    Panel list[PANELS];
    int n = panels(list);
    while (n-- > 0) if (list[n].x < 0) return 1;
    return 0;
}
/* The page behind the options, where that is not 40 left of them: a map on all of the screen (-148), a wide page (40), a list that had a split screen beside it (40). Beside their edge pieces of
 * it were seen, half of a map with its buttons and its scale (car, 0.11.6). They have the same there as on any list; it comes over the page when all of that is painted. */
static void behind_options(u32 window, u32 ctx)
{
    const int x = (int)R32(ctx + CIC_CTX_X);
    NbtRect a;
    if (x == 0 || x >= COVER_X - BESIDE_STEP || p.side || R32(window) == CIC_VT_OPTION_WINDOW || !options_cover()) return;
    update_area(ctx, &a);
    if (a.x1 < a.x2 && a.y1 < a.y2 && all_below(&a, 0) && options_x() == COVER_X) shell(&a, 1.0f, 0, NBT_W, 0);
    chip_begin();
}
static void wheel_drop(void);
static u32 paint_panel(u32 fn, int side, u32 window, u32 ctx, u32 event, u32 more)
{
    const u32 object = window - CIC_PANEL_WINDOW;
    const unsigned kind = R8(event + CIC_EVENT_KIND);
    if (kind == 2) {
        const u32 t0 = now_us();
        u32 r;
        if (!p.painting || p.window != window) {
            p.window = window;
            p.painting = 1;
            if (split(fn)) { p.split_window = window; p.split_id = R32(ctx + CIC_CTX_ID); p.split_map = fn == CIC_SPLIT_MAP_PAINT; }
            if (p.split != split_is_there()) {           /* the lists have, or lose, the edge of the clock */
                p.split = !p.split;
                menu_again();
                if (p.top && p.top != window && record_of(p.top_id, p.top) && is_visible(p.top)) ask_all(p.top);
                if (l.window && l.window != window && l.window != p.top && record_of(l.id, l.window) && is_visible(l.window)) ask_all(l.window);
            }
            if (p.line && !split_stands()) { chip_drop(&p.sheet[SPLIT]); chip_drop(&p.sheet[BAR]); p.line = 0; }        /* 384 kB, for HmiMain */
            if (skin_on()) { beat(); step_now = "submenu"; }
            if (split(fn) && p.split_front != is_focused(window)) { p.split_front = !p.split_front; menu_again(); }
            get_ready(window, R32(ctx + CIC_CTX_ID));
            p.key = 0; p.covered = p.behind = p.below = p.under = 0;
            p.to = p.ready || skin_on() ? screen_buffer() : 0;
            p.online = fn == CIC_ONLINE_PAINT; p.map = fn == CIC_SPLIT_MAP_PAINT; p.pages = 0;
            p.letters = fn == CIC_SPELLER_PAINT;
            if (!p.letters) wheel_drop();
            p.side = side && (split(fn) || R32(window) == CIC_VT_OPTION_WINDOW || (p.top && p.top != window && record_of(p.top_id, p.top) && is_visible(p.top)));
            p.slot = p.side ? R32(window) == CIC_VT_OPTION_WINDOW ? 2 : 1 : 0;
            if ((int)R32(ctx + CIC_CTX_X) <= COVER_X + (p.slot == 2 ? GLOW_X + GLOW_W - STATUS_X : 0)) p.side = 0;       /* a menu that has nearly come brings its half of the status bar's edge */
            if (p.slot == 1) p.slot = p.side;
            if (!side && !p.online && R32(ctx + CIC_CTX_X) == 0) p.slot = FIRST;
            p.ours = begin(window, ctx);
            if (p.letters && p.ours) nbt_hmi(CIC_DRAW_FINISH, idraw(), 0, 0, 0);       /* now it has little to do; after the copies of this pass wheel_half() would wait for all of them */
            if (p.letters) tell_after(R32(ctx + CIC_CTX_ID), window, 1);        /* the stock look too: without the end of this pass the next one would never begin */
            if (p.to && !(p.ours && p.covered)) {                                 /* turned on or off, or given up: all of it, not only this area */
                if (p.to->has[p.slot].panel == window && !p.to->has[p.slot].key != !p.key && !all_is_painted()) ask_all(window);
                p.to->has[p.slot].panel = window; p.to->has[p.slot].key = p.key;
            }
        }
        if (p.ours) {
            static const u32 HIDDEN[2][3] = {{CIC_PANEL_BACK + CIC_PART_SHOWN, CIC_PANEL_CONTROLLER + CIC_PART_SHOWN, CIC_PANEL_PILL + CIC_PART_SHOWN},
                                             {CIC_SPELLER_BACK + CIC_PART_SHOWN, CIC_SPELLER_BACK + CIC_PART_SHOWN, CIC_SPELLER_BACK + CIC_PART_SHOWN}};
            static const u32 COLOURS[2][4] = {{CIC_PANEL_ICON + CIC_PART_COLOUR_REST, CIC_PANEL_ICON + CIC_PART_COLOUR_FRONT,
                                               CIC_PANEL_TEXT + CIC_PART_COLOUR_REST, CIC_PANEL_TEXT + CIC_PART_COLOUR_FRONT},
                                              {CIC_SPELLER_ICON + CIC_PART_COLOUR_REST, CIC_SPELLER_ICON + CIC_PART_COLOUR_FRONT,
                                               CIC_SPELLER_TEXT + CIC_PART_COLOUR_REST, CIC_SPELLER_TEXT + CIC_PART_COLOUR_FRONT}};
            const u32 *const HIDE = HIDDEN[p.letters], *const PAINT = COLOURS[p.letters];
            const u32 front = 0xff000000u | nbt_sub_colour(&d, p.s.app) >> 8, rest = front;             /* title2d: TextColor AppColor, and grey by FadeValue (hook_colour) */
            const u32 text = object + CIC_PANEL_TEXT + CIC_PART_SHOWN, shown = R32(text);
            const u32 image = object + CIC_PANEL_ICON + CIC_PART_SHOWN, had = R32(image);
            int no_title = p.behind || (p.slot == 0 && p.dx < 0 && options_cover());       /* the second: a list in another one (CIC_PAINT_VIRTUAL) */
            NbtRect hole;
            u32 was[3], colour[4], edge[4], holes;
            NbtRect a;
            int i;
            update_area(ctx, &a);
            p.dx = (int)R32(ctx + CIC_CTX_X) - NBT_SUB_X;
            if (p.under) under_ground(&a);
            if (p.slot == FIRST && l.mode == LEFT && !p.under) { first_below_contents(window, &a); if (l.blank) no_title = 0; }      /* its picture has the title */
            else if (p.below) behind_paint(&a);
            else if (!p.covered) paint(&p.s, &a, p.dx);
            ++p.passes; p.pass_us += now_us() - t0;
            for (i = 0; i < 3; ++i) { was[i] = R32(object + HIDE[i]); R32(object + HIDE[i]) = 0; }
            for (i = 0; i < 4; ++i) { colour[i] = R32(object + PAINT[i]); R32(object + PAINT[i]) = i & 1 ? front : rest; }
            if (is_option(&p.s, p.dx)) R32(image) = 0;          /* 14 pixels of it, before the menu moves */
            if (no_title) R32(text) = R32(image) = 0;
            if (fn == CIC_TUI_PAINT) for (i = 0; i < 4; ++i) { edge[i] = R32(object + CIC_TUI_PARTS + CIC_PART_SIZE * (u32)i); R32(object + CIC_TUI_PARTS + CIC_PART_SIZE * (u32)i) = 0; }
            if (split(fn)) R32(text) = 0;               /* it gives its title a colour of its own */
            holes = R32(object + CIC_PANEL_HOLES);
            hole = hole_of(window, p.dx + NBT_SUB_X);
            if (has_no_picture(window, p.dx + NBT_SUB_X)) R32(object + CIC_PANEL_HOLES) = 0;
            if (hole.x1 < NBT_W && map_clear(&a, &hole)) {
                R32(object + CIC_PANEL_HOLES) = 0;
                if (split(fn) && is_row(p.s.row) && !p.covered) {        /* "Split screen display" lies on the map (9087) */
                    NbtRect on = a;
                    if (on.x1 < hole.x1) on.x1 = hole.x1;
                    copy(PLAIN, SOLID, &on, 0, NBT_LEFT, band_y(p.s.row), NBT_W, NBT_H, NBT_LEFT - PLAIN_X, band_y(p.s.row));
                    copy(BANDS, SOLID, &on, p.dx, BAND_X, band_y(p.s.row), NBT_W, band_y(p.s.row) + band_h(p.s.row), 0, band(p.s.row, p.s.width) * BAND_H);
                }
            }
            r = nbt_hmi(fn, window, ctx, event, more);
            R32(object + CIC_PANEL_HOLES) = holes;
            if (fn == CIC_TUI_PAINT) for (i = 0; i < 4; ++i) R32(object + CIC_TUI_PARTS + CIC_PART_SIZE * (u32)i) = edge[i];
            if (split(fn)) {
                R32(text) = shown;
                if (shown && !p.map && R32(object + CIC_PANEL_FLAGS) & CIC_PANEL_HAS_TEXT) {
                    for (i = 2; i < 4; ++i) R32(object + PAINT[i]) = p.s.title ? front : rest;
                    nbt_hmi(CIC_TEXT_PART_PAINT, object + CIC_PANEL_TEXT, ctx, 0, 0);
                }
            }
            if ((fn == CIC_PANEL_PAINT || fn == CIC_TUI_PAINT) && !p.side && !no_title && had && !p.front && R32(object + CIC_PANEL_FLAGS) & CIC_PANEL_HAS_ICON)
                nbt_hmi(CIC_ICON_PART_PAINT, object + CIC_PANEL_ICON, ctx, 0, 0);       /* the CIC has it with the focus only (0x8a450fa); title2d has it in every state */
            if (hole.x1 < NBT_W && !hole.y1 && p.dx + NBT_SUB_X < 0 && !p.behind) map_icon(object, ctx, p.dx + NBT_SUB_X);
            if (no_title) R32(text) = shown;
            R32(image) = had;
            for (i = 0; i < 4; ++i) R32(object + PAINT[i]) = colour[i];
            for (i = 2; i >= 0; --i) R32(object + HIDE[i]) = was[i];
            if (p.passes == 200) {
                say("submenus: %u us for a rectangle; made pictures for %u us so far", (unsigned)(p.pass_us / p.passes), (unsigned)p.made_us);
                house(500);
            }
            return r;
        }
    } else if (kind == 5) {
        p.painting = 0;
        if (p.ours && p.window == window && !p.under) { first_after(window, ctx); behind_options(window, ctx); }
        if (p.ours) idle();
        if (fn == CIC_SPELLER_PAINT) return 0;          /* the CIC does not tell it, only we want to know; it would paint once more */
        if (p.ours && p.window == window && (p.cursor_ours || p.covered || (p.slot == FIRST && l.mode == LEFT))) {            /* the stock one without the focus frame */
            if (split(fn)) { look_for_focus(object, ctx); ball_on_map(ctx); }
            else nbt_hmi(virtual_of(object, CIC_PANEL_BEFORE_OVERLAY), object, ctx, 0, 0);
            return 0;
        }
    }
    return nbt_hmi(fn, window, ctx, event, more);
}
u32 hook_panel(u32 window, u32 ctx, u32 event, u32 more)
{
    dial_page(record_of(R32(ctx + CIC_CTX_ID), window));
    return paint_panel(CIC_PANEL_PAINT, 0, window, ctx, event, more);
}
u32 hook_tui(u32 window, u32 ctx, u32 event, u32 more) { return paint_panel(CIC_TUI_PAINT, 0, window, ctx, event, more); }
u32 hook_online(u32 window, u32 ctx, u32 event, u32 more) { return paint_panel(CIC_ONLINE_PAINT, 0, window, ctx, event, more); }
u32 hook_speller(u32 window, u32 ctx, u32 event, u32 more) { return paint_panel(CIC_SPELLER_PAINT, 0, window, ctx, event, more); }
u32 hook_option(u32 window, u32 ctx, u32 event, u32 more) { return paint_panel(CIC_PANEL_PAINT, 1, window, ctx, event, more); }
u32 hook_split(u32 window, u32 ctx, u32 event, u32 more) { return paint_panel(CIC_SPLIT_PAINT, 1, window, ctx, event, more); }
u32 hook_split_text(u32 window, u32 ctx, u32 event, u32 more) { return paint_panel(CIC_SPLIT_TEXT_PAINT, 1, window, ctx, event, more); }
u32 hook_split_map(u32 window, u32 ctx, u32 event, u32 more) { return paint_panel(CIC_SPLIT_MAP_PAINT, 1, window, ctx, event, more); }

/* ---- the wheel for letters: CPeerL6MatchSpeller, CPeerL6PhoneSpeller, CPeerL6Speller ---- */
/* The CIC paints its dial, its controller, a filled ring for the letter in front, the letters, a second ring, a line and a dot on it. In place of
 * the first ring we paint what NBT has there: the light on the controller, turned to the letter, and the wedge. The ring knows the place. */
enum { WHEEL_N = 2, WHEEL_H = 256, WHEEL_PARTS = 8, PART_WORDS = 16 };
static struct {
    u32 window, table[PART_WORDS];
    u32 set_place;
    int x, y;                                           /* the place of the ring in the window */
    int done, next, thin;                               /* thin: a wheel for frequencies */
    u32 key[WHEEL_N];                                   /* the place each half of WHEEL was made for; 0 = none */
    int c[WHEEL_N], s[WHEEL_N];
    u32 none, at;                                       /* since when there is no memory for it; when it was painted last */
} w;
static float root(float v)
{
    float r = 186.0f;                                   /* so far from the middle the letters are */
    int i;
    for (i = 0; i < 6; ++i) r = 0.5f * (r + v / r);
    return r;
}
static int wheel_half(int dx, int dy)                   /* which half of WHEEL has the letter in this direction */
{
    const u32 key = ((u32)dx << 16 | ((u32)dy & 0xffffu)) ^ (w.thin ? 0x40008000u : 0x80008000u);
    const float length = root((float)(dx * dx + dy * dy));
    u32 *line = (u32 *)(((size_t)row_room + 31u) & ~(size_t)31u);
    int i, y, x0, y0;
    for (i = 0; i < WHEEL_N; ++i) if (w.key[i] == key) return i;
    i = w.next; w.next = (i + 1) % WHEEL_N;
    w.key[i] = key; w.c[i] = (int)((float)dx * 65536.0f / length); w.s[i] = (int)((float)dy * 65536.0f / length);
    p.made = 1; p.made_us -= now_us();                  /* the chip read this half in an earlier pass, and we waited for it when this one began */
    memset(line, 0, WHEEL_H * 4);
    for (y = 0; y < NBT_HUB; ++y) { nbt_sub_light_line(&d, w.c[i], w.s[i], y, line); put_row(&p.sheet[WHEEL].b, i * WHEEL_H + y, 0, WHEEL_H, line); }
    nbt_sub_wedge_box(w.thin, w.c[i], w.s[i], &x0, &y0);
    for (y = 0; y < NBT_WEDGE_BOX; ++y) {
        nbt_sub_wedge_line(&d, w.thin, w.c[i], w.s[i], x0, y0 + y, line + i * NBT_WEDGE_BOX);
        put_row(&p.sheet[WHEEL].b, WHEEL_N * WHEEL_H + y, i * NBT_WEDGE_BOX, (i + 1) * NBT_WEDGE_BOX, line);
    }
    made();
    return i;
}
static void wheel_copy(u32 ctx, int x, int y, int half, int what)       /* 1: what points to the letter, 2: the light; x, y: the middle of the controller */
{
    const Sheet *const sheet = &p.sheet[WHEEL];
    NbtRect a;
    int x0, y0, bad = 0;
    nbt_sub_wedge_box(w.thin, w.c[half], w.s[half], &x0, &y0);
    update_area(ctx, &a);
    chip_begin();
    x0 += x; y0 += y;
    if (what & 1) bad = chip_copy(sheet, OVER, 256, &a, x0, y0, x0 + NBT_WEDGE_BOX, y0 + NBT_WEDGE_BOX, half * NBT_WEDGE_BOX, WHEEL_N * WHEEL_H);
    if (what & 2) bad |= chip_copy(sheet, OVER, 256, &a, x - NBT_HUB / 2, y - NBT_HUB / 2, x + NBT_HUB / 2, y + NBT_HUB / 2, 0, half * WHEEL_H);
    refuse(bad);
}
static u32 ring_place(u32 part, u32 x, u32 y, u32 more)
{
    w.x = (int)x; w.y = (int)y;
    return nbt_hmi(w.set_place, part, x, y, more);
}
static u32 ring_paint(u32 part, u32 ctx, u32 more)
{
    const int mx = (int)R32(w.window + CIC_WHEEL_HUB + CIC_PART_X), my = (int)R32(w.window + CIC_WHEEL_HUB + CIC_PART_X + 4u), dx = w.x - mx, dy = w.y - my;
    const int x = (int)R32(ctx + CIC_CTX_X) + mx, y = (int)R32(ctx + CIC_CTX_Y) + my;
    int i;
    (void)part; (void)more;
    if (w.done || (!dx && !dy) || R32(w.window + CIC_WHEEL_STAGE) != 0) return 0;
    w.done = 1;
    i = wheel_half(dx, dy);
    wheel_copy(ctx, x, y, i, 3);
    return 0;
}
static void wheel_drop(void) { if (p.sheet[WHEEL].surface && now_us() - w.at > LATER_US) chip_drop(&p.sheet[WHEEL]); }      /* 640 kB, for HmiMain */
static int wheel_sheet(void)
{
    w.at = now_us();
    if (p.sheet[WHEEL].surface) return 0;
    memset(w.key, 0, sizeof w.key);
    if (w.none && now_us() - w.none < LATER_US) return -1;
    if (chip_sheet(&p.sheet[WHEEL], WHEEL_H, WHEEL_N * WHEEL_H + NBT_WEDGE_BOX, 1) == 0) return 0;
    panel_drop(1);                                      /* PAGE comes back by itself: panel_lacks() */
    if (chip_sheet(&p.sheet[WHEEL], WHEEL_H, WHEEL_N * WHEEL_H + NBT_WEDGE_BOX, 1) == 0) return 0;
    w.none = now_or_1();                                /* the CIC's own wheel for a while */
    return -1;
}
static u32 paint_wheel(u32 fn, u32 window, u32 ctx, u32 event, u32 more)
{
    static const u32 HIDE[] = {CIC_WHEEL_DIAL + CIC_PART_SHOWN, CIC_WHEEL_DIAL_FRONT + CIC_PART_SHOWN, CIC_WHEEL_DOT + CIC_PART_SHOWN, CIC_WHEEL_HAS_LINE};
    enum { HIDES = sizeof HIDE / sizeof *HIDE };
    const u32 real = R32(window + CIC_WHEEL_RINGS);
    u32 was[HIDES], r;
    int i;
    if (R8(event + CIC_EVENT_KIND) != 2 || !p.painting || !p.letters || !p.ours || p.failed) return nbt_hmi(fn, window, ctx, event, more);
    if (wheel_sheet() != 0) return nbt_hmi(fn, window, ctx, event, more);
    w.thin = 0;
    for (i = 0; i < PART_WORDS; ++i) w.table[i] = R32(real + 4u * (u32)i);
    w.set_place = w.table[CIC_PART_PLACE];
    w.table[CIC_PART_PLACE] = (u32)ring_place; w.table[CIC_PART_PAINT] = (u32)ring_paint;
    w.window = window; w.done = 0; w.x = w.y = 0;
    for (i = 0; i < HIDES; ++i) { was[i] = R32(window + HIDE[i]); R32(window + HIDE[i]) = 0; }
    for (i = 0; i < WHEEL_PARTS; ++i) R32(window + CIC_WHEEL_RINGS + CIC_PART_SIZE * (u32)i) = (u32)w.table;
    r = nbt_hmi(fn, window, ctx, event, more);
    for (i = 0; i < WHEEL_PARTS; ++i) R32(window + CIC_WHEEL_RINGS + CIC_PART_SIZE * (u32)i) = real;
    for (i = 0; i < HIDES; ++i) R32(window + HIDE[i]) = was[i];
    return r;
}
u32 hook_match_wheel(u32 window, u32 ctx, u32 event, u32 more) { return paint_wheel(CIC_MATCH_PAINT, window, ctx, event, more); }
u32 hook_phone_wheel(u32 window, u32 ctx, u32 event, u32 more) { return paint_wheel(CIC_PHONE_PAINT, window, ctx, event, more); }
u32 hook_wheel(u32 window, u32 ctx, u32 event, u32 more) { return paint_wheel(CIC_WHEEL_PAINT, window, ctx, event, more); }

/* ---- the wheel for frequencies: CPeerL6ManFreq ---- */
/* NBT's page for it (hmiradio_amfm.pba, 24132) has the panel and the controller of the wheel for letters, a picture of the scale and a thin
 * pointer. The scale is painted with the CIC's own part under a number of ours (tools/nbt_pictures.py SCALES), the numbers stay the CIC's.
 * Pointer and light lie below and above the controller: we paint them with it. */
enum { SCALE_FM = 0x1000ff00, SCALE_FM_US, SCALE_FM_JP, SCALE_PLAIN, SCALE_SIZE = 400 };
static u32 hub_paint(u32 part, u32 ctx, u32 more)
{
    const int x = (int)R32(ctx + CIC_CTX_X) + (int)R32(part + CIC_PART_X), y = (int)R32(ctx + CIC_CTX_Y) + (int)R32(part + CIC_PART_X + 4u);
    u32 r;
    wheel_copy(ctx, x, y, w.done, 1);
    r = nbt_hmi(w.set_place, part, ctx, more, 0);
    if (!p.failed) wheel_copy(ctx, x, y, w.done, 2);
    return r;
}
u32 hook_frequency(u32 window, u32 ctx, u32 event, u32 more)
{
    static int FAR[2] = {-4000, -4000};                 /* there nothing is seen of its lines */
    enum { LINES = 7, DIALS = 2 };
    const u32 hub = window + CIC_FREQ_HUB, dial = window + CIC_FREQ_DIAL, dot = window + CIC_FREQ_DOT + CIC_PART_SHOWN;
    const u32 count = R32(window + CIC_FREQ_COUNT), marks = R32(window + CIC_FREQ_MARKS), dotted = R32(dot);
    u32 lines[LINES], was[DIALS][3], real = 0, scale = SCALE_PLAIN, r;
    int i, k;
    if (R8(event + CIC_EVENT_KIND) != 2 || !p.painting || !p.letters || !p.ours || p.failed || wheel_sheet() != 0)
        return nbt_hmi(CIC_FREQUENCY_PAINT, window, ctx, event, more);
    if ((int)R32(window + CIC_FREQ_STEP) > 99) scale = count == 206u ? SCALE_FM : count == 102u ? SCALE_FM_US : count == 141u ? SCALE_FM_JP : SCALE_PLAIN;
    for (k = 0; k < LINES; ++k) lines[k] = R32(window + CIC_FREQ_LINES + 4u * (u32)k);
    if (R32(window + CIC_FREQ_STAGE) == 0 && R32(window + CIC_FREQ_LIST) && R32(window + CIC_FREQ_DOTS)) {
        const u32 list = R32(window + CIC_FREQ_LIST), at = nbt_hmi(virtual_of(list, CIC_LIST_INDEX), list, 0, 0, 0);
        if (at < count) {
            const u32 place = R32(window + CIC_FREQ_DOTS) + 8u * at;
            const int dx = (int)R32(place) - (int)R32(hub + CIC_PART_X), dy = (int)R32(place + 4u) - (int)R32(hub + CIC_PART_X + 4u);
            for (k = 0; k < LINES; ++k) R32(window + CIC_FREQ_LINES + 4u * (u32)k) = (u32)FAR - 8u * at;
            if (R8(window + CIC_FREQ_ALPHA) == 255u && nbt_hmi(virtual_of(window, CIC_FREQ_FOCUS), window, 0, 0, 0) == 1 && (dx || dy)) {
                w.thin = 1; w.done = wheel_half(dx, dy);
                real = R32(hub);
                for (i = 0; i < PART_WORDS; ++i) w.table[i] = R32(real + 4u * (u32)i);
                w.set_place = w.table[CIC_PART_PAINT]; w.table[CIC_PART_PAINT] = (u32)hub_paint;
                R32(hub) = (u32)w.table;
            }
        }
    }
    if (scale != SCALE_PLAIN) R32(window + CIC_FREQ_MARKS) = 0;           /* it has them */
    R32(dot) = 0;
    for (k = 0; k < DIALS; ++k) {
        const u32 part = dial + CIC_PART_SIZE * (u32)k;
        was[k][0] = R32(part + CIC_PART_X); was[k][1] = R32(part + CIC_PART_X + 4u); was[k][2] = R32(part + CIC_PART_NUMBER);
        R32(part + CIC_PART_X) = R32(hub + CIC_PART_X) - SCALE_SIZE / 2; R32(part + CIC_PART_X + 4u) = R32(hub + CIC_PART_X + 4u) - SCALE_SIZE / 2;
        R32(part + CIC_PART_NUMBER) = scale;
    }
    r = nbt_hmi(CIC_FREQUENCY_PAINT, window, ctx, event, more);
    for (k = 0; k < DIALS; ++k) {
        const u32 part = dial + CIC_PART_SIZE * (u32)k;
        R32(part + CIC_PART_X) = was[k][0]; R32(part + CIC_PART_X + 4u) = was[k][1]; R32(part + CIC_PART_NUMBER) = was[k][2];
    }
    if (real) R32(hub) = real;
    for (k = 0; k < LINES; ++k) R32(window + CIC_FREQ_LINES + 4u * (u32)k) = lines[k];
    R32(window + CIC_FREQ_MARKS) = marks; R32(dot) = dotted;
    return r;
}

/* ---- */
int panel_start(void *process)
{
    unsigned i;
    p.last_app = NONE;
    p.weight = 256;
    for (i = 0; i < sizeof fake_table / sizeof *fake_table; ++i) fake_table[i] = (u32)nothing;
    fake_table[CIC_CURSOR_LINK] = (u32)see_link; fake_table[CIC_CURSOR_FRAME] = (u32)see_frame;
    for (i = 0; i < 4; ++i) fake[i] = (u32)fake_table;
    if (R32(CIC_IMPORT_COLOUR) != CIC_IMPORT_COLOUR_LAZY) { set_colour = (int (*)(void *, u32))R32(CIC_IMPORT_COLOUR); p.colours = 1; }     /* bound: to libgf, or to another plugin's */
    else if (find(process, "gf_context_set_fgcolor", &set_colour) == 0) p.colours = 1;
    p.tries = guard_tries("guard_panel"); p.guard_since = now_us();
    if (guard_refuses(p.tries)) { give_up("starts ended early while it painted one: HmiMain, or the CIC went off"); return -1; }
    if (p.colours) R32(CIC_IMPORT_COLOUR) = (u32)hook_colour;
    show_start(process);
    return 0;
}
void panel_end(void)
{
    show_end();
    if (p.told_after && record_of(p.told_after_id, p.told_after)) tell_after(p.told_after_id, p.told_after, 0);
    if (p.colours && R32(CIC_IMPORT_COLOUR) == (u32)hook_colour) R32(CIC_IMPORT_COLOUR) = (u32)set_colour;
}
void panel_tick(void)
{
    const u32 us = now_us() - p.guard_since;
    guard_forgive("guard_panel", &p.tries, p.guard_since);
    if (p.guarded != 1) return;
    if (!hmi_lives() && (us < GUARD_US || beats() == p.guard_beats)) house(us < GUARD_US ? (GUARD_US - us) / 1000u + 1u : 1000u);
    else { p.guarded = 2; drop_file("guard_panel"); }
}
