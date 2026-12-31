/* PC test of nbt_draw.c: one frame of the menu as raw words.  host_draw PACK TEXTS ROW OLD MS X OUT
 * TEXTS: 9 x {u16 length, 40 x u16}. OLD < 0: no change. X: draw it in stripes of X pixels (0 = whole lines). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nbt_draw.h"

static void *load(const char *name, uint32_t *size)
{
    FILE *f = fopen(name, "rb");
    void *p;
    if (!f) exit(2);
    fseek(f, 0, SEEK_END); *size = (uint32_t)ftell(f); rewind(f);
    p = malloc(*size);
    if (!p || fread(p, 1, *size, f) != *size) exit(2);
    fclose(f);
    return p;
}
int main(int argc, char **argv)
{
    static NbtDraw d;
    static uint32_t line[NBT_W];
    static NbtRect r[NBT_RECTS + 3];
    uint32_t size, n;
    void *pack;
    uint16_t *texts;
    const uint16_t *t;
    int row, old, ms, step, k, y, x, bad = 0;
    long px = 0;
    FILE *f;
    if (argc != 8) return 2;
    pack = load(argv[1], &size); t = texts = (uint16_t *)load(argv[2], &n);
    row = atoi(argv[3]); old = atoi(argv[4]); ms = atoi(argv[5]); step = atoi(argv[6]);
    k = nbt_draw_open(&d, pack, size, nbt_draw_first(pack));
    if (k) { printf("open %d\n", k); return 1; }
    d.rows = 8;
    for (k = 0; k <= NBT_ROWS; ++k, t += 41) bad |= nbt_draw_text(&d, k, t + 1, t[0]);
    nbt_draw_focus(&d, row, row); d.app = row;
    if (old >= 0) nbt_draw_fade(&d, old, (unsigned)ms);
    f = fopen(argv[7], "wb");
    for (y = 0; y < NBT_H; ++y) {
        if (step) for (x = 0; x < NBT_W; x += step) nbt_draw_line(&d, y, x, x + step > NBT_W ? NBT_W : x + step, line);
        else nbt_draw_line(&d, y, 0, NBT_W, line);
        fwrite(line, 4, NBT_W, f);
    }
    fclose(f);
    if (old >= 0) {
        int most = 0;
        for (y = 0; y < 8; ++y) for (x = 0; x < y; ++x) {
            const int m = nbt_draw_fade_rects(&d, 1u << x | 1u << y, r, NBT_RECTS);
            long all = 0;
            if (m < 0) return 4;
            for (k = 0; k < m; ++k) all += (long)(r[k].x2 - r[k].x1) * (r[k].y2 - r[k].y1);
            fprintf(stderr, "change %d-%d: %d rectangles, %ld px\n", x, y, m, all);
            if (m > most) most = m;
        }
        if (nbt_draw_fade_rects(&d, 255, r, NBT_RECTS) < 0) return 4;
        n = (uint32_t)nbt_draw_fade_rects(&d, 1u << old | 1u << row, r, NBT_RECTS);
        n += (uint32_t)nbt_draw_focus_rects(&d, old, r + n, 3);
        for (k = 0; k < (int)n; ++k) { px += (long)(r[k].x2 - r[k].x1) * (r[k].y2 - r[k].y1); printf("%d %d %d %d\n", r[k].x1, r[k].y1, r[k].x2, r[k].y2); }
        printf("px %ld\n", px);
    }
    free(pack); free(texts);
    return bad ? 3 : 0;
}
