/* SH-4 (little endian, SH4A subset, FPU) interpreter core for the PC lab: runs the car's own binaries.
 * No MMU, interrupts, caches or timing. Python (vm.py) loads the ELF files and answers the library calls.
 * sh4_run returns when the code reaches a hook address, a breakpoint, the stop address, the limit or a fault. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef uint32_t u32;
typedef int32_t s32;
typedef struct {
    u32 r[16], fr[32], pc, pr, gbr, mach, macl, fpul, fpscr, t, q, m;
    uint64_t steps;
    u32 fault_addr, fault_kind;                 /* 1 bad address, 2 misaligned, 3 unknown instruction */
    u32 brk_skip;                               /* step over the breakpoint at this pc once */
} Cpu;
enum { R_STOP, R_HOOK, R_BREAK, R_FAULT, R_LIMIT };
#define HOOKS 0x7F000000u
#define STOP  0x7EFFFFF0u
#define PAGES (1u << 20)
static uint8_t *page[PAGES];
static uint8_t bp[PAGES];                       /* page has breakpoints */
static u32 bps[256]; static int nbp;

int sh4_map(u32 start, u32 size)
{
    uint8_t *p = calloc(1, size);
    u32 i;
    if (!p) return -1;
    for (i = 0; i < size >> 12; ++i) if (!page[(start >> 12) + i]) page[(start >> 12) + i] = p + (i << 12);
    return 0;
}
void sh4_break(u32 a, int on)
{
    int i;
    for (i = 0; i < nbp; ++i) if (bps[i] == a) { if (!on) bps[i] = bps[--nbp]; break; }
    if (on && i == nbp && nbp < 256) bps[nbp++] = a;
    memset(bp, 0, sizeof bp);
    for (i = 0; i < nbp; ++i) bp[bps[i] >> 12] = 1;
}
int sh4_get(u32 a, uint8_t *out, u32 n)
{
    while (n) { u32 k = 4096 - (a & 4095); if (k > n) k = n; if (!page[a >> 12]) return -1;
        memcpy(out, page[a >> 12] + (a & 4095), k); a += k; out += k; n -= k; }
    return 0;
}
int sh4_put(u32 a, const uint8_t *in, u32 n)
{
    while (n) { u32 k = 4096 - (a & 4095); if (k > n) k = n; if (!page[a >> 12]) return -1;
        memcpy(page[a >> 12] + (a & 4095), in, k); a += k; in += k; n -= k; }
    return 0;
}
int sh4_fill(u32 a, int v, u32 n)
{
    while (n) { u32 k = 4096 - (a & 4095); if (k > n) k = n; if (!page[a >> 12]) return -1;
        memset(page[a >> 12] + (a & 4095), v, k); a += k; n -= k; }
    return 0;
}

#define BAD(k, a) do { c->fault_kind = (k); c->fault_addr = (a); goto fault; } while (0)
/* Two pictures: the number of pixels with a byte that differs by more than tol; most = the largest difference. */
int sh4_differ(const uint8_t *a, const uint8_t *b, u32 n, int tol, int *most)
{
    int bad = 0;
    for (*most = 0; n--; a += 4, b += 4) {
        int k, w = 0;
        if (*(const u32 *)a == *(const u32 *)b) continue;
        for (k = 0; k < 4; ++k) { const int v = abs(a[k] - b[k]); if (v > w) w = v; }
        if (w > *most) *most = w;
        bad += w > tol;
    }
    return bad;
}
/* The graphics chip: a row of n pixels A, R, G, B over another. mode 1: colour = src * a * global + dst * (1 - a * global), 2: the alpha
 * plane, 3: both. As HmiMain uses it (0x8aee418); how the chip rounds is not known. */
int sh4_blend(u32 to, u32 from, u32 n, int mode, u32 global)
{
    for (; n--; to += 4, from += 4) {
        const uint8_t *const s = page[from >> 12] + (from & 4095);
        uint8_t *const d = page[to >> 12] + (to & 4095);
        const u32 a = global < 255 ? (s[0] * global + 127) / 255 : s[0];
        int k;
        if (mode & 4) {                 /* 0x602 on the colours: source as it is, target times 1 - alpha */
            for (k = 1; k < 4; ++k) { const u32 v = s[k] + d[k] * (255 - a) / 255; d[k] = (uint8_t)(v > 255 ? 255 : v); }
            continue;
        }
        if (!a) continue;
        if (mode & 1) for (k = 1; k < 4; ++k) d[k] = (uint8_t)((s[k] * a + d[k] * (255 - a)) / 255);
        if (mode & 2) d[0] = (uint8_t)(a + d[0] * (255 - a) / 255);
    }
    return 0;
}
/* A row of n pixels out of two rows of the source, fv 256ths of the way to the second one; from u on, step further each time (65536ths of a pixel), w pixels long. Transparent pixels
 * give their colour, too, as in a texture without premultiplied colours. */
int sh4_between(u32 to, u32 one, u32 two, int n, int u, int step, int w, int fv)
{
    for (; n--; to += 4, u += step) {
        const int c = u >> 16, a = c < 0 ? 0 : c >= w ? w - 1 : c, b = c + 1 < 0 ? 0 : c + 1 >= w ? w - 1 : c + 1, fu = (u >> 8) & 255;
        const u32 at[4] = {one + 4 * a, one + 4 * b, two + 4 * a, two + 4 * b};
        uint8_t *const d = page[to >> 12] + (to & 4095);
        int k;
        for (k = 0; k < 4; ++k) {
            #define T(i) (page[at[i] >> 12] + (at[i] & 4095))[k]
            d[k] = (uint8_t)(((T(0) * (256 - fu) + T(1) * fu) * (256 - fv) + (T(2) * (256 - fu) + T(3) * fu) * fv + 32768) >> 16);
            #undef T
        }
    }
    return 0;
}
#define PTR(a, n) ({ u32 a_ = (a); uint8_t *p_ = page[a_ >> 12]; if (!p_) BAD(1, a_); if (a_ & ((n) - 1)) BAD(2, a_); p_ + (a_ & 4095); })
#define L(a) (*(u32 *)PTR(a, 4))
#define W(a) (*(uint16_t *)PTR(a, 2))
#define B(a) (*(uint8_t *)PTR(a, 1))
static float i2f(u32 v) { float f; memcpy(&f, &v, 4); return f; }
static u32 f2i(float f) { u32 v; memcpy(&v, &f, 4); return v; }
static double dget(Cpu *c, int n) { uint64_t v = (uint64_t)c->fr[n] << 32 | c->fr[n + 1]; double d; memcpy(&d, &v, 8); return d; }
static void dput(Cpu *c, int n, double d) { uint64_t v; memcpy(&v, &d, 8); c->fr[n] = (u32)(v >> 32); c->fr[n + 1] = (u32)v; }
static u32 ftrc(double d) { return d != d ? 0x80000000u : d >= 2147483647.0 ? 0x7fffffffu : d <= -2147483648.0 ? 0x80000000u : (u32)(s32)d; }

int sh4_run(Cpu *c, uint64_t limit)
{
    u32 *r = c->r, *f = c->fr, slot_target = 0;
    int slot = 0;
    uint64_t end = c->steps + limit;
    for (;;) {
        u32 pc = c->pc, op, n, m, d;
        if (!slot) {
            if (pc >= STOP) return pc == STOP ? R_STOP : R_HOOK;
            if (bp[pc >> 12] && c->brk_skip != pc) { int i; for (i = 0; i < nbp; ++i) if (bps[i] == pc) return R_BREAK; }
            c->brk_skip = 0;
            if (c->steps >= end) return R_LIMIT;
        }
        ++c->steps;
        op = W(pc);
        n = op >> 8 & 15; m = op >> 4 & 15; d = op & 255;
        c->pc = pc + 2;
        if (slot) { slot = 0; c->pc = slot_target; }
#define GO(t) do { slot_target = (t); slot = 1; c->pc = pc + 2; } while (0)
        switch (op >> 12) {
        case 0xE: r[n] = (u32)(s32)(int8_t)d; break;
        case 7: r[n] += (u32)(s32)(int8_t)d; break;
        case 0xD: r[n] = L((pc & ~3u) + 4 + d * 4); break;
        case 9: r[n] = (u32)(s32)(int16_t)W(pc + 4 + d * 2); break;
        case 5: r[n] = L(r[m] + (op & 15) * 4); break;
        case 1: L(r[n] + (op & 15) * 4) = r[m]; break;
        case 0xA: case 0xB: { u32 t = pc + 4 + ((u32)((s32)(op << 20) >> 20)) * 2; if (op >> 12 == 0xB) c->pr = pc + 4; GO(t); break; }
        case 8:
            switch (n) {
            case 0: B(r[m] + (op & 15)) = (uint8_t)r[0]; break;
            case 1: W(r[m] + (op & 15) * 2) = (uint16_t)r[0]; break;
            case 4: r[0] = (u32)(s32)(int8_t)B(r[m] + (op & 15)); break;
            case 5: r[0] = (u32)(s32)(int16_t)W(r[m] + (op & 15) * 2); break;
            case 8: c->t = r[0] == (u32)(s32)(int8_t)d; break;
            case 9: if (c->t) c->pc = pc + 4 + (u32)(s32)(int8_t)d * 2; break;
            case 11: if (!c->t) c->pc = pc + 4 + (u32)(s32)(int8_t)d * 2; break;
            case 13: if (c->t) GO(pc + 4 + (u32)(s32)(int8_t)d * 2); break;     /* not taken: the slot runs as the next one */
            case 15: if (!c->t) GO(pc + 4 + (u32)(s32)(int8_t)d * 2); break;
            default: BAD(3, op);
            } break;
        case 0xC:
            switch (n) {
            case 7: r[0] = (pc & ~3u) + 4 + d * 4; break;
            case 8: c->t = !(r[0] & d); break;
            case 9: r[0] &= d; break;
            case 10: r[0] ^= d; break;
            case 11: r[0] |= d; break;
            case 0: B(c->gbr + d) = (uint8_t)r[0]; break;
            case 1: W(c->gbr + d * 2) = (uint16_t)r[0]; break;
            case 2: L(c->gbr + d * 4) = r[0]; break;
            case 4: r[0] = (u32)(s32)(int8_t)B(c->gbr + d); break;
            case 5: r[0] = (u32)(s32)(int16_t)W(c->gbr + d * 2); break;
            case 6: r[0] = L(c->gbr + d * 4); break;
            default: BAD(3, op);
            } break;
        case 6: {
            u32 v = r[m];
            switch (op & 15) {
            case 0: r[n] = (u32)(s32)(int8_t)B(v); break;
            case 1: r[n] = (u32)(s32)(int16_t)W(v); break;
            case 2: r[n] = L(v); break;
            case 3: r[n] = v; break;
            case 4: { u32 x = (u32)(s32)(int8_t)B(v); r[m] = v + 1; r[n] = x; break; }
            case 5: { u32 x = (u32)(s32)(int16_t)W(v); r[m] = v + 2; r[n] = x; break; }
            case 6: { u32 x = L(v); r[m] = v + 4; r[n] = x; break; }
            case 7: r[n] = ~v; break;
            case 8: r[n] = (v & 0xffff0000u) | (v & 255) << 8 | (v >> 8 & 255); break;
            case 9: r[n] = v << 16 | v >> 16; break;
            case 10: { u32 t = c->t; r[n] = 0u - v - t; c->t = v || t; break; }
            case 11: r[n] = 0u - v; break;
            case 12: r[n] = v & 255; break;
            case 13: r[n] = v & 65535; break;
            case 14: r[n] = (u32)(s32)(int8_t)v; break;
            case 15: r[n] = (u32)(s32)(int16_t)v; break;
            } break; }
        case 2:
            switch (op & 15) {
            case 0: B(r[n]) = (uint8_t)r[m]; break;
            case 1: W(r[n]) = (uint16_t)r[m]; break;
            case 2: L(r[n]) = r[m]; break;
            case 4: { u32 v = r[m]; B(r[n] - 1) = (uint8_t)v; r[n] -= 1; break; }
            case 5: { u32 v = r[m]; W(r[n] - 2) = (uint16_t)v; r[n] -= 2; break; }
            case 6: { u32 v = r[m]; L(r[n] - 4) = v; r[n] -= 4; break; }
            case 7: c->q = r[n] >> 31; c->m = r[m] >> 31; c->t = c->q ^ c->m; break;
            case 8: c->t = !(r[n] & r[m]); break;
            case 9: r[n] &= r[m]; break;
            case 10: r[n] ^= r[m]; break;
            case 11: r[n] |= r[m]; break;
            case 12: { u32 x = r[n] ^ r[m]; c->t = !(x & 255) || !(x & 0xff00) || !(x & 0xff0000) || !(x & 0xff000000u); break; }
            case 13: r[n] = r[m] << 16 | r[n] >> 16; break;
            case 14: c->macl = (r[n] & 65535) * (r[m] & 65535); break;
            case 15: c->macl = (u32)((s32)(int16_t)r[n] * (s32)(int16_t)r[m]); break;
            default: BAD(3, op);
            } break;
        case 3: {
            u32 a = r[n], b = r[m];
            switch (op & 15) {
            case 0: c->t = a == b; break;
            case 2: c->t = a >= b; break;
            case 3: c->t = (s32)a >= (s32)b; break;
            case 6: c->t = a > b; break;
            case 7: c->t = (s32)a > (s32)b; break;
            case 8: r[n] = a - b; break;
            case 12: r[n] = a + b; break;
            case 14: { uint64_t x = (uint64_t)a + b + c->t; r[n] = (u32)x; c->t = (u32)(x >> 32); break; }
            case 10: { u32 t = c->t; r[n] = a - b - t; c->t = (uint64_t)a < (uint64_t)b + t; break; }
            case 5: { uint64_t x = (uint64_t)a * b; c->mach = (u32)(x >> 32); c->macl = (u32)x; break; }
            case 13: { int64_t x = (int64_t)(s32)a * (s32)b; c->mach = (u32)((uint64_t)x >> 32); c->macl = (u32)x; break; }
            case 4: { u32 old = c->q, carry, x; c->q = a >> 31; a = a << 1 | c->t;
                if (old == c->m) { carry = a < b; x = a - b; } else { x = a + b; carry = x < a; }
                r[n] = x; c->q ^= c->m ^ carry; c->t = c->q == c->m; break; }
            case 15: { int64_t x = (int64_t)(s32)a + (s32)b; r[n] = (u32)x; c->t = x != (s32)x; break; }
            case 11: { int64_t x = (int64_t)(s32)a - (s32)b; r[n] = (u32)x; c->t = x != (s32)x; break; }
            default: BAD(3, op);
            } break; }
        case 4: {
            u32 v = r[n];
            if ((op & 14) == 12) {
                s32 k = (s32)r[m];
                if (k >= 0) r[n] = v << (k & 31);
                else if (op & 1) r[n] = (k & 31) ? v >> (32 - (k & 31)) : 0;
                else r[n] = (k & 31) ? (u32)((s32)v >> (32 - (k & 31))) : (u32)((s32)v >> 31);
                break;
            }
            switch (d) {
            case 0x0B: c->pr = pc + 4; GO(v); break;
            case 0x2B: GO(v); break;
            case 0x00: case 0x20: c->t = v >> 31; r[n] = v << 1; break;
            case 0x01: c->t = v & 1; r[n] = v >> 1; break;
            case 0x21: c->t = v & 1; r[n] = (u32)((s32)v >> 1); break;
            case 0x04: c->t = v >> 31; r[n] = v << 1 | c->t; break;
            case 0x05: c->t = v & 1; r[n] = v >> 1 | c->t << 31; break;
            case 0x24: { u32 t = c->t; c->t = v >> 31; r[n] = v << 1 | t; break; }
            case 0x25: { u32 t = c->t; c->t = v & 1; r[n] = v >> 1 | t << 31; break; }
            case 0x10: r[n] = v - 1; c->t = r[n] == 0; break;
            case 0x11: c->t = (s32)v >= 0; break;
            case 0x15: c->t = (s32)v > 0; break;
            case 0x08: r[n] = v << 2; break; case 0x18: r[n] = v << 8; break; case 0x28: r[n] = v << 16; break;
            case 0x09: r[n] = v >> 2; break; case 0x19: r[n] = v >> 8; break; case 0x29: r[n] = v >> 16; break;
            case 0x02: L(v - 4) = c->mach; r[n] = v - 4; break;
            case 0x12: L(v - 4) = c->macl; r[n] = v - 4; break;
            case 0x22: L(v - 4) = c->pr; r[n] = v - 4; break;
            case 0x13: L(v - 4) = c->gbr; r[n] = v - 4; break;
            case 0x52: L(v - 4) = c->fpul; r[n] = v - 4; break;
            case 0x62: L(v - 4) = c->fpscr; r[n] = v - 4; break;
            case 0x06: c->mach = L(v); r[n] = v + 4; break;
            case 0x16: c->macl = L(v); r[n] = v + 4; break;
            case 0x26: c->pr = L(v); r[n] = v + 4; break;
            case 0x17: c->gbr = L(v); r[n] = v + 4; break;
            case 0x56: c->fpul = L(v); r[n] = v + 4; break;
            case 0x66: c->fpscr = L(v); r[n] = v + 4; break;
            case 0x0A: c->mach = v; break; case 0x1A: c->macl = v; break; case 0x2A: c->pr = v; break;
            case 0x1E: c->gbr = v; break; case 0x5A: c->fpul = v; break; case 0x6A: c->fpscr = v; break;
            case 0x1B: { uint8_t x = B(v); c->t = x == 0; B(v) = x | 0x80; break; }
            case 0xA9: case 0xE9: { uint8_t b4[4]; if (sh4_get(v, b4, 4)) BAD(1, v); memcpy(&r[0], b4, 4); if (d == 0xE9) r[n] = v + 4; break; }
            default: BAD(3, op);
            } break; }
        case 0:
            if (op == 0x000B) { GO(c->pr); break; }
            if (op == 0x0009 || op == 0x00AB) break;
            if (op == 0x0008) { c->t = 0; break; }
            if (op == 0x0018) { c->t = 1; break; }
            if (op == 0x0019) { c->q = c->m = c->t = 0; break; }
            if (op == 0x0028) { c->mach = c->macl = 0; break; }
            switch (d) {
            case 0x03: { u32 t = pc + 4 + r[n]; c->pr = pc + 4; GO(t); goto done; }
            case 0x23: GO(pc + 4 + r[n]); goto done;
            case 0x83: case 0x93: case 0xA3: case 0xB3: case 0xE3: goto done;
            case 0xC3: L(r[n]) = r[0]; goto done;                               /* movca.l */
            case 0x29: r[n] = c->t; goto done;
            case 0x63: r[0] = L(r[n]); goto done;                               /* movli.l */
            case 0x73: L(r[n]) = r[0]; c->t = 1; goto done;                     /* movco.l */
            case 0x0A: r[n] = c->mach; goto done; case 0x1A: r[n] = c->macl; goto done; case 0x2A: r[n] = c->pr; goto done;
            case 0x5A: r[n] = c->fpul; goto done; case 0x6A: r[n] = c->fpscr; goto done; case 0x12: r[n] = c->gbr; goto done;
            }
            switch (op & 15) {
            case 4: B(r[n] + r[0]) = (uint8_t)r[m]; break;
            case 5: W(r[n] + r[0]) = (uint16_t)r[m]; break;
            case 6: L(r[n] + r[0]) = r[m]; break;
            case 7: c->macl = r[n] * r[m]; break;
            case 12: r[n] = (u32)(s32)(int8_t)B(r[m] + r[0]); break;
            case 13: r[n] = (u32)(s32)(int16_t)W(r[m] + r[0]); break;
            case 14: r[n] = L(r[m] + r[0]); break;
            case 15: { int64_t x = (int64_t)((uint64_t)c->mach << 32 | c->macl); s32 a = (s32)L(r[n]), b; r[n] += 4; b = (s32)L(r[m]); r[m] += 4;
                x += (int64_t)a * b; c->mach = (u32)((uint64_t)x >> 32); c->macl = (u32)x; break; }
            default: BAD(3, op);
            }
        done: break;
        case 0xF: {
            u32 lo = op & 15, wide = c->fpscr >> 20 & 1, dbl = c->fpscr >> 19 & 1;
            if (op == 0xF3FD) { c->fpscr ^= 1u << 20; break; }
            if (op == 0xF7FD) { c->fpscr ^= 1u << 19; break; }
            if (op == 0xFBFD) { u32 x[16]; memcpy(x, f, 64); memcpy(f, f + 16, 64); memcpy(f + 16, x, 64); break; }
#define FR(x) (((x) & 14) + ((x) & 1 ? 16 : 0))
            if (lo >= 6 && lo <= 12) {
                u32 a;
                if (lo == 12) { if (wide) { u32 s = FR(m), t = FR(n), x = f[s], y = f[s + 1]; f[t] = x; f[t + 1] = y; } else f[n] = f[m]; break; }
                a = lo == 6 ? r[0] + r[m] : lo == 7 ? r[0] + r[n] : lo == 8 || lo == 9 ? r[m] : lo == 10 ? r[n] : r[n] - (wide ? 8 : 4);
                if (lo == 6 || lo == 8 || lo == 9) {
                    if (wide) { u32 t = FR(n), x = L(a), y = L(a + 4); f[t] = x; f[t + 1] = y; } else f[n] = L(a);
                    if (lo == 9) r[m] = a + (wide ? 8 : 4);
                } else {
                    if (wide) { u32 s = FR(m); L(a) = f[s]; L(a + 4) = f[s + 1]; } else L(a) = f[m];
                    if (lo == 11) r[n] = a;
                }
                break;
            }
            if (lo == 13 && m == 0) { f[n] = c->fpul; break; }
            if (lo == 13 && m == 1) { c->fpul = f[n]; break; }
            if (dbl) {
                double x = dget(c, n & 14), y = dget(c, m & 14);
                n &= 14;
                switch (lo) {
                case 0: dput(c, n, x + y); break; case 1: dput(c, n, x - y); break;
                case 2: dput(c, n, x * y); break; case 3: dput(c, n, x / y); break;
                case 4: c->t = x == y; break; case 5: c->t = x > y; break;
                case 13: switch (m) {
                    case 2: dput(c, n, (double)(s32)c->fpul); break;
                    case 3: c->fpul = ftrc(x); break;
                    case 4: f[n] ^= 0x80000000u; break; case 5: f[n] &= 0x7fffffffu; break;
                    case 6: dput(c, n, sqrt(x)); break;
                    case 10: dput(c, n, i2f(c->fpul)); break; case 11: c->fpul = f2i((float)x); break;
                    default: BAD(3, op); } break;
                default: BAD(3, op);
                }
                break;
            }
            { float x = i2f(f[n]), y = i2f(f[m]);
              switch (lo) {
              case 0: f[n] = f2i(x + y); break; case 1: f[n] = f2i(x - y); break;
              case 2: f[n] = f2i(x * y); break; case 3: f[n] = f2i(x / y); break;
              case 4: c->t = x == y; break; case 5: c->t = x > y; break;
              case 14: f[n] = f2i((float)((double)i2f(f[0]) * y + x)); break;
              case 13: switch (m) {
                case 2: f[n] = f2i((float)(s32)c->fpul); break;
                case 3: c->fpul = ftrc(x); break;
                case 4: f[n] ^= 0x80000000u; break; case 5: f[n] &= 0x7fffffffu; break;
                case 6: f[n] = f2i(sqrtf(x)); break; case 7: f[n] = f2i(1.0f / sqrtf(x)); break;
                case 8: f[n] = 0; break; case 9: f[n] = 0x3f800000u; break;
                case 14: { int a = (n & 3) * 4, b = (n >> 2) * 4, i; float s = 0; for (i = 0; i < 4; ++i) s += i2f(f[a + i]) * i2f(f[b + i]); f[b + 3] = f2i(s); break; }
                case 15: if ((n & 3) == 1) { float v[4], o[4]; int b = (n >> 2) * 4, i, j; for (i = 0; i < 4; ++i) v[i] = i2f(f[b + i]);
                        for (i = 0; i < 4; ++i) { o[i] = 0; for (j = 0; j < 4; ++j) o[i] += i2f(f[16 + j * 4 + i]) * v[j]; }
                        for (i = 0; i < 4; ++i) f[b + i] = f2i(o[i]); }
                    else if (!(n & 1)) { double a = (c->fpul & 65535) * 2.0 * M_PI / 65536.0; f[n] = f2i((float)sin(a)); f[n + 1] = f2i((float)cos(a)); }
                    else BAD(3, op);
                    break;
                default: BAD(3, op); } break;
              default: BAD(3, op);
              } }
            break; }
        }
        continue;
fault:
        c->pc = pc;
        return R_FAULT;
    }
}
