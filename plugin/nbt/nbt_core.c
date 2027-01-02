/*
 * core.so: the CIC's own main menu in the look of NBT. Loaded into HmiMain by NBT.so (nbt_hmi.c).
 *
 * The CIC keeps everything it does: windows, texts, focus, input, order of the rows. We take over four virtual functions:
 *   paint of the menu's background  - draws the whole picture, background and list, from the picture pack (nbt_draw.c)
 *   paint of the menu's list        - has nothing left to do
 *   paint of the status bar         - as the stock one, but on NBT's background, which is in our picture: the CIC's clock, source,
 *                                     telephone and other signs stay what they are and where they are (NBT has the same places)
 *   "another row" of the list       - as the stock one, but asks only for the areas that change, not for 950 x 480 pixels
 * When anything is not as expected, all of them are the stock functions again and the log says why.
 *
 * How the window manager paints (PC lab, docs/CIC_HMI.md): for each dirty rectangle the background's paint with event 2;
 * then the children for each rectangle; then the background with event 5 for each. A pass begins with the first event 2 after an
 * event 5. What the pass looks like, stock or NBT, is decided there and holds until its end.
 *
 * The screen has two buffers and the layer manager only swaps them (it copies for displayables with flag 8, the HMI's has 2): what
 * one pass paints is in one of them. The CIC gets by because it paints whole widgets. We paint only what differs, so each buffer
 * remembers what of our picture it still misses, and gets it with the next frame that goes into it, or in one of its own.
 *
 * Load on the CIC: nothing runs while the menu does not change. The chip puts the picture together (nbt_menu.c). A part of it is drawn in the CPU's cache
 * and goes to the video memory in whole cache lines (the way cic-m-info measured in the car: 89 ns per pixel, the
 * graphics chip's copy from main memory 732 and more).
 *
 * Threads: painting, focus and the background change run on the HMI's own thread, the change with HmiMain's own timer
 * (CHmiTimer), as the CIC's animations do. The disk is for the others: loader() reads the pack, the plugin framework's
 * threads (core_tick) set the hooks, write the log and drop the guard file. They never call HmiMain.
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "nbt_cic.h"
#include "nbt_core.h"
#include "nbt_draw.h"
#include "nbt_unpack.h"
#include "nbt_int.h"

#ifndef NBT_VERSION
#define NBT_VERSION "0"
#endif

typedef char nbt_32bit[sizeof(void *) == 4 ? 1 : -1];
/* fn(a0, a1, a2, a3) inside HmiMain: with HmiMain's r12, which its thunks take from the caller */
__asm__(
    "\t.text\n\t.align\t2\n\t.hidden\tnbt_hmi\n\t.global\tnbt_hmi\n\t.type\tnbt_hmi,@function\nnbt_hmi:\n"
    "\tmov.l\t@r15,r1\n\tmov.l\tr12,@-r15\n\tsts.l\tpr,@-r15\n"
    "\tmov\tr4,r0\n\tmov\tr5,r4\n\tmov\tr6,r5\n\tmov\tr7,r6\n\tmov\tr1,r7\n"
    "\tmov.l\t.Lnbt_got,r12\n\tjsr\t@r0\n\tnop\n"
    "\tlds.l\t@r15+,pr\n\trts\n\tmov.l\t@r15+,r12\n"
    "\t.align\t2\n.Lnbt_got:\n\t.long\t" CIC_TEXT_OF(CIC_GOT) "\n\t.size\tnbt_hmi,.-nbt_hmi\n");

typedef struct { int n; NbtRect r[NBT_RECTS + 32]; } Asked;
enum { BUFFERS = 4, ROWS_MAX = 16, FRAME_MS = 33, TIMER_MIN_MS = 10, QUIET_MS = 100, TEXTS_MS = 400, AGAIN_US = 5000000 /* so long the CIC has the memory it asked for */, REST_US = 10000000, REST_MOST_US = 300000000, GUARD_MS = 5000, HOUSE_MS = 500, BEAT_MS = 1000, HANGS_MS = 12000, NO_ROW = 31 };

static struct {
    volatile int ready;                 /* by loader(): 1 the pack is there, -1 it is not */
    volatile int hooked, on, failed;
    char home[64];
    NbtPostFn post;
    u32 posted_at, due;
    volatile int posted, timing;        /* core_tick / the HMI timer is on its way */
    int idling;                         /* the one of on_idle */
    u32 busy_at;                        /* the last pass */
    /* on the way to a look of ours, or back: in steps on a timer, never inside of a pass */
    int making, made, cleared;          /* the timer is on its way; all is there that does not need the texts; HmiMain has made room */
    int texts;                          /* only the parts with texts are missing */
    u32 wake, wake_id, make_from, make_steps, make_worst;    /* this window waits for it */
    GfInfo *(*surface_info)(void *, GfInfo *);
    u32 *idraw;
    /* the pass that is running */
    int painting, nbt;                  /* between event 2 and event 5; drawn by us */
    Buffer *to;
    int px;
    u32 us;
    u32 gave_at, rest, patience, back_at;       /* HmiMain got memory of ours then; all of it: no look of ours for so long; since when it is there again */
    /* two buffers */
    Buffer *last, *paid;                /* the last one we painted; the one the areas we asked for are meant for */
    Asked asked[2];                     /* by us: for the pass that runs, for the next one (as the window manager's own lists) */
    int ask, at;                        /* the list for the next pass; where the last one was found */
    int single;                         /* there is only one buffer */
    int absent;                         /* so many passes for the other one came to this one: it is gone */
    int stock_again;                    /* the stock picture must come into the other buffer, too */
    u32 whole_at;                       /* the CIC asked for all of it */
    int covered;                        /* something opaque stands in front of a part of it, ours or not */
    int bare, below;                    /* a submenu of ours stands in front: the background of its application alone, and only what it leaves free */
    /* what is on the screen */
    int shown;                          /* the last pass was ours */
    u32 bg, bg_id, list;                /* background window, its id, list object */
    u32 bar, bar_id, layer;             /* status bar window, its id; the layer of the menu, for the log */
    int bar_ground;                     /* what lies below the status bar has been painted, its texts not yet */
    int dx;                             /* menu_dx() of the last pass */
    int rows, first;                    /* rows of the CIC; the first one on the screen */
    int app[ROWS_MAX], len[ROWS_MAX];
    uint16_t text[ROWS_MAX][NBT_CHARS];
    uint16_t title[NBT_CHARS];
    int title_len;
    /* the background change */
    int target;                         /* where it goes; d.app and d.old are what the last frame was */
    u32 since, start;
    int fading;
    /* first pass of this start, then the first one that paints ours: guarded */
    u32 got_at, wait_us;                /* PAGE: when it came back the last time, and how long the next try waits */
    int changed;                        /* another page has come since gave_at (menus_changed) */
    volatile int guarded, lives;        /* lives: ours is not painted any more, and the HMI goes on */
    int armed;
    int tries, refused, loaded;         /* refused: too many starts ended early; loaded: guard_load is gone */
    u32 guard_since;
    /* does the HMI thread live? While we paint, a timer of its own answers at least once a second. */
    volatile int beating, hung;         /* the timer is on its way; it did not come for HANGS_MS */
    volatile u32 beats, beat_from, beat_passes;     /* answers; since when we wait; passes since then */
    u32 guard_beats;
    u32 load_from;
    Buffer buffer[BUFFERS];
    struct { u32 passes, px, us, worst, fades, fade_us; } cost;
} g;
NbtDraw d;

/* ---- log: collected in memory by any thread, written by core_tick. Never more than log_text: how it began stays, and of the rest the newest ---- */
enum { LOG_BEGIN = 3000, LOG_LINE = 200 };
static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER, house_lock = PTHREAD_MUTEX_INITIALIZER;
static char log_text[12000];
static size_t log_len;
static u32 log_lines, log_written;                      /* so many were said, and are on the disk */
static size_t line_after(size_t at) { while (at < log_len && log_text[at - 1] != '\n') ++at; return at; }
void say(const char *fmt, ...)
{
    va_list ap;
    int n;
    pthread_mutex_lock(&log_lock);
    if (log_len + LOG_LINE > sizeof log_text) {         /* the older half of the newer ones goes */
        const size_t to = line_after(LOG_BEGIN), from = line_after((LOG_BEGIN + log_len) / 2);
        memmove(log_text + to, log_text + from, log_len - from);
        log_len -= from - to;
    }
    va_start(ap, fmt);
    n = vsnprintf(log_text + log_len, LOG_LINE - 1, fmt, ap);
    va_end(ap);
    if (n > LOG_LINE - 2) n = LOG_LINE - 2;
    if (n >= 0) { log_text[log_len + (size_t)n] = '\n'; log_len += (size_t)n + 1; ++log_lines; }
    pthread_mutex_unlock(&log_lock);
}
int put_file(const char *name, const char *text, size_t n, int now)
{
    char path[96];
    int fd, ok;
    snprintf(path, sizeof path, "%s/%s", g.home, name);
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -1;
    ok = write(fd, text, n) == (ssize_t)n;
    if (now) fsync(fd);
    close(fd);
    return ok ? 0 : -1;
}
int has_file(const char *name)
{
    char path[96];
    struct stat st;
    snprintf(path, sizeof path, "%s/%s", g.home, name);
    return stat(path, &st) == 0;
}
static void log_save(int now)                           /* house_lock is held; the disk is slow, so nobody who says something waits for it */
{
    static char out[sizeof log_text];
    size_t n;
    u32 lines;
    pthread_mutex_lock(&log_lock);
    lines = log_lines; n = log_len;
    if (lines != log_written) memcpy(out, log_text, n);
    pthread_mutex_unlock(&log_lock);
    if (lines != log_written && put_file("nbt.log", out, n, now) == 0) log_written = lines;
}
static void keep_file(const char *name, const char *as)
{
    char from[96], to[96];
    snprintf(from, sizeof from, "%s/%s", g.home, name);
    snprintf(to, sizeof to, "%s/%s", g.home, as);
    rename(from, to);
}
void drop_file(const char *name)
{
    char path[96];
    int fd;
    snprintf(path, sizeof path, "%s/%s", g.home, name);
    fd = open(path, O_WRONLY);
    if (fd < 0) return;
    if (write(fd, "0", 1) != 1) { /* then it is only deleted */ }
    unlink(path);
    fsync(fd); close(fd); sync();                       /* the CIC goes off without a word, and its disk (qnx6) forgets the last seconds: a guard file that comes back counts as a crash */
}
static void keep(void) { sync(); }

u32 now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u32)t.tv_sec * 1000000u + (u32)t.tv_nsec / 1000u;
}
u32 now_or_1(void) { const u32 us = now_us(); return us ? us : 1u; }       /* for words where 0 is "never" */
void house(unsigned ms)                          /* core_tick in ms; any thread (the framework's queue has a lock) */
{
    const u32 now = now_us(), us = ms * 1000u;
    if (g.posted && now - g.posted_at < 10000000u && (int)(g.due - (now + us)) <= 0) return;     /* a stopped plugin loses its posts */
    g.posted_at = now; g.due = now + us; g.posted = 1;      /* sooner than the one on its way: that one is one tick too many */
    g.post(ms);
}
/* ---- a chip that does not finish stops HmiMain for ever: the driver waits without a limit (devg-carmine.so 0x14c00) ----
 * The HMI thread cannot help itself then, but core_tick runs on another one: it writes down where it was and turns the skin off for the next start. */
volatile const char *step_now = "nothing";
static void on_beat(void *unused, u32 a, u32 b, u32 c)
{
    (void)unused; (void)a; (void)b; (void)c;
    ++g.beats; g.beating = 0;
    if (panel_watch()) beat();
}
void beat(void)                                  /* HMI thread, before we paint */
{
    ++g.beat_passes;
    if (g.beating) return;
    g.beat_passes = 1; g.beat_from = now_us();
    if (timer_set(on_beat, BEAT_MS)) { g.beating = 1; house(BEAT_MS * 2); }
}
int hmi_lives(void) { return g.lives; }
u32 beats(void) { return g.beats; }
static void look_for_beat(void)                  /* core_tick */
{
    u32 passes, waited;
    if (g.hung && !g.beating) {                  /* it was only slow */
        g.hung = 0; drop_file("hung");
        if (g.on) drop_file("off");
        keep();
        say("HmiMain goes on");
    }
    if (!g.beating) return;                      /* first this, then the time: beat() writes them the other way round */
    passes = g.beat_passes; waited = (now_us() - g.beat_from) / 1000u;
    if (!g.hung && waited > HANGS_MS) {
        char t[160];
        int n;
        g.hung = 1;
        say("HmiMain hangs for %u ms, %u passes, last step: %s", (unsigned)waited, (unsigned)passes, (const char *)step_now);
        n = snprintf(t, sizeof t, "%s: %u passes, last step: %s\n", NBT_VERSION, (unsigned)passes, (const char *)step_now);
        put_file("hung", t, (size_t)n, 1);
        put_file("off", "1\n", 2, 1);
        log_save(1);
    }
    house(BEAT_MS);
}
/* A step of our own, between those of the CIC: the window manager takes wishes only when it is not locked (CIC_WINDOWS_LOCK). */
u32 step_begin(void)
{
    const u32 windows = nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0), was = windows ? R32(windows + CIC_MGR_LOCKED) : 0;
    if (was) nbt_hmi(CIC_WINDOWS_LOCK, windows, 0, 0, 0);
    return was;
}
/* The pass that runs is one of the CIC's: it paints all that is to be seen, whatever was asked for. Only ours run with an open manager. */
int all_is_painted(void)
{
    const u32 windows = nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0);
    return windows && R32(windows + CIC_MGR_LOCKED);
}
void step_end(u32 was)
{
    if (was) nbt_hmi(CIC_WINDOWS_LOCK, nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0), was, 0, 0);
}
static void fade_tick(void);
static void on_timer(void *unused, u32 a, u32 b, u32 c)
{
    const u32 was = step_begin();
    (void)unused; (void)a; (void)b; (void)c;
    g.timing = 0;
    fade_tick();
    step_end(was);
}
int timer_set(void (*f)(void *, u32, u32, u32), unsigned ms)    /* once, on the HMI thread; 0 = no timer */
{
    typedef u32 (*TimerSet)(u32 timer, void *object, void (*f)(void *, u32, u32, u32), u32 delta, u32 ms, u32 repeat, u32 user, u32 more);
    const u32 timer = nbt_hmi(CIC_TIMER, 0, 0, 0, 0);
    if (!timer) return 0;
    ((TimerSet)CIC_TIMER_SET)(timer, &g, f, 0, ms < TIMER_MIN_MS ? TIMER_MIN_MS : ms, 0, 0, 0);
    return 1;
}
static void fade_in(unsigned ms)                        /* fade_tick in ms */
{
    if (!g.timing) g.timing = timer_set(on_timer, ms);
}

/* ---- the pack: read once, in the background ---- */
#define PACK_MAX (29u << 20)                            /* nbt_skinpack.py PACK_MAX */
/* skin.pak (tools/nbt_zip.py): "NBZ2", size of the pack, size of its first part, so many bytes of that packed; then these, then the rest of the pack
 * as it is: the pictures of the menus, which are packed one by one. The main menu does not wait for them. */
static int read_all(int fd, unsigned char *to, u32 n)
{
    while (n) {
        const ssize_t k = read(fd, to, n < 65536u ? n : 65536u);
        if (k <= 0) return -1;
        to += k; n -= (u32)k;
    }
    return 0;
}
static void *loader(void *unused)
{
    char path[96];
    unsigned char *p = 0;
    u32 w[4] = {0, 0, 0, 0}, read_ms;
    struct stat st;
    int fd, bad;
    (void)unused;
    snprintf(path, sizeof path, "%s/skin.pak", g.home);
    fd = open(path, O_RDONLY);
    if (fd < 0 || fstat(fd, &st) != 0 || read_all(fd, (unsigned char *)w, sizeof w) != 0 || w[0] != 0x325a424eu || w[1] > PACK_MAX || w[2] > w[1] || w[2] < 1024u || w[3] > w[1] || (w[1] | w[2] | w[3]) & 3u ||
        (u32)st.st_size != sizeof w + w[3] + w[1] - w[2]) {
        say("pack: cannot open or not one of ours, errno %d", errno); if (fd >= 0) close(fd); g.ready = -1; return 0;
    }
    p = (unsigned char *)mmap(0, w[1], PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, NOFD, 0);
    if (p == MAP_FAILED) { say("pack: no memory, errno %d", errno); close(fd); g.ready = -1; return 0; }
    bad = read_all(fd, p + w[1] - w[3], w[3]);
    read_ms = (now_us() - g.load_from) / 1000u;
    if (!bad) bad = unpack((u32 *)(void *)p, w[2] / 4, (const u32 *)(const void *)(p + w[1] - w[3]), w[3] / 4);
    if (!bad) bad = nbt_draw_open(&d, p, w[1], w[2]);
    if (bad) { say("pack: not usable (%d)", bad); munmap(p, w[1]); close(fd); g.ready = -1; return 0; }
    say("pack: %u bytes from %u in %u ms, %u of them to read; the CIC is on for %u ms", (unsigned)w[2], (unsigned)w[3], (unsigned)((now_us() - g.load_from) / 1000u), (unsigned)read_ms, (unsigned)(now_us() / 1000u));
    {
        void *const ahead = mmap(0, nbt_draw_ahead(&d, 0), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, NOFD, 0);
        if (ahead != MAP_FAILED) nbt_draw_ahead(&d, ahead);     /* without it they are made when they are needed */
    }
    __asm__ __volatile__("synco" : : : "memory");
    g.ready = 1;
    house(1);                                           /* core_tick need not wait for its turn */
    if (read_all(fd, p + w[2], w[1] - w[2]) != 0 || nbt_draw_pictures(&d, p, w[1], w[2]) != 0) say("pack: the menus keep their own pictures");
    else say("pack: the pictures, %u ms", (unsigned)((now_us() - g.load_from) / 1000u));
    close(fd);
    return 0;
}
static int start_loader(void)
{
    pthread_attr_t a;
    struct sched_param sp;
    pthread_t t;
    int rc;
    memset(&sp, 0, sizeof sp);
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&a, SCHED_RR);
    sp.sched_priority = 10;                             /* as nearly all of the CIC: the disk serves by it, with 8 it took up to 49 s to read 6 MB while the CIC starts */
    pthread_attr_setschedparam(&a, &sp);
    rc = pthread_create(&t, &a, loader, 0);
    pthread_attr_destroy(&a);
    if (rc) say("no thread: %d", rc);
    return rc;
}

/* ---- video memory ---- */
/* Another view of n bytes of video memory at vram. GF has it uncached; cached is ours alone (cic-m-info, mi_gfx.c). */
static unsigned char *view(const Buffer *b, int cached)
{
    off64_t at;
    size_t together = 0;
    unsigned in_page;
    void *v;
    if (mem_offset64(b->vram, NOFD, b->size, &at, &together) != 0 || together < b->size) {
        if (!b->phys) { say("vram: no address, errno %d", errno); return 0; }
        at = (off64_t)b->phys;
    }
    in_page = (unsigned)at & 4095u;
    v = mmap64(0, b->size + in_page, PROT_READ | PROT_WRITE | (cached ? 0 : PROT_NOCACHE), MAP_PHYS | MAP_SHARED, NOFD, at - in_page);
    if (v == MAP_FAILED) { say("vram: no view of %08x, errno %d", (unsigned)at, errno); return 0; }
    return (unsigned char *)v + in_page;
}
void view_end(unsigned char *v, size_t n)
{
    const unsigned in_page = (unsigned)v & 4095u;
    munmap(v - in_page, n + in_page);
}
/* whole cache lines: the CPU neither reads the video memory nor keeps anything of it */
static inline void burst(u32 *to, const u32 *from, int lines)
{
    for (; lines > 0; --lines, to += 8, from += 8) {
        __asm__ __volatile__("movca.l %1,@%0" : : "r"(to), "z"(from[0]) : "memory");
        to[1] = from[1]; to[2] = from[2]; to[3] = from[3]; to[4] = from[4]; to[5] = from[5]; to[6] = from[6]; to[7] = from[7];
        __asm__ __volatile__("ocbp @%0" : : "r"(to) : "memory");
    }
}
static void single(volatile u32 *to, const u32 *from, int n) { for (; n > 0; --n) *to++ = *from++; }
static int same(const volatile u32 *is, const u32 *want, int n)
{
    for (; n > 0; --n) if (*is++ != *want++) return 0;
    return 1;
}
/* Black or empty rows prove nothing: other memory may be as empty. */
static int tells(const u32 *line, int n)
{
    int i, turns = 0;
    for (i = 1; i < n && turns < 8; ++i) turns += line[i] != line[i - 1];
    return turns >= 8;
}
static void fail(const char *why)
{
    if (!g.failed) say("stock menu from now on: %s", why);
    g.failed = 1;
    house(HOUSE_MS);
}

/* row y -> line[x1..x2-1]; line lies as the row does. What the chip writes later is read the next time: no line of it stays in the cache. */
void get_row(const Buffer *b, int y, int x1, int x2, u32 *line)
{
    const volatile u32 *const slow = (const volatile u32 *)(const void *)(b->vram + (size_t)y * b->stride);
    int x;
    if (!b->vram) { memset(line + x1, 0, (size_t)(x2 - x1) * 4); return; }
    if (b->proven != 2) { for (x = x1; x < x2; ++x) line[x] = slow[x]; return; }
    {
        const u32 *const quick = (const u32 *)(const void *)(b->line + (size_t)y * b->stride);
        memcpy(line + x1, quick + x1, (size_t)(x2 - x1) * 4);
        for (x = x1 & ~7; x < x2; x += 8) __asm__ __volatile__("ocbp @%0" : : "r"(quick + x) : "memory");
    }
}
/* line[x1..x2-1] -> row y of the buffer; line lies as the row does with respect to cache lines */
void put_row(Buffer *b, int y, int x1, int x2, const u32 *line)
{
    volatile u32 *const slow = (volatile u32 *)(void *)(b->vram + (size_t)y * b->stride);
    const int a = (x1 + 7) & ~7, z = x2 & ~7;
    if (!b->vram) return;                               /* HmiMain needed the memory in the middle of this pass */
    if (a >= z) { single(slow + x1, line + x1, x2 - x1); return; }
    if (b->proven == 2) {
        single(slow + x1, line + x1, a - x1);
        burst((u32 *)(void *)(b->line + (size_t)y * b->stride) + a, line + a, (z - a) / 8);
        single(slow + z, line + z, x2 - z);
        return;
    }
    /* The first rows of a new buffer. Nothing goes through our own mapping before an uncached view of the same address has
     * shown what we wrote through GF's: a wrong address would be somebody else's memory. */
    if (b->proven == 1 && a < z && tells(line + a, z - a)) {
        burst((u32 *)(void *)(b->line + (size_t)y * b->stride) + a, line + a, (z - a) / 8);
        if (same(slow + a, line + a, z - a)) {
            b->proven = 2;
            single(slow + x1, line + x1, a - x1); single(slow + z, line + z, x2 - z);
            return;
        }
        fail("whole cache lines do not arrive in the video memory");
        b->proven = -1;
    }
    single(slow + x1, line + x1, x2 - x1);
    if (b->proven == 0 && !g.failed && tells(line + x1, x2 - x1)) {
        unsigned char *const check = view(b, 0);
        const int ok = check && !((size_t)check & 31u) && same((const volatile u32 *)(const void *)(check + (size_t)y * b->stride) + x1, line + x1, x2 - x1);
        if (check) view_end(check, b->size);
        if (ok) b->line = view(b, 1);
        if (check && !ok) fail("the address of the video memory is not certain");
        b->proven = b->line ? 1 : -1;                   /* no memory for a view: this picture is written slowly, all else goes on */
    }
}

static int look(void *surface, GfInfo *info, int width, int height)
{
    memset(info, 0, sizeof *info);
    if (!surface || !g.surface_info(surface, info)) return -1;
    if (info->width == width && info->height == height && info->format == GF_BGRA8888 && !(info->flags & GF_CPU_LINEAR) && info->vaddr &&
        info->stride >= (unsigned)width * 4u && info->stride % 32u == 0 && (size_t)info->vaddr % 32u == 0) return 0;
    say("surface %u: %dx%d format %x stride %u flags %x", info->sid, info->width, info->height, info->format, info->stride, info->flags);
    return 1;
}
static void take(Buffer *b, const GfInfo *info)
{
    b->sid = info->sid; b->vram = info->vaddr; b->phys = info->paddr; b->stride = info->stride; b->size = (size_t)info->stride * (size_t)info->height;
}
int surface_look(void *surface, Buffer *b, int width, int height)
{
    GfInfo info;
    if (look(surface, &info, width, height) != 0) return -1;
    memset(b, 0, sizeof *b);
    take(b, &info);
    return 0;
}
u32 idraw(void) { return *g.idraw; }
/* HmiMain needed all of the video memory: as if it was turned off, for a while. */
static int rests(void)
{
    if (g.rest && now_us() - g.rest > g.patience) { g.rest = 0; g.back_at = now_us(); }
    return g.rest != 0;
}
int skin_on(void) { return g.hooked && g.on && !g.failed && !rests(); }
/* the buffer HmiMain paints into now, 0 = not one we can use */
Buffer *screen_buffer(void)
{
    GfInfo info;
    Buffer *b = 0;
    int i;
    if (!*g.idraw) return 0;
    i = look((void *)R32(*g.idraw + CIC_IDRAW_SURFACE), &info, NBT_W, NBT_H);
    if (i > 0) fail("another kind of screen buffer");
    if (i) return 0;
    for (i = 0; i < BUFFERS; ++i) {
        Buffer *const q = &g.buffer[i];
        if (q->vram && q->sid == info.sid && q->vram == info.vaddr && q->phys == info.paddr && q->stride == info.stride) return q->proven < 0 ? 0 : q;
        if (!b && !q->vram) b = q;
    }
    if (!b) {                                           /* they moved: start again */
        for (i = 0; i < BUFFERS; ++i) if (g.buffer[i].line) view_end(g.buffer[i].line, g.buffer[i].size);
        memset(g.buffer, 0, sizeof g.buffer);
        b = &g.buffer[0];
    }
    g.single = 0;
    take(b, &info);
    say("buffer: surface %u stride %u flags %x at %08x", info.sid, info.stride, info.flags, (unsigned)info.paddr);
    return b;
}

/* ---- reading the CIC's list ---- */
static int in_data(u32 a) { return a >= CIC_DATA_START && a < CIC_DATA_END && !(a & 3u); }
u32 virtual_of(u32 object, u32 k)
{
    const u32 v = object && !(object & 3u) ? R32(object) : 0;
    return in_data(v) ? R32(v + 4u * k) : 0;
}
/* Text of a cell; -1 = longer than we can show or none. */
static int cell_text(u32 cell, uint16_t *out)
{
    u32 str = 0, p, n, i;
    nbt_hmi(CIC_STR_CTOR, (u32)&str, 0, 0, 0);
    nbt_hmi(CIC_CELL_TEXT, cell, (u32)&str, 0, 0);
    p = str;
    n = p ? R32(p - CIC_STR_LENGTH_BACK) : 0;
    if (n > NBT_CHARS) n = NBT_CHARS;
    for (i = 0; i < n; ++i) out[i] = ((const volatile uint16_t *)p)[i];
    nbt_hmi(CIC_STR_DTOR, (u32)&str, 0, 0, 0);
    return (int)n;
}
static int text_of_id(u32 id, uint16_t *out)
{
    u32 cell[8];
    int n;
    memset(cell, 0, sizeof cell);
    nbt_hmi(CIC_CELL_CTOR, (u32)cell, 0, 0, 0);
    cell[CIC_CELL_TYPE / 4] = 2; cell[CIC_CELL_VALUE / 4] = CIC_TEXT_ID | id;
    n = cell_text((u32)cell, out);
    nbt_hmi(CIC_CELL_DTOR, (u32)cell, 0, 0, 0);
    return n;
}
/* Rows, texts and applications of the list. 0 = as before, 1 = changed, -1 = cannot be read. */
static int read_rows(void)
{
    const u32 owner = R32(g.list + CIC_LIST_OWNER), model = owner ? R32(owner + CIC_OWNER_MODEL) : 0;
    const u32 f_rows = virtual_of(model, CIC_MODEL_ROWS), f_value = virtual_of(model, CIC_MODEL_VALUE);
    int rows, i, changed = 0;
    if (!f_rows || !f_value) return -1;
    rows = (int)nbt_hmi(f_rows, model, 0, 0, 0);
    if (rows < 1 || rows > ROWS_MAX) return -1;
    if (rows != g.rows) changed = 1;
    for (i = 0; i < rows; ++i) {
        uint16_t text[NBT_CHARS];
        u32 cell[8];
        int n = 0, app = -1;
        memset(cell, 0, sizeof cell);
        nbt_hmi(CIC_CELL_CTOR, (u32)cell, 0, 0, 0);
        if (nbt_hmi(f_value, model, (u32)i, 0, (u32)cell) & 255u) {
            if (cell[CIC_CELL_TYPE / 4] == 2) app = nbt_draw_app(&d, cell[CIC_CELL_VALUE / 4]);
            n = cell_text((u32)cell, text);
        }
        if (!g.rows) say("row %d: type %u id %08x application %d", i, cell[CIC_CELL_TYPE / 4], cell[CIC_CELL_TYPE / 4] == 2 ? cell[CIC_CELL_VALUE / 4] : 0, app);
        nbt_hmi(CIC_CELL_DTOR, (u32)cell, 0, 0, 0);
        if (app < 0 && rows == NBT_APPS) app = i;       /* the CIC's order is NBT's; the log tells the id */
        if (n != g.len[i] || memcmp(text, g.text[i], (size_t)n * 2) != 0 || app != g.app[i]) {
            changed = 1;
            g.len[i] = n; g.app[i] = app;
            memcpy(g.text[i], text, (size_t)n * 2);
        }
    }
    g.rows = rows;
    return changed;
}
static u32 fnv(u32 a, u32 n)
{
    u32 h = 0x811c9dc5u;
    for (; n; --n) h = (h ^ R8(a++)) * 0x01000193u;
    return h;
}
/* title and rows on the screen, from g.first on; -1 = a letter that NBT's font does not have */
static int set_rows(void)
{
    static int bad;
    static u32 was[3];
    u32 is[3];
    int i;
    is[0] = fnv((u32)g.text, sizeof g.text) ^ fnv((u32)g.title, sizeof g.title); is[1] = fnv((u32)g.len, sizeof g.len) + (u32)g.title_len; is[2] = (u32)g.rows << 8 | (u32)g.first | 0x10000u;
    if (!memcmp(is, was, sizeof is)) return bad;        /* the pictures with these texts are there */
    memcpy(was, is, sizeof is);
    menu_texts(is[0] ^ is[1] ^ is[2]);
    d.rows = g.rows < NBT_ROWS ? g.rows : NBT_ROWS;
    bad = nbt_draw_text(&d, NBT_ROWS, g.title, g.title_len);
    for (i = 0; i < d.rows; ++i) bad |= nbt_draw_text(&d, i, g.text[g.first + i], g.len[g.first + i]);
    return bad;
}
/* scrolls as little as possible; 1 = the rows moved */
static int scroll_to(int row)
{
    const int old = g.first;
    if (g.rows <= NBT_ROWS) g.first = 0;
    else {
        if (row >= 0 && row < g.first) g.first = row;
        if (row >= g.first + NBT_ROWS) g.first = row - NBT_ROWS + 1;
        if (g.first > g.rows - NBT_ROWS) g.first = g.rows - NBT_ROWS;
    }
    return g.first != old;
}
/* the row the wheel is on; it is CHmiList's, not the peer's. -1 = none */
static int selected_row(void) { return (int)R32(R32(g.list + CIC_LIST_OWNER) + CIC_OWNER_ROW); }
static int app_of(int row) { return row >= 0 && row < g.rows ? g.app[row] : -1; }

/* The window record of id, if it still is our window. */
u32 record_of(u32 id, u32 window)
{
    u32 key = id, record = 0;
    const u32 mgr = nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0);
    if (!mgr || nbt_hmi(CIC_FIND_WINDOW, mgr + CIC_MGR_WINDOWS, (u32)&key, (u32)&record, 0) != 1 || !record) return 0;
    return !window || R32(record + CIC_REC_LISTENER) == window + CIC_WINDOW_LISTENER ? record : 0;
}
/* While a movement of ours runs the CIC's steps ask for areas that nobody paints. What a menu left is not cut to the windows in it: their texts would be
 * painted twice on one ground. */
static void forget_below(u32 record, int depth)
{
    const u32 children = R32(record + CIC_REC_CHILDREN);
    u32 node = children ? R32(children) : 0;
    int i, k;
    for (k = 0; k < 2; ++k) {
        const u32 list = record + CIC_REC_AREAS + 24u * (u32)k;
        for (i = 0; R32(list) && i < 200; ++i) nbt_hmi(CIC_AREA_ERASE, list, R32(list), 0, 0);
    }
    if (depth < 8) for (i = 0; node && i < 200; ++i, node = R32(node)) if (R32(node + 8)) forget_below(R32(node + 8), depth + 1);
}
void areas_forget(void) { const u32 all = record_of(0, 0); if (all) forget_below(all, 0); }
int status_bar_x(void)
{
    const u32 record = g.bar ? record_of(g.bar_id, g.bar) : 0;
    int at[4];
    if (!record) return 0;
    nbt_hmi(CIC_WINDOW_PLACE, nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0), record, (u32)at, 0);
    return at[0];
}
int bar_is_in(u32 record)                                /* the status bar, or what it lies in */
{
    u32 r = record_of(g.bar_id, g.bar);
    int i;
    for (i = 0; r && i < 12; ++i, r = R32(r + CIC_REC_PARENT)) if (r == record) return 1;
    return 0;
}
/* The CIC takes its status bar off by hiding the container it lies in (0x8a5ad0c, 0x8a5aeec): the bar itself does not know. */
static int bar_is_seen(void)
{
    u32 record = record_of(g.bar_id, g.bar);
    int i;
    for (i = 0; record && i < 12; ++i, record = R32(record + CIC_REC_PARENT)) if (!R32(record + CIC_REC_SHOWN)) return 0;
    return is_visible(g.bar);
}
int is_visible(u32 window)
{
    const u32 f = virtual_of(window, CIC_WINDOW_VISIBLE);
    return f && nbt_hmi(f, window, 0, 0, 0) != 0;
}
/* Beside a split screen the CIC shows the title of a menu for 7 s; then its status bar comes to that place, x 260 (0x8a5ad0c, onShowTimer 0x8a5aeec,
 * 0x8a58aa0), and the menu loses its title (event 37). While the timer runs the bar paints nothing (0x8a58c82), though its window is there. */
int bar_on_title(void)
{
    const int x = status_bar_x();
    return x && x < BAR_ON_TITLE && bar_is_seen() && R32(g.bar - CIC_BAR_WINDOW + CIC_BAR_TIMER) == CIC_NO_TIMER;
}
/* the main menu list among the children of the background: the list object, 0 = none on the screen */
static u32 find_list(u32 record)
{
    const u32 children = R32(record + CIC_REC_CHILDREN);
    u32 node = children ? R32(children) : 0;
    int i;
    for (i = 0; node && i < 32; ++i, node = R32(node)) {
        const u32 child = R32(node + 8), listener = child ? R32(child + CIC_REC_LISTENER) : 0;
        if (listener && R32(listener) == CIC_LIST_LISTENER_VPTR) {
            const u32 window = listener - CIC_WINDOW_LISTENER;
            return is_visible(window) ? window - CIC_LIST_WINDOW : 0;
        }
    }
    return 0;
}

/* ---- changes ---- */
static const NbtRect WHOLE = {0, 0, NBT_W, NBT_H};
static void ask(const NbtRect *r, int n)
{
    Asked *const a = &g.asked[g.ask];
    const int end = panel_split_x();                    /* a split screen hides the rest, and would be painted for nothing */
    for (; n > 0; --n, ++r) {
        NbtRect in = *r;
        int xywh[4];
        if (in.x2 > end) in.x2 = end;
        if (in.x1 >= in.x2) continue;
        xywh[0] = in.x1; xywh[1] = in.y1; xywh[2] = in.x2 - in.x1; xywh[3] = in.y2 - in.y1;
        nbt_hmi(CIC_INVALIDATE_RECT, g.bg, (u32)xywh, 0, 0);
        if (a->n < (int)(sizeof a->r / sizeof *a->r)) a->r[a->n++] = in;    /* no room: taken for the CIC's, painted once more */
    }
}
static void ask_whole(void)
{
    Asked *const a = &g.asked[g.ask];
    nbt_hmi(CIC_INVALIDATE, g.bg, 0, 0, 0);
    a->r[0] = WHOLE; a->n = 1;                          /* the window manager drops the ones inside, too */
}
/* did we ask for this area of the pass that runs? They come in the order of the list. */
static int asked(int x1, int y1, int x2, int y2)
{
    const Asked *const a = &g.asked[g.ask ^ 1];
    int i, k = g.at;
    if (a->n && !memcmp(a->r, &WHOLE, sizeof WHOLE)) return 1;      /* what a window in front leaves of it */
    for (i = 0; i < a->n; ++i, ++k) {
        if (k >= a->n) k = 0;
        if (a->r[k].x1 == x1 && a->r[k].y1 == y1 && a->r[k].x2 == x2 && a->r[k].y2 == y2) { g.at = k + 1; return 1; }
    }
    return 0;
}
/* the pass that begins: is its first area one of those we asked for, and not all of it? */
static int part_of_ours(const int *r)
{
    const Asked *const a = &g.asked[g.ask];
    int i;
    for (i = 0; i < a->n; ++i) if (a->r[i].x1 == r[0] && a->r[i].y1 == r[1] && a->r[i].x2 == r[0] + r[2] && a->r[i].y2 == r[1] + r[3]) return r[2] < NBT_W;
    return 0;
}
/* the buffer the next pass goes into, as far as we know; 0 = one we have not seen yet */
static Buffer *next_buffer(void)
{
    int i;
    if (g.single) return g.last;
    for (i = 0; i < BUFFERS; ++i) if (g.buffer[i].vram && &g.buffer[i] != g.last) return &g.buffer[i];
    return 0;
}
static int misses(const Buffer *b) { return !b || !b->whole || b->rows || b->apps || b->n; }
static void has_all(Buffer *b) { b->whole = 1; b->rows = b->apps = 0; b->n = 0; }
static void all_miss(u32 rows, u32 apps)                /* a change: every buffer has to get it */
{
    int i;
    for (i = 0; i < BUFFERS; ++i) { g.buffer[i].rows |= rows; g.buffer[i].apps |= apps; }
}
static void forget(const Buffer *but)                   /* all others have nothing of our picture */
{
    int i;
    for (i = 0; i < BUFFERS; ++i) if (&g.buffer[i] != but) g.buffer[i].whole = 0;
}
/* ask for all that b misses: the next pass paints it */
static NbtRect rects[NBT_RECTS];
static void pay(Buffer *b)
{
    int n = 0, k;
    if (!b || !b->whole) ask_whole();
    else {
        if (b->apps) n = nbt_draw_fade_box(&d, b->apps, rects);
        if (n < 0) ask_whole();
        else {
            ask(rects, n);
            for (k = 0; k < 32; ++k) if (b->rows >> k & 1u) {
                const int m = nbt_draw_focus_rects(&d, k == NO_ROW ? -1 : k, rects, NBT_RECTS);
                int i;
                for (i = 0; i < m; ++i) { rects[i].x1 += g.dx; rects[i].x2 += g.dx; }
                ask(rects, m);
            }
            ask(b->more, b->n);
        }
    }
    if (b) has_all(b);
    g.paid = b;
}
/* bar, link and icon go to the row at once; the background follows in the fade tick */
static void change_focus(int row)
{
    const int old = d.focus;
    if (scroll_to(row)) { set_rows(); forget(0); }
    nbt_draw_focus(&d, row - g.first, app_of(row));
    all_miss(1u << (old >= 0 && old < NBT_ROWS ? old : NO_ROW), 0);
    /* A key comes while the window manager is locked: it only counts that something is wished, and paints all of the screen within 100 ms. Which rows a buffer
     * misses stays written down until fade_tick() or begin_pass() really asks for them; that one comes at once when the background changes, too. */
    if (!g.painting) { if (!is_visible(g.bg)) forget(0); else if (app_of(row) == d.app) nbt_hmi(CIC_INVALIDATE, g.bg, 0, 0, 0); }
    if (app_of(row) != g.target) {
        g.target = app_of(row);
        g.since = now_us();
        fade_in(TIMER_MIN_MS);
    }
}
static void settle(void) { d.app = g.target; d.old = -1; d.weight = d.dx = d.dy = 0; g.fading = 0; }
static unsigned bit_of(int app) { return app < 0 ? 0u : 1u << app; }
/* Paint and show. While CPeer has an animation its next step shows the buffer that is hidden now, so it must not be shown twice. */
void paint_now(void)
{
    if (panel_moves()) return;                          /* in the end all of it is painted */
    nbt_hmi(CIC_UPDATE, 3, 0, 0, 0);
    if (!nbt_hmi(CIC_ANIMATING, 0, 0, 0, 0)) nbt_hmi(CIC_UPDATE, 2, 0, 0, 0);
}
/* the backgrounds that a turn of the wheel would need; go: a piece of them now. 1 = there is something to do */
static int menu_is_up(void);
/* ---- the controller pressed (controller3d, signals 9 and 10) ---- */
/* The event is empty when it is new, and gone when the CIC is done with it: read in between only. Letting go opens the next menu, and the CIC works on it
 * for 200 to 300 ms: that is seen in its first pass, all else at the event's end. */
static struct { u32 event, since; int down, shown, timing, tips, way; u32 tips_at, back_at; } key;         /* tips: it is held to a side */
static void look_at_key(u32 event)
{
    const int down = R8(event + CIC_KEY_DOWN) != 0;
    const u32 code = R32(event + CIC_KEY_CODE);
    if (code >= CIC_KEY_SLOPE && code < CIC_KEY_SLOPE + 4u) {
        static const signed char WAY[4] = {2, 3, 0, 1};
        if (down && !key.tips) { key.way = WAY[code - CIC_KEY_SLOPE]; key.tips_at = now_us(); }
        if (!down && key.tips) key.back_at = now_us();
        key.tips = down;
        return;
    }
    if (code != 8u) return;
    if (down && !key.down) key.since = now_us();
    key.down = down;
}
/* How far it is tipped, in thirds, and where to: 0 left, 1 right, 2 up, 3 down */
int key_tips(int *way)
{
    enum { THIRD_US = 22000 };
    const u32 now = now_us(), since = now - key.tips_at, back = now - key.back_at;
    int n;
    *way = key.way;
    if (!key.tips_at || since > 5000000u) return 0;
    n = 1 + (int)(since / THIRD_US);
    if (n > 3) n = 3;
    return key.tips ? n : (int)(back / THIRD_US) >= n ? 0 : n - (int)(back / THIRD_US);
}
int pressed_now(void)
{
    if (key.event) look_at_key(key.event);
    return key.down && now_us() - key.since < 5000000u;         /* or it was lost */
}
static void on_key(void *unused, u32 a, u32 b, u32 c)
{
    const int now = pressed_now();
    u32 was;
    (void)unused; (void)a; (void)b; (void)c;
    key.timing = 0;
    if (now == key.shown || !skin_on()) return;
    key.shown = now;
    if (panel_moves()) return;
    was = step_begin();
    if (menu_is_up() && !g.bare) {                      /* the controller alone, in every buffer */
        const NbtRect at = panel_press_box(g.dx);
        int i;
        for (i = 0; i < BUFFERS; ++i) {
            Buffer *const b = &g.buffer[i];
            if (b->n == (int)(sizeof b->more / sizeof *b->more)) b->whole = 0; else b->more[b->n++] = at;
        }
        pay(next_buffer());
        paint_now();
    }
    else panel_pressed();
    step_end(was);
}
static u32 hook_key(u32 event)
{
    const u32 v = nbt_hmi(CIC_KEY_RESET, event, 0, 0, 0);
    key.event = event;
    return v;
}
static u32 hook_key_done(u32 event)
{
    look_at_key(event);
    if (key.event == event) key.event = 0;
    if (key.down != key.shown && !key.timing) key.timing = timer_set(on_key, 10);
    panel_key();
    return nbt_hmi(CIC_KEY_DONE, event, 0, 0, 0);
}
static void clear_room(void) { chip_wait(); nbt_hmi(CIC_BITMAPS_FREE, nbt_hmi(CIC_BITMAPS, 0, 0, 0, 0), 0, 0, 0); }
/* HmiMain keeps every picture until it is refused one. Those its last pass did not need, as it does then (0x8ae1c26): what is seen stays, and nothing has to be loaded again for it. */
static void tidy(void)
{
    const u32 all = nbt_hmi(CIC_BITMAPS, 0, 0, 0, 0), n = R32(all + CIC_BITMAPS_COUNT);
    u32 i;
    chip_wait();
    for (i = 0; i < n; ++i) {
        const u32 b = R32(R32(all + CIC_BITMAPS_LIST) + 4u * i);
        if (b && R32(b + CIC_BITMAP_PICTURE) && !(R32(b) & CIC_BITMAP_KEPT) && R32(b + CIC_BITMAP_PASS) < R32(all + CIC_BITMAPS_PASS)) nbt_hmi(CIC_BITMAP_FREE, all, b, 0, 0);
    }
}
/* Pictures of ours that are needed now: open() makes them, 0 = they are there. Not inside of a pass. */
int make_room(int (*open)(void))
{
    const int quiet = chip_quiet(1);
    int bad = open();
    if (bad) { tidy(); bad = open(); }
    if (bad) { clear_room(); bad = open(); }
    chip_quiet(quiet);
    return bad;
}
int make_room_softly(int (*open)(void))
{
    const int quiet = chip_quiet(1);
    int bad = open();
    if (bad) { tidy(); bad = open(); }
    chip_quiet(quiet);
    return bad;
}
int menu_room(void)
{
    int quiet;
    if (!make_room(menu_open)) return 0;
    quiet = chip_quiet(1); panel_drop(1); menu_drop(1); chip_quiet(quiet);           /* all of them again: they fit where they were */
    return make_room(menu_open);
}
static void try_later(int again)                        /* again: more seldom each time, up to a minute */
{
    g.wait_us = !again || !g.wait_us ? AGAIN_US : g.wait_us < 6u * AGAIN_US ? g.wait_us * 2u : 12u * AGAIN_US;
    g.gave_at = now_or_1(); g.changed = 0;
}
/* What we gave, or had no room for: 1 = there is something to take, not yet. The page that needed it, the rear camera (screen 22102), may still be there: not before another one has come.
 * What HmiMain has loaded once it keeps until it is refused a picture itself; so after the camera there was no piece of 2 MB any more, and no movement (car, 0.11.3): tidy(). A movement does
 * not wait for this, it makes room itself (make_room). */
static int take_back(int go)
{
    if (!g.gave_at && !panel_lacks()) return 0;
    if (!go || (g.gave_at && (now_us() - g.gave_at < g.wait_us || !g.changed || !panel_is_seen()))) return 1;
    if (panel_take_back()) {
        tidy();                                         /* not all of them: what is seen would be loaded again, and take the room */
        if (panel_take_back()) { try_later(1); return 1; }
    }
    g.gave_at = 0; g.got_at = now_or_1();
    return 0;
}
/* The menus are others now. The change that took the memory from us does not count. */
void menus_changed(void) { if (now_us() - g.gave_at > 1000000u) g.changed = 1; }
static int texts(int go)
{
    int r = menu_make_texts(go);
    if (r < 0) { tidy(); r = menu_make_texts(go); }
    if (r < 0) try_later(1);
    return r != 0;
}
enum { LATER = 2 };
static int ahead(int go)                                /* 1 = there is something to do, LATER = not yet */
{
    const int row = d.focus < 0 ? -1 : g.first + d.focus;
    if (!skin_on()) return 0;
    if (!g.made) return 0;
    if (take_back(go)) return LATER;
    if (!menu_is_up() || g.bare) {
        if (panel_ahead(NBT_NO_APP, go)) return 1;
        if (!g.bare || !g.shown || !texts(0)) return 0;
        /* Every movement of the lists puts its picture where the main menu has its texts (menu_lend, menu_take): made again when nobody goes on */
        return now_us() - g.busy_at < TEXTS_MS * 1000u ? LATER : texts(go);
    }
    if (texts(go)) return 1;
    return (row >= 0 && (menu_ahead(go) || (d.app >= 0 && panel_ahead(d.app, go)))) || panel_draw_ahead(go);
}
/* ---- everything ours needs is made before it is shown, and goes when it is turned off ----
 * One picture or some 50000 pixels in a step: HmiMain and the chip, which it shares with the map, have the time between them. */
static int differs(void) { return skin_on() ? pics_differ() || !g.made || g.texts : pics_differ() || g.made || chip_bytes(); }
static void make_step(void)
{
    if (skin_on() && !g.made && !g.cleared) {           /* room first: HmiMain loads again what it needs */
        clear_room();
        g.cleared = 1; g.make_from = now_us(); g.make_steps = g.make_worst = 0;
    }
    else if (pics_differ()) pics_look();
    else if (!skin_on()) {
        if (chip_bytes()) { chip_wait(); menu_drop(2); panel_drop(2); }
        g.made = g.cleared = g.texts = 0; g.gave_at = 0;
    } else if (!g.made) {
        const int bad = panel_make();
        int more = bad ? bad : menu_make();
        /* What the CIC gets first when it needs memory was made last, and lies side by side: one piece of 6 MB, the menu's texts and PAGE */
        if (!more && g.cleared < 3 && panel_lacks()) more = panel_take_back() ? -1 : 0;
        if (more > 0) return;
        if (more < 0 && g.cleared == 1) { clear_room(); g.cleared = 2; return; }        /* HmiMain has loaded pictures in between: once more */
        if (more < 0 && g.cleared == 2) { panel_drop(1); try_later(0); g.cleared = 3; return; }        /* our look without movements, until there is room */
        if (more < 0) { give_back(3); return; }         /* the CIC has it all: later */
        g.made = 1;
        say("made: %u kB of video memory, %u of them beside the CIC's own, in %u ms, %u steps, at most %u us", (unsigned)(chip_bytes() >> 10), (unsigned)(chip_far() >> 10), (unsigned)((now_us() - g.make_from) / 1000u), (unsigned)g.make_steps, (unsigned)g.make_worst);
        house(HOUSE_MS);
    } else if (g.texts) {
        const int more = menu_make_texts(1);
        if (!more) g.texts = 0;
        else if (more < 0 && menu_room()) { g.texts = 0; give_back(3); }
    }
}
static void on_making(void *unused, u32 a, u32 b, u32 c)
{
    const u32 t0 = now_us();
    u32 took;
    (void)unused; (void)a; (void)b; (void)c;
    g.making = 0;
    if (!g.painting && !(g.made && panel_moves())) {    /* a movement uses the sheets */
        chip_quiet(1);
        make_step();
        chip_quiet(0);
        took = now_us() - t0; ++g.make_steps;
        if (took > g.make_worst) g.make_worst = took;
    }
    if (differs()) g.making = timer_set(on_making, TIMER_MIN_MS);
    else if (g.wake && record_of(g.wake_id, g.wake)) nbt_hmi(CIC_INVALIDATE, g.wake, 0, 0, 0);      /* between two steps of the CIC: all of the screen is painted */
}
void get_ready(u32 window, u32 id)
{
    if (!differs()) return;
    g.wake = window; g.wake_id = id;
    if (g.making) return;
    beat();
    g.making = timer_set(on_making, TIMER_MIN_MS);
}
/* HmiMain has no video memory left: it comes first. The movements rest, then the main menu's texts go, if it is not up; then all, and the stock look is
 * there for a while. All of it comes back when there is room again (take_back, make_step). */
static int menu_is_up(void);
void give_back(int often)
{
    if (often == 1) try_later(g.got_at && now_us() - g.got_at < AGAIN_US);
    g.gave_at = now_or_1(); g.changed = 0;
    if (often == 1) panel_drop(1);
    else if (often == 2) { if ((!menu_is_up() || g.bare) && panel_covers(-1) != NBT_NO_APP) menu_drop(1); }          /* not while the menu is seen, or is about to be */
    else {
        menu_drop(2); panel_drop(2);
        g.made = g.cleared = g.texts = 0; g.rest = g.gave_at; g.lives = 1;
        g.patience = g.patience && now_us() - g.back_at < REST_MOST_US ? g.patience * 2 : REST_US;     /* needed again soon after: longer */
        if (g.patience > REST_MOST_US) g.patience = REST_MOST_US;
        say("the CIC needs the video memory itself: the stock look for now");
        house(HOUSE_MS);
    }
}
static void idle_in(unsigned ms);
static void on_idle(void *unused, u32 a, u32 b, u32 c)
{
    (void)unused; (void)a; (void)b; (void)c;
    g.idling = 0;
    if (g.timing || g.painting || g.fading || panel_moves() || now_us() - g.busy_at < QUIET_MS * 1000u) idle_in(QUIET_MS);
    else {
        int more;
        chip_quiet(1); more = ahead(1); chip_quiet(0);
        if (more) idle_in(more == LATER ? QUIET_MS : FRAME_MS);
    }
}
static void idle_in(unsigned ms)
{
    if (!g.idling) g.idling = timer_set(on_idle, ms);
}
void idle(void) { g.busy_at = now_us(); if (!g.idling && ahead(0)) idle_in(QUIET_MS); }
static void fade_tick(void)
{
    const u32 t0 = now_us();
    Buffer *const last = g.last, *const next = next_buffer();
    const int up = g.hooked && g.bg && !g.painting && record_of(g.bg_id, g.bg) && is_visible(g.bg), again = g.stock_again;
    unsigned apps;
    g.stock_again = 0;
    if (again && up && !g.shown) { nbt_hmi(CIC_INVALIDATE, g.bg, 0, 0, 0); paint_now(); return; }
    if (!skin_on() || !g.shown || g.painting) { settle(); return; }
    if (!up) { settle(); g.shown = 0; return; }
    apps = bit_of(d.app) | bit_of(d.old);
    if (g.target != d.app) {
        /* the wheel was faster than the change: the picture that is more visible goes away */
        const int from = d.old >= 0 && d.weight > 128 ? d.old : d.app;
        d.app = g.target;
        g.start = g.since; g.fading = 1;
        nbt_draw_fade(&d, from, (t0 - g.start) / 1000u);
    } else if (g.fading) nbt_draw_fade(&d, d.old, (t0 - g.start) / 1000u);
    else {                                              /* nothing changes: the other buffer gets what it misses */
        const u32 passes = g.cost.passes;
        if (!misses(next) || g.covered) {
            return;
        }
        if ((!next || !next->whole) && t0 - g.whole_at < QUIET_MS * 1000u) { fade_in(FRAME_MS); return; }      /* the CIC may be moving it */
        pay(next);
        paint_now();
        if (g.cost.passes == passes) return;
        if (g.last != last) g.absent = 0;
        else if (!next) g.single = 1;
        else if (++g.absent >= 4) {                     /* or we would paint for it for ever */
            if (next->line) view_end(next->line, next->size);
            memset(next, 0, sizeof *next);
            g.absent = 0;
        }
        return;
    }
    if (d.old < 0) g.fading = 0;
    all_miss(0, apps | bit_of(d.app) | bit_of(d.old));
    pay(next);
    paint_now();
    {
        const u32 took = now_us() - t0;
        ++g.cost.fades; g.cost.fade_us += took;
        if (g.fading) fade_in(took / 1000u < FRAME_MS ? FRAME_MS - took / 1000u : 0u);
        else if (g.cost.fades > 40 && g.cost.passes) {
            say("change: %u frames, %u us each; passes: %u, %u px and %u us each, at most %u us", (unsigned)g.cost.fades,
                (unsigned)(g.cost.fade_us / g.cost.fades), (unsigned)g.cost.passes, (unsigned)(g.cost.px / g.cost.passes),
                (unsigned)(g.cost.us / g.cost.passes), (unsigned)g.cost.worst);
            memset(&g.cost, 0, sizeof g.cost);
            house(HOUSE_MS);
        }
    }
}

/* The background belongs to the application in front (NBT: CHmiHomeApplication 0x81a39b6 asks it for its lineament). */
/* What a panel asks for while a pass runs is painted before that pass ends, so whatever takes turns here never comes to an end, and the HMI
 * hangs. However it comes about: at most 6 times, then 200 ms of rest. begin_pass() finds out by itself what is right. */
static int too_often(void)
{
    static u32 last, n, in;
    const u32 now = now_us();
    if (now - last > 200000 && in != panel_shows()) n = 0;
    if (n >= 6) return 1;
    last = now; in = panel_shows(); ++n;
    return 0;
}
void menu_below(int app)
{
    static int before = NBT_NO_APP - 1;
    static u32 since, turns;
    const int covered = app != NBT_NO_APP;
    if (!g.hooked || (covered == g.bare && (!covered || app == g.below))) return;
    if (too_often()) return;
    /* Two panels, one below the other, may both say so in one pass, and what is asked for is painted before the pass ends: without this
     * they would take turns for ever. The upper one is painted last and stays. */
    if (now_us() - since > 200000) turns = 0;
    if (app == before && (turns > 4 || now_us() - since < 100000)) return;
    ++turns;
    before = g.bare ? g.below : NBT_NO_APP; since = now_us();
    g.bare = covered; g.below = app;
    forget(0);
    if (g.shown && g.bg && is_visible(g.bg)) ask_whole();
}

void menu_again(void)
{
    if (!g.hooked || too_often()) return;
    forget(0);
    if (g.shown && g.bg && is_visible(g.bg)) ask_whole();
}
/* The background. The picture of its horizon ends hard: that is not below the panel of the main menu in its own place only. */
static void ground(const NbtRect *r, int bare)
{
    NbtRect left = *r;
    if (left.x2 > NBT_LEFT) left.x2 = NBT_LEFT;
    menu_ground(r);
    if (bare || menu_dx()) panel_horizon(&left);
}
int menu_app(void) { return g.target; }
int menu_app_of(int row) { return row >= 0 ? app_of(g.first + row) : -1; }
int menu_dx(void)
{
    const int dx = g.bg ? (int)R32(g.bg - CIC_BG_WINDOW + CIC_MENU_X) - NBT_SUB_X : 0;
    return dx < 0 && dx > -NBT_SUB_X ? dx : 0;
}
int menu_under(const NbtRect *r)
{
    if (menu_chip() <= 0 || !g.hooked) return 0;
    menu_prepare(1);
    ground(r, 1);
    return 1;
}
u32 menu_window(u32 *id) { *id = g.bg_id; return g.bg; }
/* The buffers of the screen have had pictures of another kind: who paints next starts again. */
void screens_forget(void)
{
    int i, k;
    forget(0); g.paid = 0;
    for (i = 0; i < BUFFERS; ++i) for (k = 0; k < 4; ++k) g.buffer[i].has[k].key = 0;
}

void screens_same(void)
{
    int i;
    if (g.last) for (i = 0; i < BUFFERS; ++i) if (g.buffer[i].vram && &g.buffer[i] != g.last) {
        Buffer *const b = &g.buffer[i];
        b->whole = g.last->whole; b->rows = g.last->rows; b->apps = g.last->apps; b->n = g.last->n;
        memcpy(b->more, g.last->more, sizeof b->more); memcpy(b->has, g.last->has, sizeof b->has);
    }
    g.paid = 0;
}

/* ---- the functions ---- */
/* Decides what this pass is; whole = all of the menu that can be seen is painted in it. 1 = ours */
/* Remember what comes now, in case it is the last thing. -1 = no file. In a pass the chip is ours, and all who draw wait for it: not for the disk, too. */
int guard_file(const char *name, int tries)
{
    char n[2];
    int bad;
    n[0] = (char)('1' + tries); n[1] = '\n';
    chip_pause(1);
    bad = put_file(name, n, 2, 1);
    chip_pause(0);
    return bad;
}
/* So many starts in a row ended early: 2 are too many for this one; 3 = it lived without ours, so we try again, and 4 = that ended early, too: until the
 * owner turns it on. 5 = a start after that. */
int guard_tries(const char *name)
{
    char path[96], n = 0;
    int fd, tries = 0;
    snprintf(path, sizeof path, "%s/%s", g.home, name);
    fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    if (read(fd, &n, 1) == 1 && n > '0' && n <= '9') tries = n - '0';
    close(fd);
    return tries;
}
int guard_refuses(int tries) { return tries == 2 || tries > 3; }
void guard_forgive(const char *name, int *tries, u32 since)       /* core_tick */
{
    const u32 ms = (now_us() - since) / 1000u;
    if (*tries != 2 && *tries != 4) return;
    if (ms < GUARD_MS) house(GUARD_MS - ms); else { put_file(name, *tries == 2 ? "3\n" : "5\n", 2, 1); ++*tries; }
}
static int ended_early(const char *name) { const int tries = guard_tries(name); return tries && tries != 3 && tries != 5; }       /* the last start, with ours */
static int guard(void)
{
    if (g.guarded != 1 && guard_file("guard_paint", g.tries) != 0) { fail("no guard file"); return -1; }
    g.guard_since = now_us(); g.guard_beats = g.beats; g.guarded = 1;
    house(GUARD_MS);
    return 0;
}
static int begin_pass(u32 window, u32 ctx, int whole)
{
    const u32 id = R32(ctx + CIC_CTX_ID), record = record_of(id, window);
    u32 list;
    int row, changed;
    const int was = g.shown;
    g.ask ^= 1; g.asked[g.ask].n = 0; g.at = 0;         /* what we asked for is painted now */
    if (!record || R32(ctx + CIC_CTX_X) || R32(ctx + CIC_CTX_Y) || R32(ctx + CIC_CTX_W) != NBT_W || R32(ctx + CIC_CTX_H) != NBT_H) return 0;
    list = find_list(record);
    if (!list) return 0;
    if (!g.guarded && guard()) return 0;                /* our pictures are made after it */
    if (!g.made) return 0;                              /* get_ready() is at work */
    if (!g.armed) { if (guard()) return 0; g.armed = 1; }
    g.to = screen_buffer();
    if (!g.to) return 0;
    {
        const int app = panel_covers(menu_opacity(window)), covered = app != NBT_NO_APP;
        if (g.bare != covered) { g.bare = covered; g.shown = 0; }
        g.below = app;
    }
    if (g.bg != window || g.bg_id != id || g.list != list) { g.bg = window; g.bg_id = id; g.list = list; g.shown = 0; g.rows = 0; g.first = 0; }
    if (g.dx != menu_dx()) { g.dx = menu_dx(); forget(0); }
    changed = read_rows();
    if (changed < 0) { g.rows = 0; return 0; }
    row = selected_row();
    g.layer = R32(ctx + CIC_CTX_LAYER);
    if (changed || !g.shown) {
        forget(0);
        g.title_len = text_of_id(nbt_draw_title_id(&d), g.title);
        scroll_to(row);
        if (set_rows()) { fail("a letter that is not in NBT's font"); return 0; }
        d.focus = -2;                                   /* its text may be another one */
    }
    if (g.bare && (g.target != g.below || d.app != g.below || d.old >= 0)) {
        g.target = g.below;                             /* at once, as the picture of the submenu beside it */
        settle(); forget(0);
    }
    if (whole && g.shown && !changed) {                 /* all of it is painted now; a change of the background goes on */
        if (d.focus != row - g.first) {
            if (scroll_to(row)) { set_rows(); forget(0); }
            all_miss(1u << (d.focus >= 0 && d.focus < NBT_ROWS ? d.focus : NO_ROW), 0);
            nbt_draw_focus(&d, row - g.first, app_of(row));
        }
        if (!g.bare && g.target != app_of(row)) { g.target = app_of(row); g.since = now_us(); fade_in(TIMER_MIN_MS); }
    } else if (whole || !g.shown) {
        if (d.focus != row - g.first || d.icon_app != app_of(row)) nbt_draw_focus(&d, row - g.first, app_of(row));
        g.target = g.bare ? g.below : app_of(row);
        settle();                                       /* not whole: the rest is still the stock picture, pay() asks for it */
    } else if (!g.bare && (d.focus != row - g.first || g.target != app_of(row))) {
        if (d.focus == -2) forget(0);
        change_focus(row);
    }
    if (!g.bare && !was && !panel_moves() && menu_texts_new() && menu_make_texts(0)) { g.texts = 1; get_ready(window, id); return 0; }
    if (menu_prepare(g.bare) != 0) { g.texts = 1; get_ready(window, id); return 0; }           /* HmiMain has the memory of its texts. Before anything is asked for: that is painted before this pass ends */
    if (g.paid && g.paid != g.to) g.paid->whole = 0;    /* it was meant for another buffer: that one starts again */
    g.paid = 0;
    if (whole) {
        if (!asked(0, 0, NBT_W, NBT_H)) { forget(g.to); g.whole_at = now_us(); }        /* the menu comes back: who knows what the other one has */
        has_all(g.to);
    } else if (misses(g.to)) pay(g.to);                 /* goes on with these before anything is shown */
    g.last = g.to;
    return 1;
}
u32 menu_look(void) { return (u32)(d.focus & 255) | (u32)(d.icon_app & 255) << 8 | (u32)(d.app & 255) << 16; }
void ground_until(int x) { if (x > status_bar_x()) g.bar_ground = 1; }
static void draw(const int *r)
{
    NbtRect a;
    int i;
    a.x1 = r[0] > 0 ? r[0] : 0; a.y1 = r[1] > 0 ? r[1] : 0;
    a.x2 = r[0] + r[2] < NBT_W ? r[0] + r[2] : NBT_W; a.y2 = r[1] + r[3] < NBT_H ? r[1] + r[3] : NBT_H;
    if (!g.bare && a.x2 < NBT_W && panel_all_wide()) a.x2 = NBT_W;
    if (g.bare && a.x2 > panel_hides()) a.x2 = panel_hides();
    ground_until(a.x2);
    if (a.x1 >= a.x2 || a.y1 >= a.y2) return;
    if (!asked(a.x1, a.y1, a.x2, a.y2) && !(g.bare && panel_strip(a.x1, a.y1, a.y2))) for (i = 0; i < BUFFERS; ++i) {        /* the CIC's own: the other buffer needs it, too */
        Buffer *const q = &g.buffer[i];
        if (q == g.to || !q->whole) continue;
        if (q->n == (int)(sizeof q->more / sizeof *q->more)) q->whole = 0; else q->more[q->n++] = a;
    }
    ground(&a, g.bare);
    if (!g.bare && panel_menu_waits()) { panel_menu_back(&a, menu_dx()); menu_waits(&a, menu_dx()); }
    else if (!g.bare) menu_paint(&a, menu_dx());
    else if (panel_edges()) panel_behind(&a);
    if (menu_chip() < 0) fail("the chip does not copy");
    g.px += (a.x2 - a.x1) * (a.y2 - a.y1);
}
void update_rect(u32 ctx, int r[5])
{
    r[0] = r[1] = r[2] = r[3] = r[4] = 0;
    nbt_hmi(CIC_UPDATE_RECT, nbt_hmi(CIC_WINDOW_MGR, 0, 0, 0, 0), R32(ctx + CIC_CTX_ID), (u32)r, 0);
}
void update_area(u32 ctx, NbtRect *a)
{
    int r[5];
    update_rect(ctx, r);
    a->x1 = r[0] > 0 ? r[0] : 0; a->y1 = r[1] > 0 ? r[1] : 0;
    a->x2 = r[0] + r[2] < NBT_W ? r[0] + r[2] : NBT_W; a->y2 = r[1] + r[3] < NBT_H ? r[1] + r[3] : NBT_H;
}
static u32 hook_background(u32 window, u32 ctx, u32 event, u32 more)
{
    const unsigned kind = R8(event + CIC_EVENT_KIND);
    if (kind == 2) {
        const u32 t0 = now_us();
        int r[5];
        update_rect(ctx, r);
        if (!g.painting) {
            const int was = g.shown;
            if (skin_on()) { beat(); step_now = "main menu"; }
            g.painting = 1; g.px = 0; g.us = 0; g.bar_ground = 0;
            get_ready(window, R32(ctx + CIC_CTX_ID));
            if (r[0] <= 0 && r[1] <= 0 && r[3] >= NBT_H && !part_of_ours(r)) g.covered = r[2] < NBT_W;     /* all of it that can be seen */
            g.nbt = skin_on() && begin_pass(window, ctx, all_is_painted() || (r[0] <= 0 && r[1] <= 0 && r[2] >= NBT_W && r[3] >= NBT_H));
            g.shown = g.nbt;
            if (!g.nbt) forget(0);
            if (was && !g.nbt) { nbt_hmi(CIC_INVALIDATE, window, 0, 0, 0); g.stock_again = 1; fade_in(FRAME_MS); }
        }
        if (g.nbt) {
            draw(r);
            g.us += now_us() - t0;
            return 0;
        }
    } else if (g.nbt) {                                 /* event 5 comes once per rectangle, too */
        if (g.painting && kind == 5) {
            g.painting = 0;
            __asm__ __volatile__("synco" : : : "memory");
            if (g.failed) nbt_hmi(CIC_INVALIDATE, window, 0, 0, 0);
            ++g.cost.passes; g.cost.px += (u32)g.px; g.cost.us += g.us;
            if (g.us > g.cost.worst) g.cost.worst = g.us;
            /* Something in front: no pass of our own, the other buffer may hold an older one of it. The CIC's next pass gets what is missing. */
            if (!g.fading && !g.failed && !g.covered) {
                if (!g.single && misses(next_buffer())) fade_in(FRAME_MS);
            }
            idle();
        }
        return 0;
    } else if (kind == 5) g.painting = 0;
    return nbt_hmi(CIC_BG_PAINT, window, ctx, event, more);
}
static u32 hook_list(u32 window, u32 ctx, u32 event, u32 more)
{
    if (g.nbt && window - CIC_LIST_WINDOW == g.list) return 0;
    return nbt_hmi(CIC_LIST_PAINT, window, ctx, event, more);
}
/* 1 = the main menu that is on the screen is ours */
static int menu_is_up(void)
{
    const u32 record = g.shown && skin_on() ? record_of(g.bg_id, g.bg) : 0;
    return record && is_visible(g.bg) && find_list(record) == g.list;
}
static u32 hook_bar(u32 window, u32 ctx, u32 event, u32 more)
{
    const u32 bar = window - CIC_BAR_WINDOW, a = bar + CIC_BAR_BACK + CIC_PART_SHOWN, b = bar + CIC_BAR_BACK_2 + CIC_PART_SHOWN;
    u32 was_a, was_b, r;
    if (!menu_is_up() && panel_covers(-1) == NBT_NO_APP) return nbt_hmi(CIC_BAR_PAINT, window, ctx, event, more);
    if (!g.bar) {
        say("status bar: %d,%d %ux%u layer %u, menu layer %u", (int)R32(ctx + CIC_CTX_X), (int)R32(ctx + CIC_CTX_Y), (unsigned)R32(ctx + CIC_CTX_W),
            (unsigned)R32(ctx + CIC_CTX_H), (unsigned)R32(ctx + CIC_CTX_LAYER), (unsigned)g.layer);
        house(HOUSE_MS);
    }
    if (g.bar != window) { g.bar = window; g.bar_id = R32(ctx + CIC_CTX_ID); if (bar_on_title()) menu_again(); }        /* what lies below did not know it yet */
    g.bar_id = R32(ctx + CIC_CTX_ID);
    /* A second time on themselves the texts get bolder: once on each ground (a list that closes paints none), and not for a piece of the place it has left,
     * which may lie across the new one. */
    if (g.nbt && R8(event + CIC_EVENT_KIND) == 2) {
        const int x = (int)R32(ctx + CIC_CTX_X), y = (int)R32(ctx + CIC_CTX_Y), end = x + (int)R32(ctx + CIC_CTX_W), low = y + (int)R32(ctx + CIC_CTX_H);
        NbtRect r;
        int all;
        update_area(ctx, &r);
        all = r.x1 <= x && r.x2 >= (end < NBT_W ? end : NBT_W) && r.y1 <= y && r.y2 >= low;
        if (!g.bar_ground || (!all && (r.x1 < x || r.x2 > end))) return 0;
        if (all) g.bar_ground = 0;
    }
    /* The CIC lets its texts and icons come step by step when the main menu comes (its paint asks for no more than what it was told last). Our movement is over by
     * then and has it whole: it would go grey and come back (car, 0.11.23). 0 = it is not to be seen. */
    if (R8(window + CIC_WINDOW_ALPHA) && R8(window + CIC_WINDOW_ALPHA) < 255u) nbt_hmi(virtual_of(window, CIC_WINDOW_OPACITY), window, 255u, 0, 0);
    was_a = R32(a); was_b = R32(b);
    R32(a) = R32(b) = 0;
    panel_bar(1);
    r = nbt_hmi(CIC_BAR_PAINT, window, ctx, event, more);
    panel_bar(0);
    R32(a) = was_a; R32(b) = was_b;
    return r;
}
/* The wheel: CHmiList::select has stored the new row and tells its peer. The stock one asks for the whole list. */
static u32 hook_selected(u32 list, u32 old)
{
    int row;
    if (!g.shown || !skin_on() || list != g.list || g.painting) return nbt_hmi(CIC_LIST_SELECTED, list, old, 0, 0);
    row = selected_row();
    if (row >= g.rows) return nbt_hmi(CIC_LIST_SELECTED, list, old, 0, 0);
    if (row - g.first != d.focus && !nbt_hmi(CIC_IS_HELD, list + CIC_LIST_WINDOW, 0, 0, 0)) change_focus(row);
    return 0;
}

/* ---- on and off ---- */
/* The HMI may paint while these words change: the others do what the stock ones do until the last one took a pass. */
static const struct { u32 slot, stock; u32 (*ours)(); } HOOKS[] = {
    {CIC_SLOT_PICTURE, CIC_PICTURE_READ, (u32 (*)())hook_picture},
    {CIC_SLOT_DIAL_PAINT, CIC_DIAL_PAINT, (u32 (*)())hook_dial},
    {CIC_SLOT_KEY_RESET, CIC_KEY_RESET, (u32 (*)())hook_key},
    {CIC_SLOT_KEY_DONE, CIC_KEY_DONE, (u32 (*)())hook_key_done},
    {CIC_SLOT_LIST_SELECTED, CIC_LIST_SELECTED, (u32 (*)())hook_selected},
    {CIC_SLOT_LIST_PAINT, CIC_LIST_PAINT, (u32 (*)())hook_list},
    {CIC_SLOT_BAR_PAINT, CIC_BAR_PAINT, (u32 (*)())hook_bar},
    {CIC_SLOT_BG_PAINT, CIC_BG_PAINT, (u32 (*)())hook_background},
    {CIC_SLOT_BUTTON_PAINT, CIC_BUTTON_PAINT, (u32 (*)())hook_button},              /* the last PANEL_HOOKS: left out when the panel cannot work */
    {CIC_SLOT_ROW_HELD, CIC_ROW_HELD, (u32 (*)())hook_row_held},
    {CIC_SLOT_BUTTON_HELD, CIC_BUTTON_HELD, (u32 (*)())hook_button_held},
    {CIC_SLOT_GAUGE_PAINT, CIC_GAUGE_PAINT, (u32 (*)())hook_gauge},
    {CIC_SLOT_LABEL_PAINT, CIC_LABEL_PAINT, (u32 (*)())hook_label},
    {CIC_SLOT_FORM_PAINT, CIC_FORM_PAINT, (u32 (*)())hook_form},
    {CIC_SLOT_STATIC_PAINT, CIC_STATIC_PAINT, (u32 (*)())hook_static},
    {CIC_SLOT_LED_PAINT, CIC_LED_PAINT, (u32 (*)())hook_led},
    {CIC_SLOT_SEAT_PAINT, CIC_SEAT_PAINT, (u32 (*)())hook_seat},
    {CIC_SLOT_FIELD_PAINT, CIC_FIELD_PAINT, (u32 (*)())hook_field},
    {CIC_SLOT_SEPARATOR_PAINT, CIC_SEPARATOR_PAINT, (u32 (*)())hook_separator},
    {CIC_SLOT_ONLINE_PAINT, CIC_ONLINE_PAINT, (u32 (*)())hook_online},
    {CIC_SLOT_SPELLER_PAINT, CIC_SPELLER_PAINT, (u32 (*)())hook_speller},
    {CIC_SLOT_MATCH_PAINT, CIC_MATCH_PAINT, (u32 (*)())hook_match_wheel},
    {CIC_SLOT_PHONE_PAINT, CIC_PHONE_PAINT, (u32 (*)())hook_phone_wheel},
    {CIC_SLOT_WHEEL_PAINT, CIC_WHEEL_PAINT, (u32 (*)())hook_wheel},
    {CIC_SLOT_FREQUENCY_PAINT, CIC_FREQUENCY_PAINT, (u32 (*)())hook_frequency},
    {CIC_SLOT_SPLIT_PAINT, CIC_SPLIT_PAINT, (u32 (*)())hook_split},
    {CIC_SLOT_SPLIT_TEXT_PAINT, CIC_SPLIT_TEXT_PAINT, (u32 (*)())hook_split_text},
    {CIC_SLOT_SPLIT_MAP_PAINT, CIC_SPLIT_MAP_PAINT, (u32 (*)())hook_split_map},
    {CIC_SLOT_OPTION_PAINT, CIC_PANEL_PAINT, (u32 (*)())hook_option},
    {CIC_SLOT_FULL_PAINT, CIC_PANEL_PAINT, (u32 (*)())hook_panel},
    {CIC_SLOT_ON_MAP_PAINT, CIC_PANEL_PAINT, (u32 (*)())hook_panel},
    {CIC_SLOT_TOOL_PAINT, CIC_PANEL_PAINT, (u32 (*)())hook_panel},
    {CIC_SLOT_TUI_PAINT, CIC_TUI_PAINT, (u32 (*)())hook_tui},
    {CIC_SLOT_PANEL_PAINT, CIC_PANEL_PAINT, (u32 (*)())hook_panel},
};
enum { HOOK_COUNT = sizeof HOOKS / sizeof *HOOKS, PANEL_HOOKS = 26 };
int find(void *process, const char *name, void *out)
{
    void *const p = dlsym(process, name);
    if (!p) { say("no %s", name); return -1; }
    memcpy(out, &p, sizeof p);
    return 0;
}
static int hook(void)
{
    static const struct { u32 at, n, sum; } F[] = CIC_FUNCTIONS;
    void *const self = dlopen(0, RTLD_NOW);
    static const struct { const char *name; u32 at; } TABLES[] = {
        {CIC_VT_BG_NAME, CIC_VT_BG}, {CIC_VT_LIST_NAME, CIC_VT_LIST}, {CIC_VT_BAR_NAME, CIC_VT_BAR}, {CIC_VT_PANEL_NAME, CIC_VT_PANEL},
        {CIC_VT_OPTION_NAME, CIC_VT_OPTION}, {CIC_VT_SPLIT_NAME, CIC_VT_SPLIT}, {CIC_VT_SPLIT_TEXT_NAME, CIC_VT_SPLIT_TEXT}, {CIC_VT_SPLIT_MAP_NAME, CIC_VT_SPLIT_MAP},
        {CIC_VT_FULL_NAME, CIC_VT_FULL}, {CIC_VT_ON_MAP_NAME, CIC_VT_ON_MAP}, {CIC_VT_TOOL_NAME, CIC_VT_TOOL}, {CIC_VT_TUI_NAME, CIC_VT_TUI}, {CIC_VT_ONLINE_NAME, CIC_VT_ONLINE},
        {CIC_VT_SPELLER_NAME, CIC_VT_SPELLER}, {CIC_VT_SEPARATOR_NAME, CIC_VT_SEPARATOR}, {CIC_VT_FORM_NAME, CIC_VT_FORM}, {CIC_VT_FIELD_NAME, CIC_VT_FIELD}, {CIC_VT_STATIC_NAME, CIC_VT_STATIC}, {CIC_VT_LED_NAME, CIC_VT_LED},
        {CIC_VT_SEAT_NAME, CIC_VT_SEAT}, {CIC_VT_BUTTON_NAME, CIC_VT_BUTTON},
        {CIC_VT_GAUGE_NAME, CIC_VT_GAUGE}, {CIC_VT_DIAL_NAME, CIC_VT_DIAL}, {CIC_VT_LABEL_NAME, CIC_VT_LABEL}, {CIC_VT_KEY_NAME, CIC_VT_KEY}, {CIC_VT_ROWS_NAME, CIC_VT_ROWS}, {CIC_VT_ANY_BUTTON_NAME, CIC_VT_ANY_BUTTON}};
    unsigned i, panels;
    if (!self || find(self, CIC_IDRAW_NAME, &g.idraw) || find(self, "gf_surface_get_info", &g.surface_info)) return -1;
    for (i = 0; i < sizeof TABLES / sizeof *TABLES; ++i) {
        u32 at = 0;
        if (find(self, TABLES[i].name, &at)) return -1;
        if (at != TABLES[i].at) { say("another HmiMain: table %s at %08x", TABLES[i].name, (unsigned)at); return -1; }
    }
    for (i = 0; i < sizeof F / sizeof *F; ++i)
        if (fnv(F[i].at, F[i].n) != F[i].sum) { say("another HmiMain: function at %08x", (unsigned)F[i].at); return -1; }
    for (i = 0; i < HOOK_COUNT; ++i)
        if (R32(HOOKS[i].slot) != HOOKS[i].stock) { say("table word %08x is %08x", (unsigned)HOOKS[i].slot, (unsigned)R32(HOOKS[i].slot)); return -1; }
    if (chip_start(self) != 0) say("no copies by the chip");
    panels = panel_start(self) == 0;
    chip_hook(1);
    g.hooked = 1;
    for (i = 0; i < HOOK_COUNT - PANEL_HOOKS * !panels; ++i) R32(HOOKS[i].slot) = (u32)HOOKS[i].ours;
    say("the main menu is ours%s", panels ? ", the submenus too" : "");
    return 0;
}
static void start_again(void)
{
    g.refused = g.failed = 0;
    if (start_loader() != 0) fail("no thread");
    house(HOUSE_MS);                                    /* core_tick waits for it */
}
static void core_tick(void)
{
    g.posted = 0;
    pthread_mutex_lock(&house_lock);                    /* the framework has four threads */
    if (!g.hooked && !g.failed) {
        if (g.ready < 0) fail("no pack");
        else if (!g.ready) house(HOUSE_MS);
        else if (hook() != 0) fail("nothing was changed");
    }
    if (!g.loaded && (g.failed || g.guarded)) { g.loaded = 1; drop_file("guard_load"); }        /* from here on guard_paint counts, or nothing of ours runs */
    guard_forgive("guard_paint", &g.tries, g.load_from);
    if (g.refused && g.tries == 3) { say("HmiMain lives: once more"); start_again(); }
    if (g.guarded == 1) {
        const u32 ms = (now_us() - g.guard_since) / 1000u;
        if (!g.lives && (ms < GUARD_MS || g.beats == g.guard_beats)) house(ms < GUARD_MS ? GUARD_MS - ms : BEAT_MS);      /* no answer: it may hang */
        else { g.guarded = 2; drop_file("guard_paint"); }
    }
    look_for_beat();
    panel_tick();
    log_save(0);
    pthread_mutex_unlock(&house_lock);
}
static int core_open(const char *home, NbtPostFn post_fn)
{
    if (g.post || !home || strlen(home) >= sizeof g.home || !post_fn) return -1;
    strcpy(g.home, home);
    g.post = post_fn;
    g.target = -1;
    g.on = !has_file("off");
    keep_file("nbt.log", ended_early("guard_paint") || ended_early("guard_panel") ? "nbt.log.bad" : "nbt.log.1");       /* what the last start said; the next ones must not take the place of a bad one */
    say("NBT skin " NBT_VERSION "%s%s", g.on ? "" : ", turned off", has_file("hung") ? ", the last start hung" : "");
    g.load_from = now_us();
    g.tries = guard_tries("guard_paint");
    g.refused = guard_refuses(g.tries);
    if (g.refused) fail("starts ended early while it painted: HmiMain, or the CIC went off");
    else if (start_loader() != 0) fail("no thread");
    house(HOUSE_MS);
    return 0;
}
/* Comes from the row in Settings, where the main menu is not on the screen: its next paint has the other look. If it were on
 * the screen, the next area it paints would bring all of it (hook_background, begin_pass). */
static int core_is_on(void) { return g.on && !g.refused; }
static int core_toggle(void)
{
    pthread_mutex_lock(&house_lock);                    /* core_tick writes and deletes the same files */
    g.on = !core_is_on(); g.rest = g.patience = 0;
    g.lives = !g.on;                                    /* it did not end while it painted ours: nothing to count at the next start */
    if (g.on) {
        drop_file("off"); drop_file("hung");
        if (g.refused) {                                /* it is wanted again: now */
            drop_file("guard_paint");
            g.tries = 0; start_again();
        }
        drop_file("guard_panel");
    } else put_file("off", "1\n", 2, 0);
    keep();
    say("turned %s", g.on ? "on" : "off");
    house(HOUSE_MS);
    pthread_mutex_unlock(&house_lock);
    return g.on;
}
static const char *core_state(void)
{
    if (g.refused) return "Off: starts ended early. On starts it";
    if (g.failed) return "It does not run, see the USB report";
    if (!g.on && has_file("hung")) return "Turned off: the CIC did not respond";
    if (panel_refused()) return panel_refused() > 3 && has_file("guard_panel") ? "Submenus are off: turn it off and on" : "The submenus come with the next start";
    return g.hooked ? "Look of the main menu" : "Loading the pictures...";
}
static void core_close(void)
{
    int i;
    if (!g.hooked) return;
    for (i = HOOK_COUNT - 1; i >= 0; --i) if (R32(HOOKS[i].slot) == (u32)HOOKS[i].ours) R32(HOOKS[i].slot) = HOOKS[i].stock;
    panel_end();
    chip_hook(0);
    g.hooked = 0;
}

__attribute__((visibility("default"))) const NbtCoreV1 *nbt_core_query(void)
{
    static const NbtCoreV1 core = {NBT_CORE_ABI, sizeof(NbtCoreV1), core_open, core_tick, core_toggle, core_is_on, core_close, core_state};
    return &core;
}
