/*
 * The CIC's own pictures - icons, sliders, gauges, check boxes - from NBT: HmiMain asks its resource data base for a picture by number
 * (HmiPeer::getBitmap 0x8ac9690 -> table word +40 of the data base), and for the numbers of our pack it gets ours. Format, size and
 * packing are those of ResDB.bitmap, HmiMain unpacks them itself: no more work, no more video memory than with the stock ones.
 */
#include <string.h>
#include "nbt_cic.h"
#include "nbt_core.h"
#include "nbt_int.h"

typedef struct { uint16_t number, w, h, format; u32 at, size; } Pic;
static struct { u32 on, given, freed; } p;

static const Pic *find_picture(u32 number)
{
    const Pic *const e = (const Pic *)(const void *)(d.pictures + 1);
    int lo = 0, hi = (int)d.pictures[0] - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (e[mid].number == number) return e + mid;
        if (e[mid].number < number) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}
int picture_is_mask(u32 number)          /* those that are the same in both have no size of ours */
{
    const Pic *const e = d.pictures && number >> 16 == 0x1000u ? find_picture(number & 0xffffu) : 0;
    return e && e->format == 4;
}
/* The bytes of resource *id into the stream; > 0 = so many. 0x10: a picture, 0x12: its height, width and format. HmiMain asks for both, and while it does
 * another thread may bring the pack or turn us off: whose pictures it gets changes in pics_look() only, between two of its messages. */
u32 hook_picture(u32 base, u32 id, u32 stream, u32 more)
{
    const u32 want = R32(id), kind = want >> 16;
    const Pic *e;
    if ((kind == 0x1000u || kind == 0x1200u) && p.on && (e = find_picture(want & 0xffffu)) != 0 && e->size) {
        u32 n = 0;
        if (kind == 0x1000u) {
            u32 zip[2];
            nbt_hmi(CIC_UNZIP_CTOR, (u32)zip, 0, 0, 0);
            n = nbt_hmi(CIC_UNZIP, (u32)zip, stream, (u32)d.pictures + e->at, e->size);
            nbt_hmi(CIC_UNZIP_DTOR, (u32)zip, 0, 0, 0);
        } else if (nbt_hmi(virtual_of(stream, CIC_STREAM_ROOM), stream, 5, 0, 0)) {
            const u32 to = nbt_hmi(virtual_of(stream, CIC_STREAM_DATA), stream, 0, 0, 0);
            R8(to) = (unsigned char)(e->h >> 8); R8(to + 1) = (unsigned char)e->h;
            R8(to + 2) = (unsigned char)(e->w >> 8); R8(to + 3) = (unsigned char)e->w;
            R8(to + 4) = (unsigned char)e->format;
            n = 5;
        }
        nbt_hmi(CIC_STREAM_SEEK, stream, 0, 0, 0);
        if ((int)n > 0) { ++p.given; return n; }
    }
    return nbt_hmi(CIC_PICTURE_READ, base, id, stream, more);
}
/* Turned on or off since HmiMain has loaded its pictures? Then it forgets them, as it does itself when the video memory is full (0x8ae1d8a),
 * and loads each again when it needs it. Not inside of a pass: it does not expect that there ("pIDraw->drawCounter() <= 0"). */
int pics_differ(void) { return (d.pictures && skin_on() && !panel_stock()) != (int)p.on; }
void pics_look(void)
{
    const u32 on = d.pictures && skin_on() && !panel_stock();
    if (on == p.on) return;
    chip_wait();
    p.on = on;
    step_now = "free the pictures of the CIC";
    nbt_hmi(CIC_BITMAPS_FREE, nbt_hmi(CIC_BITMAPS, 0, 0, 0, 0), 0, 0, 0);
    if (!p.freed++) say("pictures: %u of NBT", (unsigned)d.pictures[0]);
}

/* ---- the sport displays ----
 * The CIC makes them of pictures and goes on to do so, with its data and times; ours (tools/nbt_dial.py) are cut in the same way, but lie in other places. The
 * numbers stand as in NBT (hmivehicle.pba 32358: a circle of 70 round the middle, 35 to 325 degrees), by the scale of the gauge. */
static void dial_place(u32 window, const int16_t *at)
{
    int look, i;
    for (look = 0; look < 2; ++look) for (i = 0; i < NBT_DIAL_PARTS; ++i) {
        const u32 picture = window + CIC_DIAL_LOOKS + CIC_DIAL_LOOK * look + CIC_DIAL_PICTURE * i;
        R32(picture + 4) = (u32)at[2 * i]; R32(picture + 8) = (u32)at[2 * i + 1];
    }
}
enum { GREY = (int)0xffb0bcc0u, WHITE = (int)0xfffcfcfcu };           /* the CIC's: numbers and unit, names; hook_colour() makes the grey the application's colour */
/* Numbers and names have AppColor as in NBT (labelcolor2d), and so has the unit, by the owner's wish (NBT: COLOR_STATE_ACTIVE). The names are painted before the gauges: when their page begins. */
void dial_page(u32 record)
{
    const u32 list = record ? R32(record + CIC_REC_CHILDREN) : 0;
    u32 node = list ? R32(list) : 0, name[4];
    int i, dials = 0, names = 0;
    for (i = 0; node && i < 8; ++i, node = R32(node)) {                 /* it has two of each */
        const u32 r = R32(node + 8), listener = r ? R32(r + CIC_REC_LISTENER) : 0, window = listener - CIC_WINDOW_LISTENER;
        if (!listener || (listener & 3u)) continue;
        if (R32(window) == CIC_VT_DIAL_WINDOW) ++dials;
        if (R32(window) == CIC_VT_NAME_WINDOW && names < 4) name[names++] = R32(window + CIC_NAME_TEXT);
    }
    while (dials && names-- > 0) if (name[names]) R32(name[names] + CIC_NAME_PART + CIC_PART_COLOUR) = (u32)(p.on ? GREY : WHITE);
}
u32 hook_dial(u32 window, u32 ctx, u32 event, u32 more)
{
    enum { TEXTS = 6 };                                 /* the unit, then the numbers */
    static const struct { short x, y, align; } TEXT[2][TEXTS] = {{{135, 149, 7}, {46, 189, 6}, {46, 106, 6}, {135, 60, 7}, {223, 106, 8}, {223, 189, 8}},
                                                                 {{135, 135, 7}, {76, 176, 7}, {79, 115, 7}, {132, 85, 7}, {186, 115, 7}, {189, 176, 7}}};
    static int16_t stock[2 * NBT_DIAL_PARTS];
    const u32 first = window + CIC_DIAL_LOOKS + 2 * CIC_DIAL_PICTURE;         /* no piece of the ring lies where the CIC's does */
    int i;
    if (d.dial) {
        const int is_stock = !stock[4] || (int)R32(first + 4) == stock[4];
        if (!stock[4]) for (i = 0; i < NBT_DIAL_PARTS; ++i) { const u32 at = window + CIC_DIAL_LOOKS + CIC_DIAL_PICTURE * i; stock[2 * i] = (int16_t)R32(at + 4); stock[2 * i + 1] = (int16_t)R32(at + 8); }
        if (is_stock == (int)p.on) {
            dial_place(window, p.on ? d.dial : stock);
            for (i = 0; i < TEXTS; ++i) {
                const u32 text = window + (i ? CIC_DIAL_NUMBERS + CIC_DIAL_NUMBER * (i - 1) : CIC_DIAL_UNIT);
                nbt_hmi(CIC_TEXT_PLACE, text, (u32)TEXT[p.on][i].x, (u32)TEXT[p.on][i].y, 0);
                nbt_hmi(CIC_TEXT_ALIGN, text, (u32)TEXT[p.on][i].align, 0, 0);
            }
        }
    }
    return nbt_hmi(CIC_DIAL_PAINT, window, ctx, event, more);
}
