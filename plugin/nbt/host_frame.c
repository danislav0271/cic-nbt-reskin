/* PC only: whole frames by nbt_draw.c for the lab (tools/sh4vm/skin.py, ctypes). */
#include <stdlib.h>
#include "nbt_draw.h"
static NbtDraw *d;
int frame_open(const void *pack, uint32_t size) { d = (NbtDraw *)malloc(sizeof *d); return d ? nbt_draw_open(d, pack, size, nbt_draw_first(pack)) : -1; }
int frame_text(int rows, int row, const uint16_t *text, int length) { d->rows = rows; return nbt_draw_text(d, row, text, length); }
void frame(int row, int icon, int app, int old, unsigned ms, uint32_t *out)
{
    int y;
    nbt_draw_focus(d, row, icon);
    d->app = app; d->old = -1; d->weight = d->dx = d->dy = 0;
    if (old >= -1 && ms < NBT_FADE_MS) nbt_draw_fade(d, old, ms);
    for (y = 0; y < NBT_H; ++y) nbt_draw_line(d, y, 0, NBT_W, out + y * NBT_W);
}
/* a submenu in front as it should be on the screen, without the CIC's texts */
void frame_sub(int app, int below, int edge, int row, int width, int controller, int title, uint32_t *out)
{
    static uint32_t over[NBT_W];
    NbtSub s = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    int y, x, c;
    s.app = app; s.row = row; s.width = width; s.controller = controller; s.arrows = 3; s.title = title; s.ring = !controller;
    d->app = below; d->old = -1; d->weight = d->dx = d->dy = 0;
    for (y = 0; y < NBT_H; ++y) {
        uint32_t *const line = out + y * NBT_W;
        nbt_sub_below(d, edge, y, 0, 396, line);
        nbt_sub_over(d, &s, y, 336, 396, over);
        for (x = 336; x < 396; ++x) {
            const uint32_t a = over[x] & 255u;
            uint32_t r = 255u;
            for (c = 8; c < 32; c += 8) r |= ((over[x] >> c & 255u) * a + (line[x] >> c & 255u) * (255u - a)) / 255u << c;
            line[x] = r;
        }
        nbt_sub_line(d, &s, y, 396, NBT_W, line);
    }
}
int frame_sub_app(unsigned icon) { return nbt_sub_app(d, icon); }
