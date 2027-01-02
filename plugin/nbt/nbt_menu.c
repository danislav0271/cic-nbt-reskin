/*
 * The main menu from finished parts in the video memory: the CPU draws a part once, the chip puts them together.
 *
 *   LEFT      760 wide: the background without the picture of an application. Its rows are the same down to 315, so there are only 16 of the first ones,
 *             and the ones between. Right of it is the PLAIN of nbt_panel.c
 *   PART      the picture of an application, x 0..511 and 512..767. A second one lies in PAGE of nbt_panel.c while no page moves: the last one, or the next one
 *   OVER      two of 512, x 312..1335: panel, title and rows without the focus
 *   TEXT      per row x 504..: the bar with the focus and what lies on it; beside a split screen the last alone
 *   BAR       for there: per row the bar, then its lines, every second column; the chip makes them as wide as the CIC has its cursor
 *   LINK      per row x 312..503: link, controller, icon, the panel's edge. The row with the focus and the next one
 *
 * All but LEFT are transparent somewhere: powers of two wide and high (nbt_chip.c). All of it is made in small steps while nothing is painted (menu_make);
 * until then the menu is the stock one. Beside a split screen the CIC has the menu 290 to the left, and the bar is narrower.
 */
#include <string.h>
#include "nbt_cic.h"
#include "nbt_core.h"
#include "nbt_int.h"

enum { OVER_X = 312, OVER_W = 512, LINK_X = 312, BAND_X = 504, SLOTS = 2, CURVE_X = 512, CURVE_W = 768, BAND_Y = 68, BAND_STEP = 50, BAND_H = 54,
       NEAR = 2, SAME = 16, SHEET_H = 512, HEADER_H = 60, HEADER_END = 1130, TITLE_END = 736, FRAME_X = 672 /* the back of the status bar is right of it */, LINES_AT_ONCE = 96, TEXT_W = 1024, TEXT_WIDE = 768, LINES = 16,
       CORNER = 8 /* of the bar: it does not get narrower */, BAR_TEXELS = NBT_BAR_W / 2, BAR_ROWS = 64, LINK_STEP = 256 /* in one picture, side by side */ };
enum { HEAD_ALL, HEAD_SPLIT /* no back of the status bar */, HEAD_ICON /* and its clock in place of the title's text */ };

static struct {
    int state;                          /* 0 = not tried, 1 = ready, -1 = there is no memory */
    Sheet left, over[2], bar, text[NEAR], link, part[2];
    int y1[NBT_ROWS], y2[NBT_ROWS], link_h;
    int same1;                          /* the rows of the background are the same up to here */
    struct { int app, lines; u32 used; } slot[SLOTS];         /* 0 in part, 1 in PAGE */
    u32 clock, texts_no;                /* texts_no: made of the texts themselves: what was drawn from the same ones is found again */
    int head;
    int texts, lines;                   /* over shows the texts of now; so many lines of them */
    int still;                          /* so many lines of what does not depend on them */
    int row[NEAR], icon[NEAR], narrow[NEAR];    /* which row and icon text and link hold; -1 = none; for the narrow bar */
    int end;                            /* the rows without the focus end here */
    u32 done_no;                        /* the texts that were made last: in nbt_kept.c, too */
    int waited, only_keep;              /* only_keep: not into the video memory yet */
} m;

static Sheet *const ALL[] = {&m.left, &m.part[0], &m.part[1], &m.over[0], &m.over[1], &m.link, &m.bar, &m.text[0], &m.text[1]};
enum { FIRST_TEXTS = 3, LAST_TEXTS = 8 };               /* of ALL: what an open application does not need, side by side; the large ones first, or the small ones take their place */
static void no_rows(void) { int i; for (i = 0; i < NEAR; ++i) m.row[i] = -1; }
void menu_drop(int much)
{
    unsigned i;
    for (i = 0; i < sizeof ALL / sizeof *ALL; ++i) if (much > 1 || (i >= FIRST_TEXTS && i <= LAST_TEXTS)) chip_drop(ALL[i]);
    m.lines = m.texts = 0; no_rows();
    if (much > 1) m.state = m.still = 0;
}
static int same_rows(int a, int b) { return !memcmp(d.horizon + a * NBT_LEFT, d.horizon + b * NBT_LEFT, NBT_LEFT * 4); }
/* the next picture that is missing; 1 = there was one, 0 = they are all there, -1 = no memory */
static int open_menu(void)
{
    const struct { int w, h; } SIZE[] = {{NBT_LEFT, SAME + NBT_H - m.same1}, {CURVE_X, SHEET_H}, {CURVE_W - CURVE_X, SHEET_H}, {OVER_W, SHEET_H}, {OVER_W, SHEET_H}, {512, SHEET_H}, {512, 2 * NEAR * BAR_ROWS},
        {TEXT_W, 64}, {TEXT_W, 64}};
    unsigned i;
    for (i = 0; i < sizeof ALL / sizeof *ALL; ++i) if (!ALL[i]->surface) {
        return chip_sheet(ALL[i], SIZE[i].w, SIZE[i].h, i > 0) == 0 ? 1 : -1;
    }
    return 0;
}
int menu_chip(void) { return m.state; }
int menu_lacks(void)
{
    unsigned i;
    for (i = 0; m.state > 0 && i < sizeof ALL / sizeof *ALL; ++i) if (!ALL[i]->surface) return 1;
    return 0;
}
int menu_texts_new(void) { return m.done_no != m.texts_no; }
int menu_open(void) { int i = 0; if (m.state > 0) while ((i = open_menu()) > 0) { } return i; }
static void texts_again(void) { m.texts = m.lines = 0; no_rows(); }
void menu_texts(u32 which) { m.texts_no = which; texts_again(); }

/* ---- parts by the CPU ---- */
static void wait(void)                                  /* the chip may still copy from there */
{
    if (!m.waited) chip_wait();
    m.waited = 1;
}
typedef void (*Part)(const NbtDraw *d, int what, int y, int x1, int x2, u32 *line);
static void curve_line(const NbtDraw *n, int app, int y, int x1, int x2, u32 *line) { nbt_draw_lineament(n, app, y, x1, x2, line); }
static void ground_line(const NbtDraw *n, int what, int y, int x1, int x2, u32 *line) { (void)what; memcpy(line + x1, n->horizon + y * NBT_LEFT + x1, (size_t)(x2 - x1) * 4); }
/* Screen x1..x2-1, y1..y2-1 into the sheet at (to_x, to_y); every x1 and to_x is a multiple of 8: whole cache lines. keep: it is needed again */
static void make(Sheet *s, Part part, int what, int x1, int y1, int x2, int y2, int to_x, int to_y, int keep)
{
    static u32 room[NBT_W + OVER_W];
    u32 *const line = (u32 *)(((size_t)room + 31u) & ~(size_t)31u);
    const u32 key[KEPT_KEY] = {'m', (u32)part, (u32)what, (u32)x1, (u32)y1, (u32)x2, (u32)y2, m.texts_no,
                               what >= 0 && x1 < BAND_X ? (u32)d.icon_app : 0u, y1 < HEADER_H ? (u32)m.head : 0u};      /* the icon is in the controller, the title in the header */
    const int w = x2 - x1;
    int there = 0;
    u32 *of = keep ? kept(key, w, y2 - y1, &there) : 0;
    for (; y1 < y2; ++y1, ++to_y) {
        if (!there) { part(&d, what, y1, x1, x2, line); if (of) memcpy(of, line + x1, (size_t)w * 4); }
        if (!m.only_keep && s->surface) put_row(&s->b, to_y, to_x, to_x + w, (there ? of : line + x1) - to_x);
        if (of) of += w;
    }
}
/* A curve is empty in nearly half of its box: drawn and copied in strips of 64 lines (one piece for the chip), the last one of 32, each as wide as its lines are. */
enum { STRIP = 64, STRIPS = (NBT_H + STRIP - 1) / STRIP };
static struct { int16_t x1, x2; } strip[NBT_APPS][STRIPS];
static void need_strips(int app)
{
    int k, y;
    if (strip[app][STRIPS - 1].x2) return;
    for (k = 0; k < STRIPS; ++k) {
        int x1 = CURVE_W, x2 = 0;
        for (y = k * STRIP; y < (k + 1) * STRIP && y < NBT_H; ++y) if (d.span[app][y][1]) {
            if (d.span[app][y][0] < x1) x1 = d.span[app][y][0];
            if (d.span[app][y][1] > x2) x2 = d.span[app][y][1];
        }
        strip[app][k].x1 = (int16_t)(x1 < 0 ? 0 : x1); strip[app][k].x2 = (int16_t)(x2 > CURVE_W ? CURVE_W : x2);
    }
    if (!strip[app][STRIPS - 1].x2) strip[app][STRIPS - 1].x2 = -1;             /* nothing in the last one, and it is known */
}
static void more_lines(int k, int lines)
{
    const int app = m.slot[k].app, to = m.slot[k].lines + lines < NBT_H ? m.slot[k].lines + lines : NBT_H;
    int y;
    need_strips(app);
    for (y = m.slot[k].lines; y < to; ++y) {            /* 8 columns and a line more: whether the chip looks beside its piece is not known */
        const int i = (y ? y - 1 : 0) / STRIP, j = (y + 1 < NBT_H ? y + 1 : y) / STRIP;
        const int a = strip[app][i].x1 < strip[app][j].x1 ? strip[app][i].x1 : strip[app][j].x1, b = strip[app][i].x2 > strip[app][j].x2 ? strip[app][i].x2 : strip[app][j].x2;
        const int x1 = a > 8 ? (a - 8) & ~7 : 0, x2 = b + 8 < CURVE_W ? (b + 15) & ~7 : CURVE_W, end = !k && x2 > CURVE_X ? CURVE_X : x2, from = x1 > CURVE_X ? x1 : CURVE_X;
        if (x1 < end) make(k ? panel_page() : &m.part[0], curve_line, app, x1, y, end, y + 1, x1, y, 0);
        if (end < x2) make(&m.part[1], curve_line, app, from, y, x2, y + 1, from - CURVE_X, y, 0);
    }
    m.slot[k].lines = to;
}
static int slots(void) { return panel_page() ? SLOTS : 1; }
static int slot_of(int app)
{
    const int n = slots();
    int k, i;
    if (n < SLOTS && m.slot[1].app >= 0) menu_leave_page();
    for (i = 0; i < n; ++i) if (m.slot[i].app == app) return i;
    for (i = 1, k = 0; i < n; ++i) if (m.slot[i].used < m.slot[k].used) k = i;
    m.slot[k].app = app; m.slot[k].lines = 0;
    return k;
}
static int curves(int app)                              /* its slot, finished */
{
    int k;
    if (app < 0) return -1;
    k = slot_of(app);
    m.slot[k].used = ++m.clock;
    if (m.slot[k].lines < NBT_H) { wait(); more_lines(k, NBT_H); }
    return k;
}
void menu_lose_page(void) { m.slot[1].app = -1; m.slot[1].lines = 0; }         /* HmiMain needs its memory: a new one has nothing in it */
/* The panel needs PAGE: what is shown from there moves to the other place. */
void menu_leave_page(void)
{
    Sheet *const page = panel_sheet();
    if (m.state > 0 && page && m.slot[1].app >= 0 && m.slot[1].app == d.app && m.slot[1].lines == NBT_H) {
        chip_begin();
        chip_between(page, &m.part[0], 0, 0, CURVE_X, NBT_H, 0, 0);
        chip_between(page, &m.part[1], CURVE_X, 0, CURVE_W, NBT_H, 0, 0);
        m.slot[0] = m.slot[1];
    }
    menu_lose_page();
}
/* what: a row, + LINES its two lines instead of the bar; every second column */
static void bar_line(const NbtDraw *n, int what, int y, int x1, int x2, u32 *line)
{
    static u32 room[NBT_W];
    int x;
    nbt_draw_bar(n, what % LINES, what / LINES, y, NBT_BAR_X, NBT_BAR_X + NBT_BAR_W, room);
    for (x = x1; x < x2; ++x) line[x] = x < BAR_TEXELS ? room[NBT_BAR_X + 2 * x] : 0;
}
static void row_parts(int row)                          /* for d.icon_app */
{
    const int y = BAND_Y + BAND_STEP * row, k = row % NEAR, narrow = menu_dx();
    if (narrow) {
        make(&m.bar, bar_line, row, 0, y, (BAR_TEXELS + 7) & ~7, y + BAND_H, 0, BAR_ROWS * k, 1);
        make(&m.bar, bar_line, row + LINES, 0, y, (BAR_TEXELS + 7) & ~7, y + BAND_H, 0, BAR_ROWS * (k + NEAR), 1);
    }
    make(&m.text[k], narrow ? nbt_draw_on_bar : nbt_draw_over, row, BAND_X, y, BAND_X + TEXT_WIDE, y + BAND_H, 0, 0, 1);
    make(&m.link, nbt_draw_over, row, LINK_X, m.y1[row], BAND_X, m.y2[row], LINK_STEP * k, 0, 1);
    if (!m.only_keep) { m.row[k] = row; m.icon[k] = d.icon_app; m.narrow[k] = narrow; }
}
static int has_row(int row, int icon) { const int k = row % NEAR; return m.row[k] == row && m.icon[k] == icon && m.narrow[k] == menu_dx(); }
static int head_now(void) { return bar_on_title() ? HEAD_ICON : menu_dx() ? HEAD_SPLIT : HEAD_ALL; }
static void over_lines(int from, int end)                /* in the same pieces each time, so that they are found again */
{
    const int letters = d.text[NBT_ROWS].count;
    const NbtSprite *const title = d.title;             /* its icon, the light below it, the back of the status bar; glow: the light alone */
    const int middle = OVER_X + OVER_W, texts = (m.end + 15) & ~7;      /* right of it nobody looks (paint) */
    int to;
    for (; from < end; from = to) {
        to = from < HEADER_H ? HEADER_H : (from / LINES_AT_ONCE + 1) * LINES_AT_ONCE;
        if (to > end) to = end;
        if (m.head == HEAD_ICON) d.text[NBT_ROWS].count = 0;
        make(&m.over[0], nbt_draw_over, -1, OVER_X, from, OVER_X + OVER_W, to, 0, from, 1);
        if (m.head != HEAD_ALL && from < HEADER_H) {
            d.title = d.glow[NBT_APPS];
            make(&m.over[0], nbt_draw_over, -1, FRAME_X, from, OVER_X + OVER_W, to, FRAME_X - OVER_X, from, 1);
        }
        if (from < HEADER_H || texts > middle) make(&m.over[1], nbt_draw_over, -1, middle, from, from < HEADER_H || texts > middle + OVER_W ? middle + OVER_W : texts, to, 0, from, 1);
        d.text[NBT_ROWS].count = letters; d.title = title;
    }
}
static void text_lines(int lines)
{
    const int from = m.lines, to = from + lines < NBT_H ? from + lines : NBT_H;
    int k;
    if (!from) {
        m.head = head_now(); m.end = d.strip->x + d.strip->w;
        for (k = 0; k < d.rows; ++k) if (d.text[k].count) { const int n = d.text[k].count - 1, e = d.text[k].x[n] + d.text[k].glyph[n]->w; if (e > m.end) m.end = e; }
    }
    over_lines(from, to);
    m.lines = to; m.texts = to == NBT_H;
    if (m.texts) m.done_no = m.texts_no;
}
static void still_lines(int lines)
{
    const int from = m.still, to = from + lines < NBT_H ? from + lines : NBT_H;
    int y;
    for (y = from; y < to; ++y) {                       /* where row y of the sheet comes from */
        const int row = y < SAME ? 0 : y < SAME + NBT_H - m.same1 ? m.same1 + y - SAME : -1;
        if (row >= 0) make(&m.left, ground_line, 0, 0, row, NBT_LEFT, row + 1, 0, y, 0);
    }
    m.still = to;
}
/* The next step on the way to a menu of ours, while nothing is painted. 1 = there was one, 0 = all is there that does not need the texts. */
int menu_make(void)
{
    int i;
    if (m.state) return 0;
    if (!m.link_h) {
        for (i = 0; i < NBT_ROWS; ++i) {
            nbt_draw_link_lines(&d, i, &m.y1[i], &m.y2[i]);
            if (m.y1[i] > BAND_Y + i * BAND_STEP) m.y1[i] = BAND_Y + i * BAND_STEP;
            if (m.y2[i] < BAND_Y + i * BAND_STEP + BAND_H) m.y2[i] = BAND_Y + i * BAND_STEP + BAND_H;
            if (m.y2[i] > NBT_H) m.y2[i] = NBT_H;
            if (m.y2[i] - m.y1[i] > m.link_h) m.link_h = m.y2[i] - m.y1[i];
        }
        for (m.same1 = 1; m.same1 < NBT_H - SAME && same_rows(0, m.same1); ++m.same1) { }
        return 1;
    }
    i = open_menu();
    if (i) return i;
    if (m.still < NBT_H) { still_lines(LINES_AT_ONCE); return 1; }
    for (i = 0; i < SLOTS; ++i) { m.slot[i].app = -1; m.slot[i].lines = 0; m.slot[i].used = 0; }
    texts_again();
    m.state = 1;
    return 0;
}
/* The same for what shows the texts, once they are known. 1 = there was something to do, -1 = no memory for it; go = 0: only look */
int menu_make_texts(int go)
{
    if (m.state <= 0 || m.texts) return 0;
    if (go) { const int more = open_menu(); if (more) return more; }        /* some of them were given back */
    if (go) { m.waited = 0; wait(); text_lines(LINES_AT_ONCE); }
    return 1;
}
/* what the pass that begins needs */
int menu_prepare(int bare)
{
    const int k = d.focus;
    int i = 0;
    if (!bare && !m.texts) while ((i = open_menu()) > 0) { }
    if (i < 0) return -1;
    m.waited = 0;
    if (d.weight && slots() == SLOTS) curves(d.old);
    curves(d.app);
    if (!bare && !m.texts) { wait(); text_lines(NBT_H); }
    if (!bare && m.head != head_now()) { wait(); m.head = head_now(); over_lines(0, HEADER_H); }
    if (!bare && k >= 0 && !has_row(k, d.icon_app)) { wait(); row_parts(k); }
    if (m.waited) __asm__ __volatile__("synco" : : : "memory");
    return 0;
}
/* Nothing moves: a piece of the pictures that a turn of the wheel would need. go = 0: only look. 1 = there is something to do */
static void row_ahead(int row, int only_keep)
{
    const int focus = d.focus, icon = d.icon_app;
    if (!only_keep) wait();
    m.only_keep = only_keep;
    nbt_draw_focus(&d, row, menu_app_of(row)); row_parts(row); nbt_draw_focus(&d, focus, icon);         /* with the shadow of its text */
    m.only_keep = 0;
    if (!only_keep) __asm__ __volatile__("synco" : : : "memory");
}
int menu_ahead(int go)
{
    static int last = -1, back;                         /* which way the wheel turned the last time */
    static u32 drawn, drawn_no;                         /* bits: these rows are drawn, for these texts */
    const int focus = d.focus;
    int want[2], i, k;
    if (m.state <= 0 || focus < 0) return 0;
    if (focus != last) { back = last >= 0 && focus < last; last = focus; }
    if (drawn_no != m.texts_no) { drawn_no = m.texts_no; drawn = 0; }
    m.waited = 0;
    k = back ? focus - 1 : focus + 1;
    if (m.texts && k >= 0 && k < d.rows && !has_row(k, menu_app_of(k))) { if (go) row_ahead(k, 0); return 1; }
    for (i = 0; m.texts && i < d.rows; ++i) if (!(drawn >> i & 1u)) { if (go) { row_ahead(i, 1); drawn |= 1u << i; } return 1; }
    want[0] = menu_app_of(k); want[1] = menu_app_of(back ? focus + 1 : focus - 1);
    i = want[0] >= 0 && want[0] != d.app ? 0 : 1;       /* there is room for one */
    if (slots() < SLOTS || d.weight || want[i] < 0 || want[i] == d.app) return 0;
    for (k = 0; k < SLOTS; ++k) if (m.slot[k].app == want[i] && m.slot[k].lines == NBT_H) return 0;
    if (go) {
        if (d.app >= 0) m.slot[slot_of(d.app)].used = ++m.clock;
        k = slot_of(want[i]);
        m.slot[k].used = ++m.clock;
        wait();
        more_lines(k, LINES_AT_ONCE);
        __asm__ __volatile__("synco" : : : "memory");
    }
    return 1;
}
Sheet *menu_lend(int half)
{
    if (m.state <= 0 || !m.over[half].surface) return 0;
    m.texts = m.lines = 0;
    return &m.over[half];
}
Sheet *menu_link_room(int *x)
{
    const int k = (d.focus + 1) % NEAR;
    if (m.state <= 0 || !m.link.surface) return 0;
    m.row[k] = -1; *x = LINK_STEP * k;
    return &m.link;
}
Sheet *menu_lend_links(void)
{
    if (m.state <= 0 || !m.link.surface) return 0;
    no_rows();
    return &m.link;
}

/* ---- by the chip ---- */
static int curve(int app, int weight, const NbtRect *r, int x, int y)
{
    const int k = curves(app);
    int i, bad = 0;
    if (k < 0) return 0;
    need_strips(app);
    for (i = 0; i < STRIPS; ++i) {
        const int x1 = strip[app][i].x1, x2 = strip[app][i].x2, y1 = i * STRIP, y2 = y1 + STRIP < NBT_H ? y1 + STRIP : NBT_H, end = !k && x2 > CURVE_X ? CURVE_X : x2;
        if (x1 < end) bad |= chip_copy(k ? panel_page() : &m.part[0], OVER, weight, r, x + x1, y + y1, x + end, y + y2, x1, y1);
        if (end < x2) { const int from = x1 > CURVE_X ? x1 : CURVE_X; bad |= chip_copy(&m.part[1], OVER, weight, r, x + from, y + y1, x + x2, y + y2, from - CURVE_X, y1); }
    }
    return bad;
}
static void check(int bad)
{
    if (bad <= 0 || m.state <= 0) return;               /* -1: it is gone in this pass */
    if (chip_fails()) { say("main menu: the chip does not copy"); m.state = -1; }
    else { u32 id; const u32 window = menu_window(&id); if (window) nbt_hmi(CIC_INVALIDATE, window, 0, 0, 0); }
}
void menu_ground(const NbtRect *r)
{
    NbtRect left = *r;
    int bad = 0, k;
    if (left.x2 > NBT_LEFT) left.x2 = NBT_LEFT;
    chip_begin();
    panel_right(r);
    for (k = 0; k < m.same1; k += SAME) bad |= chip_copy(&m.left, SOLID, 256, &left, 0, k, NBT_LEFT, k + SAME < m.same1 ? k + SAME : m.same1, 0, 0);
    bad |= chip_copy(&m.left, SOLID, 256, &left, 0, m.same1, NBT_LEFT, NBT_H, 0, SAME);
    if (d.weight && slots() < SLOTS) bad |= curve(d.app, 256, &left, 0, 0);         /* a page moves: there is one place only */
    else {
        bad |= curve(d.app, d.weight ? 256 - d.weight : 256, &left, -d.dx, -d.dy);
        if (d.weight) bad |= curve(d.old, d.weight, &left, 0, 0);
    }
    check(bad);
}
/* Where the parts are painted: moved by dx, or with a page that is turned (nbt_tilt.c), so much of them */
static struct { const NbtRect *clip; int dx, weight, bad, head; float behind; } at;      /* head: where the header ends */
static void part(const Sheet *s, int x1, int y1, int x2, int y2, int fx, int fy)
{
    if (x1 >= x2 || y1 >= y2) return;
    if (at.behind == 0.0f) at.bad |= chip_copy(s, OVER, at.weight, at.clip, x1 + at.dx, y1, x2 + at.dx, y2, fx, fy);
    else at.bad |= card_box(s, OVER, at.weight, at.clip, 0, at.behind, x1, y1, x2, y2, fx, fy);
}
static void over(int x1, int y1, int x2, int y2)        /* of both */
{
    const int middle = OVER_X + OVER_W;
    if (x1 < middle) part(&m.over[0], x1, y1, x2 < middle ? x2 : middle, y2, x1 - OVER_X, y1);
    if (x2 > middle) part(&m.over[1], x1 > middle ? x1 : middle, y1, x2, y2, (x1 > middle ? x1 : middle) - middle, y1);
}
/* The bar, or its lines, as wide as the CIC has its cursor beside a split screen; on the way there in between. */
static void bar(int k, int top, int lines)
{
    const int wide = NBT_BAR_W + (CIC_MENU_CURSOR_SPLIT - NBT_BAR_W) * at.dx / (CIC_BESIDE_X - NBT_SUB_X);
    const int x1 = BAND_X + at.dx, x2 = NBT_BAR_X + wide + at.dx, y = BAR_ROWS * (k % NEAR + NEAR * lines);
    const int from = CORNER + (BAND_X - NBT_BAR_X - CORNER) * (NBT_BAR_W - CORNER) / (wide - CORNER);
    NbtRect in;
    if (at.clip->y1 >= top + BAND_H || at.clip->y2 <= top || at.clip->x2 <= x1 || at.clip->x1 >= x2) return;
    in = *at.clip; if (in.y1 < top) in.y1 = top; if (in.y2 > top + BAND_H) in.y2 = top + BAND_H;
    chip_clip(&in);
    at.bad |= chip_scale(&m.bar, OVER, at.weight, from / 2, y, BAR_TEXELS, y + BAR_ROWS, x1, top, x2, top + BAR_ROWS);        /* so high because of pieces() in nbt_chip.c */
    chip_begin();
}
static void paint(int controller)
{
    const int k = d.focus, top = BAND_Y + BAND_STEP * k, end = top + BAND_H;
    if (controller < 0) { over(398 /* HEAD_X */, 0, at.head, HEADER_H); over(BAND_X, HEADER_H, m.end, NBT_H); return; }        /* its texts alone */
    if (k < 0 || panel_bare() || !has_row(k, d.icon_app)) { over(OVER_X, 0, at.head, HEADER_H); over(OVER_X, HEADER_H, m.end, NBT_H); return; }
    over(OVER_X, 0, BAND_X, controller ? m.y1[k] : NBT_H);
    if (controller) {
        part(&m.link, LINK_X, m.y1[k], BAND_X, m.y2[k], LINK_STEP * (k % NEAR), 0);
        over(OVER_X, m.y2[k], BAND_X, NBT_H);
    } else part(&m.link, NBT_MENU_LINK_END, top, BAND_X, end, LINK_STEP * (k % NEAR) + NBT_MENU_LINK_END - LINK_X, top - m.y1[k]);
    over(BAND_X, 0, at.head, HEADER_H); over(BAND_X, HEADER_H, m.end, top); over(BAND_X, end, m.end, NBT_H);
    if (m.narrow[k % NEAR]) { panel_dark(at.clip, at.dx, BAND_X, top, NBT_LEFT, end); bar(k, top, 0); }
    part(&m.text[k % NEAR], BAND_X, top, BAND_X + TEXT_WIDE, end, 0, 0);
    if (m.narrow[k % NEAR]) bar(k, top, 1);
}
void menu_paint(const NbtRect *r, int dx)
{
    at.clip = r; at.dx = dx; at.weight = 256; at.behind = 0.0f; at.bad = 0; at.head = HEADER_END;
    chip_begin();
    if (dx) panel_dark(r, dx, NBT_LEFT, 0, NBT_LEFT - dx, NBT_H);           /* OVER has it up to there */
    paint(1);
    panel_bar_back(r);
    if (d.focus >= 0 && pressed_now() && !panel_moves() && panel_press_make()) at.bad |= panel_press_paint(r, dx, 0);
    check(at.bad);
}
void menu_waits(const NbtRect *r, int dx)
{
    enum { GREY = 104, HEAD_X = 398 };                  /* 100 of 252, as a list without the focus; the panel's edge ends left of its icon */
    at.clip = r; at.dx = dx; at.weight = GREY; at.behind = 0.0f; at.bad = 0;
    chip_begin();
    over(HEAD_X, 0, HEADER_END, HEADER_H); over(BAND_X, HEADER_H, m.end, NBT_H);
    check(at.bad);
}
void menu_link_rows(int *y1, int *y2) { const int k = d.focus; *y1 = k < 0 ? NBT_H : m.y1[k]; *y2 = k < 0 ? 0 : m.y2[k]; }
int menu_bar_start(const NbtRect *r, int weight)
{
    const int k = d.focus, top = BAND_Y + BAND_STEP * k;
    if (k < 0 || !has_row(k, d.icon_app)) return 0;
    at.clip = r; at.dx = menu_dx(); at.weight = weight; at.behind = 0.0f; at.bad = 0;
    part(&m.link, NBT_MENU_LINK_END, top, BAND_X, top + BAND_H, LINK_STEP * (k % NEAR) + NBT_MENU_LINK_END - LINK_X, top - m.y1[k]);
    return at.bad;
}
NbtRect menu_band(void)
{
    NbtRect r = {0, 0, 0, 0};
    if (d.focus >= 0) { r.x1 = BAND_X + menu_dx(); r.x2 = r.x1 + TEXT_WIDE; r.y1 = BAND_Y + BAND_STEP * d.focus; r.y2 = r.y1 + BAND_H; }
    return r;
}
int menu_bar_goes(const NbtRect *r, int weight)
{
    const int k = d.focus, top = BAND_Y + BAND_STEP * k;
    if (k < 0) return 0;
    at.clip = r; at.dx = menu_dx(); at.weight = 256; at.behind = 0.0f; at.bad = 0;
    chip_begin();
    if (at.dx) panel_dark(r, at.dx, NBT_LEFT, 0, NBT_LEFT - at.dx, NBT_H);
    over(BAND_X, top, m.end, top + BAND_H);
    at.weight = weight;
    if (weight <= 0 || !has_row(k, d.icon_app)) return at.bad;
    if (!m.narrow[k % NEAR]) { part(&m.text[k % NEAR], BAND_X, top, BAND_X + TEXT_WIDE, top + BAND_H, 0, 0); return at.bad; }
    bar(k, top, 0);
    at.weight = 256; part(&m.text[k % NEAR], BAND_X, top, BAND_X + TEXT_WIDE, top + BAND_H, 0, 0);           /* the text alone: it stays */
    at.weight = weight; bar(k, top, 1);
    return at.bad;
}
/* In a movement: turned, so much of it; controller = 0: without it and its link, on the panel alone */
int menu_turned(const NbtRect *r, float behind, int weight, int controller)
{
    if (d.focus >= 0 && !has_row(d.focus, d.icon_app) && !menu_lacks()) { m.waited = 0; wait(); row_parts(d.focus); __asm__ __volatile__("synco" : : : "memory"); }       /* the wheel was turned meanwhile */
    at.clip = r; at.dx = 0; at.weight = weight; at.behind = behind; at.bad = 0; at.head = TITLE_END;      /* the back of the status bar does not turn */
    chip_begin();
    paint(controller);
    return at.bad;
}
