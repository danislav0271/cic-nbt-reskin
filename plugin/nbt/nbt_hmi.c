/*
 * NBT.so: the skin's own HMI plugin (flash, /mnt/EFS_RO/Hmi/data/ro/Plugins/NBT; HmiMain keeps 4 characters of a folder
 * name). HmiMain loads it at boot. After cic-m-info's MInfo.so, whose interfaces are proven in the car.
 *
 * It makes the bmw::PluginApp with one row in Settings, "NBT menu", whose page has the choices On and Off; waits in a
 * thread of its own until the hard disk has core.so, loads it and gives it time on the plugin framework's threads (never on
 * the one that paints, see nbt_core.h). No static constructors.
 *
 * guard_load on the disk counts starts: written before core.so is loaded, deleted when HmiMain lived on for 10 s. After
 * three starts without that, core.so is not loaded any more and the CIC is as it came from BMW.
 */
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "nbt_core.h"

#define HOME "/mnt/hbdebug/nbt"
#define TRACE "/tmp/nbt_hmi.txt"
enum { ACTION_ON = 16, ACTION_OFF = 17, MODEL_LABEL = 37, MODEL_ON = 38, MODEL_OFF = 39, PAGE = 40,    /* ids of NBT.xml */
       EVENT_FOCUS = 1,                             /* a page came to the front (cic-m-info, in the car) */
       APP_BYTES = 512,                             /* bmw::PluginApp uses 248 (cic-m-info, hmi_real_test.py) */
       TRIES = 3 };

typedef struct { void *object; int (*stub)(void *object, const void *map); } Delegate;
typedef struct {
    unsigned opaque[3];
    void *(*create)(void *dispatcher, const char *name, const void *deps, const void *params);
    void (*destroy)(void *app);
} PluginAppInfo;

static struct {
    void *(*op_new)(unsigned);
    void (*ctor)(void *app, void *dispatcher, void *name, const void *deps, const void *params);
    void (*add_map)(void *app, unsigned action, const Delegate *d);
    void (*add_event)(void *app, unsigned component, unsigned event, const Delegate *d);
    void (*post)(void *app, void *runnable, unsigned ms);
    void (*update_text)(void *app, unsigned model, const void *text);
    void (*update_bool)(void *app, unsigned model, unsigned char value);
    void *(*wstr_ctor)(void *s, const unsigned short *text);
    void (*wstr_dtor)(void *s);
    void *(*str_ctor)(void *s, const char *text);
    void (*str_dtor)(void *s);
} B;
static const char *const NAMES[] = {
    "_Znwj",
    "_ZN3bmw9PluginAppC1ERNS_11IDispatcherENS_11BasicStringIcEERKNS_6BundleES7_",
    "_ZN3bmw9PluginApp17addHandlerWithMapEjRKNS_8DelegateIbRKNS_3MapIjNS_7VariantEEEvvvEE",
    "_ZN3bmw9PluginApp17addHandlerWithMapEjjRKNS_8DelegateIbRKNS_3MapIjNS_7VariantEEEvvvEE",
    "_ZN3bmw9PluginApp4postEPNS_8RunnableEj",
    "_ZN3bmw9PluginApp11updateModelEjRKNS_11BasicStringItEE",
    "_ZN3bmw9PluginApp11updateModelEjb",
    "_ZN3bmw11BasicStringItEC1EPKt",
    "_ZN3bmw11BasicStringItED1Ev",
    "_ZN3bmw11BasicStringIcEC1EPKc",
    "_ZN3bmw11BasicStringIcED1Ev",
};
typedef char nbt_names[sizeof NAMES / sizeof *NAMES == sizeof B / sizeof(void *) ? 1 : -1];

static void *g_app;
static const NbtCoreV1 *g_core;
enum { WAITING, ON_DISK, LOADED, REFUSED, NEVER };
static volatile int g_state;                        /* WAITING -> ON_DISK by waiter(); then run() */
static pthread_mutex_t g_loading = PTHREAD_MUTEX_INITIALIZER;
static void post(unsigned ms);

static char g_trace[256];
static void trace(const char *what)                 /* a line in RAM; the USB installer copies it */
{
    const size_t n = strlen(g_trace), a = strlen(what);
    int f;
    if (n + a + 2 > sizeof g_trace) return;
    memcpy(g_trace + n, what, a);
    g_trace[n + a] = '\n'; g_trace[n + a + 1] = 0;
    f = open(TRACE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (f < 0) return;
    if (write(f, g_trace, n + a + 1) < 0) { /* nothing to do about it */ }
    close(f);
}

static int put_count(char count)
{
    const int f = open(HOME "/guard_load", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int bad;
    if (f < 0) return -1;
    bad = write(f, &count, 1) != 1 || fsync(f) != 0;
    close(f);
    return bad ? -1 : 0;
}

/* ---- the disk, in a thread: it may not be there yet, or be slow ---- */
static void *waiter(void *unused)
{
    struct stat st;
    char buf[4096], count = '0';
    int i, n, f;
    (void)unused;
    sleep(3);                                       /* the HMI starts first */
    for (i = 0; stat(HOME "/core.so", &st) != 0; ++i) {
        if (i == 60) { trace("no core.so"); g_state = NEVER; return 0; }
        sleep(2);
    }
    f = open(HOME "/guard_load", O_RDONLY);
    if (f >= 0) { if (read(f, &count, 1) != 1 || count < '0' || count > '9') count = '0'; close(f); }
    if (count == '0' + TRIES || count > '1' + TRIES) {      /* this start goes without it; if it lives, the next one tries once more, as with guard_paint */
        trace("core.so not loaded: three starts ended early"); g_state = REFUSED;
        sleep(30);
        if (g_state == REFUSED && count == '0' + TRIES) put_count('1' + TRIES);
        return 0;
    }
    if (put_count((char)(count + 1)) != 0) { trace("no guard file"); g_state = NEVER; return 0; }
    f = open(HOME "/core.so", O_RDONLY);            /* into the disk cache, for a quick dlopen */
    if (f >= 0) { while (read(f, buf, sizeof buf) > 0) { } close(f); }
    g_state = ON_DISK;
    /* PluginAppHandler::enqueue drops what is posted before HmiMain has called PluginApp::start: ask until run() was there */
    for (i = 0, n = 0; i < 300 && n < 10; ++i) {
        if (g_state == ON_DISK) post(10); else ++n;
        sleep(1);
    }
    unlink(HOME "/guard_load"); sync();
    return 0;
}
static int start_waiter(void)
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
    sp.sched_priority = 8;
    pthread_attr_setschedparam(&a, &sp);
    rc = pthread_create(&t, &a, waiter, 0);
    pthread_attr_destroy(&a);
    return rc;
}

/* ---- time: bmw::Runnable = {vptr}; vtable {offset, typeinfo, D1, D0, run}. Static, never freed. ---- */
static void nothing(void *self) { (void)self; }
static void *g_vt[5];
static void *g_runnable;
static void post(unsigned ms) { if (g_app) B.post(g_app, &g_runnable, ms); }

static void label(const char *ascii)
{
    unsigned short w[48];
    unsigned s[4], n = 0;
    if (!g_app) return;
    for (; ascii[n] && n < 47; ++n) w[n] = (unsigned char)ascii[n];
    w[n] = 0;
    B.wstr_ctor(s, w);
    B.update_text(g_app, MODEL_LABEL, s);
    B.wstr_dtor(s);
}
/* The page: the dot is at On or Off. Before core.so runs it is at Off, and the label says why. */
static const char *volatile g_told;
static void show_state(void)
{
    const int on = g_core && g_core->is_on();
    if (!g_app) return;
    B.update_bool(g_app, MODEL_ON, (unsigned char)on);
    B.update_bool(g_app, MODEL_OFF, (unsigned char)!on);
    g_told = g_core ? g_core->state() : 0;
    label(g_core ? g_told : g_state == REFUSED ? "Off: starts ended early. On starts it" : g_state == NEVER ? "It does not run, see the USB report" : "Starting...");
}
static void load_core(void)
{
    void *const lib = dlopen(HOME "/core.so", RTLD_NOW);
    void *const q = lib ? dlsym(lib, NBT_CORE_QUERY) : 0;
    NbtCoreQueryFn query;
    const NbtCoreV1 *core;
    memcpy(&query, &q, sizeof query);
    core = q ? query() : 0;
    if (!core || core->abi != NBT_CORE_ABI || core->struct_size < sizeof *core || core->open(HOME, post) != 0) {
        g_state = NEVER; trace("core.so does not work"); return;
    }
    g_core = core;                                  /* never unloaded */
    g_state = LOADED;
    trace("core.so runs");
    show_state();
}
static void run(void *self)
{
    (void)self;
    if (!g_app) return;
    pthread_mutex_lock(&g_loading);                 /* the framework has four threads */
    if (g_state == ON_DISK) load_core();
    pthread_mutex_unlock(&g_loading);
    if (g_core) { g_core->tick(); if (g_core->state() != g_told) show_state(); }
}
static int choose(int on)
{
    if (g_core && !g_core->is_on() != !on) g_core->toggle();
    if (on && g_state == REFUSED) {                 /* it is wanted again: now */
        g_state = WAITING; unlink(HOME "/guard_load");
        if (start_waiter() != 0) g_state = NEVER;
    }
    show_state();                                   /* always: the HMI may have moved the dot by itself */
    return 1;
}
static int on_on(void *object, const void *map) { (void)object; (void)map; return choose(1); }
static int on_off(void *object, const void *map) { (void)object; (void)map; return choose(0); }
/* what was told before the HMI had taken the plugin in is lost: once more when the page opens */
static int on_page(void *object, const void *map) { (void)object; (void)map; show_state(); return 1; }

/* ---- factory ---- */
static int resolve(void)
{
    void *const self = dlopen(0, RTLD_NOW);
    unsigned i;
    if (!self) return -1;
    for (i = 0; i < sizeof NAMES / sizeof *NAMES; ++i) {
        void *const p = dlsym(self, NAMES[i]);
        if (!p) { trace(NAMES[i]); return -1; }
        memcpy((char *)&B + i * sizeof p, &p, sizeof p);
    }
    return 0;
}
static void *create(void *dispatcher, const char *name, const void *deps, const void *params)
{
    unsigned name_obj[4];
    Delegate d;
    void *app;
    if (g_app || !name || !*name || resolve() != 0) return 0;
    app = B.op_new(APP_BYTES);
    if (!app) return 0;
    memset(app, 0, APP_BYTES);
    B.str_ctor(name_obj, name);
    B.ctor(app, dispatcher, name_obj, deps, params);
    B.str_dtor(name_obj);
    g_app = app;
    g_vt[2] = g_vt[3] = (void *)&nothing;
    g_vt[4] = (void *)&run;
    g_runnable = &g_vt[2];
    d.object = app;
    d.stub = on_on; B.add_map(app, ACTION_ON, &d);
    d.stub = on_off; B.add_map(app, ACTION_OFF, &d);
    d.stub = on_page; B.add_event(app, PAGE, EVENT_FOCUS, &d);
    trace("created");
    if (g_state == WAITING && start_waiter() != 0) { g_state = NEVER; trace("no thread"); }
    return app;
}
static void destroy(void *app)
{
    typedef void (*Dtor)(void *);
    Dtor *vt;
    if (!app) return;
    if (g_core) g_core->close();
    if (app == g_app) g_app = 0;
    memcpy(&vt, app, sizeof vt);
    vt[1](app);
}

__attribute__((visibility("default"))) PluginAppInfo pluginAppInfo = {{0, 0, 0}, create, destroy};
