/* a.bin b.bin (16-bit code words) -> lines "start end delta" (words of a): the same code, literals and jumps masked, at one shift. Grams of N words that both have once, longest rising sequence. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
typedef uint16_t u16; typedef uint64_t u64;
typedef struct { u64 h; uint32_t at; } G;
static u16 *get(const char *p, long *n) { FILE *f = fopen(p, "rb"); u16 *d; fseek(f, 0, SEEK_END); *n = ftell(f) / 2; rewind(f); d = malloc(*n * 2); if (fread(d, 2, *n, f) != (size_t)*n) exit(1); fclose(f); return d; }
static u16 mask(u16 w) { int h = w >> 12, b = w >> 8; if (h == 9 || h == 13 || b == 0xC7) return w & 0xFF00; if (h == 10 || h == 11) return w & 0xF000; return w; }
static int cmp(const void *a, const void *b) { const G *x = a, *y = b; return x->h < y->h ? -1 : x->h > y->h ? 1 : x->at < y->at ? -1 : x->at > y->at; }
static G *grams(const u16 *d, long n, int N, long *m)
{
    G *g = malloc(sizeof *g * n); long i, k, o = 0; int j;
    for (i = 0; i + N <= n; ++i) { u64 h = 1469598103934665603ull; for (j = 0; j < N; ++j) h = (h ^ mask(d[i + j])) * 1099511628211ull; g[i].h = h ^ (h >> 29); g[i].at = (uint32_t)i; }
    n = i; qsort(g, n, sizeof *g, cmp);
    for (i = 0; i < n; i = k) { for (k = i + 1; k < n && g[k].h == g[i].h; ++k) { } if (k == i + 1) g[o++] = g[i]; }
    *m = o; return g;
}
typedef struct { uint32_t a, b; } P;
static int cp(const void *x, const void *y) { return ((const P *)x)->a < ((const P *)y)->a ? -1 : 1; }
int main(int c, char **v)
{
    long n, m, x, y, i, j, k = 0, len = 0; int N = atoi(v[3]); u16 *a = get(v[1], &n), *b = get(v[2], &m); G *g = grams(a, n, N, &x), *h = grams(b, m, N, &y);
    P *p = malloc(sizeof *p * (x < y ? x : y)); int *tail, *prev, *seq; long cover = 0, pieces = 0; (void)c;
    for (i = j = 0; i < x && j < y;) { if (g[i].h < h[j].h) ++i; else if (g[i].h > h[j].h) ++j; else { p[k].a = g[i++].at; p[k++].b = h[j++].at; } }
    qsort(p, k, sizeof *p, cp); tail = malloc(4 * (k + 1)); prev = malloc(4 * k); seq = malloc(4 * k);
    for (i = 0; i < k; ++i) { long lo = 0, hi = len; while (lo < hi) { long q = (lo + hi) / 2; if (p[tail[q]].b < p[i].b) lo = q + 1; else hi = q; } prev[i] = lo ? tail[lo - 1] : -1; tail[lo] = (int)i; if (lo == len) ++len; }
    for (i = tail[len - 1], j = len; i >= 0; i = prev[i]) seq[--j] = (int)i;
    for (i = 0; i < len; i = j) { long d = (long)p[seq[i]].b - p[seq[i]].a; for (j = i + 1; j < len && (long)p[seq[j]].b - p[seq[j]].a == d; ++j) { } printf("%u %u %ld\n", p[seq[i]].a, p[seq[j - 1]].a + N, d); cover += p[seq[j - 1]].a + N - p[seq[i]].a; ++pieces; }
    fprintf(stderr, "words %ld %ld, unique in both %ld, in order %ld, pieces %ld, covered %.1f%%\n", n, m, k, len, pieces, 100.0 * cover / n); return 0;
}
