/*
 * The page that goes behind, or comes back from there: NBT's movement of the panel in the depth (nbt_as_scene.ssf, track anim_panel_001;
 * docs/spec/design.md D6). In front, state 0x100D: x -310, flat. Behind, state 0x1004: x -350, 120 further away, turned by 27 degrees.
 *   forward  300 -> 310 after 19 of 29 frames, 60 fps; its contents 1 -> 0 in 500 ms (contentAlpha)
 *   back     320 -> 330 after 30 of 40 frames, 60 fps; its contents 0 -> 1 in 167 ms
 * "Half sine out" runs over all frames with the delay. The camera is 1600 away in front of (640, 240): one column of the screen shows one
 * column of the page, higher or lower. The chip copies strips of the page, each at one height.
 * The first list of an application goes to the left instead and stays in sight (selectiontable3d, 0x100D -> 0x100C): frames 1120 -> 1130 after
 * 20 of 30 at 60 fps, half sine out, from x -640 (x 0 of the screen: the CIC has it there, too) to -710.5, 223.9 further away, 56 degrees;
 * back 1100 -> 1110, the same.
 * Beside a split screen NBT's page is "wide", 0x200D: x -600, which is the CIC's 40, and goes behind to 0x2004: -664, as far and as much turned.
 * What comes when an application opens swings in from the left (state 0x100 -> 0x100D), here as behind or u below 0:
 *   the main menu   4100 -> 4140 after 24 of 64 frames, 72 fps, half sine out; -310 again at the end
 *   the first list  3200 -> 3230 after 24 of 54 frames; u above 1: at the left at once (0x100 -> 0x100C), 3000 -> 3030 after 36 of 66, 66 fps
 *   either beside a split screen (0x100 -> 0x200D)   3100 -> 3130 after 24 of 54 frames, 72 fps: as the first list, to -600
 * It is seen from 500 ms on (contentAlpha 0 -> 1 at frames 15 to 18 of 30 a second, PanelObjectFade at 15 to 28).
 */
#include "nbt_cic.h"
#include "nbt_core.h"
#include "nbt_int.h"

enum { FORWARD_MS = 483, FORWARD_FRAMES = 29, FORWARD_WAIT = 19, GONE_MS = 500,
       BACK_MS = 667, BACK_FRAMES = 40, BACK_WAIT = 30, COME_MS = 300, THERE_MS = 467,
       /* In NBT the page that goes slides away until 500 ms, and the contents of this one come from 667 to 833. The CIC's page is gone after
        * 300 ms: they come as fast, but then, or the screen would be empty for so long. */
       LEFT_MS = 500, LEFT_FRAMES = 30, LEFT_WAIT = 20,
       STRIP = 16, FLAT_X = 330, CARD_X = 396, CARD_Y = 269 };

static float sine(float x)                              /* 0..3.1 */
{
    if (x > 1.5707963f) x = 3.1415927f - x;
    {
    const float q = x * x;
    return x * (1.0f - q / 6.0f * (1.0f - q / 20.0f * (1.0f - q / 42.0f)));
    }
}
static float cosine(float x) { return x > 1.0f ? (x > 1.5707963f ? -sine(x - 1.5707963f) : sine(1.5707963f - x)) : 1.0f - x * x / 2.0f * (1.0f - x * x / 12.0f * (1.0f - x * x / 30.0f)); }
static float ease(int ms, int whole) { return ms >= whole ? 1.0f : ms <= 0 ? 0.0f : sine(1.5707963f * (float)ms / (float)whole); }
float tilt_ease(int ms, int whole) { return ease(ms, whole); }

/* Where the page is after so many ms: how far behind, and how much of its contents is seen (0..256). 0 = it has arrived. */
int tilt_at(int back, int ms, float *behind, int *contents)
{
    const float f = back ? ease(ms, BACK_MS) * BACK_FRAMES - BACK_WAIT : ease(ms, FORWARD_MS) * FORWARD_FRAMES - FORWARD_WAIT;
    const float u = f <= 0.0f ? 0.0f : f >= 10.0f ? 1.0f : f / 10.0f;
    *behind = back ? 1.0f - u : u;
    if (back) *contents = ms <= COME_MS ? 0 : ms >= THERE_MS ? 256 : (ms - COME_MS) * 256 / (THERE_MS - COME_MS);
    else *contents = ms >= GONE_MS ? 0 : 256 - ms * 256 / GONE_MS;
    return ms < (back ? BACK_MS : GONE_MS);
}

typedef struct { float sine, cosine, x, far; } Place;
/* anim_panel_001 at frames 4140, 4138, ... 4116 (tools/nbt_anim.py): x, how far away, degrees */
static const float SWING[][3] = {{-310.0f, 0.0f, 0.0f}, {-317.2f, 40.2f, 7.2f}, {-324.3f, 80.4f, 14.3f}, {-337.2f, 118.8f, 21.5f}, {-355.9f, 155.4f, 28.8f}, {-374.5f, 192.0f, 36.1f}, {-403.5f, 221.1f, 43.4f}, {-432.5f, 250.2f, 50.7f}, {-465.4f, 274.1f, 57.8f}, {-502.1f, 292.9f, 64.9f}, {-538.8f, 311.7f, 72.0f}, {-579.4f, 318.1f, 79.2f}, {-620.0f, 324.5f, 86.3f}};
static int beside, low_at, up_at;
void tilt_beside(int low, int up, int split) { beside = split; low_at = low; up_at = up; }
static void place(float behind, Place *p)
{
    float a = behind * 27.0f * 0.017453293f;
    if (behind < 0.0f && beside) {
        a = behind * -135.0f * 0.017453293f;
        p->sine = sine(a); p->cosine = cosine(a); p->x = -600.0f + 309.5f * behind; p->far = 1600.0f - 189.1f * behind;
        return;
    }
    if (behind < 0.0f) {
        const float at = -behind * 20.0f;               /* 1 = 40 frames */
        const int most = (int)(sizeof SWING / sizeof *SWING) - 2, k = (int)at < most ? (int)at : most;
        const float f = at - (float)k > 1.0f ? 1.0f : at - (float)k;
        const float *const m = SWING[k], *const n = SWING[k + 1];
        a = (m[2] + (n[2] - m[2]) * f) * 0.017453293f;
        p->sine = sine(a); p->cosine = cosine(a); p->x = m[0] + (n[0] - m[0]) * f; p->far = 1600.0f + m[1] + (n[1] - m[1]) * f;
        return;
    }
    p->sine = sine(a); p->cosine = cosine(a);
    p->x = (float)(low_at - 310) + (beside && low_at == up_at ? -64.0f : (float)(up_at - low_at - 40)) * behind; p->far = 1600.0f + 120.0f * behind;
}
static void left_place(float u, Place *p)
{
    const float v = u < 0.0f ? -u : u > 1.0f ? u - 1.0f : u, a = (u < 0.0f ? v * 135.0f : u > 1.0f ? 56.0f + v * 79.0f : v * 56.0f) * 0.017453293f;
    p->sine = sine(a); p->cosine = cosine(a);
    if (u > 1.0f) { p->x = -710.5f - 199.0f * v; p->far = 1823.9f - 34.8f * v; return; }
    p->x = -640.0f - (u < 0.0f ? 269.5f : 70.5f) * v; p->far = 1600.0f + (u < 0.0f ? 189.1f : 223.9f) * v;
}
/* the way in: 0 the main menu, 1 the first list, or either beside a split screen: -1 far away .. 0 there; 2 it is at the left at once: 2 .. 1. The result: it still moves */
int swing_at(int what, int ms, float *u)
{
    static const struct { int frames, wait, fps; } TRACK[3] = {{64, 24, 72}, {54, 24, 72}, {66, 36, 66}};
    const int frames = TRACK[what].frames, wait = TRACK[what].wait, whole = frames * 1000 / TRACK[what].fps;
    const float f = (ease(ms, whole) * (float)frames - (float)wait) / (float)(frames - wait), to = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
    *u = what == 2 ? 2.0f - to : to - 1.0f;
    return ms < whole;
}
int left_at(int back, int ms, float *u)                 /* 0 = it has arrived */
{
    const float f = (ease(ms, LEFT_MS) * LEFT_FRAMES - LEFT_WAIT) / (LEFT_FRAMES - LEFT_WAIT), to = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
    *u = back ? 1.0f - to : to;
    return ms < LEFT_MS;
}
/* the column of the flat page that column x of the screen shows, and its zoom */
static float column(const Place *p, int x, float *zoom)
{
    const float t = (float)(x - 640) / 1600.0f, at = (t * p->far - p->x) / (p->cosine - t * p->sine);
    *zoom = 1600.0f / (p->far + at * p->sine);
    return at + (float)FLAT_X;
}
static int seen_at(const Place *p, int x)               /* where column x of the flat page is seen */
{
    float at = (float)(x - FLAT_X);
    at = 1600.0f * (p->x + at * p->cosine) / (p->far + at * p->sine) + 640.0f;
    return (int)(at < 0.0f ? at - 0.5f : at + 0.5f);
}
int tilt_x(float behind, int x) { Place p; place(behind, &p); return seen_at(&p, x); }
void tilt_around(int left, float u, int x1, int x2, NbtRect r[4])
{
    Place p;
    float zoom, other;
    int from, to, i;
    if (left) left_place(u, &p); else place(u, &p);
    from = seen_at(&p, x1) + 1; to = seen_at(&p, x2) - 1;
    if (from < 0) from = 0;
    if (from > NBT_W) from = NBT_W;
    if (to > NBT_W) to = NBT_W;
    if (to < from) to = from;
    column(&p, from, &zoom); column(&p, to, &other);
    if (other < zoom) zoom = other;
    for (i = 0; i < 4; ++i) { r[i].x1 = from; r[i].x2 = to; r[i].y1 = 0; r[i].y2 = NBT_H; }
    r[0].x1 = 0; r[0].x2 = from; r[1].x1 = to; r[1].x2 = NBT_W;
    r[2].y2 = zoom < 1.0f ? (int)(NBT_H / 2 * (1.0f - zoom)) + 1 : 0; r[3].y1 = NBT_H - r[2].y2;
}

/* One strip of the ends of a panel, columns a..b-1 of their sheet: curved_panel is 645 high, NBT_H of it on the page itself, and fades out there. */
static int strip_ends(const Sheet *ends, int how, int weight, int a, int b, int x, int to, int half)
{
    const int out = half * 645 / NBT_H, seen = out < NBT_H / 2 ? out : NBT_H / 2, rows = out > half ? (seen - half) * NBT_ENDS / (out - half) : 0;
    if (rows <= 0) return 0;
    return chip_scale(ends, how, weight, a, NBT_ENDS - rows, b, NBT_ENDS, x, NBT_H / 2 - seen, to, NBT_H / 2 - half) |
           chip_scale(ends, how, weight, a, NBT_ENDS, b, NBT_ENDS + rows, x, NBT_H / 2 + half, to, NBT_H / 2 + seen);
}
/* From column x to end as large as it is. On its own: inside strips() gcc 3.3.5 keeps the zoom at the end over the loop, and it was another number after the first copies */
static int __attribute__((noinline)) is_flat(const Place *p, int x, int end)
{
    float a, b;
    column(p, x, &a); column(p, end, &b);
    return a > 0.998f && a < 1.002f && b > 0.998f && b < 1.002f;             /* less than half a line off at the top and the bottom */
}
/* Columns x1..x2-1 of the flat page, which lie from column from_x of the sheet on, one of every so many, inside clip; in strips that wide. Without a sheet the ends alone.
 * Not 0: the chip does not do it; -1: the sheet is gone. */
static int strips(const Place *p, const Sheet *s, const Sheet *ends, int how, int weight, const NbtRect *clip, int x1, int x2, int from_x, int every, int wide)
{
    const int end = seen_at(p, x2);
    float zoom, next_zoom;
    int x = seen_at(p, x1), at = x1, bad = 0;
    if (weight <= 0) return 0;
    if (x < 0) { at = (int)(column(p, 0, &zoom) + 0.5f); if (at < x1) at = x1; x = 0; }
    column(p, x, &zoom);
    if (is_flat(p, x, end)) wide = NBT_W;               /* in one piece */
    chip_clip(clip);
    while (x < end && x < clip->x2 && !bad) {
        const int to = x + wide < end ? x + wide : end;
        int next = to == end ? x2 : (int)(column(p, to, &next_zoom) + 0.5f), half;
        if (to == end) column(p, end, &next_zoom);
        if (next > x2) next = x2;
        half = (int)(120.0f * (zoom + next_zoom) + 0.5f);
        if (next > at && to > clip->x1) {
            const int a = from_x + (at - x1) / every, b = from_x + (next - x1 + every - 1) / every;
            if (s) bad = chip_scale(s, how, weight, a, 0, b, NBT_H, x, NBT_H / 2 - half, to, NBT_H / 2 + half);
            if (ends && !bad) bad = strip_ends(ends, how, weight, a, b, x, to, half);
        }
        if (next > at) at = next;
        x = to; zoom = next_zoom;
    }
    chip_begin();
    return bad;
}
int tilt_paint(const Sheet *s, int how, int weight, const NbtRect *clip, float behind, int x1, int x2, int from_x)
{
    Place p;
    place(behind, &p);
    return strips(&p, s, 0, how, weight, clip, x1, x2, from_x, 1, STRIP);
}
int tilt_strips(const Sheet *s, const Sheet *ends /* or 0 */, int how, int weight, const NbtRect *clip, float behind, int x1, int x2, int from_x, int every, int wide)
{
    Place p;
    place(behind, &p);
    return strips(&p, s, ends, how, weight, clip, x1, x2, from_x, every, wide);
}
int left_strips(const Sheet *s, const Sheet *ends /* or 0 */, int how, int weight, const NbtRect *clip, float u, int x1, int x2, int from_x, int every, int wide)
{
    Place p;
    left_place(u, &p);
    return strips(&p, s, ends, how, weight, clip, x1, x2, from_x, every, wide);
}
/* A part of a page, x1..x2-1, y1..y2-1 of the flat one; (fx, fy) in the sheet belongs to its corner. */
int card_box(const Sheet *s, int how, int weight, const NbtRect *clip, int left, float u, int x1, int y1, int x2, int y2, int fx, int fy)
{
    Place p;
    float zoom, next_zoom;
    int x, end, at = x1, bad = 0, wide = STRIP;
    if (weight <= 0) return 0;
    if (u == 0.0f) {
        const int dx = left ? -FLAT_X : low_at;
        return chip_copy(s, how, weight, clip, x1 + dx, y1, x2 + dx, y2, fx, fy);
    }
    if (left) left_place(u, &p); else place(u, &p);
    x = seen_at(&p, x1); end = seen_at(&p, x2);
    if (x < 0) { at = (int)(column(&p, 0, &zoom) + 0.5f); if (at < x1) at = x1; x = 0; }
    column(&p, x, &zoom);
    if (is_flat(&p, x, end)) wide = NBT_W;
    chip_clip(clip);
    while (x < end && x < clip->x2 && !bad) {
        const int to = x + wide < end ? x + wide : end;
        int next = (int)(column(&p, to, &next_zoom) + 0.5f);
        const float z = 0.5f * (zoom + next_zoom);
        if (to == end || next > x2) next = x2;
        if (next > at && to > clip->x1)
            bad = chip_scale(s, how, weight, fx + at - x1, fy, fx + next - x1, fy + y2 - y1, x, (int)(NBT_H / 2 + 0.5f + (float)(y1 - NBT_H / 2) * z), to, (int)(NBT_H / 2 + 0.5f + (float)(y2 - NBT_H / 2) * z));
        if (next > at) at = next;
        x = to; zoom = next_zoom;
    }
    chip_begin();
    return bad;
}
/* What hangs on a page at the place of its controller (root_controller.panel): the square of that half size around (fx, fy) in the sheet. */
int card_paint(const Sheet *s, int how, int weight, const NbtRect *clip, int left, float u, int half, float scale, int fx, int fy)
{
    Place p;
    float zoom;
    int size;
    if (scale == 1.0f) return card_box(s, how, weight, clip, left, u, CARD_X - half, CARD_Y - half, CARD_X + half, CARD_Y + half, fx - half, fy - half);
    if (weight <= 0) return 0;
    if (left) left_place(u, &p); else place(u, &p);     /* in one piece: it is small, and changes its size anyway */
    size = (int)((float)half * scale + 0.5f);
    {
        const int x1 = seen_at(&p, CARD_X - size), x2 = seen_at(&p, CARD_X + size), at = seen_at(&p, CARD_X);
        int y, h, bad;
        if (x2 <= x1) return 0;
        column(&p, at, &zoom);
        y = (int)(NBT_H / 2 + 0.5f + (float)(CARD_Y - NBT_H / 2) * zoom); h = (int)((float)size * zoom + 0.5f);
        chip_clip(clip);
        bad = chip_scale(s, how, weight, fx - half, fy - half, fx + half, fy + half, x1, y - h, x2, y + h);
        chip_begin();
        return bad;
    }
}
