/*
 * The picture pack as nbt_zip.py packs it, in whole words: a word with the number of new words (bits 0-7), how many to repeat (8-15) and from how
 * far back (16-31); then the new words. A little larger than deflate, but hardly any work: while the CIC starts the CPU has next to no time for us
 * (deflate: 3.6 s with the CIC at rest, 11 to 39 s at its start).
 * The packed words lie at the end of the memory the pack is unpacked into. Checked by the sum of the pack.
 */
#ifndef NBT_UNPACK_H
#define NBT_UNPACK_H

#include <stdint.h>

static int unpack(uint32_t *to, uint32_t size, const uint32_t *from, uint32_t packed)     /* words */
{
    const uint32_t *const begin = to, *const end = to + size, *const last = from + packed;
    while (from < last) {
        const uint32_t w = *from++, far = w >> 16;
        uint32_t n = w & 255u, again = w >> 8 & 255u;
        if (n > (uint32_t)(last - from) || n + again > (uint32_t)(end - to)) return -1;
        for (; n; --n) *to++ = *from++;
        if (!again) continue;
        if (!far || far > (uint32_t)(to - begin) || to + again > from) return -2;       /* the last: over what is not read yet */
        for (; again; --again, ++to) *to = *(to - far);
    }
    return to == end ? 0 : -3;
}

#endif
