/*
 * What the CPU has drawn once is kept in its own memory: the pictures in the video memory take turns, and the car needs 9 ns for an instruction (docs/CIC_HMI.md).
 * A piece is found again by what it was drawn from. All of it on the HMI thread.
 */
#include <stdlib.h>
#include <string.h>
#include "nbt_int.h"

enum { PIECES = 192, KEPT_MAX = 16 << 20 };
static struct { u32 key[KEPT_KEY]; u32 *pixels; size_t size; u32 used; } piece[PIECES];
static size_t all;
static u32 clock_;

/* w x h pixels for this key: *there = they are as they were left; else draw them. 0 = no memory */
u32 *kept(const u32 key[KEPT_KEY], int w, int h, int *there)
{
    const size_t size = (size_t)w * (size_t)h * 4u;
    int i, k = -1;
    *there = 0;
    for (i = 0; i < PIECES; ++i) if (piece[i].pixels && piece[i].size == size && !memcmp(piece[i].key, key, sizeof piece[i].key)) {
        piece[i].used = ++clock_; *there = 1;
        return piece[i].pixels;
    }
    for (;;) {                                          /* a free place, and not too much; else the one that was not needed for the longest time */
        int old = -1;
        k = -1;
        for (i = 0; i < PIECES; ++i) if (!piece[i].pixels) k = i; else if (old < 0 || piece[i].used < piece[old].used) old = i;
        if (k >= 0 && (all + size <= KEPT_MAX || old < 0)) break;
        if (old < 0) return 0;
        free(piece[old].pixels); all -= piece[old].size; piece[old].pixels = 0;
    }
    piece[k].pixels = (u32 *)malloc(size);
    if (!piece[k].pixels) return 0;
    memcpy(piece[k].key, key, sizeof piece[k].key); piece[k].size = size; piece[k].used = ++clock_; all += size;
    return piece[k].pixels;
}
