/*
 * The NBT main menu, drawn line by line from the picture pack (tools/nbt_skinpack.py). Integer only, no system calls,
 * no memory of its own: the caller gives the pack and one NbtDraw. The same code runs on the PC and in the CIC.
 *
 * Pixels are Carmine's video memory words, RRGGBBAA. Places and sizes come from tools/nbt_frame.py (NBT data).
 */
#ifndef NBT_DRAW_H
#define NBT_DRAW_H

#include <stdint.h>

#define NBT_W 1280
#define NBT_H 480
#define NBT_LEFT 760                    /* the background picture of the application lies left of this */
#define NBT_APPS 8
#define NBT_ROWS 8                      /* rows on the screen */
#define NBT_CHARS 40
#define NBT_FADE_MS 150                 /* background2d: BlendFactor 1 -> 0 (nbt_frame.background_anim) */
#define NBT_RECTS 400                   /* no change needs more (tools/test_nbt_skin.py) */
#define NBT_BANDS 60                    /* of 8 lines */

typedef struct { int x1, y1, x2, y2; } NbtRect;          /* x2, y2 are the first ones outside */
typedef struct { uint16_t code; int16_t left, top; uint16_t w, h; int16_t advance; uint32_t offset; } NbtGlyph;
typedef struct { int16_t x, y; uint16_t w, h; uint32_t row[1]; } NbtSprite;
typedef struct { const unsigned char *data; const NbtGlyph *glyph; const uint32_t *pair; uint32_t glyphs, pairs; } NbtFont;
typedef struct { const NbtGlyph *glyph[NBT_CHARS]; int16_t x[NBT_CHARS]; int count, base, top, bottom; const NbtFont *font; } NbtText;

enum { NBT_SHADOW_X = 492, NBT_SHADOW_W = 718, NBT_SHADOW_H = 50 };

/* A submenu's panel at its place in front (its window at x 330), at the places of the CIC */
enum { NBT_PLAIN_X = 392, NBT_PLAIN_W = NBT_LEFT - NBT_PLAIN_X, NBT_PLAIN_Y = 64 /* above it is what depends on the title */ };
enum { NBT_SUB_X = 330, NBT_SUB_ROWS = 7, NBT_SUB_BACK = 5, NBT_SUB_NO_ROW = 7, NBT_SUB_SPLIT = 480, NBT_SUB_BAR = 678, NBT_SUB_TAIL = 976,
       NBT_LINE_W = 96, NBT_LINE_END = 32,
       /* what can have the focus, NbtSub.row. The CIC has frames for lists of 7 rows (y 70 + 58 n) and of 8 (68 + 50 n), one, two and three
        * rows high, and for toolbars at window x 148 (both kinds of rows) and at 92 (the owner's manual). nbt_skinpack.py: foci() */
       NBT_ROW_50 = 16, NBT_ROW_TALL2 = 32, NBT_ROW_TALL3 = 40, NBT_TOOL_ROW = 8, NBT_TOOL_PAGE = 24, NBT_TOOL_58 = 48, NBT_SUB_FOCI = 56,
       NBT_TOOL_W = 66, NBT_TOOL_H = 50,
       NBT_TOOLS_W = 198, NBT_LABEL_W = 80, NBT_LABEL_H = 82, NBT_LABEL_END = 32, NBT_LABEL_SHADOW = 16,
       NBT_FORM_W = 140, NBT_FORM_END = 54, NBT_FORM_H = 54 };   /* a separator: left end, tile, right end */
typedef struct {
    int app;
    int row;                            /* what has the focus, one of the above; NBT_SUB_NO_ROW: nothing */
    int width;                          /* of its focus frame */
    int controller, arrows;             /* there is one; its arrows, 1 left | 2 right */
    int title;                          /* the glow below the title */
    int push;                           /* 0, or 1 + 3 * (left, right, up, down) + third of the way: the controller pushed; NBT_PRESSED + 0..6: pressed; it is drawn alone */
    int ring;                           /* no controller: its ring shows the edge of the page behind */
    int beside;                         /* split screen, options beside a list: the status bar is not above it; without a controller: the small hole */
    int whole;                          /* the panel of the wheel for letters: no hole */
    int far;                            /* the first list of an application, at x 0: the status bar is not above it */
    int pill;                           /* without the focus: the small hole with the pill */
    int moved;                          /* from x NBT_SUB_TAIL on the bar is drawn so far to the right: the end of one that is too long for a page at 330 (negative) */
} NbtSub;

typedef struct {
    const uint32_t *horizon, *panel, *right;
    const NbtSprite *lineament[NBT_APPS], *ahead[NBT_APPS] /* the same, for the chip: nbt_draw_ahead() */, *icon[NBT_APPS], *bar[NBT_ROWS], *lines[NBT_ROWS], *link[NBT_ROWS], *strip, *title;
    NbtFont font[2];                    /* rows, title */
    const uint32_t *menu;
    const NbtSprite *sub_bar[NBT_SUB_FOCI], *sub_link[NBT_SUB_FOCI], *glow[NBT_APPS + 1] /* the last one: the main menu's */, *arrow[2], *status;
    struct { const uint32_t *at; int x, y, w, h; } hole[4];     /* the panel around the ring of the controller; without one, beside a list; without any hole; at the left of the next list */
    const uint32_t *split;              /* the line beside a split screen, NBT_SPLIT_W x NBT_H, not premultiplied; */
    const int16_t *dial;                /* the pictures of a sport display: x, y of each in its window */
    const NbtSprite *menu_hub[16];      /* for each row, its light at the link; then the icon of each application; in NBT_MENU_HUB */
    const NbtSprite *ball;              /* and its ball, where the pill of a list is */
    const uint32_t *option;             /* the options menu while it waits at the right: panel and pill, NBT_OPTION_W x NBT_H */
    const uint32_t *ends;               /* NBT_LEFT_COLUMNS x 2 NBT_ENDS: what a panel that is turned away shows above and below the flat one */
    const uint32_t *hub, *light, *wedge, *pointer; /* the wheel for letters: its controller, what its light adds, what points to a letter, to a frequency */
    const uint32_t *sub_table;
    const uint32_t *plain;              /* 0, or NBT_PLAIN_W x NBT_H from NBT_PLAIN_X on: a panel without focus as nbt_sub_line draws it, for those with one */
    const uint32_t *pictures;           /* NBT's for the CIC's own numbers (tools/nbt_pictures.py); 0 = none */
    const uint32_t *form;               /* NBT_FORM_W x NBT_FORM_H of a button with a background, not premultiplied: with the focus, without */
    const NbtSprite *push[12];
    const NbtSprite *press[16];         /* the controller pressed: + row 0..6 of a list, + 8 + row of the main menu */
    const NbtSprite *behind;            /* x 312..823: the page before the submenu, tilted, at rest: its panel without contents */
    const NbtSprite *pill, *pill_icon[2 * NBT_APPS], *pill_menu;    /* in that small hole; the icons of lists, then of options menus; that of the main menu */
    const uint32_t *tools;              /* NBT_TOOLS_W wide, not premultiplied: the label with its shadow; below it a button at rest, in front, with the focus */
    const uint32_t *line;               /* NBT_LINE_W pixels of a separator, not premultiplied: panel in front, behind */
    int line_y, line_h;                 /* its lines in the 8 px high picture */
    uint32_t white[256];                /* the text colour by coverage, premultiplied */
    /* what is on the screen */
    NbtText text[NBT_ROWS + 1];         /* the last one is the title */
    int rows, focus;                    /* rows shown; the row with the bar, -1 = none */
    int icon_app;                       /* the icon in the controller */
    int app, old;                       /* the background; the one that goes away (-1 = none) */
    int weight, dx, dy;                 /* of the old background 0..256; how far the new one still has to move */
    uint16_t keep[2][256];              /* for a layer's alpha: what stays of the picture below; new and old background */
    int16_t span[NBT_APPS][NBT_H][2];   /* first and last + 1 pixel of a lineament's line */
    uint32_t cover[NBT_APPS][NBT_BANDS][3];  /* the 8 x 8 blocks it touches, at rest or on its way */
    int16_t curve[NBT_H];               /* the panel begins here; left of it BASE and HORIZON are the same */
    int16_t shadow_end[NBT_ROWS];       /* 0 = not made yet */
    uint32_t shadow[NBT_ROWS][NBT_SHADOW_H][NBT_SHADOW_W];
    uint16_t spread[NBT_SHADOW_H][NBT_SHADOW_W];
} NbtDraw;

int nbt_draw_open(NbtDraw *d, const void *pack, uint32_t size, uint32_t first);       /* 0, or what is wrong with the pack */
/* The chip wants the backgrounds with colours that are not multiplied. That is 80 % of the first step of every change of the menu's row: so once,
 * while the pack is read, where they lie: nbt_draw_line() and nbt_sub_below(), which the car does not use, cannot be used after it. 0 for to: the bytes it needs. */
uint32_t nbt_draw_ahead(NbtDraw *d, void *to);
int nbt_draw_pictures(NbtDraw *d, const void *pack, uint32_t size, uint32_t first);   /* the rest of it is there, too */
uint32_t nbt_draw_first(const void *pack);                                            /* on the PC: where that begins */
int nbt_sub_focus(int row, int *y, int *h);
/* the link alone, transparent, of a row of the main menu or of a list, up to a controller of half the size */
typedef struct { const NbtSprite *s; int y1, y2 /* its lines */, edge, dx, dy;  int end /* not drawn from this x on */; } NbtLink;
void nbt_draw_link_open(const NbtDraw *d, int menu, int row, NbtLink *l);
void nbt_draw_link_alone(const NbtLink *l, int y, int x1, int x2, uint32_t *line);
void nbt_link_line(const NbtDraw *d, int menu, int row, int y, int x1, int x2, uint32_t *line);
int nbt_draw_app(const NbtDraw *d, uint32_t textid);                                  /* application of a CIC text id, -1 */
uint32_t nbt_draw_title_id(const NbtDraw *d);
int nbt_draw_text(NbtDraw *d, int row, const uint16_t *text, int length);             /* row NBT_ROWS: title. -1: a missing glyph */
void nbt_draw_focus(NbtDraw *d, int row, int app);                                    /* bar, link and icon jump there; app: icon */
void nbt_draw_fade(NbtDraw *d, int old, unsigned ms);                                 /* old -> d->app, ms after the change */
int nbt_draw_fade_rects(const NbtDraw *d, unsigned apps, NbtRect *r, int max);        /* what may change when these (bits) take part */
int nbt_draw_focus_rects(const NbtDraw *d, int old_row, NbtRect *r, int max);         /* what the jump changes */
void nbt_draw_line(const NbtDraw *d, int y, int x1, int x2, uint32_t *line);          /* line[x1..x2-1], x from the screen's left */

/* The same picture in parts for the graphics chip, over each other: back, the backgrounds of the applications, over. Colours of the
 * last two are not multiplied with their alpha. focus: d->focus or -1 (without the bar, the link and the controller). */
void nbt_draw_back(const NbtDraw *d, int focus, int y, int x1, int x2, uint32_t *line);       /* right of NBT_LEFT all of it */
void nbt_draw_over(const NbtDraw *d, int focus, int y, int x1, int x2, uint32_t *line);
enum { NBT_BAR_X = 493, NBT_BAR_W = 702, NBT_MENU_LINK_END = 490 };                                            /* the link of the main menu ends, the bar of the main menu; its first 8 pixels stay as they are when it is narrower */
void nbt_draw_bar(const NbtDraw *d, int row, int lines, int y, int x1, int x2, uint32_t *line);
void nbt_draw_on_bar(const NbtDraw *d, int row, int y, int x1, int x2, uint32_t *line);
void nbt_draw_lineament(const NbtDraw *d, int app, int y, int x1, int x2, uint32_t *line);
void nbt_draw_link_lines(const NbtDraw *d, int row, int *y1, int *y2);
int nbt_draw_fade_box(const NbtDraw *d, unsigned apps, NbtRect *r);

int nbt_sub_app(const NbtDraw *d, uint32_t icon);                                     /* application of a panel's title icon, -1 */
uint32_t nbt_sub_colour(const NbtDraw *d, int app);                                   /* AppColor, RRGGBB00 */
void nbt_sub_line(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line);  /* as nbt_draw_line, nothing shines through */
void nbt_menu_hub_line(const NbtDraw *d, int y, uint32_t *line);                               /* line y of that picture, with the icon */
void nbt_sub_controller_line(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line);     /* without the panel */
void nbt_sub_over(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line);  /* the panel alone, colour not premultiplied */
/* The panel of the first list when it is turned at the left (nbt_left_line: 256 pixels, not premultiplied): x 336..463 as it is, then of
 * 464..1279 the middle of every 16 pixels. And its pill: NBT_PILL pixels from NBT_PILL_X, y counts from NBT_PILL_Y. */
enum { NBT_FINE_X = 336, NBT_FINE_W = 128, NBT_COARSE = 16, NBT_COARSE_N = 51, NBT_LEFT_COLUMNS = NBT_FINE_W + NBT_COARSE_N, NBT_ENDS = 64 /* rows of what a panel that is turned away shows above the flat one */, NBT_PILL = 80, NBT_PILL_X = 356, NBT_PILL_Y = 229 };
void nbt_left_line(const NbtDraw *d, int y, uint32_t *line);
enum { NBT_BALL = 2 * NBT_APPS, NBT_PILL_MENU };
enum { NBT_DIAL_PARTS = 83 };
enum { NBT_MENU_HUB = 128, NBT_MENU_HUB_ALL = 152 };       /* the main menu's controller for a movement: so large a picture of so many pixels of the screen */
void nbt_left_pill_line(const NbtDraw *d, int icon, int y, uint32_t *line);        /* icon: application, + NBT_APPS for an options menu; or NBT_BALL, NBT_PILL_MENU */
void nbt_sub_below(const NbtDraw *d, int edge, int y, int x1, int x2, uint32_t *line);        /* what lies under a submenu: background; edge: with that of a page behind it */
enum { NBT_PRESSED = 13 };
void nbt_draw_status(const NbtDraw *d, int y, int x1, int x2, uint32_t *line);     /* the back of the status bar alone, transparent */
int nbt_sub_press(int row);              /* NbtSub.push while the controller is pressed; 0 = without a row there is none */
void nbt_menu_press_line(const NbtDraw *d, int y, int x1, int x2, uint32_t *line);       /* the main menu's, pressed, with its icon, transparent */
void nbt_sub_push_line(const NbtDraw *d, const NbtSub *s, int y, int x1, int x2, uint32_t *line);  /* the pushed controller alone, transparent */
void nbt_sub_behind_line(const NbtDraw *d, int what, int y, int x1, int x2, uint32_t *line);  /* this edge alone, transparent */

/* The wheel for letters. (c, s): the direction of the letter, 1.0 = 65536, s downwards; places from the middle of the controller. */
/* The split screen's line (tools/nbt_frame.py split_panel), places on the screen: opaque from SOLID on; from COARSE on 64 columns for the rest of it. */
enum { NBT_SPLIT_X = 816, NBT_SPLIT_W = 128, NBT_SPLIT_FINE = 64, NBT_SPLIT_COARSE = NBT_SPLIT_X + NBT_SPLIT_FINE, NBT_SPLIT_SOLID = 830, NBT_SPLIT_LINE = 837, NBT_SPLIT_BALL_X = NBT_SPLIT_LINE - 25, NBT_BALL_Y = 443 };
enum { NBT_OPTION_W = 96, NBT_OPTION_PILL = 37 /* the middle of its pill */ };
enum { NBT_HUB = 226, NBT_WEDGE_W = 202, NBT_WEDGE_H = 84, NBT_WEDGE_IN = 103, NBT_WEDGE_OUT = 204, NBT_WEDGE_HALF = 21, NBT_WEDGE_BOX = 128,
       NBT_LIGHT_IN = 75, NBT_LIGHT_OUT = 113, NBT_LIGHT_HIGH = 76, NBT_LIGHT_NEAR = 69,
       NBT_POINTER_W = 150, NBT_POINTER_H = 20, NBT_POINTER_IN = 95, NBT_POINTER_OUT = 170, NBT_POINTER_HALF = 5 };
void nbt_sub_light_line(const NbtDraw *d, int c, int s, int y, uint32_t *line);       /* line y of NBT_HUB: the controller where the light is, not premultiplied */
void nbt_sub_wedge_box(int thin, int c, int s, int *x, int *y);                       /* thin: the pointer to a frequency; it lies in NBT_WEDGE_BOX pixels from there on */
void nbt_sub_wedge_line(const NbtDraw *d, int thin, int c, int s, int x, int y, uint32_t *line);  /* NBT_WEDGE_BOX pixels, not premultiplied */

#endif
