/*
 * Raw deflate (RFC 1951) from a file straight into memory: the output is its own window. For the picture pack (nbt_zip.py): 28 MB are 9 in the
 * file, and the disk of the CIC takes longer than this. One stream at a time. Checked by the sum of the pack.
 */
#ifndef NBT_INFLATE_H
#define NBT_INFLATE_H

#include <stdint.h>
#include <string.h>
#include <unistd.h>

enum { ZIP_BLOCK = 65536, ZIP_FAST = 10, ZIP_BITS = 15 };
typedef struct { uint16_t fast[1 << ZIP_FAST], count[ZIP_BITS + 1], symbol[288]; } ZipCode;   /* fast: symbol << 4 | length, 0 = a longer one */
static struct {
    int fd, bad;
    uint32_t hold, bits, at, have, left;                /* left: what is still in the file */
    unsigned char block[ZIP_BLOCK];
    ZipCode lengths, distances;
} zip;

static void zip_block(void)
{
    const ssize_t n = zip.left ? read(zip.fd, zip.block, zip.left < ZIP_BLOCK ? zip.left : ZIP_BLOCK) : 0;
    zip.at = 0; zip.have = n > 0 ? (uint32_t)n : 0u;
    if (!zip.have) {                                    /* zeros behind the end: the last codes look ahead; more than that is an error */
        memset(zip.block, 0, 8);
        zip.have = 8;
        if (++zip.bad > 1) zip.bad = 100;
    } else zip.left -= zip.have;
}
static inline void zip_fill(void)                       /* 25 bits or more */
{
    while (zip.bits <= 24) {
        if (zip.at == zip.have) zip_block();
        zip.hold |= (uint32_t)zip.block[zip.at++] << zip.bits;
        zip.bits += 8;
    }
}
static inline uint32_t zip_get(unsigned n)              /* up to 16, after zip_fill */
{
    const uint32_t v = zip.hold & ((1u << n) - 1u);
    zip.hold >>= n; zip.bits -= n;
    return v;
}
static int zip_code(ZipCode *c, const unsigned char *length, int n)
{
    uint16_t first[ZIP_BITS + 2];
    int i, code = 0, left = 1, at[ZIP_BITS + 2];
    memset(c, 0, sizeof *c);
    for (i = 0; i < n; ++i) ++c->count[length[i]];
    c->count[0] = 0;
    for (i = 1, at[1] = 0; i <= ZIP_BITS; ++i) {
        left = left * 2 - c->count[i];
        if (left < 0) return -1;
        code = i > 1 ? (code + c->count[i - 1]) << 1 : 0;
        first[i] = (uint16_t)code;
        at[i + 1] = at[i] + c->count[i];
    }
    for (i = 0; i < n; ++i) if (length[i]) {
        const int l = length[i];
        uint32_t v = first[l]++, back = 0;
        int k;
        c->symbol[at[l]++] = (uint16_t)i;
        if (l > ZIP_FAST) continue;
        for (k = 0; k < l; ++k) back |= (v >> k & 1u) << (l - 1 - k);
        for (; back < 1u << ZIP_FAST; back += 1u << l) c->fast[back] = (uint16_t)(i << 4 | l);
    }
    return 0;
}
static inline int zip_symbol(const ZipCode *c)          /* after zip_fill */
{
    const unsigned f = c->fast[zip.hold & ((1u << ZIP_FAST) - 1u)];
    int code = 0, first = 0, index = 0, l;
    uint32_t v = zip.hold;
    if (f) { zip.hold >>= f & 15u; zip.bits -= f & 15u; return (int)(f >> 4); }
    for (l = 1; l <= ZIP_BITS; ++l, v >>= 1) {
        const int count = c->count[l];
        code |= (int)(v & 1u);
        if (code - count < first) { zip.hold >>= l; zip.bits -= (uint32_t)l; return c->symbol[index + code - first]; }
        index += count; first = (first + count) << 1; code <<= 1;
    }
    return -1;
}
static int zip_tables(void)
{
    static const unsigned char ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    unsigned char length[320];
    int lengths, distances, codes, i = 0;
    zip_fill();
    lengths = (int)zip_get(5) + 257; distances = (int)zip_get(5) + 1; codes = (int)zip_get(4) + 4;
    if (lengths > 286 || distances > 30) return -1;
    memset(length, 0, sizeof length);
    for (; i < codes; ++i) { zip_fill(); length[ORDER[i]] = (unsigned char)zip_get(3); }
    if (zip_code(&zip.lengths, length, 19)) return -1;
    for (i = 0; i < lengths + distances;) {
        int s, n, what = 0;
        zip_fill();
        s = zip_symbol(&zip.lengths);
        if (s < 0) return -1;
        if (s < 16) { length[i++] = (unsigned char)s; continue; }
        if (s == 16) { if (!i) return -1; what = length[i - 1]; n = 3 + (int)zip_get(2); }
        else n = s == 17 ? 3 + (int)zip_get(3) : 11 + (int)zip_get(7);
        if (i + n > lengths + distances) return -1;
        while (n--) length[i++] = (unsigned char)what;
    }
    return zip_code(&zip.lengths, length, lengths) || zip_code(&zip.distances, length + lengths, distances) ? -1 : 0;
}
static int zip_fixed(void)
{
    unsigned char length[288];
    int i;
    for (i = 0; i < 288; ++i) length[i] = (unsigned char)(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
    if (zip_code(&zip.lengths, length, 288)) return -1;
    memset(length, 5, 30);
    return zip_code(&zip.distances, length, 30);
}
/* `packed` bytes of the file from here on -> exactly size bytes. 0 = good */
static int zip_read(int fd, uint32_t packed, unsigned char *out, uint32_t size)
{
    static const uint16_t LENGTH[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint16_t DISTANCE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    uint32_t to = 0;
    int last;
    memset(&zip, 0, sizeof zip);
    zip.fd = fd; zip.left = packed;
    do {
        uint32_t kind;
        zip_fill();
        last = (int)zip_get(1); kind = zip_get(2);
        if (kind == 0) {
            uint32_t n;
            zip_get(zip.bits & 7u);
            zip_fill();
            n = zip_get(16);
            zip_fill();
            if ((zip_get(16) ^ n) != 0xffffu || n > size - to) return -2;
            for (; n; --n) { zip_fill(); out[to++] = (unsigned char)zip_get(8); }
            continue;
        }
        if (kind == 3 || (kind == 1 ? zip_fixed() : zip_tables())) return -3;
        for (;;) {
            int s;
            uint32_t n, far;
            zip_fill();
            s = zip_symbol(&zip.lengths);
            if (s < 256) {
                if (s < 0 || to >= size) return -4;
                out[to++] = (unsigned char)s;
                continue;
            }
            if (s == 256) break;
            if ((s -= 257) > 28) return -5;
            n = LENGTH[s];
            if (s >= 8 && s < 28) { zip_fill(); n += zip_get((unsigned)(s - 4) >> 2); }
            zip_fill();
            s = zip_symbol(&zip.distances);
            if (s < 0 || s > 29) return -6;
            far = DISTANCE[s];
            if (s >= 4) { zip_fill(); far += zip_get((unsigned)(s - 2) >> 1); }
            if (far > to || n > size - to) return -7;
            if (!(far & 3u) && !(to & 3u)) {            /* most of it: whole pixels */
                uint32_t *p = (uint32_t *)(void *)(out + to);
                const uint32_t *q = (const uint32_t *)(const void *)(out + to - far);
                to += n;
                for (; n >= 4; n -= 4) *p++ = *q++;
                if (n) { unsigned char *b = (unsigned char *)p; const unsigned char *a = (const unsigned char *)q; while (n--) *b++ = *a++; }
            } else for (; n; --n, ++to) out[to] = out[to - far];
        }
        if (zip.bad > 1) return -8;
    } while (!last);
    return to == size ? 0 : -9;
}

#endif
