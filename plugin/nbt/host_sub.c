/* PC test of the submenu part of nbt_draw.c.  host_sub PACK OUT { APP ROW WIDTH CONTROLLER }...
 * OUT: for each, the picture on NBT's background as raw words: left of x 396 the panel alone over what lies below (as the chip
 * does it), right of it the finished picture (as nbt_panel.c copies it). Then all pills, and the panel of the first list at the left. */
#include <stdio.h>
#include <stdlib.h>
#include "nbt_draw.h"

int main(int argc, char **argv)
{
    static NbtDraw d;
    static uint32_t line[NBT_W], over[NBT_W];
    uint32_t size, *pack;
    int k, y, x, c;
    FILE *f = fopen(argv[1], "rb"), *o = fopen(argv[2], "wb");
    if (!f || !o) return 2;
    fseek(f, 0, SEEK_END); size = (uint32_t)ftell(f); rewind(f);
    pack = (uint32_t *)malloc(size);
    if (!pack || fread(pack, 1, size, f) != size || (k = nbt_draw_open(&d, pack, size, nbt_draw_first(pack))) != 0) return 1;
    for (k = 3; k + 3 < argc; k += 4) {
        NbtSub s = {atoi(argv[k]), atoi(argv[k + 1]), atoi(argv[k + 2]), atoi(argv[k + 3]), 3, 1, 0, 0, 0, 0, 0, 0};
        d.app = s.app;
        for (y = 0; y < NBT_H; ++y) {
            nbt_sub_below(&d, 1, y, 0, 396, line);
            nbt_sub_over(&d, &s, y, 320, 396, over);
            for (x = 320; x < 396; ++x) {
                const uint32_t a = over[x] & 255u;
                uint32_t r = 255u;
                for (c = 8; c < 32; c += 8) r |= ((over[x] >> c & 255u) * a + (line[x] >> c & 255u) * (255u - a)) / 255u << c;
                line[x] = r;
            }
            for (x = 396; x < NBT_W; x += 100) nbt_sub_line(&d, &s, y, x, x + 100 > NBT_W ? NBT_W : x + 100, line);
            fwrite(line, 4, NBT_W, o);
        }
    }
    for (k = 0; k <= 2 * NBT_APPS; ++k) for (y = 0; y < NBT_PILL; ++y) { nbt_left_pill_line(&d, k < 2 * NBT_APPS ? k : NBT_PILL_MENU, y, line); fwrite(line, 4, NBT_PILL, o); }
    for (y = 0; y < NBT_H; ++y) { nbt_left_line(&d, y, line); fwrite(line, 4, NBT_FINE_W, o); }
    printf("%d %d %08x\n", nbt_sub_app(&d, 0x1000de91u), nbt_sub_app(&d, 0x1000de8bu), (unsigned)nbt_sub_colour(&d, 3));
    fclose(f); fclose(o); free(pack);
    return 0;
}
