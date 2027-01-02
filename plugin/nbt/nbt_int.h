/* What nbt_core.c (main menu, video memory, files) and nbt_panel.c (submenus) of core.so share. */
#ifndef NBT_INT_H
#define NBT_INT_H

#include <stddef.h>
#include <stdint.h>
#include "nbt_draw.h"

typedef uint32_t u32;
#define R32(A) (*(volatile u32 *)(A))
#define R8(A) (*(volatile unsigned char *)(A))

/* ---- GF ---- */
#pragma pack(4)
typedef struct {
    unsigned sid;
    int width, height;
    unsigned format, stride;
    unsigned char *vaddr;
    unsigned long long paddr;
    int colors;
    void *palette;
    unsigned flags;
    long reserved[6];
} GfInfo;
#pragma pack()
typedef char nbt_gf_vaddr[offsetof(GfInfo, vaddr) == 20 && offsetof(GfInfo, flags) == 40 ? 1 : -1];
#define GF_BGRA8888 0x1420u
#define GF_CPU_LINEAR 4u                /* not set: a pixel lies turned, RRGGBBAA, as in our pack */

typedef struct {                        /* a picture in the video memory */
    unsigned sid;
    unsigned char *vram, *line;         /* the uncached view of GF, our cached view */
    size_t size;
    unsigned stride;
    unsigned long long phys;
    int proven;                         /* 0 nothing, 1 the address is right, 2 whole cache lines arrive */
    /* what a buffer of the screen still misses of our picture */
    int whole;                          /* 0 = all of it */
    u32 rows, apps;                     /* bits: the bar was there (NO_ROW: nowhere), these pictures changed */
    NbtRect more[8];                    /* areas the CIC asked for while the other buffer was the one to paint */
    int n;
    struct {
        u32 panel, key;                 /* the submenu it shows (window), and with which focus (nbt_panel.c) */
    } has[4];                           /* the list, the split screen at its right side, the options menu, the first list */
} Buffer;

enum { NBT_NO_APP = -1 };
extern NbtDraw d;
u32 nbt_hmi(u32 fn, u32 a0, u32 a1, u32 a2, u32 a3);    /* a call into HmiMain */
void say(const char *fmt, ...);
int put_file(const char *name, const char *text, size_t n, int now);
int has_file(const char *name);
void drop_file(const char *name);
u32 now_us(void);
u32 now_or_1(void);
int guard_file(const char *name, int tries);              /* on the disk before the next pixel; 0 = it is */
int guard_tries(const char *name);
int guard_refuses(int tries);
void guard_forgive(const char *name, int *tries, u32 since);
u32 panel_shows(void);                  /* another number after each pass */
void house(unsigned ms);
void beat(void);                        /* HMI thread, before we paint: a timer of this thread has to answer, or core_tick takes it for hung */
int hmi_lives(void);                    /* our look was turned off, or rests: it did not end while it painted */
u32 beats(void);                        /* so many answers */
extern volatile const char *step_now;   /* what the HMI thread does, for the report when it hangs */
int timer_set(void (*f)(void *, u32, u32, u32), unsigned ms);    /* once, on the HMI thread; 0 = no timer */
void paint_now(void);
u32 step_begin(void);                                           /* around a step of our own: asks for areas and paints them */
void step_end(u32 was);
int all_is_painted(void);
void menus_changed(void);
void idle(void);                        /* at the end of a pass: what may be needed next is made while nothing happens */
void put_row(Buffer *b, int y, int x1, int x2, const u32 *line);        /* line[x1..x2-1] -> row y */
void get_row(const Buffer *b, int y, int x1, int x2, u32 *line);        /* and back; nothing of it stays in the cache */
u32 virtual_of(u32 object, u32 k);
u32 record_of(u32 id, u32 window);
void view_end(unsigned char *v, size_t n);              /* Buffer.line goes with its picture */
int is_visible(u32 window);
enum { BAR_Y = 6, BAR_W = 452, BAR_H = 44, BAR_ON_TITLE = 480 };      /* its window (0x8a58aa0); left of the last one it is on the title of a page */
void areas_forget(void);                /* nothing is asked for any more */
int bar_on_title(void);
int bar_is_in(u32 record);
int status_bar_x(void);                 /* where the CIC has its status bar now, 0 = not known */
void screens_forget(void);              /* the buffers of the screen have something else: all of it again */
void screens_same(void);                /* the other one has been made the same as the last one that was painted */
void ground_until(int x);               /* what lies below the status bar has been painted, as far as x */
int find(void *process, const char *name, void *out);
Buffer *screen_buffer(void);            /* the one HmiMain paints into now, 0 = none we can use */
int skin_on(void);                      /* turned on, and nothing is wrong */
void update_rect(u32 ctx, int r[5]);     /* the area being painted, on the screen: x, y, w, h; all 0 when the CIC does not say */
void update_area(u32 ctx, NbtRect *a);  /* the same as a rectangle on the screen */
u32 idraw(void);
int surface_look(void *surface, Buffer *b, int width, int height);      /* fills b; 0 = as we need it */
int key_tips(int *way);
int pressed_now(void);                  /* the controller is held down */
void panel_horizon(const NbtRect *r);    /* the background's lines run out before their picture ends */
void panel_pressed(void);               /* it was pressed or let go: the menu with the focus is painted */
int panel_press_make(void);             /* the main menu's pressed controller: 1 = it is there */
int panel_press_paint(const NbtRect *r, int x, int y);
NbtRect panel_press_box(int dx);
void menu_again(void);                  /* all of the main menu, or of what is seen of it */
void menu_below(int app);               /* a submenu of this application stands in front of the main menu; NBT_NO_APP: none */

/* nbt_chip.c */
typedef struct { void *surface; Buffer b; int w, h, far /* not in HmiMain's own memory */; } Sheet;
enum { SOLID, OVER, OVER_ANY, MIXED, COVER /* chip_scale(): the second half of OVER_ANY */ };  /* a plain copy; over a picture without transparent places; over any; as OVER, the colours are multiplied already */
void get_ready(u32 window, u32 id);     /* in a pass of this window: turned on or off since the last one? Then the pictures come or go in steps, and it is painted again */
void chip_hook(int on);                 /* HmiMain gets our memory when it has none */
int make_room(int (*open)(void));       /* pictures of ours that are needed now, not inside of a pass; 0 = they are there (nbt_core.c) */
int make_room_softly(int (*open)(void));       /* only with what HmiMain's last pass did not need */
int menu_room(void);                    /* the same for the main menu's; PAGE goes for them, too */
int menu_lacks(void);                   /* some of them are missing */
int menu_open(void);                    /* the main menu's that were given back: 0 = they are there */
void give_back(int often);              /* the more often it is asked, the more goes (nbt_core.c) */
int chip_fails(void);
int chip_quiet(int yes);                /* what follows is not inside of a pass; as it was before */
void chip_wait(void);
int chip_start(void *process);          /* -1 = this libgf lacks something */
int chip_sheet(Sheet *s, int w, int h, int alpha);     /* -1 = none */
void chip_drop(Sheet *s);
u32 chip_bytes(void);
u32 chip_far(void);                     /* so many of them beside HmiMain's own memory */
int chip_copy(const Sheet *s, int how, int weight, const NbtRect *clip, int x1, int y1, int x2, int y2, int fx, int fy);
void chip_begin(void);                  /* before the copies of a rectangle */
void chip_smooth(int on);               /* copies of another size mix the pixels of the source; off again before anybody else draws */

void chip_clip(const NbtRect *a);       /* chip_scale stays inside, until chip_begin */
int chip_screens(unsigned sid);         /* what is seen, for frames of our own; -1 = it cannot be read */
void chip_screens_end(void);
void chip_pause(int yes);               /* in a pass: the others may have the chip */
int chip_open(void);                    /* around such a frame */
void chip_shut(void);
int chip_keep(unsigned sid, const NbtRect *a);
int chip_take_seen(unsigned sid, const Sheet *s, int x1, int y1, int x2, int y2, int to_x, int to_y);
int chip_take(const Sheet *s, int x1, int y1, int x2, int y2, int to_x, int to_y);
int chip_between(const Sheet *from, const Sheet *to, int x1, int y1, int x2, int y2, int to_x, int to_y);
int chip_onto(const Sheet *from, const Sheet *to, int weight, int x1, int y1, int x2, int y2, int to_x, int to_y);        /* mixed with what is there, which covers as much as before */
int chip_dim(const Sheet *black, int bx, const Sheet *to, int x, int w, int h, int weight);     /* so much of black over columns of a sheet */
int chip_alpha(const Sheet *s, int x, int y, const NbtRect *to);        /* the alpha of that pixel over all of the area, whose colours stay: so much of what another program shows below it */
int chip_scale(const Sheet *s, int how, int weight, int x1, int y1, int x2, int y2, int to_x1, int to_y1, int to_x2, int to_y2);

/* nbt_tilt.c: a page that goes behind or comes back */
int tilt_at(int back, int ms, float *behind, int *contents);
float tilt_ease(int ms, int whole);     /* NBT's "half sine out", 0..1 */
int tilt_x(float behind, int x);
void tilt_around(int left, float u, int x1, int x2, NbtRect r[4]);        /* what these columns of a page leave free of the screen */
void tilt_beside(int low, int up, int split);       /* so far right of 330 stand the page that turns and the one that comes over it; split: beside a split screen, or on the way there or back. Until it is taken back */
int tilt_paint(const Sheet *s, int how, int weight, const NbtRect *clip, float behind, int x1, int x2, int from_x);

int left_at(int back, int ms, float *u);        /* the first list, to the left: 0..1 */
int card_box(const Sheet *s, int how, int weight, const NbtRect *clip, int left, float u, int x1, int y1, int x2, int y2, int fx, int fy);
int card_paint(const Sheet *s, int how, int weight, const NbtRect *clip, int left, float u, int half, float scale, int fx, int fy);
int swing_at(int what, int ms, float *u);       /* what comes when an application opens: 0 the main menu, 1 the first list: -1..0; 2 at the left: 2..1 */
int tilt_strips(const Sheet *s, const Sheet *ends /* or 0 */, int how, int weight, const NbtRect *clip, float behind, int x1, int x2, int from_x, int every, int wide);
int left_strips(const Sheet *s, const Sheet *ends /* or 0 */, int how, int weight, const NbtRect *clip, float u, int x1, int x2, int from_x, int every, int wide);

/* nbt_pics.c */
u32 hook_picture(u32 base, u32 id, u32 stream, u32 more);
int picture_is_mask(u32 number);        /* HmiMain gives it a colour */
int pics_differ(void);                  /* turned on or off since HmiMain has loaded its pictures */
void dial_page(u32 record);              /* a page begins to paint: has it sport displays? */
u32 hook_dial(u32 window, u32 ctx, u32 event, u32 more);
void pics_look(void);                   /* then it forgets them; not inside of a pass */

/* nbt_kept.c */
enum { KEPT_KEY = 20 };
u32 *kept(const u32 key[KEPT_KEY], int w, int h, int *there);

/* nbt_menu.c: the main menu in parts in the video memory */
int menu_chip(void);                    /* 1 = the parts can be used, -1 = the chip does not copy */
int menu_make(void);                    /* a step towards that, while nothing is painted; 0 = done, -1 = no memory */
int menu_make_texts(int go);
int menu_texts_new(void);               /* they have never been drawn: that takes the time of several pictures */
void menu_drop(int much);               /* 1 = what an open application does not need, 2 = all */
void menu_leave_page(void);             /* before something else goes into PAGE */
void menu_lose_page(void);              /* it is gone */
void menu_texts(u32 which);                  /* other texts */
int menu_prepare(int bare);             /* once per pass, before menu_paint; -1 = there is no memory for it */
void menu_ground(const NbtRect *r);     /* the background of the application */
void menu_paint(const NbtRect *r, int x);       /* the menu on it, moved by x; after menu_ground() */
void menu_waits(const NbtRect *r, int x);       /* its texts alone, grey */
int menu_turned(const NbtRect *r, float behind, int weight, int controller);
void menu_link_rows(int *y1, int *y2);  /* the lines of the screen that have the link of now */
int menu_bar_start(const NbtRect *r, int weight);       /* the first pixels of the bar, which lie with the link */
NbtRect menu_band(void);                /* the row with the focus, without them */
int menu_bar_goes(const NbtRect *r, int weight);        /* that row on the background, with so much of its bar */
int menu_under(const NbtRect *r);       /* the background of the application, 0 = not possible */
u32 menu_window(u32 *id);               /* of the main menu, 0 = not seen yet */
int menu_dx(void);                      /* how far the CIC has moved it: beside a split screen it stands 290 to the left */
/* While an application is open the main menu's pictures of texts are not seen: a movement may have them, they come back later. */
Sheet *menu_lend(int half);             /* two of 512 x 512, side by side; 0 = there are none */
Sheet *menu_link_room(int *x);          /* the place in it of the row beside the focus: 256 wide from x on */
Sheet *menu_lend_links(void);           /* another one of 512 x 512 */
int menu_ahead(int go);                 /* what a turn of the wheel would need */
int menu_app_of(int row);               /* the application of a row on the screen, -1 = there is none */

int panel_start(void *process);         /* once, before the hooks; -1 = no submenus of ours */
u32 hook_panel(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_tui(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_online(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_option(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_speller(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_match_wheel(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_phone_wheel(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_wheel(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_frequency(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_split(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_split_text(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_split_map(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_separator(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_form(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_field(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_static(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_led(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_seat(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_row_held(u32 list);
u32 hook_button_held(u32 button);
u32 hook_button(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_gauge(u32 window, u32 ctx, u32 event, u32 more);
u32 hook_label(u32 label, u32 ctx, u32 event, u32 more);
int panel_lets_through(void);                   /* from here on the first list of an application hides the main menu */
int menu_opacity(u32 window);
int menu_app(void);                      /* whose background the main menu has */            /* 0..255: the main menu's; 0 while an application is open */
int panel_edges(void);                  /* a page has gone behind the one in front: its edge is seen */
int panel_ahead(int app, int go);       /* a piece of the pictures the next submenu (app >= 0) or the next row needs; go = 0: only look */
int panel_draw_ahead(int go);           /* the rows of all lists, once: only drawn, for later (nbt_kept.c) */
int panel_watch(void);                  /* once in a second while a movement runs: 1 = it does; one that hangs is ended, so that the CIC paints again */
void panel_key(void);                   /* the CIC has worked on a key: a movement may begin */
int panel_split_x(void);                /* where a split screen begins to hide what lies below, NBT_W without one */
int panel_bare(void);                   /* what is painted now is without the bar: it comes when the movement is over */
int panel_moves(void);                  /* a movement runs: all that is seen is ours, and what the CIC paints is not shown before it ends */
int panel_make(void);                   /* as menu_make() */
int panel_hides(void);                  /* from here on the pages of an application hide the main menu */
void panel_drop(int much);              /* 1 = PAGE, 2 = all */
int panel_lacks(void);                  /* something had no room, or was given to HmiMain */
int panel_take_back(void);              /* 1 = there is no room yet */
int panel_is_seen(void);
void panel_right(const NbtRect *r);     /* the background right of the main menu's own */
void panel_dark(const NbtRect *r, int dx, int x1, int y1, int x2, int y2);      /* what a panel in front takes of the background there, moved by dx */
u32 menu_look(void);                    /* row, icon and background of the main menu as it was painted last */
int panel_all_wide(void);               /* a pass of ours, and no split screen in it: 1 = the menu is painted up to the right edge, whatever the CIC says */
void panel_bar_back(const NbtRect *a);  /* beside a split screen the clock comes in place of the title: the edge and the line of NBT's status bar there, over the glow of the title */
int panel_menu_waits(void);             /* the split screen beside the main menu has the focus */
void panel_menu_back(const NbtRect *a, int dx);
void panel_behind(const NbtRect *r);    /* the page behind, below those in front */
Sheet *panel_sheet(void);               /* PAGE, 0 = not there */
Sheet *panel_page(void);                /* the same while no page moves */
int panel_strip(int x1, int y1, int y2);        /* did the panel ask for this piece of the menu below it, for a new focus? It sees to both buffers */
int panel_stock(void);                  /* the submenus stay as they are: then with their own pictures */
int panel_refused(void);                /* for this start: guard_panel */
int panel_covers(int opacity);                 /* the application of our submenu in front of the main menu, NBT_NO_APP = there is none; opacity: the main menu's, -1 = as last time */
void panel_bar(int paints);             /* the status bar paints: its texts keep their colours */
void panel_end(void);
void panel_tick(void);                  /* with core_tick: files */

#endif
