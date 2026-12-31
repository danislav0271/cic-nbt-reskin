/*
 * Pictures in the video memory ("sheets") and copies by the graphics chip (Fujitsu Carmine).
 *
 * What the driver does itself and what it leaves to the CPU (devg-carmine.so of the car, 2010/03/11):
 *   carmine_ctx_blit 0xc2e0: without alpha both pictures need the same format, any width. With alpha 0x10000 (pixel) or 0x50000 (pixel
 *     times a global one) the row of the source must be a power of two pixels long (0xc75c), or libffb does it pixel by pixel. The chip
 *     then draws the whole picture as a texture and clips it (0xb960), so pictures with alpha stay small.
 *   carmine_alloc_surface 0x144e0 rounds a row up to 64 bytes only: the width must be right when the picture is made (as HmiMain's 0x8aeecba).
 *   carmine_ctx_scaled_blit 0xc920: the same rule, and width and height both a power of two: the texture's place is divided by the surface's
 *     size, but its height goes to the chip rounded up (0xbea4..0xbece, 0xbff4..0xc040). It draws nothing but what is asked for. The last column
 *     and row of the source are its end there, not a part of it (seen in the command list), so we give it the ones after them.
 * What it costs (cars' logs, docs/CIC_HMI.md): a plain pixel 10 ns, one with alpha about 17, and one that is drawn and clipped away 4: a copy with alpha of a small
 *     part of a large picture is done as a scaled one of the same size (chip_copy).
 * How much there is: HmiMain has 20 MB of the chip's memory and no more, for all of its pictures (carmine-l6-7785-1280x480.conf in the car's
 * first IFS: "memzones: 3,34,20,...", "2: 20 MB BMW HMI"). When it is full, HmiMain throws away every picture it does not use, then all of
 * them, and loads them again, with every screen (0x8ae1d8a, 0x8ae22ec): 0.7.0 wanted 24 MB and the CIC stood still (PC lab, zone.py). So ours
 * are few, and HmiMain comes first: when it gets no picture three times in a row, it gets ours (hook_create).
 * Waiting: gf_draw_finish does it only between gf_draw_begin and gf_draw_end; outside it returns error 11 at once (libgf 0x9a40).
 * gf_alpha_t: u32 mode, 2 words place in the map, map, u8 at 16 the global alpha (libgf gf_context_set_alpha 0x7100, HmiMain 0x8aee22a).
 */
#include <string.h>
#include "nbt_cic.h"
#include "nbt_core.h"
#include "nbt_int.h"

static struct {
    int ready;
    int (*create)(void **surface, void *dev, int w, int h, unsigned format, const void *palette, unsigned flags);
    int (*release)(void *surface);
    int (*begin)(void *ctx);
    int (*end)(void *ctx);
    int (*set_clip)(void *ctx, int x1, int y1, int x2, int y2);
    int (*copy)(void *ctx, void *src, void *dst, int x1, int y1, int x2, int y2, int dx, int dy);
    int (*scaled)(void *ctx, void *src, void *dst, int x1, int y1, int x2, int y2, int dx1, int dy1, int dx2, int dy2);
    int (*alpha)(void *ctx, const u32 *a);
    int (*no_alpha)(void *ctx);
    int (*planes)(void *ctx, unsigned mask);
    int (*all_planes)(void *ctx);
    int (*finish)(void *ctx);
    int (*filter)(void *ctx, int kind); /* 0 = there is no such function */
    int (*attach)(void **surface, void *dev, unsigned sid);
    int (*zone)(void *dev, int zone);   /* 0 = there is no such function */
    struct { unsigned sid; void *surface; } screen[2];
    u32 bytes, far;                     /* far: so many of them are in the zone of the layer manager */
    int quiet;                          /* no pass runs: a step of ours on a timer */
    int refused;                        /* so often HmiMain got no picture, */
    u32 refused_at, said_at;            /* the last time then; and when the log had one of ours */
    NbtRect clip;                       /* chip_clip() */
    int hooked;
    u32 slot;                           /* the import slot as it was */
    int (*theirs)(void **surface, void *dev, int w, int h, unsigned format, const void *palette, unsigned flags);
} c;
typedef int (*Create)(void **surface, void *dev, int w, int h, unsigned format, const void *palette, unsigned flags);
enum { AGAIN_US = 1000000 };
/* gf_surface_create for HmiMain: it has thrown away what it can, and there is still no room. */
static int hook_create(void **surface, void *dev, int w, int h, unsigned format, const void *palette, unsigned flags)
{
    const int was = c.quiet;
    int rc = c.theirs(surface, dev, w, h, format, palette, flags), step, last;
    if (rc && now_us() - c.refused_at > AGAIN_US) c.refused = 0;
    /* It asks three times: after the first refusal the pictures go that its pass has not needed (0x8ae1c26), after the second one all of them. So with the second one it needs more than
     * there is, and ours that are not seen go; with the third one it all. */
    if (!rc || !c.bytes || ++c.refused < 2) { if (!rc) c.refused = 0; else c.refused_at = now_us(); return rc; }
    c.refused_at = now_us();
    say("no video memory for the CIC's %dx%d of kind %x, %u kB are ours", w, h, format, (unsigned)(c.bytes >> 10));
    if (c.far && c.refused == 2 && format != 8u) return rc;        /* what the first two steps give lies elsewhere */
    c.quiet = 1;                                        /* HmiMain has let go of the chip before it asked (0x8aeec5c) */
    last = c.refused == 2 && (format != 8u || w < 1024) ? 2 : 3;             /* for its font pictures it asks twice, and never again (0x8af9e30) */
    for (step = c.refused == 2 && !c.far ? 1 : 3; rc && step <= last; ++step) {
        give_back(step);
        rc = c.theirs(surface, dev, w, h, format, palette, flags);
    }
    c.quiet = was;
    if (!rc) c.refused = 0;
    return rc;
}
void chip_hook(int on)
{
    if (on && c.ready && !c.hooked && R32(CIC_IMPORT_CREATE) != (u32)hook_create) {
        c.slot = R32(CIC_IMPORT_CREATE);                /* bound already: to libgf, or to another plugin's */
        c.theirs = c.slot == CIC_IMPORT_CREATE_LAZY ? c.create : (Create)c.slot;
        R32(CIC_IMPORT_CREATE) = (u32)hook_create; c.hooked = 1;
    }
    if (!on && c.hooked && R32(CIC_IMPORT_CREATE) == (u32)hook_create) { R32(CIC_IMPORT_CREATE) = c.slot; c.hooked = 0; }
}

int chip_start(void *process)
{
    if (find(process, "gf_surface_create", &c.create) || find(process, "gf_surface_free", &c.release) || find(process, "gf_draw_begin", &c.begin) || find(process, "gf_draw_finish", &c.finish) ||
        find(process, "gf_draw_end", &c.end) || find(process, "gf_context_set_clipping", &c.set_clip) || find(process, "gf_draw_blit2", &c.copy) || find(process, "gf_draw_blitscaled", &c.scaled) ||
        find(process, "gf_context_set_alpha", &c.alpha) || find(process, "gf_context_disable_alpha", &c.no_alpha) ||
        find(process, "gf_context_set_planemask", &c.planes) || find(process, "gf_context_disable_planemask", &c.all_planes) ||
        find(process, "gf_surface_attach_by_sid", &c.attach)) return -1;
    if (find(process, "gf_dev_select_zone", &c.zone)) c.zone = 0;
    if (find(process, "gf_context_set_filter", &c.filter)) c.filter = 0;
    c.ready = 1;
    return 0;
}
static void *context(void) { return (void *)R32(idraw() + CIC_IDRAW_CONTEXT); }
/* Between pixels of the source instead of the nearest one, for copies that change the size: libgf 0x78a0 sets bit 11 of the context's flags (1 takes it away, 2 and 3 set it), which only
 * carmine_ctx_scaled_blit reads (0xca1a): 16 in its texture's word, what carmine_3d_tex_config writes for GL_LINEAR (0x190a0). The context is HmiMain's: always off again. */
void chip_smooth(int on) { if (c.filter) c.filter(context(), on ? 2 : 1); }

int chip_quiet(int yes) { const int was = c.quiet; c.quiet = yes; return was; }
/* Until the chip has drawn all it was told: before the CPU writes where it may still read. */
void chip_wait(void)
{
    void *const ctx = context();
    step_now = "wait for the chip";
    if (c.quiet && c.begin(ctx) != 0) return;           /* never seen: the HMI has no context */
    c.finish(ctx);
    if (c.quiet) c.end(ctx);
}
/* Pictures come from io-display and go back to it. Inside of gf_draw_begin we hold a lock that all processes share, and io-display would wait for it
 * for ever, and we for io-display (0.9.1 did). So a pass lets go of the chip for that, as HmiMain does before it makes a picture (0x8aeec5c). */
static void let_go(void) { if (!c.quiet) c.end(context()); }
static void take_back(void) { if (!c.quiet) c.begin(context()); }
void chip_pause(int yes) { if (c.ready) { if (yes) let_go(); else take_back(); } }
/* alpha: the picture has transparent pixels. */
/* The large ones, and with them all that a movement needs, go where memory lies idle: HmiMain has its own for its pictures and fonts, and neither has to give way to the other.
 * With them 8 MB are left there, 2 with M Info open; the layer manager has taken its own at the start. */
enum { FAR_LEAST = 512 << 10, FAR_MOST = 13824 << 10 };
static int create_far(Sheet *s, void *dev, int w, int h)
{
    const u32 size = (u32)(w * h * 4);
    int rc;
    if (!c.zone || size < FAR_LEAST || c.far + size > FAR_MOST || R32((u32)dev + CIC_GF_ZONE) != CIC_ZONE_HMI) return -1;
    if (c.zone(dev, CIC_ZONE_LAYERS) != 0) { c.zone = 0; return -1; }
    rc = c.create(&s->surface, dev, w, h, GF_BGRA8888, 0, 2);
    c.zone(dev, CIC_ZONE_HMI);
    if (rc) s->surface = 0;
    s->far = s->surface != 0;
    return rc;
}
int chip_sheet(Sheet *s, int w, int h, int alpha)
{
    void *dev;
    int rc;
    step_now = "a new picture";
    if (!c.ready) return -1;
    if (s->surface) return 0;
    dev = (void *)R32(idraw() + CIC_IDRAW_DEVICE);
    let_go();
    rc = create_far(s, dev, w, h);
    if (!s->surface) rc = c.create(&s->surface, dev, w, h, GF_BGRA8888, 0, 2);
    if (rc || !s->surface) {
        if (!c.said_at || now_us() - c.said_at > 60000000u) say("no video memory for %dx%d, error %d, %u kB are ours", w, h, rc, (unsigned)(c.bytes >> 10));
        c.said_at = now_or_1(); s->surface = 0;
    }
    take_back();
    if (!s->surface) return -1;
    if (surface_look(s->surface, &s->b, w, h) != 0 || (alpha && (s->b.stride & (s->b.stride - 1)))) {
        say("a picture of %dx%d has rows of %u bytes", w, h, s->b.stride);
        chip_drop(s);
        return -1;
    }
    s->w = w; s->h = h;
    c.bytes += (u32)s->b.size;
    if (s->far) c.far += (u32)s->b.size;
    return 0;
}
void chip_drop(Sheet *s)
{
    if (s->surface) {
        chip_wait();                                    /* it may still copy from there */
        let_go();
        c.release(s->surface);
        take_back();
        if (s->w) { c.bytes -= (u32)s->b.size; if (s->far) c.far -= (u32)s->b.size; }
    }
    if (s->b.line) view_end(s->b.line, s->b.size);
    memset(s, 0, sizeof *s);
}
u32 chip_bytes(void) { return c.bytes; }
u32 chip_far(void) { return c.far; }
/* The driver refused something. Once may happen: what is missing is painted again. 1 = the third time within 10 s: it does not do it. */
int chip_fails(void)
{
    static u32 at;
    static int n;
    const u32 now = now_us();
    if (now - at > 10000000u) n = 0;
    at = now;
    return ++n >= 3;
}

/* The next piece of so many pixels that are left, from pixel `at` of `all`: a power of two. After the first one it may be larger than what is left, and is cut */
static int piece(int left, int at, int all, int first)
{
    int size = 1;
    while (size * 2 <= left) size *= 2;
    return !first && size < left && at + size * 2 <= all ? size * 2 : size;
}
/* w x h pixels of the sheet from (fx, fy) on to (x, y), one to one. The chip makes a textured rectangle of it and divides by its sides: with one of 308 lines it took a line twice, and one row of
 * the main menu was a pixel higher whenever the row with the focus made such a piece (car, 0.9.2 to 0.11.1; owner's frames of 2026-12-25). Sides that are powers of two divide exactly;
 * HmiMain's own copies have no others (carmine_ctx_blit draws the whole picture). Two pieces each way, more at the end of a sheet. */
static int pieces(void *ctx, const Sheet *s, int fx, int fy, int w, int h, int x, int y)
{
    NbtRect all;                                        /* only the last pieces are larger, to the right and below: cut once */
    int bad = 0, i, k, pw, ph;
    all.x1 = x; all.y1 = y; all.x2 = x + w; all.y2 = y + h;
    chip_clip(&all);
    for (k = 0; k < h; k += ph) {
        ph = piece(h - k, fy + k, s->h, !k);
        for (i = 0; i < w; i += pw) {
            pw = piece(w - i, fx + i, s->w, !i);
            bad |= c.scaled(ctx, s->surface, 0, fx + i, fy + k, fx + i + pw, fy + k + ph, x + i, y + k, x + i + pw - 1, y + k + ph - 1);
        }
    }
    chip_begin();
    return bad;
}
/* Screen area x1..x2-1, y1..y2-1 of the picture whose pixel (fx, fy) belongs to (x1, y1), inside clip. weight: 1..256, how much of it. */
int chip_copy(const Sheet *s, int how, int weight, const NbtRect *clip, int x1, int y1, int x2, int y2, int fx, int fy)
{
    u32 a[9];
    void *const ctx = context();
    int bad, exact;
    step_now = "copy";
    if (x1 < clip->x1) { fx += clip->x1 - x1; x1 = clip->x1; }
    if (y1 < clip->y1) { fy += clip->y1 - y1; y1 = clip->y1; }
    if (x2 > clip->x2) x2 = clip->x2;
    if (y2 > clip->y2) y2 = clip->y2;
    if (x1 >= x2 || y1 >= y2 || weight <= 0) return 0;
    if (!s || !s->surface) return -1;                   /* given back in this pass */
    x2 += fx - x1 - 1; y2 += fy - y1 - 1;               /* the last pixel in the picture */
    if (how == SOLID) return c.copy(ctx, s->surface, 0, fx, fy, x2, y2, x1, y1);
    memset(a, 0, sizeof a);
    a[0] = weight < 256 ? 0x50102u : 0x10102u;          /* as HmiMain's own (0x8aee22a, 0x8aee418) */
    ((unsigned char *)a)[16] = (unsigned char)((weight * 255 + 128) >> 8);
    c.alpha(ctx, a); c.planes(ctx, 0x00ffffffu);
    exact = !(s->w & (s->w - 1)) && !(s->h & (s->h - 1)) && (x2 - fx + 1) * (y2 - fy + 1) < s->w * s->h;
    bad = exact ? pieces(ctx, s, fx, fy, x2 - fx + 1, y2 - fy + 1, x1, y1) : c.copy(ctx, s->surface, 0, fx, fy, x2, y2, x1, y1);
    if (how == OVER_ANY) {
        a[0] = weight < 256 ? 0x50602u : 0x10602u;
        c.alpha(ctx, a); c.planes(ctx, 0xff000000u);
        bad |= exact ? pieces(ctx, s, fx, fy, x2 - fx + 1, y2 - fy + 1, x1, y1) : c.copy(ctx, s->surface, 0, fx, fy, x2, y2, x1, y1);
    }
    c.all_planes(ctx); c.no_alpha(ctx);
    return bad;
}
void chip_begin(void) { static const NbtRect all = {0, 0, NBT_W, NBT_H}; chip_clip(&all); }      /* each of HmiMain's own copies sets its clipping first, too */
/* gf_context_set_clipping (libgf 0x6d00) refuses an area without a size and keeps the last one: remembered here, chip_scale() looks. */
void chip_clip(const NbtRect *a)
{
    c.clip = *a;
    if (c.clip.x1 < 0) c.clip.x1 = 0;
    if (c.clip.y1 < 0) c.clip.y1 = 0;
    if (c.clip.x2 > NBT_W) c.clip.x2 = NBT_W;
    if (c.clip.y2 > NBT_H) c.clip.y2 = NBT_H;
    if (c.clip.x1 < c.clip.x2 && c.clip.y1 < c.clip.y2) c.set_clip(context(), c.clip.x1, c.clip.y1, c.clip.x2 - 1, c.clip.y2 - 1);
}
/* What the screen buffer shows now -> the sheet. HmiMain fills pictures of its own like this (the third argument). */
int chip_take(const Sheet *s, int x1, int y1, int x2, int y2, int to_x, int to_y)
{
    step_now = "copy of the screen";
    if (!s || !s->surface) return -1;
    return c.copy(context(), (void *)R32(idraw() + CIC_IDRAW_SURFACE), s->surface, x1, y1, x2 - 1, y2 - 1, to_x, to_y);
}
/* ---- frames of our own (nbt_panel.c, movements) ---- */
/* The buffers of the screen by their numbers: what is seen now can be read while the other one is painted. HmiMain has the hidden one only, and
 * asks for it by its number each time (0x8aed0c4). */
static void *screen_of(unsigned sid)
{
    int i;
    for (i = 0; i < 2; ++i) if (c.screen[i].surface && c.screen[i].sid == sid) return c.screen[i].surface;
    i = c.screen[0].surface != 0;
    if (c.screen[i].surface) c.release(c.screen[i].surface);
    c.screen[i].surface = 0; c.screen[i].sid = sid;
    if (c.attach(&c.screen[i].surface, (void *)R32(idraw() + CIC_IDRAW_DEVICE), sid) != 0) c.screen[i].surface = 0;
    return c.screen[i].surface;
}
void chip_screens_end(void)
{
    int i;
    for (i = 0; i < 2; ++i) { if (c.screen[i].surface) c.release(c.screen[i].surface); c.screen[i].surface = 0; }
}
/* before the first copy, the chip is not ours: 0 = the screen can be read */
int chip_screens(unsigned sid) { return screen_of(sid) ? 0 : -1; }
int chip_open(void) { return c.begin(context()); }
void chip_shut(void) { step_now = "wait for the chip"; c.finish(context()); c.end(context()); }
int chip_keep(unsigned sid, const NbtRect *a)           /* what is seen there stays */
{
    void *const seen = screen_of(sid);
    step_now = "copy of what is seen";
    if (a->x1 >= a->x2 || a->y1 >= a->y2) return 0;
    chip_begin();
    return seen ? c.copy(context(), seen, 0, a->x1, a->y1, a->x2 - 1, a->y2 - 1, a->x1, a->y1) : -1;
}
int chip_take_seen(unsigned sid, const Sheet *s, int x1, int y1, int x2, int y2, int to_x, int to_y)
{
    void *const seen = screen_of(sid);
    step_now = "copy of what is seen";
    return seen && s && s->surface ? c.copy(context(), seen, s->surface, x1, y1, x2 - 1, y2 - 1, to_x, to_y) : -1;
}
int chip_between(const Sheet *from, const Sheet *to, int x1, int y1, int x2, int y2, int to_x, int to_y)
{
    step_now = "copy between pictures";
    if (!from || !to || !from->surface || !to->surface) return -1;
    return c.copy(context(), from->surface, to->surface, x1, y1, x2 - 1, y2 - 1, to_x, to_y);
}
/* What a page of its own keeps of its colours; how much it covers stays. */
int chip_dim(const Sheet *black, int bx, const Sheet *to, int x, int w, int h, int weight) { return chip_onto(black, to, weight, bx, 0, bx + w, h, x, 0); }
/* over what the other picture has; how much that covers stays */
int chip_onto(const Sheet *from, const Sheet *to, int weight, int x1, int y1, int x2, int y2, int to_x, int to_y)
{
    u32 a[9];
    void *const ctx = context();
    int bad;
    step_now = "mix of two pictures";
    if (!from || !to || !from->surface || !to->surface) return -1;
    memset(a, 0, sizeof a);
    a[0] = weight < 256 ? 0x50102u : 0x10102u; ((unsigned char *)a)[16] = (unsigned char)((weight * 255 + 128) >> 8);
    c.alpha(ctx, a); c.planes(ctx, 0x00ffffffu);
    bad = c.copy(ctx, from->surface, to->surface, x1, y1, x2 - 1, y2 - 1, to_x, to_y);
    c.all_planes(ctx); c.no_alpha(ctx);
    return bad;
}
int chip_alpha(const Sheet *s, int x, int y, const NbtRect *to)
{
    void *const ctx = context();
    int bad;
    step_now = "transparency";
    if (to->x1 >= to->x2 || to->y1 >= to->y2) return 0;
    if (!s->surface) return -1;
    c.planes(ctx, 0xff000000u);
    bad = c.scaled(ctx, s->surface, 0, x, y, x + 1, y + 1, to->x1, to->y1, to->x2 - 1, to->y2 - 1);
    c.all_planes(ctx);
    return bad;
}
/* A part of the sheet to a part of the screen of another size, inside chip_clip. Width and height of the sheet are powers of two.
 * gf_draw_blitscaled (libgf 0x9804) gives the chip what clipping and target have in common, and does not look whether that is anything: beside the clipping it gets an area that
 * ends before it begins, and wrote strips through the pictures behind the screen (car, 0.11.0). */
int chip_scale(const Sheet *s, int how, int weight, int x1, int y1, int x2, int y2, int to_x1, int to_y1, int to_x2, int to_y2)
{
    u32 a[9];
    void *const ctx = context();
    int bad;
    step_now = "scale";
    if (!s || !s->surface) return -1;
    if (how == OVER_ANY) {                              /* the colours, then how much it covers */
        bad = chip_scale(s, OVER, weight, x1, y1, x2, y2, to_x1, to_y1, to_x2, to_y2);
        return bad ? bad : chip_scale(s, COVER, weight, x1, y1, x2, y2, to_x1, to_y1, to_x2, to_y2);
    }
    if (to_x1 >= to_x2 || to_y1 >= to_y2 || to_x2 <= c.clip.x1 || to_x1 >= c.clip.x2 || to_y2 <= c.clip.y1 || to_y1 >= c.clip.y2 || c.clip.x1 >= c.clip.x2 || c.clip.y1 >= c.clip.y2) return 0;
    if (how != SOLID || weight < 256) {
        memset(a, 0, sizeof a);
        a[0] = how == MIXED ? 0x10602u : how == COVER ? (weight < 256 ? 0x50602u : 0x10602u) : weight < 256 ? 0x50102u : 0x10102u;    /* 0x600: the source as it is (devg-carmine.so 0xd0a0) */
        ((unsigned char *)a)[16] = (unsigned char)((weight * 255 + 128) >> 8);
        c.alpha(ctx, a); c.planes(ctx, how == COVER ? 0xff000000u : 0x00ffffffu);
    }
    if (x2 - x1 == to_x2 - to_x1 && y2 - y1 == to_y2 - to_y1) {
        const NbtRect in = c.clip;
        const int left = to_x1 > in.x1 ? to_x1 : in.x1, top = to_y1 > in.y1 ? to_y1 : in.y1;
        bad = pieces(ctx, s, x1 + left - to_x1, y1 + top - to_y1, (to_x2 < in.x2 ? to_x2 : in.x2) - left, (to_y2 < in.y2 ? to_y2 : in.y2) - top, left, top);
        chip_clip(&in);
    } else bad = c.scaled(ctx, s->surface, 0, x1, y1, x2, y2, to_x1, to_y1, to_x2 - 1, to_y2 - 1);
    if (how != SOLID || weight < 256) { c.all_planes(ctx); c.no_alpha(ctx); }
    return bad;
}
