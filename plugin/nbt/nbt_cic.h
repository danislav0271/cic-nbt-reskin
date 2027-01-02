/*
 * What the skin uses of HmiMain CIC_L6_1107 B1107-501-1123S Rev 76617 (SHA-256 1FCECDC9...B976), proven in docs/CIC_HMI.md
 * and run in the PC lab (tools/sh4vm). HmiMain has fixed load addresses. Every function is compared with its FNV-1a 32
 * fingerprint before anything is changed (tools/test_nbt_cic.py computes them again from the local dump).
 */
#ifndef NBT_CIC_H
#define NBT_CIC_H

#define CIC_GOT                 0x09260d94      /* no suffix, the assembler reads it, too: r12 inside HmiMain; its thunks take it from the caller */
#define CIC_DATA_START          0x0917a924u     /* its writable segment: the vtables */
#define CIC_DATA_END            0x092f33a0u

/* functions */
#define CIC_BG_PAINT             0x08a4e3c4u     /* paint of the main menu background (thunk) */
#define CIC_BG_PAINT_BODY        0x08a4e3d4u
#define CIC_LIST_PAINT           0x08a281f0u     /* paint of the main menu list (thunk) */
#define CIC_LIST_PAINT_BODY      0x08a28200u
#define CIC_LIST_SELECTED        0x08a288c8u     /* (list, old row): CHmiList::select (0x88ef51c) has another row */
#define CIC_BAR_PAINT            0x08a58c58u     /* paint of the status bar, CPeerL6StatusbarNormal (thunk) */
#define CIC_BAR_PAINT_BODY       0x08a58c68u
#define CIC_BAR_BACK_PAINT       0x08acce6cu     /* (three part picture, .): nothing when its +40 is 0; the body calls it for one of two */
#define CIC_IS_HELD              0x08ac5104u     /* (window): changes are not shown now */
#define CIC_INVALIDATE           0x08ac5358u     /* (window, 0) */
#define CIC_SEE_THROUGH          0x08ac5428u     /* (window, 1): the windows below it are painted, too */
/* (manager, 1): a wish to be painted is only counted. The main loop (0x8204464, 0x8204640) locks it while it works on messages, timers
 * too, and then paints ALL of the screen if there was a wish and the last time is more than 100 ms ago; CPeer's animations unlock it for
 * their own steps (0x8ac6de8, 0x8ac6e38). */
#define CIC_WINDOWS_LOCK         0x08ae6978u
/* 1 = an animation of CPeer runs, or its last picture still has to be shown. A step of it (0x8ac6aec, every 50 ms) shows the other buffer
 * whatever is in it (update 2), then paints (update 3): what is painted stays hidden until the next step. */
#define CIC_ANIMATING            0x08ac7780u
#define CIC_DESKTOP              0x0895f8fcu     /* () -> CHmiDesktop */
#define CIC_SPLIT_ON             0x089ab5ccu     /* (CSplitscreen) -> bool: the menus are laid out for one. Its window stays until the movement has ended (0x8966eb4) */
#define CIC_MAP_CLEAR            0x08a44f40u     /* virtual 38 of a panel: makes the places of the list at + CIC_PANEL_HOLES transparent, all of them whatever area is painted */
#define CIC_INVALIDATE_RECT      0x08ac52ecu     /* (window, {x, y, w, h}, 0) */
#define CIC_WINDOW_MGR           0x08ae5524u     /* () */
#define CIC_UPDATE_RECT          0x08ae7f28u     /* (mgr, window id, out {x, y, w, h, u16}): the area being painted, on the
                                                  * screen. Writes 18 bytes (0x8ae7fae): give it room */
#define CIC_WINDOW_PLACE         0x08ae5724u     /* (mgr, record, out {x, y, w, h}): where it is on the screen; the record has its place in its parent */
#define CIC_FIND_WINDOW          0x08ae9520u     /* (mgr + 28, &id, &record): 1 = found */
#define CIC_ASK_WINDOW           0x08ae69f4u     /* (mgr, window id, {x, y, w, h}, 0); id 0 = all of the screen */
#define CIC_AREA_ERASE           0x08ae99c8u     /* (list of areas in a record, node): as the manager drops one that lies in another (0x8ae6d60) */
#define CIC_WISHES_CLEAR         0x08ae69e0u     /* (mgr) */
#define CIC_FRAME_BEGIN          0x08aec9bcu     /* (idraw): the buffer from the layer manager, gf_draw_begin; every pass that paints */
#define CIC_FRAME_END            0x08aecb00u     /* (idraw): gf_draw_end */
#define CIC_SHOW                 0x08aecb84u     /* (idraw): lmgrUpdateVfb, and lets the buffer go */
#define CIC_MS                   0x08d762e8u     /* () -> ms, as the main loop reads it */
#define CIC_LOOP_AT              0x09274dd4u     /* the main loops (0x8204464, 0x8204640): when they painted last; they wait for 100 ms */
#define CIC_LOOP_AT_2            0x09274de0u
#define CIC_ANIMATIONS           0x09262324u     /* -> _ZN5CPeer12m_animationsE: {records, how many}; a record: {peer, kind, param, duration, elapsed} */
#define CIC_UPDATE               0x08ae39f0u     /* (mode, 0): 3 = paint, 2 = show */
#define CIC_TIMER                0x081fbf3cu     /* (0): the CHmiTimer of the process unit this thread runs, for CIC_TIMER_SET */
#define CIC_TIMER_SET            0x08a729b4u     /* (timer, object, function, 0, ms >= 10, 0 = once, 0, 0) -> id; the function gets
                                                  * (object, ., ., .) on the same thread. As CPeerL6RoundGauge::onNeedleTimer */
#define CIC_TIMER_SET_BODY       0x08d5df60u
#define CIC_DRAW_FINISH          0x08aece20u     /* (IDraw): waits for the graphics chip */
#define CIC_CELL_CTOR            0x088fb67cu     /* (cell) */
#define CIC_CELL_DTOR            0x088fba40u     /* (cell) */
#define CIC_CELL_TEXT            0x088fbcdcu     /* (cell, string) */
#define CIC_STR_CTOR             0x081f98f8u     /* (string) */
#define CIC_STR_DTOR             0x081f9430u     /* (string) */
#define CIC_PANEL_PAINT          0x08a45020u     /* paint of a submenu's panel, CPeerL6TableBackground (thunk) */
#define CIC_PANEL_PAINT_BODY     0x08a45030u     /* event 2: pictures, title, controller; event 5: slot 57, then slot 55 */
#define CIC_TUI_PAINT            0x08ab1184u     /* the same of CPeerL6ToolTUIBackground (thunk): peer 5023, the menus of plugins. Then two parts more while a menu closes */
#define CIC_TUI_BODY             0x08ab1194u
#define CIC_TUI_PARTS            (3876u + 40u)   /* CIC_PART_SHOWN of the first of four pictures, 92 apart: the CIC's own edge while a menu moves */
#define CIC_ONLINE_PAINT         0x08a4b9d0u     /* the same of CPeerL6OnlineBackground (thunk), with one more text or gauge of its own */
#define CIC_ONLINE_BODY          0x08a4b9e0u
/* the same of the split screens: the object has the same layout, event 5 is slot 55 alone */
#define CIC_TEXT_PART_PAINT      0x08adb95cu     /* (part, ctx, 0): the title */
#define CIC_ICON_PART_PAINT      0x08ace6b0u     /* the same for its icon */
#define CIC_SPLIT_PAINT          0x08a40908u     /* CPeerL6SplitScreenTableBackground (thunk) */
#define CIC_SPLIT_BODY           0x08a40918u
#define CIC_SPLIT_TEXT_PAINT     0x08a40e2cu     /* CPeerL6TextSplitScreenTableBackground */
#define CIC_SPLIT_TEXT_BODY      0x08a40e3cu
#define CIC_SPLIT_MAP_PAINT      0x08a4118cu     /* CPeerL6MapSplitScreenTableBackground */
#define CIC_SPLIT_MAP_BODY       0x08a4119cu
#define CIC_PANEL_OVERLAY_BODY   0x08a45334u     /* slot 55: link and frame of the focus, by two cursor objects */

#define CIC_SPELLER_PAINT        0x08a425d4u     /* the panel of the wheel for letters, CPeerL6SpellerBackground (thunk): event 2 only */
#define CIC_SPELLER_BODY         0x08a425e4u
/* the wheel; window = object, no thunks. Paint: dial and controller (0x8a38114), a filled ring for the letter in front (0x8a38234), letters,
 * text in the middle, line, second ring, dot */
#define CIC_MATCH_PAINT          0x08a8952cu     /* CPeerL6MatchSpeller */
#define CIC_PHONE_PAINT          0x08a3a260u     /* CPeerL6PhoneSpeller */
#define CIC_WHEEL_PAINT          0x08a36b68u     /* CPeerL6Speller */
#define CIC_FREQUENCY_PAINT      0x08a3e18cu     /* CPeerL6ManFreq, as a window; goes on at 0x8a3e19c */
#define CIC_FREQUENCY_BODY       0x08a3e19cu
#define CIC_FREQUENCY_SCALE      0x08a3eb3cu     /* (object, frequencies): the marks, the places of the pointer, the numbers */
#define CIC_WHEEL_BACK           0x08a38114u
#define CIC_WHEEL_RING           0x08a38234u     /* (window, ctx, {x, y}, which of the 8) */
#define CIC_WHEEL_LINE           0x08a38174u
#define CIC_FORM_PAINT           0x08a0adecu     /* paint of a button with a background, CPeerL6InputButton (thunk) */
#define CIC_FORM_BODY            0x08a0ae0cu     /* object = window - 8: background +800 in front, else +452, then icon and text */
#define CIC_FIELD_PAINT          0x08a13aa4u     /* the same for a field of a form, CPeerL6FormButton (thunk): strips +460 and +808 of the object */
#define CIC_FIELD_BODY           0x08a13ac4u
#define CIC_STATIC_PAINT         0x08a64354u     /* boxes behind texts, one of two strips as above (object = window - 4: +784, +436): CPeerL6StaticGraphics, */
#define CIC_LED_PAINT            0x08a93ae4u     /* CPeerL6LEDFlat, */
#define CIC_SEAT_PAINT           0x08a66ea0u     /* CPeerL6SeatClima */
#define CIC_BUTTON_PAINT         0x08a0dce8u     /* paint of a toolbar's button, CPeerL6ControlButton (thunk); event 2 only */
#define CIC_BUTTON_BODY          0x08a0dd08u     /* object = window - 8: tile +544 with the focus, else +452; icon; with the focus the label +636 */
#define CIC_DIAL_PAINT           0x08a6fa68u     /* CPeerL6RoundGauge, the sport displays: dial, so many pieces of the ring (+16576), marks, needle (+16580), unit, five numbers */
#define CIC_DIAL_BODY            0x08a6fa78u
#define CIC_DIAL_RING            0x08a72630u
#define CIC_TEXT_PLACE           0x08adb4ccu     /* (text, x, y) */
#define CIC_TEXT_ALIGN           0x08adb3eeu     /* (text, 6 left, 7 middle, 8 right; the bottom at y) */
#define CIC_GAUGE_PAINT          0x08a0fc4cu     /* the same with a gauge, CPeerL6ControlGaugeButton: all of it 4 further */
#define CIC_GAUGE_BODY           0x08a0fc6cu
#define CIC_LABEL_PAINT          0x08adf340u     /* paint of the label, CGfxL6ToolTip: three part picture +48, text +396. The button calls it, or
                                                 * (+1184 is 1, e.g. screen 27340) the window manager after all windows, by its table */
/* A window's virtual 23, event (window, code, value): the desktop sends it a menu's place (6), opacity (7) and level (8) at every step of a
 * movement, 14 at its end. A jump each to (object, code, value). */
#define CIC_SEPARATOR_PAINT      0x08a30e54u     /* paint of a separator, CPeerL6Separator (thunk); event 2 only */
#define CIC_SEPARATOR_BODY       0x08a30e74u     /* window virtual 14 (front): 0x1000e023..25, else e026..28: the numbers of NBT's stripline2d */

/* pictures (nbt_pics.c) */
#define CIC_PICTURE_READ        0x08d38c4cu     /* a resource into a stream: (data base, &number, stream) -> bytes; table word +40 */
#define CIC_UNZIP_CTOR          0x08d542e4u     /* CHmiUnZip, 4 bytes */
#define CIC_UNZIP               0x08d54398u     /* (self, stream to, u32 size + NRV2D from, its bytes) -> bytes */
#define CIC_UNZIP_DTOR          0x08d54318u     /*  */
#define CIC_STREAM_SEEK         0x08d73f50u     /* (stream, 0, 0): back to its begin */
#define CIC_BITMAPS             0x08ae15a4u     /* the one CHmiBitmapManager */
#define CIC_BITMAPS_FREE        0x08ae22ecu     /* waits for the chip, frees every loaded picture; HmiMain does it when the memory is full */
#define CIC_BITMAP_FREE         0x08ae215cu     /* (the manager, a bitmap): frees its picture; at 0x8ae1c26 HmiMain does it for those its pass has not needed, when it is refused memory */
#define CIC_BITMAPS_PASS        4u              /* the number of its pass, */
#define CIC_BITMAPS_LIST        108u            /* the bitmaps, */
#define CIC_BITMAPS_COUNT       112u            /* so many */
#define CIC_BITMAP_KEPT         8u              /* a bit of its first word: not to be freed */
#define CIC_BITMAP_PASS         12u             /* the pass that has painted it last */
#define CIC_BITMAP_PICTURE      36u             /* 0 = not loaded */
#define CIC_STREAM_ROOM         7u              /* virtual functions of a stream: (bytes) -> 1, */
#define CIC_STREAM_DATA         6u              /* address of its bytes; both as 0x8d38bc0 uses them */

#define CIC_FUNCTIONS { \
    { CIC_DIAL_PAINT, 16u, 0xf778ef84u }, \
    { CIC_DIAL_BODY, 196u, 0xf2ec9ed4u }, \
    { CIC_DIAL_RING, 172u, 0x2d960528u }, \
    { CIC_TEXT_PLACE, 124u, 0xb552a7c0u }, \
    { CIC_TEXT_ALIGN, 60u, 0x3b234eacu }, \
    { CIC_SPELLER_PAINT, 16u, 0xb6a957ceu }, \
    { CIC_SPELLER_BODY, 312u, 0x4b0cc415u }, \
    { CIC_MATCH_PAINT, 216u, 0x92aaf8u }, \
    { CIC_PHONE_PAINT, 424u, 0xb5f98281u }, \
    { CIC_WHEEL_PAINT, 210u, 0xb4bf1d94u }, \
    { CIC_FREQUENCY_PAINT, 16u, 0x652354d5u }, \
    { CIC_FREQUENCY_BODY, 984u, 0xeee268e2u }, \
    { CIC_FREQUENCY_SCALE, 2976u, 0xbeae100bu }, \
    { CIC_WHEEL_BACK, 96u, 0x6dc23fa9u }, \
    { CIC_WHEEL_RING, 132u, 0x94f4cc99u }, \
    { CIC_WHEEL_LINE, 112u, 0x363fe6ceu }, \
    { CIC_PICTURE_READ, 160u, 0x90764ee9u }, \
    { CIC_UNZIP_CTOR, 40u, 0x640e2dbcu }, \
    { CIC_UNZIP, 160u, 0xf9574d83u }, \
    { CIC_UNZIP_DTOR, 24u, 0xde9a0f22u }, \
    { CIC_STREAM_SEEK, 24u, 0x4428c616u }, \
    { CIC_BITMAPS, 24u, 0x3da92f74u }, \
    { CIC_BITMAPS_FREE, 156u, 0x77ff9003u }, \
    { CIC_BITMAP_FREE, 122u, 0x48bda1cau }, \
    { CIC_BG_PAINT, 16u, 0x45af7fccu }, \
    { CIC_BG_PAINT_BODY, 32u, 0xec81ffe1u }, \
    { CIC_LIST_PAINT, 16u, 0xcbef0858u }, \
    { CIC_LIST_PAINT_BODY, 32u, 0x207224eau }, \
    { CIC_LIST_SELECTED, 96u, 0x6b88f31fu }, \
    { CIC_BAR_PAINT, 16u, 0x0baa94c9u }, \
    { CIC_BAR_PAINT_BODY, 200u, 0x5d22022fu }, \
    { CIC_BAR_BACK_PAINT, 48u, 0x4e2366ddu }, \
    { CIC_PANEL_PAINT, 16u, 0xee91ccfcu }, \
    { CIC_PANEL_PAINT_BODY, 96u, 0x422d2d51u }, \
    { CIC_TEXT_PART_PAINT, 48u, 0xd357e994u }, \
    { CIC_ICON_PART_PAINT, 48u, 0xadd2bb98u }, { CIC_KEY_RESET, 36u, 0x1af7327u }, { CIC_KEY_DONE, 28u, 0x9e0c7490u }, { CIC_KEY_PUSH, 48u, 0xb2e61ed8u }, { CIC_ROW_HELD, 16u, 0x28607fbfu }, { CIC_BUTTON_HELD, 20u, 0x6e1a0b4u }, \
    { CIC_SPLIT_PAINT, 16u, 0xc4a1f9acu }, \
    { CIC_SPLIT_BODY, 96u, 0x21574205u }, \
    { CIC_SPLIT_TEXT_PAINT, 16u, 0x49a9989eu }, \
    { CIC_SPLIT_TEXT_BODY, 96u, 0x915cc20eu }, \
    { CIC_SPLIT_MAP_PAINT, 16u, 0xa0c22a2au }, \
    { CIC_SPLIT_MAP_BODY, 96u, 0x81671f2du }, \
    { CIC_TUI_PAINT, 16u, 0x70a2f335u }, \
    { CIC_TUI_BODY, 42u, 0xe7817102u }, \
    { CIC_WINDOW_PLACE, 46u, 0x5ac2be80u }, \
    { CIC_AREA_ERASE, 64u, 0x8da6ae8du }, \
    { CIC_ONLINE_PAINT, 16u, 0x6f314cdeu }, \
    { CIC_ONLINE_BODY, 42u, 0x959122b6u }, \
    { CIC_PANEL_OVERLAY_BODY, 160u, 0x20180390u }, \
    { CIC_FORM_PAINT, 16u, 0x77e4747eu }, \
    { CIC_FORM_BODY, 96u, 0xc17d7180u }, \
    { CIC_FIELD_PAINT, 16u, 0x54b02650u }, \
    { CIC_FIELD_BODY, 96u, 0xf19144c8u }, \
    { CIC_STATIC_PAINT, 96u, 0x21ed603du }, \
    { CIC_LED_PAINT, 96u, 0xb3cac379u }, \
    { CIC_SEAT_PAINT, 96u, 0x9d208c69u }, \
    { CIC_BUTTON_PAINT, 12u, 0xda266d7du }, \
    { CIC_BUTTON_BODY, 178u, 0x55f48293u }, \
    { CIC_GAUGE_PAINT, 12u, 0xda266d7du }, \
    { CIC_GAUGE_BODY, 184u, 0xd3c6a5ebu }, \
    { CIC_LABEL_PAINT, 124u, 0xd2cd90abu }, \
    { CIC_SEPARATOR_PAINT, 12u, 0xda266d7du }, \
    { CIC_SEPARATOR_BODY, 96u, 0x50d39921u }, \
    { CIC_IS_HELD, 18u, 0x51c5c636u }, \
    { CIC_INVALIDATE, 176u, 0x723c4df4u }, \
    { CIC_SEE_THROUGH, 60u, 0xd1cea58du }, \
    { CIC_ANIMATING, 48u, 0x93d988b9u }, \
    { CIC_DESKTOP, 24u, 0x3da92f74u }, \
    { CIC_SPLIT_ON, 30u, 0x6c4a4f09u }, \
    { CIC_MAP_CLEAR, 196u, 0x3400568cu }, \
    { CIC_WINDOWS_LOCK, 18u, 0x4274deb9u }, \
    { CIC_INVALIDATE_RECT, 108u, 0x76edfe5au }, \
    { CIC_WINDOW_MGR, 16u, 0xeb6dc0bbu }, \
    { CIC_UPDATE_RECT, 160u, 0xc5cd64e6u }, \
    { CIC_FIND_WINDOW, 56u, 0x4a26e093u }, \
    { CIC_ASK_WINDOW, 60u, 0x24bb748du }, \
    { CIC_WISHES_CLEAR, 12u, 0x108e810fu }, \
    { CIC_FRAME_BEGIN, 240u, 0x75f3f78u }, \
    { CIC_FRAME_END, 68u, 0xa7c90f7bu }, \
    { CIC_SHOW, 140u, 0xe9ede66u }, \
    { CIC_MS, 20u, 0xf3e866e0u }, \
    { CIC_UPDATE, 148u, 0xcfb48321u }, \
    { CIC_TIMER, 40u, 0x07df5994u }, \
    { CIC_TIMER_SET, 108u, 0x81072bc5u }, \
    { CIC_TIMER_SET_BODY, 472u, 0xb57fec26u }, \
    { CIC_DRAW_FINISH, 48u, 0x1261e199u }, \
    { CIC_CELL_CTOR, 32u, 0xff903aceu }, \
    { CIC_CELL_DTOR, 32u, 0x630201a7u }, \
    { CIC_CELL_TEXT, 176u, 0xc04c5c1au }, \
    { CIC_STR_CTOR, 32u, 0x1f55b2f5u }, \
    { CIC_STR_DTOR, 32u, 0x7e5b90bcu }, \
}

/* the words we replace: virtual functions of the two peers */
#define CIC_SLOT_PICTURE        0x0922c86cu     /* CIC_PICTURE_READ */
#define CIC_VT_BG_NAME          "_ZTV28CPeerL6ApplicationBackground"
#define CIC_VT_BG               0x091f0b38u
#define CIC_VT_LIST_NAME        "_ZTV19CPeerL6MainMenuList"
#define CIC_VT_LIST             0x091ec6acu
#define CIC_VT_BAR_NAME         "_ZTV22CPeerL6StatusbarNormal"
#define CIC_VT_BAR              0x091f1c40u
#define CIC_VT_PANEL_NAME       "_ZTV22CPeerL6TableBackground"
#define CIC_VT_PANEL            0x091eff1cu
#define CIC_SLOT_PANEL_PAINT    (0x091f0014u + 4u * 9u)
#define CIC_VT_ONLINE_NAME      "_ZTV23CPeerL6OnlineBackground"
#define CIC_VT_ONLINE           0x091f08b8u
#define CIC_SLOT_ONLINE_PAINT   (CIC_VT_ONLINE + 4u * 71u)
/* panels that paint themselves with the same function, by tables of their own */
#define CIC_VT_OPTION_NAME      "_ZTV28CPeerL6OptionTableBackground"     /* the menu of the OPTION key */
#define CIC_VT_OPTION           0x091ef33cu
#define CIC_SLOT_OPTION_PAINT   (CIC_VT_OPTION + 4u * 71u)
#define CIC_VT_OPTION_WINDOW    0x091ef434u     /* its window's */
/* With a split screen the CIC has the list in front, or its options, at 40, one behind it at 20, and the split screen from 700 on, above all of them (0x89e24bc) */
#define CIC_BESIDE_X            40
#define CIC_SPLIT_ICON          3952u           /* parts of a split screen: the picture of its application on the line (0x8a417b4, 0x8a4167c), */
#define CIC_SPLIT_MAP_LINE      4064u           /* and the line at the left of the map (picture d9e2, 0x8a41344) */
#define CIC_SPLIT_X             700
#define CIC_VT_SPLIT_NAME       "_ZTV33CPeerL6SplitScreenTableBackground"
#define CIC_VT_SPLIT            0x091efa20u
#define CIC_SLOT_SPLIT_PAINT    (CIC_VT_SPLIT + 4u * 71u)
#define CIC_VT_SPLIT_TEXT_NAME  "_ZTV37CPeerL6TextSplitScreenTableBackground"
#define CIC_VT_SPLIT_TEXT       0x091ef7dcu
#define CIC_SLOT_SPLIT_TEXT_PAINT (CIC_VT_SPLIT_TEXT + 4u * 71u)
#define CIC_VT_SPLIT_MAP_NAME   "_ZTV36CPeerL6MapSplitScreenTableBackground"
#define CIC_VT_SPLIT_MAP        0x091ef598u
#define CIC_SLOT_SPLIT_MAP_PAINT (CIC_VT_SPLIT_MAP + 4u * 71u)
#define CIC_VT_FULL_NAME        "_ZTV21CPeerL6FullBackground"
#define CIC_VT_FULL             0x091f065cu
#define CIC_SLOT_FULL_PAINT     (CIC_VT_FULL + 4u * 71u)
#define CIC_VT_ON_MAP_NAME      "_ZTV25CPeerL6TableMapBackground"
#define CIC_VT_ON_MAP           0x091f03fcu
#define CIC_SLOT_ON_MAP_PAINT   (CIC_VT_ON_MAP + 4u * 72u)
#define CIC_VT_TOOL_NAME        "_ZTV21CPeerL6ToolBackground"
#define CIC_VT_TOOL             0x091f7f40u
#define CIC_SLOT_TOOL_PAINT     (CIC_VT_TOOL + 4u * 72u)
#define CIC_VT_TUI_NAME         "_ZTV24CPeerL6ToolTUIBackground"
#define CIC_VT_TUI              0x091f9250u
#define CIC_SLOT_TUI_PAINT      (CIC_VT_TUI + 4u * 72u)
#define CIC_VT_SPELLER_NAME     "_ZTV24CPeerL6SpellerBackground"
#define CIC_VT_SPELLER          0x091efcacu
#define CIC_VT_SPELLER_WINDOW   0x091efd78u
#define CIC_SLOT_SPELLER_PAINT  (CIC_VT_SPELLER_WINDOW + 4u * 9u)
#define CIC_SLOT_MATCH_PAINT    (0x091f5d2cu + 4u * 9u)
#define CIC_SLOT_PHONE_PAINT    (0x091eed60u + 4u * 9u)
#define CIC_SLOT_WHEEL_PAINT    (0x091ee980u + 4u * 9u)
#define CIC_SLOT_FREQUENCY_PAINT (0x091ef1d8u + 4u * 9u)
/* CPeerL6SpellerBackground: offsets in the object, window at + 36 as in the others */
#define CIC_SPELLER_BACK        452u
#define CIC_SPELLER_ICON        1860u
#define CIC_SPELLER_ICON_ID     1912u
#define CIC_SPELLER_TEXT        1952u
#define CIC_SPELLER_ALPHA_MAX   420u            /* byte, event 7 (0x8a4302e) */
/* the wheel, offsets in the window */
#define CIC_WHEEL_STAGE         372u            /* its controller: 0 as large as it gets .. 5 */
#define CIC_WHEEL_HUB           376u            /* parts of 92 bytes; the first of six */
#define CIC_WHEEL_DIAL          928u
#define CIC_WHEEL_DIAL_FRONT    1020u
#define CIC_WHEEL_DOT           1296u
#define CIC_WHEEL_RINGS         1388u           /* eight */
#define CIC_WHEEL_HAS_LINE      2756u
/* the wheel for frequencies (CPeerL6ManFreq), offsets in the window = object + 4 */
#define CIC_FREQ_ALPHA          32u             /* byte */
#define CIC_FREQ_FOCUS          15u             /* virtual: 1 = the pointer is painted (0x8a3e32c) */
#define CIC_FREQ_LIST           352u            /* its component; CIC_LIST_INDEX: which frequency */
#define CIC_LIST_INDEX          70u
#define CIC_FREQ_HUB            356u            /* parts of 92 bytes; the first of six */
#define CIC_FREQ_DOT            1000u
#define CIC_FREQ_DIAL           1092u           /* two parts, the second one for the front */
#define CIC_FREQ_MARKS          1284u           /* how many marks are painted */
#define CIC_FREQ_LINES          1288u           /* seven lists of {x, y}: for every frequency an end of a line of the pointer */
#define CIC_FREQ_DOTS           1292u           /* and where its dot is */
#define CIC_FREQ_COUNT          1316u           /* frequencies */
#define CIC_FREQ_STAGE          4748u
#define CIC_FREQ_STEP           4760u           /* kHz */
#define CIC_PART_SIZE           92u
#define CIC_PART_PLACE          5u              /* virtual: (part, x, y) */
#define CIC_VT_SEPARATOR_NAME   "_ZTV16CPeerL6Separator"
#define CIC_VT_SEPARATOR        0x091ed3ecu
#define CIC_VT_FORM_NAME        "_ZTV18CPeerL6InputButton"
#define CIC_VT_FORM             0x091e8988u
#define CIC_SLOT_FORM_PAINT     (0x091e8ab8u + 4u * 9u)
#define CIC_VT_FIELD_NAME       "_ZTV17CPeerL6FormButton"
#define CIC_VT_FIELD            0x091e9de8u
#define CIC_SLOT_FIELD_PAINT    (0x091e9f28u + 4u * 9u)
#define CIC_FIELD_REST          (460u - 8u)
#define CIC_FIELD_FRONT         (808u - 8u)
#define CIC_VT_STATIC_NAME      "_ZTV21CPeerL6StaticGraphics"
#define CIC_VT_STATIC           0x091f2584u
#define CIC_SLOT_STATIC_PAINT   (0x091f2634u + 4u * 9u)
#define CIC_VT_LED_NAME         "_ZTV14CPeerL6LEDFlat"
#define CIC_VT_LED              0x091f6cb4u
#define CIC_SLOT_LED_PAINT      (0x091f6d60u + 4u * 9u)
#define CIC_VT_SEAT_NAME        "_ZTV16CPeerL6SeatClima"
#define CIC_VT_SEAT             0x091f2c48u
#define CIC_SLOT_SEAT_PAINT     (0x091f2d00u + 4u * 9u)
#define CIC_BOX_REST            (436u - 4u)
#define CIC_BOX_FRONT           (784u - 4u)
#define CIC_BOX_FIRST           0x1000e23cu     /* its left picture: 52 high, from the third on 110 + 58 n; two alike of each height */
#define CIC_BOX_LAST            0x1000e265u
#define CIC_VT_BUTTON_NAME      "_ZTV20CPeerL6ControlButton"
#define CIC_VT_BUTTON           0x091e8f8cu
#define CIC_SLOT_BUTTON_PAINT   (0x091e90d4u + 4u * 9u)
#define CIC_VT_DIAL_NAME        "_ZTV17CPeerL6RoundGauge"
#define CIC_VT_DIAL             0x091f44e0u
#define CIC_SLOT_DIAL_PAINT     (CIC_VT_DIAL + 172u + 4u * 9u)
enum { CIC_DIAL_LOOKS = 436 - 4, CIC_DIAL_LOOK = 8072 - 436, CIC_DIAL_PICTURE = 92,      /* from the window: two looks, each 83 pictures {table, x, y ..} */
       CIC_DIAL_UNIT = 15708 - 4, CIC_DIAL_NUMBERS = 15852 - 4, CIC_DIAL_NUMBER = 144 };
#define CIC_VT_DIAL_WINDOW      0x091f458cu
#define CIC_VT_NAME_WINDOW      0x091eb010u     /* a window of CPeerL6Label (its table + 168), the names below the gauges: -> its text, the part at 12; colour of a part in front */
enum { CIC_NAME_TEXT = 388, CIC_NAME_PART = 12, CIC_PART_COLOUR = 32 };
#define CIC_VT_GAUGE_NAME       "_ZTV25CPeerL6ControlGaugeButton"
#define CIC_VT_GAUGE            0x091e94dcu
#define CIC_SLOT_GAUGE_PAINT    (0x091e9638u + 4u * 9u)
/* A key of the controller: a new event, which is emptied (slot 8) before CMainMenuECController::onErgoCommanderPush (0x82461d8) fills it and puts it into
 * the queue of the HMI thread. When everybody has seen it it is emptied again (slot 9) and deleted (0x8905360). A list does what it does when the
 * controller is let go (0x8fa6e68). */
#define CIC_VT_KEY_NAME         "_ZTV19CHmiControllerEvent"
#define CIC_VT_KEY              0x091bc8c0u
#define CIC_SLOT_KEY_RESET      (CIC_VT_KEY + 8u + 4u * 8u)
#define CIC_KEY_RESET           0x08905318u
#define CIC_SLOT_KEY_DONE       (CIC_VT_KEY + 8u + 4u * 9u)
#define CIC_KEY_DONE            0x0890533cu
#define CIC_KEY_PUSH            0x082461d8u     /* only looked at: it says what is in the event */
#define CIC_KEY_CODE            24u             /* 8 = the controller is pressed */
#define CIC_KEY_SLOPE           9u              /* 9 up, 10 down, 11 left, 12 right: it is pushed that way (onErgoCommanderSlope 0x8245e00; 40 to 43 between them) */
#define CIC_KEY_DOWN            28u             /* byte: 1 down, 0 up */
/* CHmiList: is the row with the focus held down? Its input handler asks (0x8fa7048), and the painter of its rows, which lays a box of 0x0c0c0c over the row
 * then (0x8a25a7e, colour 27). */
#define CIC_VT_ROWS_NAME        "_ZTV8CHmiList"
#define CIC_VT_ROWS             0x091bbdb8u
#define CIC_SLOT_ROW_HELD       (CIC_VT_ROWS + 8u + 304u)
#define CIC_ROW_HELD            0x088efdecu
#define CIC_VT_ANY_BUTTON_NAME  "_ZTV10CHmiButton"
#define CIC_VT_ANY_BUTTON       0x091bc530u
#define CIC_SLOT_BUTTON_HELD    (CIC_VT_ANY_BUTTON + 8u + 248u)
#define CIC_BUTTON_HELD         0x08904038u     /* the same for a button: CPeerL6Button (0x89f6c7c) fills its row with one colour then, but for 2 pixels at its edge */
#define CIC_VT_LABEL_NAME       "_ZTV13CGfxL6ToolTip"
#define CIC_VT_LABEL            0x091fe20cu
#define CIC_SLOT_LABEL_PAINT    (CIC_VT_LABEL + 8u + 4u * 2u)
#define CIC_BUTTON_REST         (452u - 8u)     /* from the window: the tile 0x1000e1f4 */
#define CIC_BUTTON_FRONT        (544u - 8u)
#define CIC_BUTTON_LABEL        (636u - 8u)
#define CIC_BUTTON_ICON         1764u
#define CIC_LABEL_STRIP         48u             /* from the label: its width at + 340 (u16), left, middle and right picture 0x1000e174..76 */
#define CIC_STRIP_WIDTH         340u
#define CIC_STRIP_LEFT          48u
#define CIC_STRIP_MIDDLE        140u
#define CIC_STRIP_RIGHT         232u
#define CIC_LABEL_TEXT          396u
#define CIC_PART_X              4u
#define CIC_PART_NUMBER         52u             /* of a picture part: 0x1000NNNN */
#define CIC_PART_PAINT          2u              /* virtual: (part, context, 0) */
#define CIC_FORM_REST           (452u - 8u)     /* from the window: pictures 0x1000e2a8..aa, the numbers of NBT's formbutton2d */
#define CIC_FORM_FRONT          (800u - 8u)     /* 0x1000e2a5..a7 */
#define CIC_SLOT_SEPARATOR_PAINT (0x091ed51cu + 4u * 9u)
#define CIC_SLOT_BAR_PAINT      (0x091f1cc8u + 4u * 9u)
#define CIC_SLOT_BG_PAINT       (0x091f0be4u + 4u * 9u)
#define CIC_SLOT_LIST_PAINT     (0x091ec758u + 4u * 9u)
#define CIC_SLOT_LIST_SELECTED  (CIC_VT_LIST + 8u + 4u * 4u)

/* peers: the window part of the background is object + 36, of the list object + 4 */
#define CIC_LIST_WINDOW         4u
#define CIC_LIST_LISTENER_VPTR  0x091ec86cu     /* at window + 8; the window manager knows a window by it */
#define CIC_WINDOW_LISTENER     8u
#define CIC_WINDOW_ID           16u
#define CIC_WINDOW_SEE          28u             /* what CIC_SEE_THROUGH was told last */
#define CIC_WINDOW_VISIBLE      11u             /* virtual */
#define CIC_LIST_OWNER          0x15cu          /* CHmiList */
/* list + 0x178 (setFocus, slot 7) is the first row on the screen, 0 in the main menu: not the row the wheel moves */
#define CIC_OWNER_ROW           172u            /* the selected row (its slot 70 returns it) */
#define CIC_OWNER_MODEL         176u
#define CIC_MODEL_ROWS          5u              /* virtual */
#define CIC_MODEL_VALUE         6u              /* virtual: (row, column, cell) -> bool */

#define CIC_MENU_X              7636u           /* word in the main menu's object: where the CIC has it now, event 6 (0x8a4e924): GFXPOS_DSKTBL 330, _SPLITSCREEN 40 */
#define CIC_MENU_CURSOR_SPLIT   567             /* GFXPOS_CURSOR_MAINMENU_SPLIT, else _MAINMENU 702 (0x8a28a70) */
#define CIC_MENU_ALPHA          380u            /* byte in the main menu's window: event 7 stores its opacity (0x8a4e9ac), 0 while an application is open */
#define CIC_BG_WINDOW           36u             /* the window part of the main menu's background is object + 36 */
#define CIC_BG_OWNER            28u             /* its CHmiContainer, as CIC_PANEL_OWNER */
#define CIC_BAR_WINDOW          4u              /* the window part of the status bar is object + 4 */
#define CIC_BAR_TIMER           4112u           /* beside a split screen: while it runs a menu has its title, and the status bar paints nothing */
#define CIC_NO_TIMER            0xffffffffu
#define CIC_BAR_BACK            996u            /* its two backgrounds: which one, window slot 14 says */
#define CIC_BAR_BACK_2          1344u
#define CIC_PART_SHOWN          40u             /* 0x8ad01a0 sets it, 0x8ad01b0 reads it */

/* CPeerL6TableBackground: offsets in the object; its window part is object + 36 */
#define CIC_PANEL_HOLES         380u            /* the list of these places, 0 = none */
#define CIC_PANEL_OWNER         28u             /* its CHmiContainer; 0x88f6d20 finds the panel by its virtual 48 */
/* The desktop's open menus, a list in the order they were opened: next, before, container, kind (1 = the first of an application, 2 and 3 = the
 * next ones, 9 = options), .., the application (+ 24). */
#define CIC_DESKTOP_APP         24u             /* the application whose menus are open: its layout goes by it (0x89644b8) */
#define CIC_DESKTOP_MENUS       32u
#define CIC_DESKTOP_SPLIT       472u            /* CSplitscreen, for CIC_SPLIT_ON */
#define CIC_MENU_OWNER          8u              /* in a node: its container; what follows is set by 0x89af9b8, 0x89af9f0 (x), 0x89afb00 (opacity) */
#define CIC_MENU_APP            24u
#define CIC_MENU_CLOSES         68u
#define CIC_MENU_TO_X           88u             /* where it is on its way to, */
#define CIC_MENU_TO_OPACITY     96u             /* and what its opacity (event 7) is going to be */
#define CIC_OWNER_WINDOW        48u             /* virtual: its window */
#define CIC_OWNER_FOCUSED       21u             /* virtual of the container (0x88f4ecc): the desktop asks it where a menu belongs */
#define CIC_PANEL_WINDOW        36u
#define CIC_PANEL_BACK          404u            /* CGfxL6Background */
#define CIC_PANEL_PICTURE       (404u + 56u)    /* its first picture tells the kind of panel and its colour theme (0x8ad073c) */
#define CIC_PANEL_CONTROLLER    1352u
#define CIC_PANEL_ARROWS        (1352u + 1344u) /* 0x8ad4c38: bits 16 left, 17 right, 18 up, 19 down; 20..23 the same, pressed */
#define CIC_PANEL_ICON          2704u           /* title icon and text: CIC_PART_SHOWN as below */
#define CIC_PANEL_PILL          2796u           /* the picture of the small button of a panel without the focus (0x8a4747a gives it CIC_PANEL_PILL_ID) */
#define CIC_PANEL_TEXT          2888u
#define CIC_PART_COLOUR_REST    20u             /* AARRGGBB of a part whose panel is not in front (state 0), and in front (state 3) */
#define CIC_PART_COLOUR_FRONT   32u
#define CIC_PANEL_ICON_ID       3036u
#define CIC_ICON_ONLINE         0x1000de93u     /* title icon of BMW Online and the browser */
#define CIC_ICON_PAGES          0x1000dfd3u     /* title icon of the browser's page with two buttons to turn it (screen 24098) */
#define CIC_PANEL_PILL_ID       3040u
#define CIC_PANEL_ROW           3828u           /* byte: the row of the focus (0x8a4538a reads it for the cursor) */
#define CIC_PANEL_CURSORS       3068u           /* link; the frame in use; the two frames to choose from */
#define CIC_PANEL_ALPHA         68u             /* bytes: what was asked for last (0x8a47f48), */
#define CIC_PANEL_ALPHA_MAX     3829u           /* and event 7 of the desktop, which it is never above */
#define CIC_PANEL_PUSHED        (1352u + 1336u) /* how far, 0..10 pixels: event 0 left, 1 right, 2 up, 3 down, value 1 / 0 (0x8a4663e), in 150 ms */
#define CIC_PANEL_FLAGS         3836u
#define CIC_PANEL_HAS_TEXT      2u              /* bit 1: there is a title (0x8a40edc) */
#define CIC_PANEL_HAS_ICON      16u             /* bit 4: there is one (0x8a450f6) */
#define CIC_PANEL_NO_CONTROLLER 0x20u
#define CIC_WINDOW_FRONT        14u             /* virtual: 1 = this panel is the one in front */
#define CIC_WINDOW_EVENT        23u             /* virtual: (code, value), as 0x88f6d20 calls it: 6 = x, 7 = most opacity, 8 = 0 in front .. 10 */
#define CIC_WINDOW_OPACITY      38u             /* virtual: (0..255), as 0x89afd12 calls it after event 7; gives the smaller one of the two to all that lies in it */
#define CIC_WINDOW_ALPHA        32u             /* byte in a window: what that one was told last (0x8ac55d4) */
#define CIC_PANEL_BEFORE_OVERLAY 57u            /* virtual of the object */
#define CIC_PANEL_OVERLAY       55u
#define CIC_CURSOR_LINK         4u              /* virtuals of a cursor object: (index, context), (index, visible, width; context, .) */
#define CIC_CURSOR_FRAME        5u

/* the classes of the frames, 0x4c apart: CGfxL6CursorSaveRect7Items (with one more picture; stays stock), CGfxL6CursorRect7Items (y 70 + 58 n),
 * CGfxL6CursorRect8Items (68 + 50 n), CGfxL6CursorRectPaging (the same at window x 92) */
#define CIC_VT_CURSOR_7         0x091fbc1cu
#define CIC_VT_CURSOR_8         0x091fbc68u
#define CIC_VT_CURSOR_PAGE      0x091fbd00u
#define CIC_CURSOR_ICON_W       67              /* frame around the icon of a line of an address (screen 16069), and the width of that line */
#define CIC_ADDRESS_W           928

/* window records of the manager */
#define CIC_MGR_WINDOWS         28u
#define CIC_MGR_AREAS           24u             /* byte: which of the two lists of a record is being painted (0x8ae6d60); what is asked for meanwhile goes to the other */
#define CIC_REC_AREAS           60u             /* {first, last, count, ...}, 24 bytes each; node {next, ., x, y, w, h}: places on the screen */
#define CIC_REC_LISTENER        176u
#define CIC_REC_AFTER           180u            /* the same once more, for a window that gets event 5; else 0 (0x8ae77a2) */
#define CIC_PAINT_VIRTUAL       0x08a6b3a8u     /* that of CPeerL6VirtualTableBackground (0x91f337c) alone, and empty: a list with others in it, which paint themselves (CD, collection) */
#define CIC_PEER_PAINT          9u              /* virtual of a window: paint(window, context, event, .) */
#define CIC_REC_X               24u
#define CIC_REC_W               32u             /* and height (0x8ae5724) */
#define CIC_MGR_STOPPED         80u     /* in the window manager: how many want no painting; while it is not 0 CIC_UPDATE returns at once (0x8ae6f70) */
#define CIC_MGR_LOCKED          92u     /* in the window manager */
#define CIC_REC_SHOWN           4u              /* 0 = hidden (0x8ae7944), with all that is in it */
#define CIC_REC_PARENT          184u
#define CIC_REC_CHILDREN        188u            /* -> list -> node {next, ., record} */

/* paint(window, context, event, .) */
#define CIC_CTX_X               0u
#define CIC_CTX_Y               4u
#define CIC_CTX_W               16u
#define CIC_CTX_H               20u
#define CIC_CTX_ID              40u
#define CIC_CTX_LAYER           44u
#define CIC_EVENT_KIND          9u              /* byte: 2 before the children, 5 after them */

#define CIC_IDRAW_NAME          "_ZN9CHmiMedia8m_pIDrawE"
#define CIC_IDRAW_SURFACE       76u             /* gf surface of the buffer being painted */
/* The driver divides the video memory (carmine-l6-7785-1280x480.conf in the first IFS): zone 2 "20 MB BMW HMI", zone 1 "34 MB layermanager". gf_surface_create takes the zone of the
 * device (libgf 0x12464); HmiMain sets it once (0x8aec4d4). In the car zone 1 has
 * 21.8 MB free, 15.8 with the owner's M Info open, which has 6 MB there (the driver's own lists, five sessions until 2026-12-27); all others took theirs at the start. */
#define CIC_GF_ZONE             0x354u          /* in the device, as gf_dev_select_zone (libgf 0xe060) leaves it */
#define CIC_ZONE_HMI            2
#define CIC_ZONE_LAYERS         1
#define CIC_IDRAW_DEVICE        12u             /* gf device: 0x8aeed3e gives it to gf_surface_create */
#define CIC_IDRAW_CONTEXT       16u             /* gf context all of HmiMain's painting uses */

/* its import slot of gf_context_set_fgcolor(context, AARRGGBB): all its texts and tinted pictures; before the first call it is lazy */
#define CIC_IMPORT_COLOUR       0x09260dd4u
#define CIC_IMPORT_COLOUR_LAZY  0x081f105cu
#define CIC_IMPORT_CREATE       0x0926115cu     /* the same of gf_surface_create */
#define CIC_IMPORT_CREATE_LAZY  0x081f2914u
#define CIC_IMPORT_SHOW         0x09260facu     /* the same of lmgrUpdateVfb, which HmiMain calls in one place only (0x8aecb9e in "show", 0x8aecb84) */
#define CIC_IMPORT_SHOW_LAZY    0x081f1d44u

#define CIC_CELL_TYPE           4u              /* 1 text, 2 text id (at + 12) */
#define CIC_CELL_VALUE          12u
#define CIC_TEXT_ID             0x20000000u
#define CIC_STR_LENGTH_BACK     8u

#define CIC_TEXT_OF_(x) #x
#define CIC_TEXT_OF(x) CIC_TEXT_OF_(x)
/* All numbers above are those of HmiMain B1107-501-1123S. Another build has a file with its own, made by tools/cic_port.py (build.sh: -DCIC_PORT). */
#ifdef CIC_PORT
#include CIC_PORT
#endif
#endif
