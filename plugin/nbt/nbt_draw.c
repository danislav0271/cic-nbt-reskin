/* See nbt_draw.h. */
#include <string.h>
#include "nbt_draw.h"

enum { P_HORIZON = 2, P_PANEL, P_RIGHT, P_STRIP, P_TITLE, P_FONT, P_FONT_TITLE, P_MENU,
       P_LINEAMENT = 0x10, P_BAR = 0x20, P_LINES = 0x30, P_LINK = 0x40, P_ICON = 0x50, P_MENU_HUB = 0x60,
       P_SUB_HOLE = 10, P_SUB_TABLE, P_STATUS, P_SUB_LINE, P_SUB_FORM, P_PICTURES, P_GLOW = 0x80, P_PRESS = 0xe0, P_ARROW = 0x90, P_TOOLS = 0xa0, P_BEHIND = 0xb0, P_SPLIT_HOLE = 0xb1, P_WHOLE_HOLE, P_HUB, P_LIGHT, P_WEDGE, P_POINTER = 0xb6, P_LEFT_HOLE, P_PILL, P_OPTION, P_LEFT_ENDS, P_SPLIT, P_BALL, P_MENU_GLOW = 0x88, P_MENU_PILL, P_DIAL, P_PILL_ICON = 0xd0, P_PUSH = 0xc0, P_SUB_BAR = 0x100, P_SUB_LINK = 0x140 };
enum { ROW_TOP = 70, ROW_H = 50, TEXT_X = 330 + 146 + 70, TEXT_END = 330 + 146 + 702, TITLE_X = 330 + 32 + 98, TITLE_END = 330 + 32 + 800,
       /* baselines by nbt_frame.nbt_text: 36 px in a row of 50, 32 px in the title cell 9..47 */
       ROW_BASE = 37, TITLE_BASE = 38,
       MOVE_X = 12, MOVE_Y = 5 };               /* how far a new background is away at first */

/* ---- pixels: two channels at a time ---- */
#define LANES 0x00ff00ffu
/* src over dst, src premultiplied. The alpha byte is the lowest; 256 - a - a / 128 makes 255 opaque and 0 nothing. */
static inline uint32_t over(uint32_t dst, uint32_t src)
{
    const uint32_t a = src & 255u, k = 256u - a - (a >> 7);
    return src + ((((dst & LANES) * k + 0x00800080u) >> 8 & LANES) | (((dst >> 8 & LANES) * k + 0x00800080u) & ~LANES));
}
/* the same with src only w / 256 there (w 0..256); k = what stays of dst, 256 - w * alpha, from NbtDraw.keep */
static inline uint32_t part(uint32_t dst, uint32_t src, uint32_t w, uint32_t k)
{
    return (((src & LANES) * w + (dst & LANES) * k) >> 8 & LANES) | (((src >> 8 & LANES) * w + (dst >> 8 & LANES) * k) & ~LANES);
}
static const uint32_t *run(const uint32_t *p, int *x, int *n) { *x += (int)(*p & 0xffffu); *n = (int)(*p >> 16); return p + 1; }

/* ---- pack ---- */
static void touch(NbtDraw *d, int app, int x1, int x2, int y)
{
    int i;
    if (y < 0) y = 0;
    if (x1 < 0) x1 = 0;
    for (i = x1 >> 3; i <= (x2 - 1) >> 3; ++i) d->cover[app][y >> 3][i >> 5] |= 1u << (i & 31);
}
static void survey(NbtDraw *d, int app)
{
    const NbtSprite *const s = d->lineament[app];
    const uint32_t *const base = (const uint32_t *)(const void *)s, *p, *end;
    int y, x, n;
    for (y = 0; y < s->h; ++y) {
        int16_t *const span = d->span[app][s->y + y];
        for (x = s->x, p = base + s->row[y], end = base + s->row[y + 1]; p < end; x += n, p += n) {
            p = run(p, &x, &n);
            if (span[0] == span[1]) span[0] = (int16_t)x;
            span[1] = (int16_t)(x + n);
            touch(d, app, x - MOVE_X, x + n, s->y + y); touch(d, app, x - MOVE_X, x + n, s->y + y - MOVE_Y);
        }
    }
}
uint32_t nbt_draw_first(const void *pack)
{
    const uint32_t *const w = (const uint32_t *)pack;
    uint32_t i;
    for (i = 0; i < w[3]; ++i) if (w[4 + 4 * i] == P_PICTURES) return w[5 + 4 * i];
    return 0;
}
/* The pictures of the menus are there now, too; their sum is in their entry. */
int nbt_draw_pictures(NbtDraw *d, const void *pack, uint32_t size, uint32_t first)
{
    const uint32_t *const w = (const uint32_t *)pack;
    uint32_t i, sum = 0;
    for (i = first / 4; i < size / 4; ++i) sum += w[i];
    for (i = 0; i < w[3]; ++i) if (w[4 + 4 * i] == P_PICTURES) {
        if (w[6 + 4 * i] != sum) return 1;
        d->pictures = (const uint32_t *)(const void *)((const char *)pack + first);
        return 0;
    }
    return 2;
}
/* first: so many bytes of it are there, all but the pictures of the menus, which come last; the sum in the head is of these */
int nbt_draw_open(NbtDraw *d, const void *pack, uint32_t size, uint32_t first)
{
    const uint32_t *const w = (const uint32_t *)pack;
    uint32_t i, sum = 0;
    int k;
    memset(d, 0, sizeof *d);
    d->focus = d->icon_app = d->app = d->old = -1;
    if (size < 16 || w[0] != 0x3153424eu || w[1] != size || first > size || first & 31u) return 1;
    for (i = 4; i < first / 4; ++i) sum += w[i];
    if (sum != w[2]) return 2;
    for (i = 0; i < w[3]; ++i) {
        const uint32_t *const e = w + 4 + 4 * i;
        const uint32_t id = e[0], n = id & 15u;
        const void *const at = (const char *)pack + e[1];
        switch (id) {
        case P_HORIZON: d->horizon = (const uint32_t *)at; break;
        case P_PANEL: d->panel = (const uint32_t *)at; break;
        case P_RIGHT: d->right = (const uint32_t *)at; break;
        case P_STRIP: d->strip = (const NbtSprite *)at; break;
        case P_TITLE: d->title = (const NbtSprite *)at; break;
        case P_MENU: d->menu = (const uint32_t *)at; break;
        case P_SUB_HOLE: case P_SPLIT_HOLE: case P_WHOLE_HOLE: case P_LEFT_HOLE:
            k = id == P_SUB_HOLE ? 0 : id == P_LEFT_HOLE ? 3 : (int)(id - P_SPLIT_HOLE) + 1;
            d->hole[k].at = (const uint32_t *)at;
            d->hole[k].w = (int)(e[2] & 0xffffu); d->hole[k].x = (int)(e[2] >> 16); d->hole[k].h = (int)(e[3] & 0xffffu); d->hole[k].y = (int)(e[3] >> 16);
            break;
        case P_HUB: case P_LIGHT:
            if (e[2] != NBT_HUB || e[3] != NBT_HUB) return 3;
            if (id == P_HUB) d->hub = (const uint32_t *)at; else d->light = (const uint32_t *)at;
            break;
        case P_WEDGE: if (e[2] != NBT_WEDGE_W || e[3] != NBT_WEDGE_H) return 3; d->wedge = (const uint32_t *)at; break;
        case P_OPTION: if (e[2] != NBT_OPTION_W || e[3] != NBT_H) return 3; d->option = (const uint32_t *)at; break;
        case P_SPLIT: if (e[2] != NBT_SPLIT_W || e[3] != NBT_H) return 3; d->split = (const uint32_t *)at; break;
        case P_BALL: d->ball = (const NbtSprite *)at; break;
        case P_MENU_GLOW: d->glow[NBT_APPS] = (const NbtSprite *)at; break;
        case P_MENU_PILL: d->pill_menu = (const NbtSprite *)at; break;
        case P_DIAL: if (e[2] != NBT_DIAL_PARTS) return 3; d->dial = (const int16_t *)at; break;
        case P_LEFT_ENDS: if (e[2] != NBT_LEFT_COLUMNS || e[3] != 2 * NBT_ENDS) return 3; d->ends = (const uint32_t *)at; break;
        case P_POINTER: if (e[2] != NBT_POINTER_W || e[3] != NBT_POINTER_H) return 3; d->pointer = (const uint32_t *)at; break;
        case P_STATUS: d->status = (const NbtSprite *)at; break;
        case P_SUB_LINE: d->line = (const uint32_t *)at; d->line_y = (int)e[2]; d->line_h = (int)e[3]; break;
        case P_SUB_FORM: if (e[2] != NBT_FORM_W || e[3] != NBT_FORM_H) return 3; d->form = (const uint32_t *)at; break;
        case P_TOOLS: if (e[2] != NBT_TOOLS_W || e[3] != NBT_LABEL_H + NBT_TOOL_H) return 3; d->tools = (const uint32_t *)at; break;
        case P_PILL: d->pill = (const NbtSprite *)at; break;
        case P_BEHIND: d->behind = (const NbtSprite *)at; break;
        case P_PICTURES: if (e[1] != first) return 3; break;           /* nbt_draw_pictures() */
        case P_SUB_TABLE: d->sub_table = (const uint32_t *)at; break;
        case P_FONT: case P_FONT_TITLE: {
            NbtFont *const f = &d->font[id - P_FONT];
            f->data = (const unsigned char *)at;
            f->glyphs = ((const uint32_t *)at)[0]; f->pairs = ((const uint32_t *)at)[1];
            f->glyph = (const NbtGlyph *)(const void *)(f->data + 8);
            f->pair = (const uint32_t *)(const void *)(f->glyph + f->glyphs);
            break; }
        default:
            if (id >= P_SUB_BAR) {
                const uint32_t f = id & 63u;
                if (f >= NBT_SUB_FOCI || id >= P_SUB_LINK + 64u) return 3;
                (id < P_SUB_LINK ? d->sub_bar : d->sub_link)[f] = (const NbtSprite *)at;
                break;
            }
            if (id >= P_PUSH && id < P_PUSH + 12u) { d->push[id - P_PUSH] = (const NbtSprite *)at; break; }
            if ((id & ~15u) == P_MENU_HUB) { d->menu_hub[n] = (const NbtSprite *)at; break; }
            if ((id & ~15u) == P_PRESS) { d->press[n] = (const NbtSprite *)at; break; }
            if ((id & ~15u) == P_PILL_ICON) { d->pill_icon[n] = (const NbtSprite *)at; break; }
            if (n >= 8) return 3;
            switch (id & ~15u) {
            case P_LINEAMENT: d->lineament[n] = (const NbtSprite *)at; break;
            case P_BAR: d->bar[n] = (const NbtSprite *)at; break;
            case P_LINES: d->lines[n] = (const NbtSprite *)at; break;
            case P_LINK: d->link[n] = (const NbtSprite *)at; break;
            case P_ICON: d->icon[n] = (const NbtSprite *)at; break;
            case P_GLOW: d->glow[n] = (const NbtSprite *)at; break;
            case P_ARROW: if (n > 1) return 3; d->arrow[n] = (const NbtSprite *)at; break;
            default: return 3;
            }
        }
    }
    for (k = 0; k < 8; ++k) if (!d->lineament[k] || !d->bar[k] || !d->lines[k] || !d->link[k] || !d->icon[k] || !d->glow[k] || !d->pill_icon[k] || !d->pill_icon[k + NBT_APPS] || !d->arrow[k & 1]) return 4;
    for (k = 0; k < NBT_SUB_FOCI; ++k) {
        int y, h;
        const int kind = nbt_sub_focus(k, &y, &h);
        if ((kind || k == NBT_SUB_NO_ROW) && !d->sub_link[k]) return 4;
        if (kind == 1 && (!d->sub_bar[k] || d->sub_bar[k]->y < y || d->sub_bar[k]->y + d->sub_bar[k]->h > y + h)) return 4;
    }
    for (k = 0; k < 12; ++k) if (!d->push[k]) return 4;
    for (k = 0; k < 16; ++k) if ((k != 7 && !d->press[k]) || !d->menu_hub[k]) return 4;
    if (!d->behind || !d->pill || !d->pill_menu || !d->dial || !d->form || !d->tools || !d->line || d->line_y < 0 || d->line_h < 1 || d->line_y + d->line_h > 8) return 4;
    if (!d->sub_table || !d->status) return 4;
    if (!d->hub || !d->light || !d->wedge || !d->pointer || !d->option || !d->ends || !d->split || !d->ball || !d->glow[NBT_APPS]) return 4;
    for (k = 0; k < 4; ++k) if (!d->hole[k].at || d->hole[k].x < 0 || d->hole[k].x + d->hole[k].w > NBT_LEFT || d->hole[k].y + d->hole[k].h > NBT_H) return 4;
    if (!d->horizon || !d->panel || !d->right || !d->strip || !d->title || !d->menu || !d->font[0].data || !d->font[1].data) return 4;
    for (i = 0; i < 256; ++i) d->white[i] = (252u * i + 127u) / 255u * 0x01010100u | i;      /* COLOR_WHITE */
    for (k = 0; k < NBT_APPS; ++k) survey(d, k);
    for (k = 0; k < NBT_H; ++k) {
        int x = 0;
        while (x < NBT_LEFT && !d->panel[k * NBT_LEFT + x]) ++x;
        d->curve[k] = (int16_t)x;
    }
    return 0;
}
/* The place of the focus: 1 = a row, y and h are those of its bar with the lines; 2 = a button of a toolbar, y is its own; 0 = there is none. */
int nbt_sub_focus(int row, int *y, int *h)
{
    static const struct { unsigned char rows, y, step, h; } KIND[NBT_SUB_FOCI / 8] =
        {{7, 70, 58, 56}, {8, 68, 50, 0}, {8, 68, 50, 56}, {8, 68, 50, 0}, {6, 70, 58, 100}, {5, 69, 58, 144}, {7, 70, 58, 0}};
    const int k = row >> 3, n = row & 7;
    if (row < 0 || row >= NBT_SUB_FOCI || n >= KIND[k].rows || (k == NBT_TOOL_PAGE >> 3 && n > 1 && n < 6)) return 0;     /* there is the controller */
    *y = KIND[k].y + n * KIND[k].step; *h = KIND[k].h ? KIND[k].h : NBT_TOOL_H;
    return KIND[k].h ? 1 : 2;
}
int nbt_draw_app(const NbtDraw *d, uint32_t textid)
{
    const uint16_t *const e = (const uint16_t *)(const void *)(d->menu + 2);
    int lo = 0, hi = (int)d->menu[1] - 1;
    if (textid >> 16 && textid >> 16 != 0x2000u) return -1;
    textid &= 0xffffu;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (e[2 * mid] == textid) return e[2 * mid + 1];
        if (e[2 * mid] < textid) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}
uint32_t nbt_draw_title_id(const NbtDraw *d) { return d->menu[0]; }

/* ---- text ---- */
static const NbtGlyph *glyph_of(const NbtFont *f, unsigned code)
{
    int lo = 0, hi = (int)f->glyphs - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (f->glyph[mid].code == code) return &f->glyph[mid];
        if (f->glyph[mid].code < code) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}
static int kerning(const NbtFont *f, unsigned left, unsigned right)
{
    const uint32_t key = (uint32_t)left << 16 | right;
    int lo = 0, hi = (int)f->pairs - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (f->pair[2 * mid] == key) return (int)(int32_t)f->pair[2 * mid + 1];
        if (f->pair[2 * mid] < key) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}
int nbt_draw_text(NbtDraw *d, int row, const uint16_t *text, int length)
{
    const int title = row == NBT_ROWS, end = title ? TITLE_END : TEXT_END;
    NbtText *const t = &d->text[row];
    int pen = title ? TITLE_X : TEXT_X, i, bad = 0;
    t->count = 0; t->top = NBT_H; t->bottom = 0;
    if (!title) d->shadow_end[row] = 0;
    t->font = &d->font[title];
    t->base = title ? TITLE_BASE : ROW_TOP + ROW_H * row + ROW_BASE;
    for (i = 0; i < length && t->count < NBT_CHARS; ++i) {
        const NbtGlyph *const g = glyph_of(t->font, text[i]);
        if (!g) { bad = -1; continue; }
        if (i) pen += kerning(t->font, text[i - 1], text[i]);
        if (pen + g->left + g->w > end) break;
        if (g->w) {
            if (t->base + g->top < t->top) t->top = t->base + g->top;
            if (t->base + g->top + g->h > t->bottom) t->bottom = t->base + g->top + g->h;
            t->glyph[t->count] = g;
            t->x[t->count++] = (int16_t)(pen + g->left);
        }
        pen += g->advance;
    }
    return bad;
}

/* ---- the dark halo of the text on the bar: nbt_frame.font_shadow ---- */
/* 16ths of a pixel's coverage: the four bilinear samples 2.5 px away on the axes and the four 1.25 px away on the
 * diagonals (the one at +1.25, -1.25 counts a ninth), half of the sum. As seen from the covered pixel. */
static const struct { signed char x, y; unsigned char w; } SPREAD[] = {
    {0, 0, 32}, {-2, 0, 16}, {-3, 0, 16}, {2, 0, 16}, {3, 0, 16}, {0, -2, 16}, {0, -3, 16}, {0, 2, 16}, {0, 3, 16},
    {-1, -1, 18}, {-2, -1, 6}, {-1, -2, 6}, {-2, -2, 2}, {1, 1, 18}, {2, 1, 6}, {1, 2, 6}, {2, 2, 2},
    {1, -1, 18}, {2, -1, 6}, {1, -2, 6}, {2, -2, 2}, {-1, 1, 2}, {-2, 1, 1}, {-1, 2, 1}};
static void spread(NbtDraw *d, int x, int y, unsigned coverage)
{
    unsigned i;
    x -= NBT_SHADOW_X;
    if (y >= 3 && y < NBT_SHADOW_H - 3 && x >= 3 && x < NBT_SHADOW_W - 3)
        for (i = 0; i < sizeof SPREAD / sizeof *SPREAD; ++i)
            d->spread[y + SPREAD[i].y][x + SPREAD[i].x] += (uint16_t)(coverage * SPREAD[i].w >> 1);
    else for (i = 0; i < sizeof SPREAD / sizeof *SPREAD; ++i) {
        const int u = x + SPREAD[i].x, v = y + SPREAD[i].y;
        if (u >= 0 && u < NBT_SHADOW_W && v >= 0 && v < NBT_SHADOW_H) d->spread[v][u] += (uint16_t)(coverage * SPREAD[i].w >> 1);
    }
}
static void make_shadow(NbtDraw *d)
{
    uint32_t (*const shadow)[NBT_SHADOW_W] = d->shadow[d->focus];
    const int top = ROW_TOP + ROW_H * d->focus;
    const NbtText *const text = &d->text[d->focus];
    int x, y, k, end = NBT_SHADOW_X;
    if (text->count) {
        const int e = text->x[text->count - 1] + text->glyph[text->count - 1]->w;
        if (e > end) end = e;
    }
    end = end + 4 - NBT_SHADOW_X; if (end > NBT_SHADOW_W) end = NBT_SHADOW_W;
    d->shadow_end[d->focus] = (int16_t)(NBT_SHADOW_X + end);
    for (y = 0; y < NBT_SHADOW_H; ++y) {
        memset(d->spread[y], 0, (size_t)end * sizeof **d->spread);
        memset(shadow[y], 0, (size_t)end * sizeof **shadow);
    }
    /* The colour the text layer has there, as NBT's render target holds it: colour times coverage, or every edge of a letter would be solid white,
     * for the halo is dense there. 0 = black, where only the halo reaches */
    {
        const NbtText *const t = text;
        for (k = 0; k < t->count; ++k) {
            const NbtGlyph *const g = t->glyph[k];
            const unsigned char *m = t->font->data + g->offset;
            for (y = 0; y < g->h; ++y)
                for (x = 0; x < g->w; ++x, ++m) if (*m) {
                    const int v = t->base + g->top + y - top;
                    spread(d, t->x[k] + x, v, *m);
                    if (v >= 0 && v < NBT_SHADOW_H) {
                        uint32_t *const at = &shadow[v][t->x[k] + x - NBT_SHADOW_X];
                        if (d->white[*m] > *at) *at = d->white[*m];         /* letters may touch */
                    }
                }
        }
    }
    for (y = 0; y < NBT_SHADOW_H; ++y)
        for (x = 0; x < end; ++x) {
            unsigned a = d->spread[y][x];
            uint32_t c;
            if (!a) continue;                                        /* then there is no colour either */
            a = a >> 5; if (a > 255) a = 255;
            c = shadow[y][x];
            if (c) c = ((c >> 24) * a / 255u) << 24 | ((c >> 16 & 255u) * a / 255u) << 16 | ((c >> 8 & 255u) * a / 255u) << 8;
            shadow[y][x] = c | a;
        }
}
void nbt_draw_focus(NbtDraw *d, int row, int app)
{
    d->focus = row >= 0 && row < d->rows ? row : -1;
    d->icon_app = app;
    if (d->focus >= 0 && !d->shadow_end[d->focus]) make_shadow(d);
}

/* ---- the background change ---- */
/* background2d: BlendFactor falls linearly, the new picture moves from (-20, -15) of 1360 with a half sine; its steps here
 * are whole pixels: 20 / 1360 * 800 = 11.8 px to the left and 15 / 1360 * 480 = 5.3 px up */
void nbt_draw_fade(NbtDraw *d, int old, unsigned ms)
{
    /* 256 * (1 - sin(i / 16 * pi / 2)) */
    static const unsigned char rest[17] = {255, 231, 206, 182, 158, 135, 114, 94, 75, 58, 43, 30, 19, 11, 5, 1, 0};
    unsigned i;
    d->old = old; d->weight = 0; d->dx = d->dy = 0;
    if (ms >= NBT_FADE_MS || old == d->app) { d->old = -1; return; }
    i = ms * 16u / NBT_FADE_MS;
    d->weight = (int)(256u - ms * 256u / NBT_FADE_MS);
    {
        unsigned a, now = 0, was = 0;                                /* alpha + alpha / 128 times the weight, without a multiplication */
        for (a = 0; a < 256; ++a, now += 256u - (unsigned)d->weight, was += (unsigned)d->weight) {
            const unsigned more = a >> 7;
            d->keep[0][a] = (uint16_t)(256u - ((now + more * (256u - (unsigned)d->weight)) >> 8));
            d->keep[1][a] = (uint16_t)(256u - ((was + more * (unsigned)d->weight) >> 8));
        }
    }
    d->dx = (rest[i] * MOVE_X + 128) >> 8;
    d->dy = (rest[i] * MOVE_Y + 128) >> 8;
}
static void widen(NbtRect *r, int x1, int y1, int x2, int y2)
{
    if (x1 >= x2 || y1 >= y2) return;
    if (r->x1 >= r->x2) { r->x1 = x1; r->y1 = y1; r->x2 = x2; r->y2 = y2; return; }
    if (x1 < r->x1) r->x1 = x1;
    if (y1 < r->y1) r->y1 = y1;
    if (x2 > r->x2) r->x2 = x2;
    if (y2 > r->y2) r->y2 = y2;
}
/* whole 8 x 8 blocks (cache lines of the video memory); small gaps are cheaper than another rectangle */
int nbt_draw_fade_rects(const NbtDraw *d, unsigned apps, NbtRect *r, int max)
{
    enum { COLUMNS = NBT_LEFT / 8, GAP = 4 };
    int y, k, i, n = 0;
    for (y = 0; y < NBT_BANDS; ++y) {
        uint32_t w[3] = {0, 0, 0};
        int last = -GAP - 2;                                         /* the last block of the open rectangle */
        for (k = 0; k < NBT_APPS; ++k) if (apps >> k & 1u)
            for (i = 0; i < 3; ++i) w[i] |= d->cover[k][y][i];
        for (i = 0; i < COLUMNS; ++i) {
            if (!w[i >> 5]) { i |= 31; continue; }
            if (!(w[i >> 5] >> (i & 31) & 1u)) continue;
            if (i - last > GAP) {
                if (n == max) return -1;
                r[n].x1 = 8 * i; r[n].y1 = 8 * y; r[n].y2 = 8 * y + 8;
                ++n;
            }
            r[n - 1].x2 = 8 * i + 8;
            last = i;
        }
    }
    return n;
}
static void with(NbtRect *r, const NbtSprite *s) { widen(r, s->x, s->y, s->x + s->w, s->y + s->h); }
int nbt_draw_focus_rects(const NbtDraw *d, int old_row, NbtRect *r, int max)
{
    const int row[2] = {old_row, d->focus};
    NbtRect link = {0, 0, 0, 0};
    int k, n = 0;
    for (k = 0; k < 2; ++k) {
        NbtRect b = {0, 0, 0, 0};
        if (row[k] < 0 || row[k] >= NBT_ROWS || n >= max || (k && row[0] == row[1])) continue;
        with(&b, d->bar[row[k]]); with(&b, d->lines[row[k]]);
        b.x1 &= ~7; b.x2 = (b.x2 + 7) & ~7;
        r[n++] = b;
        with(&link, d->link[row[k]]);
    }
    if (link.x1 < link.x2 && n < max) { link.x1 &= ~7; link.x2 = (link.x2 + 7) & ~7; r[n++] = link; }
    return n;
}

/* ---- one line of the screen ---- */
/* every run of row y of a sprite between x1 and x2: p[i] belongs to x + i, i in from..to-1 */
#define RUNS(S, DX, Y, BODY) do { \
    const NbtSprite *const s_ = (S); \
    const int y_ = (Y) - s_->y; \
    if (y_ >= 0 && y_ < s_->h) { \
        const uint32_t *p = (const uint32_t *)(const void *)s_ + s_->row[y_], *const end_ = (const uint32_t *)(const void *)s_ + s_->row[y_ + 1]; \
        int x = s_->x - (DX), n_; \
        for (; p < end_; x += n_, p += n_) { \
            int i, to; \
            p = run(p, &x, &n_); \
            if (x >= x2) break; \
            i = x < x1 ? x1 - x : 0; to = x + n_ > x2 ? x2 - x : n_; \
            __builtin_prefetch(p + i + 8); __builtin_prefetch(p + i + 16); __builtin_prefetch(p + i + 24); \
            for (; i < to; ++i) BODY; \
        } \
    } } while (0)
static void sprite_line(const NbtSprite *s, int down, int y, int x1, int x2, uint32_t *line)
{
    RUNS(s, 0, y - down, line[x + i] = over(line[x + i], p[i]));
}
static void lineaments(const NbtDraw *d, int old, int y, int x1, int x2, uint32_t *line)
{
    if (x1 >= x2) return;
    if (old < 0) {
        if (d->app >= 0) RUNS(d->lineament[d->app], d->dx, y + d->dy, line[x + i] = over(line[x + i], p[i]));
    } else {                                    /* | 255: the sum of the alphas may be 256 */
        const uint32_t w = (uint32_t)d->weight, v = 256u - w;
        if (d->app >= 0) RUNS(d->lineament[d->app], d->dx, y + d->dy, line[x + i] = part(line[x + i], p[i], v, d->keep[0][p[i] & 255u]) | 255u);
        RUNS(d->lineament[old], 0, y, line[x + i] = part(line[x + i], p[i], w, d->keep[1][p[i] & 255u]) | 255u);
    }
}
static void left_line(const NbtDraw *d, int y, int x1, int x2, uint32_t *line)
{
    const int now = d->app, old = d->weight ? d->old : -1, curve = d->curve[y];
    int a1 = x2, a2 = x1, k;
    memcpy(line + x1, d->horizon + y * NBT_LEFT + x1, (size_t)(x2 - x1) * 4);
    for (k = x1 > curve ? x1 : curve; k < x2; ++k) line[k] = over(line[k], d->panel[y * NBT_LEFT + k]);
    /* only where a lineament lies: (horizon + lineaments) + panel */
    if (now >= 0 && y + d->dy < NBT_H && d->span[now][y + d->dy][1]) {
        a1 = d->span[now][y + d->dy][0] - d->dx; a2 = d->span[now][y + d->dy][1] - d->dx;
    }
    if (old >= 0 && d->span[old][y][1]) {
        if (a1 >= a2) { a1 = d->span[old][y][0]; a2 = d->span[old][y][1]; }
        if (d->span[old][y][0] < a1) a1 = d->span[old][y][0];
        if (d->span[old][y][1] > a2) a2 = d->span[old][y][1];
    }
    if (a1 < x1) a1 = x1;
    if (a2 > x2) a2 = x2;
    if (a1 >= a2) return;
    if (a1 < curve) { lineaments(d, old, y, a1, a2 < curve ? a2 : curve, line); a1 = curve; }
    if (a1 < a2) {
        const uint32_t *panel = d->panel + y * NBT_LEFT + a1;
        uint32_t *to = line + a1, *const end = line + a2;
        memcpy(to, d->horizon + y * NBT_LEFT + a1, (size_t)(a2 - a1) * 4);
        lineaments(d, old, y, a1, a2, line);
        for (; to < end; ++to) *to = over(*to, *panel++);
    }
}
static void text_line(const NbtDraw *d, const NbtText *t, int y, int x1, int x2, uint32_t *line)
{
    int k;
    if (y < t->top || y >= t->bottom) return;
    for (k = 0; k < t->count; ++k) {
        const NbtGlyph *const g = t->glyph[k];
        const int v = y - t->base - g->top, x = t->x[k];
        const unsigned char *m;
        int i, to;
        if (v < 0 || v >= g->h || x >= x2 || x + g->w <= x1) continue;
        m = t->font->data + g->offset + v * g->w;
        i = x < x1 ? x1 - x : 0; to = x + g->w > x2 ? x2 - x : g->w;
        for (; i < to; ++i) if (m[i]) line[x + i] = over(line[x + i], d->white[m[i]]);
    }
}
/* The line below row k. The bar has two of its own, over all of its width: with the ones below it the lower one was thicker up to where these end, with a dark seam above it (car, 0.11.1) */
static void row_line(const NbtDraw *d, int k, int focus, int y, int x1, int x2, uint32_t *line) { if (focus < 0 || (k != focus && k != focus - 1)) sprite_line(d->strip, ROW_H * k, y, x1, x2, line); }
/* all that stands in front of the background and the panel */
static void front(const NbtDraw *d, int focus, int y, int x1, int x2, uint32_t *line)
{
    const int row = (y - ROW_TOP) / ROW_H, inside = y >= ROW_TOP && row < NBT_ROWS;
    int k;
    if (focus >= 0) {
        sprite_line(d->bar[focus], 0, y, x1, x2, line);
        if (inside && row == focus) {
            const uint32_t *const s = d->shadow[row][y - ROW_TOP - ROW_H * row] - NBT_SHADOW_X;
            int x = x1 > NBT_SHADOW_X ? x1 : NBT_SHADOW_X;
            const int to = x2 < d->shadow_end[row] ? x2 : d->shadow_end[row];
            for (; x < to; ++x) if (s[x]) line[x] = over(line[x], s[x]);
        }
    }
    if (y < ROW_TOP) {
        sprite_line(d->title, 0, y, x1, x2, line);
        text_line(d, &d->text[NBT_ROWS], y, x1, x2, line);
    }
    if (!inside || row != focus)                        /* there the content lies below the bar, and the halo has it */
    for (k = inside ? (row ? row - 1 : 0) : y >= ROW_TOP ? NBT_ROWS - 1 : 0; k < d->rows && k <= row + 1; ++k) {
        row_line(d, k, focus, y, x1, x2, line);
        text_line(d, &d->text[k], y, x1, x2, line);
    }
    if (focus >= 0) {
        sprite_line(d->lines[focus], 0, y, x1, x2, line);
        sprite_line(d->link[focus], 0, y, x1, x2, line);
        if (d->icon_app >= 0) sprite_line(d->icon[d->icon_app], 0, y, x1, x2, line);
    }
}
static void right_line(const NbtDraw *d, int y, int x1, int x2, uint32_t *line)
{
    const int from = x1 > NBT_LEFT ? x1 : NBT_LEFT;
    if (x2 > from) memcpy(line + from, d->right + y * (NBT_W - NBT_LEFT) + from - NBT_LEFT, (size_t)(x2 - from) * 4);
}
void nbt_draw_line(const NbtDraw *d, int y, int x1, int x2, uint32_t *line)
{
    if (x1 < NBT_LEFT) left_line(d, y, x1, x2 < NBT_LEFT ? x2 : NBT_LEFT, line);
    right_line(d, y, x1, x2, line);
    front(d, d->focus, y, x1, x2, line);
}

/* ---- the parts for the graphics chip ---- */
/* It multiplies the colour with alpha itself: divide by it. The table is 255 / a, 16 bits after the point. */
static uint32_t inverse[256];
static void straight(uint32_t *p, int n)
{
    if (!inverse[255]) {
        uint32_t a;
        for (a = 1; a < 256; ++a) inverse[a] = (0xff0000u + a / 2u) / a;
    }
    for (; n > 0; --n, ++p) {
        const uint32_t v = *p, a = v & 255u, k = inverse[a];
        uint32_t r, g, b;
        if (!a || a == 255u) continue;
        r = ((v >> 24) * k + 0x8000u) >> 16; g = ((v >> 16 & 255u) * k + 0x8000u) >> 16; b = ((v >> 8 & 255u) * k + 0x8000u) >> 16;
        if (r > 255u) r = 255u;
        if (g > 255u) g = 255u;
        if (b > 255u) b = 255u;
        *p = r << 24 | g << 16 | b << 8 | a;
    }
}
void nbt_draw_back(const NbtDraw *d, int focus, int y, int x1, int x2, uint32_t *line)
{
    const int left = x2 < NBT_LEFT ? x2 : NBT_LEFT;
    if (x1 < left) memcpy(line + x1, d->horizon + y * NBT_LEFT + x1, (size_t)(left - x1) * 4);
    if (x2 > NBT_LEFT) {
        right_line(d, y, x1, x2, line);
        front(d, focus, y, x1 > NBT_LEFT ? x1 : NBT_LEFT, x2, line);
    }
}
void nbt_draw_over(const NbtDraw *d, int focus, int y, int x1, int x2, uint32_t *line)
{
    const int left = x2 < NBT_LEFT ? x2 : NBT_LEFT, x = x1 > d->curve[y] ? x1 : d->curve[y];
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    if (x < left) memcpy(line + x, d->panel + y * NBT_LEFT + x, (size_t)(left - x) * 4);          /* right of it there is nothing below that it would darken */
    front(d, focus, y, x1, x2, line);
    straight(line + x1, x2 - x1);
}
/* The bar of a row alone, or its two lines. Each row has its own: NBT's light falls on them from above. */
void nbt_draw_bar(const NbtDraw *d, int row, int lines, int y, int x1, int x2, uint32_t *line)
{
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    sprite_line(lines ? d->lines[row] : d->bar[row], 0, y, x1, x2, line);
    straight(line + x1, x2 - x1);
}
/* What lies on the bar: the text with its halo */
void nbt_draw_on_bar(const NbtDraw *d, int row, int y, int x1, int x2, uint32_t *line)
{
    const int v = y - ROW_TOP - ROW_H * row;
    int x = x1 > NBT_SHADOW_X ? x1 : NBT_SHADOW_X;
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    if (v >= 0 && v < NBT_SHADOW_H) {
        const uint32_t *const s = d->shadow[row][v] - NBT_SHADOW_X;
        const int to = x2 < d->shadow_end[row] ? x2 : d->shadow_end[row];
        for (; x < to; ++x) line[x] = s[x];
    }
    straight(line + x1, x2 - x1);
}
uint32_t nbt_draw_ahead(NbtDraw *d, void *to)
{
    uint32_t all = 0;
    int k;
    for (k = 0; k < NBT_APPS; ++k) {
        const NbtSprite *const s = d->lineament[k];
        const uint32_t n = k == NBT_SUB_BACK ? s->row[s->h] * 4u : 0;           /* this one is needed as it is, too: nbt_sub_line() */
        if (to) {
            NbtSprite *const t = n ? (NbtSprite *)to : (NbtSprite *)(size_t)s;
            uint32_t *p = (uint32_t *)(void *)t + s->row[0], *const end = (uint32_t *)(void *)t + s->row[s->h];
            if (n) memcpy(t, s, n);
            while (p < end) { const int w = (int)(*p >> 16); straight(p + 1, w); p += 1 + w; }
            d->ahead[k] = t;
        }
        all += (n + 31u) & ~31u;
    }
    return all;
}
void nbt_draw_lineament(const NbtDraw *d, int app, int y, int x1, int x2, uint32_t *line)
{
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    if (d->ahead[app]) { RUNS(d->ahead[app], 0, y, line[x + i] = p[i]); return; }
    RUNS(d->lineament[app], 0, y, line[x + i] = p[i]);
    straight(line + x1, x2 - x1);
}
/* the lines that link, controller and bar of a row need left of x */
void nbt_draw_link_lines(const NbtDraw *d, int row, int *y1, int *y2)
{
    NbtRect r = {0, 0, 0, 0};
    with(&r, d->link[row]); with(&r, d->bar[row]); with(&r, d->lines[row]);
    *y1 = r.y1; *y2 = r.y2 < NBT_H ? r.y2 : NBT_H;
}
/* where these backgrounds are, at rest and on their way; whole blocks. 0 = nowhere */
int nbt_draw_fade_box(const NbtDraw *d, unsigned apps, NbtRect *r)
{
    int k;
    memset(r, 0, sizeof *r);
    for (k = 0; k < NBT_APPS; ++k) if (apps >> k & 1u) { const NbtSprite *const s = d->lineament[k]; widen(r, s->x - MOVE_X, s->y - MOVE_Y, s->x + s->w, s->y + s->h); }
    r->x1 = r->x1 > 0 ? r->x1 & ~7 : 0; r->x2 = (r->x2 + 7) & ~7;
    if (r->y1 < 0) r->y1 = 0;
    if (r->x2 > NBT_LEFT) r->x2 = NBT_LEFT;
    if (r->y2 > NBT_H) r->y2 = NBT_H;
    return r->x1 < r->x2;
}

/* ---- submenus ---- */
int nbt_sub_app(const NbtDraw *d, uint32_t icon)
{
    const uint16_t *const e = (const uint16_t *)(const void *)(d->sub_table + NBT_APPS + 1);
    int lo = 0, hi = (int)d->sub_table[NBT_APPS] - 1;
    if (icon >> 16 != 0x1000u) return -1;
    icon &= 0xffffu;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (e[2 * mid] == icon) return e[2 * mid + 1];
        if (e[2 * mid] < icon) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}
uint32_t nbt_sub_colour(const NbtDraw *d, int app) { return d->sub_table[app]; }

/* the panel with the ring for the controller over line; x2 <= NBT_LEFT */
static void sub_panel(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line)
{
    const int full = !s->whole && !s->controller && (s->pill || s->beside == 2);
    const int i = s->whole ? 2 : full || (s->beside && !s->controller), in = y >= d->hole[i].y && y < d->hole[i].y + d->hole[i].h, a = d->hole[i].x, z = a + d->hole[i].w;
    const uint32_t *const p = d->panel + y * NBT_LEFT, *const h = d->hole[i].at + (y - d->hole[i].y) * d->hole[i].w - a;
    const int curve = in && a < d->curve[y] ? a : d->curve[y];      /* the big hole of the main menu begins at the curve */
    int x = x1 > curve ? x1 : curve;
    if (full && y >= d->hole[3].y && y < d->hole[3].y + d->hole[3].h) {         /* HoleSmallObjectFade 1 (table3d, optiontable3d in state 0x100C); the split screen's is 0.5 */
        const int b = d->hole[3].x, e = b + d->hole[3].w;
        const uint32_t *const f = d->hole[3].at + (y - d->hole[3].y) * d->hole[3].w - b;
        for (; x < x2; ++x) line[x] = over(line[x], x >= b && x < e ? f[x] : in && x >= a && x < z ? h[x] : p[x]);
        return;
    }
    for (; x < x2; ++x) line[x] = over(line[x], in && x >= a && x < z ? h[x] : p[x]);
}
/* the bar of another width: the same picture stretched (its mesh is, nbt_frame.focus_bar_mesh) */
static void stretched(const NbtSprite *s, int width, int X, int y, int x1, int x2, uint32_t *line)     /* it begins at X */
{
    enum { CORNER = 8 };                        /* the corner of the link stays as it is */
    static const uint32_t none[2] = {0, 0};
    const uint32_t *const base = (const uint32_t *)(const void *)s, *p, *end, *q;
    uint32_t step, at, src = 0, below = 0, out = 0;     /* the last one: a bar is the same for long pieces */
    int x, n;
    if (y < s->y || y >= s->y + s->h || width < 32) return;
    p = base + s->row[y - s->y]; end = base + s->row[y - s->y + 1];
    if (p >= end) return;
    x = s->x - (NBT_SUB_SPLIT - 2);
    p = run(p, &x, &n);
    step = ((uint32_t)(NBT_SUB_BAR - CORNER) << 16) / (uint32_t)(width - CORNER);
    if (x1 < X + 2) x1 = X + 2;
    at = x1 - X <= CORNER ? (uint32_t)(x1 - X) << 16 : ((uint32_t)CORNER << 16) + step * (uint32_t)(x1 - X - CORNER);
    for (; x1 < x2; at += x1 - X < CORNER ? 65536u : step, ++x1) {
        const int i = (int)(at >> 16);
        uint32_t a, b;
        while (i >= x + n && p + n < end) { p += n; x += n; p = run(p, &x, &n); }
        if (i < x - 1) continue;
        if (i >= x + n) break;
        q = i < x ? none : p + (i - x);
        a = *q; b = i + 1 < x + n ? (i < x ? p[0] : q[1]) : 0;
        if (a != b) {
            const uint32_t f = at >> 8 & 255u;
            a = (((a & LANES) * (256u - f) + (b & LANES) * f) >> 8 & LANES) | (((a >> 8 & LANES) * (256u - f) + (b >> 8 & LANES) * f) & ~LANES);
        }
        if (a != src || line[x1] != below) { src = a; below = line[x1]; out = over(below, src); }
        line[x1] = out;
    }
}
/* the largest n with n * n <= room */
static int chord(int room)
{
    int n = 0, bit = 512;
    if (room < 0) return 0;
    for (; bit; bit >>= 1) if ((n + bit) * (n + bit) <= room) n += bit;
    return n;
}
/* The link to a small button ends at its corner, x 478. Beside the controller (y 209 to 328) its picture has the lines of a bar, too: they lay on the button and below it (car, 0.11.19). */
static int link_end(int row, int x2) { return ((row >= NBT_TOOL_ROW && row < NBT_ROW_50) || row >= NBT_TOOL_58) && x2 > NBT_SUB_SPLIT - 1 ? NBT_SUB_SPLIT - 1 : x2; }
/* the picture of link and controller outside of the controller, around (396, 269) */
static void link_alone(const NbtSprite *s, int radius, int y, int x1, int x2, uint32_t *line)
{
    const int v = y - 269, room = radius * radius - v * v;
    const int half = room > 0 ? chord(room - 1) + 1 : 0;
    if (!half) { sprite_line(s, 0, y, x1, x2, line); return; }
    if (x1 < 396 - half) sprite_line(s, 0, y, x1, x2 < 396 - half ? x2 : 396 - half, line);
    if (x2 > 396 + half) sprite_line(s, 0, y, x1 > 396 + half ? x1 : 396 + half, x2, line);
}
/* bar, lines, link, controller and arrows, in this order */
static void sub_front(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line)
{
    if (s->title) sprite_line(d->glow[s->app], 0, y, x1, x2, line);
    if (!s->beside) sprite_line(d->status, 0, y, x1, x2, line);
    if (d->sub_bar[s->row]) {
        if (s->width == NBT_SUB_BAR) sprite_line(d->sub_bar[s->row], 0, y, x1, x2, line);
        else {
            const int from = NBT_SUB_SPLIT - 2, in = s->moved ? NBT_SUB_TAIL : x2;       /* 330 + 148 */
            if (x1 < in) stretched(d->sub_bar[s->row], s->width, from, y, x1, x2 < in ? x2 : in, line);
            if (x2 > in) stretched(d->sub_bar[s->row], s->width, from + s->moved, y, x1 > in ? x1 : in, x2, line);
        }
    }
    if (s->controller && s->push) link_alone(d->sub_link[s->row], 62, y, x1, link_end(s->row, x2), line);
    else if (s->controller) {
        sprite_line(d->sub_link[s->row], 0, y, x1, link_end(s->row, x2), line);
        if (s->arrows & 1) sprite_line(d->arrow[0], 0, y, x1, x2, line);
        if (s->arrows & 2) sprite_line(d->arrow[1], 0, y, x1, x2, line);
    }
}
/* A picture w wide at (u, v), 1.0 = 65536, between four of its pixels; the last row and column have no right and lower ones */
static __inline__ uint32_t between(const uint32_t *p, int w, int u, int v)
{
    const uint32_t *const q = p + (v >> 16) * w + (u >> 16);
    const uint32_t f = (uint32_t)u >> 8 & 255u, g = (uint32_t)v >> 8 & 255u, a = q[0], b = q[1], c = q[w], e = q[w + 1];
    uint32_t t, r;
    if (!(a | b | c | e)) return 0;
    t = (((a & LANES) * (256u - f) + (b & LANES) * f) >> 8 & LANES) * (256u - g) + (((c & LANES) * (256u - f) + (e & LANES) * f) >> 8 & LANES) * g;
    r = (((a >> 8 & LANES) * (256u - f) + (b >> 8 & LANES) * f) >> 8 & LANES) * (256u - g) + (((c >> 8 & LANES) * (256u - f) + (e >> 8 & LANES) * f) >> 8 & LANES) * g;
    return (t >> 8 & LANES) | (r & ~LANES);
}
void nbt_sub_light_line(const NbtDraw *d, int c, int s, int y, uint32_t *line)
{
    /* the light lies between two radii, not further than HIGH from the axis and NEAR from the middle: two pieces of the ring (tools/nbt_skinpack.py looks) */
    enum { MID = NBT_HUB - 1, IN = NBT_LIGHT_IN, OUT = NBT_LIGHT_OUT, HIGH = NBT_LIGHT_HIGH, NEAR = NBT_LIGHT_NEAR, CENTRE = MID * 32768 };
    const uint32_t *const hub = d->hub + y * NBT_HUB;
    const int dy = 2 * y - MID, out = chord(4 * OUT * OUT - dy * dy), in = chord(4 * IN * IN - dy * dy);
    const int parts = in > 1 ? 2 : 1;
    int k, x, end, u, v;
    memset(line, 0, NBT_HUB * 4);
    if (dy * dy >= 4 * OUT * OUT) return;
    for (k = 0; k < parts; ++k) {                       /* halves of a pixel -> pixels */
        x = k ? (MID + in + 1) / 2 : (MID - out + 1) / 2;
        end = k || parts == 1 ? (MID + out) / 2 + 1 : (MID - in) / 2 + 1;
        if (x < 0) x = 0;
        if (end > NBT_HUB) end = NBT_HUB;
        u = (2 * x - MID) * (c >> 1) + dy * (s >> 1) + CENTRE; v = dy * (c >> 1) - (2 * x - MID) * (s >> 1) + CENTRE;
        for (; x < end; ++x, u += c, v -= s) {
            uint32_t l, h, r, g, b;
            if ((uint32_t)(v - (CENTRE - HIGH * 65536)) > 2u * HIGH * 65536u) continue;
            if ((uint32_t)(u - (CENTRE - NEAR * 65536)) < 2u * NEAR * 65536u || (uint32_t)u >= (uint32_t)MID << 16) continue;
            l = between(d->light, NBT_HUB, u, v);
            if (!(l & 0xf8f8f800u)) continue;
            h = hub[x];
            r = (h >> 24) + (l >> 24); g = (h >> 16 & 255u) + (l >> 16 & 255u); b = (h >> 8 & 255u) + (l >> 8 & 255u);
            line[x] = (r > 255u ? 255u : r) << 24 | (g > 255u ? 255u : g) << 16 | (b > 255u ? 255u : b) << 8 | (h & 255u);
        }
    }
}
void nbt_sub_wedge_box(int thin, int c, int s, int *x, int *y)
{
    const int R = thin ? (NBT_POINTER_IN + NBT_POINTER_OUT) / 2 : (NBT_WEDGE_IN + NBT_WEDGE_OUT) / 2;
    *x = ((c * R + 32768) >> 16) - NBT_WEDGE_BOX / 2; *y = ((s * R + 32768) >> 16) - NBT_WEDGE_BOX / 2;
}
static __inline__ void turned(const NbtDraw *d, const uint32_t *px, int w, int h, int in, int half, int c, int s, int x, int y, uint32_t *line)
{
    const int dx = 2 * x + 1, dy = 2 * y + 1, hy = y + NBT_HUB / 2;     /* two pixels of the picture are one of the screen's; it has an edge without alpha */
    int u = dx * c + dy * s - (2 * in * 65536 + 32768), v = dy * c - dx * s + (2 * half * 65536 - 32768), i;
    for (i = 0; i < NBT_WEDGE_BOX; ++i, u += 2 * c, v -= 2 * s) {
        const int hx = x + i + NBT_HUB / 2;
        uint32_t q;
        line[i] = 0;
        if ((uint32_t)v >= (uint32_t)(h - 1) << 16 || (uint32_t)u >= (uint32_t)(w - 1) << 16) continue;
        q = between(px, w, u, v);
        if ((uint32_t)hx < NBT_HUB && (uint32_t)hy < NBT_HUB && (q & 255u)) {               /* below the controller */
            const uint32_t o = d->hub[hy * NBT_HUB + hx] & 255u, a = (q & 255u) * (256u - o - (o >> 7)) >> 8;
            q = a ? (q & ~255u) | a : 0;
        }
        line[i] = q;
    }
}
void nbt_sub_wedge_line(const NbtDraw *d, int thin, int c, int s, int x, int y, uint32_t *line)
{
    if (thin) turned(d, d->pointer, NBT_POINTER_W, NBT_POINTER_H, NBT_POINTER_IN, NBT_POINTER_HALF, c, s, x, y, line);
    else turned(d, d->wedge, NBT_WEDGE_W, NBT_WEDGE_H, NBT_WEDGE_IN, NBT_WEDGE_HALF, c, s, x, y, line);
}
int nbt_sub_press(int row)                              /* a list of 7 has its frame at 72 + 58 n, 50 high; the others get the nearest: the light on the ring */
{
    int y, h;
    if (row == NBT_SUB_NO_ROW || !nbt_sub_focus(row, &y, &h)) return 0;
    y = (y + h - 122 + 29) / 58;
    return NBT_PRESSED + (y < 0 ? 0 : y > 6 ? 6 : y);
}
void nbt_menu_press_line(const NbtDraw *d, int y, int x1, int x2, uint32_t *line)
{
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    if (d->focus >= 0) sprite_line(d->press[8 + (d->focus & 7)], 0, y, x1, x2, line);
    if (d->icon_app >= 0) sprite_line(d->icon[d->icon_app], 0, y, x1, x2, line);
    straight(line + x1, x2 - x1);
}
void nbt_sub_push_line(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line)
{
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    sprite_line(s->push >= NBT_PRESSED ? d->press[s->push - NBT_PRESSED] : d->push[s->push - 1], 0, y, x1, x2, line);
    if (s->arrows & 1) sprite_line(d->arrow[0], 0, y, x1, x2, line);
    if (s->arrows & 2) sprite_line(d->arrow[1], 0, y, x1, x2, line);
    straight(line + x1, x2 - x1);
}
static uint32_t sprite_at(const NbtSprite *s, int x, int y) { uint32_t one[1] = {0}; sprite_line(s, 0, y, x, x + 1, one - x); return one[0]; }
void nbt_draw_link_open(const NbtDraw *d, int menu, int row, NbtLink *l)
{
    const int far = (menu ? 81 : 62) + 3;
    uint32_t most = 0;
    int i, k;
    l->s = menu ? d->link[row] : d->sub_link[row]; l->end = menu ? NBT_W : link_end(row, NBT_W);
    l->edge = far - 3;                                  /* the controller is in this picture, in the main menu with the edge of its hole, up to 80 */
    l->y1 = l->s->y; l->y2 = l->s->y + l->s->h < NBT_H ? l->s->y + l->s->h : NBT_H;
    if (l->y1 < 269 - l->edge) l->y2 = 269; else if (l->y2 > 269 + l->edge) l->y1 = 269;          /* a link that goes further up or down lies on that side alone */
    /* It points to the middle of the controller: where does it come by, a little outside of that? */
    l->dx = l->dy = 0;
    for (k = l->y2 == 269 || l->y1 == 269 ? 0 : 1; k < 2 && !most; ++k)         /* above or below, else at its side */
        for (i = -far; i <= far; ++i) {
            const int x = k ? far : i, y = k ? i : l->y2 == 269 ? -far : far;
            const uint32_t v = x > 0 && 269 + y >= l->y1 && 269 + y < l->y2 ? sprite_at(l->s, 396 + x, 269 + y) & 255u : 0;
            if (v > most) { most = v; l->dx = x; l->dy = y; }
        }
}
/* The controller gets smaller: inside of its place each pixel near the way of the link has the colour of the one that lies outside on the same way */
void nbt_draw_link_alone(const NbtLink *l, int y, int x1, int x2, uint32_t *line)
{
    enum { NEAR = 6 };
    const int v = y - 269, far = l->edge + 3, end = l->edge * 4 / 9;
    int x, to;
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    if (x2 > l->end) x2 = l->end;
    if (x1 >= x2) return;
    link_alone(l->s, l->edge, y, x1, x2, line);
    if (v > -l->edge && v < l->edge && l->dx) {
        if (l->dx == far) { x = 396; to = 396 + l->edge; } else { x = 396 + l->dx * v / l->dy; to = x + NEAR + 1; x -= NEAR; }
        if (x < x1) x = x1;
        if (to > x2) to = x2;
        for (; x < to; ++x) {
            const int u = x - 396, at = u * u + v * v, beside = u * l->dy - v * l->dx;
            if (at >= end * end && at < l->edge * l->edge && beside <= NEAR * far && beside >= -NEAR * far) {
                const int r = chord(at * 36), k = v * 6 * far;          /* 6 times */
                line[x] = sprite_at(l->s, 396 + (u * 6 * far + r / 2) / r, 269 + (k + (k < 0 ? -r : r) / 2) / r);
            }
        }
    }
    straight(line + x1, x2 - x1);
}
/* the link alone, transparent; menu: of the main menu */
void nbt_link_line(const NbtDraw *d, int menu, int row, int y, int x1, int x2, uint32_t *line)
{
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    sprite_line(menu ? d->link[row] : d->sub_link[row], 0, y, x1, menu ? x2 : link_end(row, x2), line);
    straight(line + x1, x2 - x1);
}
void nbt_menu_hub_line(const NbtDraw *d, int y, uint32_t *line)
{
    memset(line, 0, NBT_MENU_HUB * 4);
    if (d->focus >= 0) sprite_line(d->menu_hub[d->focus & 7], 0, y, 0, NBT_MENU_HUB, line);
    if (d->icon_app >= 0) sprite_line(d->menu_hub[8 + d->icon_app], 0, y, 0, NBT_MENU_HUB, line);
    straight(line, NBT_MENU_HUB);
}
void nbt_sub_controller_line(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line)
{
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    sub_front(d, s, y, x1, x2, line);
    straight(line + x1, x2 - x1);
}
/* From x 760 on the pack has the panel with its background only: black, its alpha falls alike in every line (measured on nbt_frame.py,
 * 3 of 255 at most; tools/test_nbt_skin.py). */
static const unsigned char FALL[] = {255, 252, 248, 245, 241, 238, 234, 231, 226, 222, 218, 214, 209, 204, 200, 194, 189, 183, 178, 172, 167, 161, 156, 149, 142,
                                     136, 129, 124, 116, 110, 102, 95, 87};
void nbt_left_line(const NbtDraw *d, int y, uint32_t *line)
{
    const uint32_t *const p = d->panel + y * NBT_LEFT, last = p[NBT_LEFT - 4] & 255u;
    int i, k;
    memset(line, 0, 256 * 4);
    for (i = 0; i < NBT_FINE_W + NBT_COARSE_N; ++i) {
        const int x = NBT_FINE_X + (i < NBT_FINE_W ? i : NBT_FINE_W + NBT_COARSE / 2 + NBT_COARSE * (i - NBT_FINE_W));
        uint32_t v = x < NBT_LEFT ? p[x] : (last * FALL[(x - NBT_LEFT) / NBT_COARSE] + 128u) >> 8;
        for (k = 0; k <= 3; k += k ? 2 : 1)     /* the main menu's hole is in the panel: a list's covers it, the split screen's that, and ours is a part of the last */
            if (y >= d->hole[k].y && y < d->hole[k].y + d->hole[k].h && x >= d->hole[k].x && x < d->hole[k].x + d->hole[k].w)
                v = d->hole[k].at[(y - d->hole[k].y) * d->hole[k].w + x - d->hole[k].x];
        line[i] = v;
    }
    straight(line, NBT_FINE_W + NBT_COARSE_N);
}
void nbt_left_pill_line(const NbtDraw *d, int icon, int y, uint32_t *line)
{
    memset(line, 0, NBT_PILL * 4);
    sprite_line(icon == NBT_BALL ? d->ball : d->pill, 0, NBT_PILL_Y + y, NBT_PILL_X, NBT_PILL_X + NBT_PILL, line - NBT_PILL_X);
    if (icon != NBT_BALL) sprite_line(icon == NBT_PILL_MENU ? d->pill_menu : d->pill_icon[icon], 0, NBT_PILL_Y + y, NBT_PILL_X, NBT_PILL_X + NBT_PILL, line - NBT_PILL_X);
    straight(line, NBT_PILL);
}
void nbt_sub_below(const NbtDraw *d, int edge, int y, int x1, int x2, uint32_t *line)
{
    if (x2 > NBT_LEFT) {                        /* always under the panel */
        const int from = x1 > NBT_LEFT ? x1 : NBT_LEFT;
        memcpy(line + from, d->right + y * (NBT_W - NBT_LEFT) + from - NBT_LEFT, (size_t)(x2 - from) * 4);
        x2 = from;
    }
    if (x1 >= x2 || x1 >= NBT_LEFT) return;
    memcpy(line + x1, d->horizon + y * NBT_LEFT + x1, (size_t)(x2 - x1) * 4);
    lineaments(d, d->weight ? d->old : -1, y, x1, x2, line);
    if (edge) sprite_line(d->behind, 0, y, x1, x2, line);
}
void nbt_draw_status(const NbtDraw *d, int y, int x1, int x2, uint32_t *line)
{
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    sprite_line(d->status, 0, y, x1, x2, line);
    straight(line + x1, x2 - x1);
}
/* the edge of the page before alone, transparent */
void nbt_sub_behind_line(const NbtDraw *d, int what, int y, int x1, int x2, uint32_t *line)
{
    (void)what;
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    sprite_line(d->behind, 0, y, x1, x2, line);
    straight(line + x1, x2 - x1);
}
void nbt_sub_line(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line)
{
    const int left = x2 < NBT_LEFT ? x2 : NBT_LEFT;
    if (x2 > NBT_LEFT) {
        const int from = x1 > NBT_LEFT ? x1 : NBT_LEFT;
        memcpy(line + from, d->right + y * (NBT_W - NBT_LEFT) + from - NBT_LEFT, (size_t)(x2 - from) * 4);
    }
    if (x1 < left && d->plain && x1 >= NBT_PLAIN_X && y >= NBT_PLAIN_Y && !s->ring && !s->whole && !s->pill && (!s->beside || s->controller))
        memcpy(line + x1, d->plain + y * NBT_PLAIN_W + x1 - NBT_PLAIN_X, (size_t)(left - x1) * 4);
    else if (x1 < left) {
        memcpy(line + x1, d->horizon + y * NBT_LEFT + x1, (size_t)(left - x1) * 4);
        /* The panel lets through at most 6 of 255 of it, in 40 pixels more than 4 (measured for all pairs of applications): one background
         * for all, so that another application costs nothing. 5 is the one that is nearest to all others. */
        sprite_line(d->lineament[NBT_SUB_BACK], 0, y, x1, left, line);
        sprite_line(d->behind, 0, y, x1, left, line);
        sub_panel(d, s, y, x1, left, line);
    }
    if (s->ring && x2 > 396) {                  /* inside of the ring, radius 60 around (396, 268.5) */
        const int v = 2 * y - 537, room = 120 * 120 - v * v;
        int end = 396;
        while (room > 0 && 4 * (end - 396) * (end - 396) <= room) ++end;
        if (end > x2) end = x2;
        if (end > 396) sprite_line(d->behind, 0, y, x1 > 396 ? x1 : 396, end, line);
    }
    sub_front(d, s, y, x1, x2, line);
}
void nbt_sub_over(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line)
{
    memset(line + x1, 0, (size_t)(x2 - x1) * 4);
    sub_panel(d, s, y, x1, x2, line);
    sub_front(d, s, y, x1, x2, line);
    straight(line + x1, x2 - x1);               /* the chip multiplies (docs/CIC_HMI.md) */
}
