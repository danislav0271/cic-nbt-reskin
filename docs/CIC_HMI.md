# CIC HmiMain: what the NBT plugin hooks into

Goal (decision 2026-12-16): the CIC keeps its own texts, menus and functions; only the look and
behaviour become NBT. So the plugin must draw the screens the stock HMI shows, in the NBT style.
This file lists what is **proven** in our car's HmiMain and what is still open. Car binary:
`dumps/stick_v14/ifs2_raw/usr/Hmi/bin/HmiMain` (SH-4 LE, build CIC_L6_1107 B1107-501-1123S,
Rev 76617). Tool: `tools/sh4dis.py` (dynamic symbols from PT_DYNAMIC, capstone SH-4A).

## Identity

- SHA-256 `1FCECDC9C62CFAFFE6B9D22EE72FE5D9C44A38E7F238FB1C08A080D740B9A976`. This is **not** the
  HmiMain analysed by the CIC Plugin Framework (`DBEEF804…`, HIGH_ECE_USA), so their addresses do
  not carry over. libAppFramework.A.so: `E5972004…`.
- No section headers; the dynamic symbol table has 20 133 entries, 19 654 defined (names kept).

## Screen model (CIC "L6" HMI)

- Widgets (logic and data): 31 classes with exported `CLASSINFO`/`FACTORY`, among them
  CHmiComponent, CHmiContainer, CHmiList, CHmiButton, CHmiLabel, CHmiGauge, CHmiDescription,
  CHmiMenuManager, CHmiStatusbarController. Their virtual methods are not exported by name.
- Presentation: every widget is drawn by a **peer**. 156 peer classes, e.g. CPeerL6List,
  CPeerL6MainMenuList, CPeerL6GeneralList, CPeerL6Label, CPeerL6Button, CPeerL6Separator,
  CPeerL6ScrollBar, CPeerL6TableBackground, CPeerL6SplitScreenTableBackground,
  CPeerL6StatusbarNormal, CPeerL6SplitscreenList, CPeerL6OptionTableBackground, CPeerContainer.
  **379 peer vtables are exported** (`_ZTV12CPeerL6Label` 472 B, `_ZTV11CPeerL6List` 488 B …), so a
  plugin can find them by name (dlsym) instead of by fixed address.
- Peer animation state is global: `CPeer::m_animations`, `m_animationSpeed`, `m_animationStart`,
  `m_animationUpdate`, `m_frameCount`, `s_animationTimer`, `CPeer::onAnimationTimer`.
- Drawing layer: COSQNXGFSurface, COSQNXGFDraw (QNX GF), CGfxBitmap, CHmiSurfaceAbstract,
  CHmiWindowMgr, CHmiFontManager, CHmiJetFont; focus cursor and link: IGfxCursorLink,
  CGfxL6CursorRect7Items, CGfxL6Link8Items (the CIC already has a controller-to-focus link).
- Texts: TextDatabaseSubsystem, SecondTextDatabaseSubsystem, CHmiZipTextDatabase,
  CTextIDDataModel (the labels in the car's language).

## Drawing API (proven from the QNX GF calls in each slot)

- PLT: each stub is 28 bytes and starts 8 bytes before its lazy GOT value; JMPREL (DT_JMPREL
  0x81efbd4, 396 imports) names every stub, so `bsrf` calls into the PLT resolve to import names.
- Frame/window (`_ZTV12COSQNXGFDraw`, IHmiDraw): slot 8 init (gf_dev_attach, gf_display_attach,
  lmgrComponentConnect), 9 begin frame (gf_surface_attach_by_sid, gf_draw_begin), 10 end
  (gf_draw_end), 14 flush, 15 finish, 17 lmgrLockDisplay/Unlock, 18 lmgrUpdateVfb. The CIC HMI draws
  into a layermanager displayable, the same layermanager the CFW overlay uses.
- Primitives (`_ZTV15COSQNXGFSurface` implements CHmiSurfaceAbstract, 30 slots; vptr → slot 0, slot k
  at +4k): 2 polygon fill, 3 polyline, 4 filled rect with alpha, 5/6 rect, 7 bg colour, 8 fg colour,
  9 pen width, 10 antialias, **15 blit with alpha (gf_draw_blit2)**, 23 attach, 27 clipping,
  30 create surface, **31 scaled blit (gf_draw_blitscaled)**. Text is not drawn by GF (software into
  the surface memory).
- Every GF primitive call sits in 0x8aedc0e…0x8aef542, i.e. inside COSQNXGFSurface.

## Paint path (proven)

Found with the trace points (`tools/sh4otf.py`: every `__OTF<module>_<Class>_<method>` object is used
right after the prologue of the function it names, through `OTF_CppScopeUse`):

1. `CHmiWindowMgr::updateWindow` 0x8ae6f40 (CHmiWindowMgr.cpp) runs a frame: gets the IDraw
   (assert `NULL != pIDraw`), the target surface `getSurface` 0x8ae801c, the peer pass 0x8ae7584
   ("%u ms processing time for peer update") and the overlay pass 0x8ae72e0 ("… draw Overlay
   elements").
2. The peer pass sends each window's listener an event record (12 bytes, byte +8 = type) through
   listener vtable slot 2.
3. `CPeerWindow` implements that listener (`IHmiWindowListener` group, thunk 0x8ac4608 →
   **0x8ac4618**). For event types 2 and 5 it takes `CHmiWindowMgr::get()` 0x8ae5524 (function-local
   singleton), checks the dirty rect 0x8ae7f28, fills a paint context with 0x8ae806c and calls
   **this->vt[9] (offset +36) (this, ctx)** — the paint method of the CPeerWindow group.
4. Paint slot 9 per family: CPeerWindow 0x8ac5204, **CPeerL6List 0x8a2593c** (thunk −4 → 0x8a2594c),
   CPeerICList 0x89ebe40 (→ 0x89ebe50, the cluster peer that reads the rows and sends them to the
   cluster).
5. Paint context (filled by 0x8ae806c): +0/+4 window position on screen (0x8ae5724), +8…+20 window
   rect, +40 window id, **+44 layer index** (byte 0 of the window record), +48 id, +57 event type.
6. Drawing: `CHmiWindowMgr::getSurface(mgr, layer)` 0x8ae801c returns the `CHmiSurfaceAbstract*`
   (cached at mgr+88). The peer helper 0x8ae8228 (assert `NULL != pISurface`) fills a rectangle:
   surface slot 9 (1), slot 11 (0), colour conversion 0x8ae4f98, slot 8 fg colour, slot 7 bg colour,
   slot 4 filled rect, with the rect moved by the context position — the same surface slots as in
   "Drawing API".

## Hook point for the plugin (proven)

- HmiMain's vtables lie in the RW load segment (PT_LOAD 0x917a924–0x92f33a0, flags RW): code in the
  process can replace a vtable entry without mprotect.
- The peer vtables are exported (`_ZTV11CPeerL6List` …), so `dlsym(dlopen(0, 2), name)` finds them,
  as the CFW bootstrap already does for other symbols.
- CPeerL6List paint entry = word 48 + 2 + 9 = **word 59** of `_ZTV11CPeerL6List`; it is called with
  r4 = the CPeerWindow sub-object (object + 4) and r5 = the paint context.
- CPeerL6List fields (IPeerList base): owner `CHmiList*` at +0x15c (setOwner, slot 14, also sets a
  dirty bit at +0x180), **focus index at +0x164** (setFocus slot 7, getFocus slot 8).
- **CPeerL6MainMenuList** (main menu; `_ZTV19CPeerL6MainMenuList`, 120 words, groups 0/41/104/110/115):
  bases `CPeerList` (+0, which holds IPeerList and CPeerWindow at +4) and `IPeerAnimatable`
  (+0x17c). Paint = CPeerWindow-group slot 9 = **word 52** (thunk 0x8a281f0, −4 → 0x8a28200).
  CPeerList fields: owner `CHmiList*` +0x15c (setOwner 0x8ac440c), **focus +0x178** (getFocus
  0x8ac3e2c).
- The stock peers read the entry text from **column 0**: the cluster list peer (0x89ebf9c), the
  main menu peer (0x8a284d4, cell built with 0x88fb67c just before) and CPeerList (0x8ac4084) all
  call `getValue(model, row, 0, cell)`. The main menu peer takes the model from its owner
  (this+0x13c+32 = +0x15c) through CHmiList slot 86 (vt+0x158), i.e. list+176. The main menu model
  `CMainMenuSimpleMapTableModel` is a CDefaultTableModel subclass (getValue unchanged; it overrides
  slots 12, 24, 26 only); cells are set with slot 7 `setValue(cell, row, col)` (0x88fd5fc grows
  the row and column counts).
- **r12 rule.** HmiMain's this-adjusting thunks (e.g. 0x8a2593c: `add #-4,r4; r3 = r12 + lit;
  jmp @r3`) take the GOT base from the caller's r12. Code in a plugin library has its own GOT in r12,
  so every call into HmiMain (original paint, virtual calls on models, helpers) must go through a
  trampoline that loads HmiMain's GOT base **0x9260d94** (DT_PLTGOT) into r12 and restores it.
  Normal HmiMain functions compute r12 themselves; thunks do not.
- HmiMain is ET_EXEC (fixed load address), so the addresses below are valid for this build only.
- `THmiString<unsigned short>`: one pointer p to UTF-16 data; header 12 bytes before it:
  p−12 reference count (atomic_sub_value on the dtor path 0x81f9430 → 0x8d765b0), **p−8 length**
  (0x82f6678 compares it), p−4 probably capacity (not proven). Empty string rep 0x922e9d8 (p = rep + 12).
- Build-specific helpers (not exported; the plugin must check the bytes at each address before use):
  CHmiWindowMgr::get 0x8ae5524, getSurface 0x8ae801c, CHmiContentData ctor 0x88fb67c / dtor 0x88fba40 /
  toString 0x88fbcdc, THmiString ctor 0x81f98f8 / dtor 0x81f9430.

## Class structures (proven)

- `CLASSINFO` is only a pointer to the class name string, set at start-up (0x8d65594 stores r5 in
  *r4; record "CPeerL6List"); it carries no hierarchy or layout. Layout comes from the factories and
  the C++ RTTI (`_ZTI…`, __vmi_class_type_info).
- Factories: `CHmiList::CHmiListFactory::create` 0x8900fe0 → operator new(0x1a4), ctor 0x88edf3c(obj, 0, 0);
  `CPeerL6List::CPeerL6ListFactory::create` 0x8a23ddc → operator new(0x1d4), ctor 0x8a24a80(obj),
  **returns obj + 4** (the HMI holds the peer through its CPeerWindow base).
- CPeerL6List = IPeerList (+0) + CPeerWindow (+4 = IPeerWindow, IHmiPropertyStreamable +8,
  IHmiWindowListener +12). IPeerList has 13 methods (15 slots incl. 2 dtors), IPeerWindow 50
  (52 slots); CPeerWindow (72 slots in its groups) implements IPeerWindow.
- CHmiList = CHmiComponent (+0: IHmiStreamable, IHmiPropertyStreamable +4, CDelegateTarget +8,
  IHmiAbkCriteria +28) + IHmiTableModelListener (+152): the list's rows come from a table model.
- The frame loop calls slot 9 of the CPeerWindow group (see "Paint path"). Slot 6 (0x8ac48c4) is
  a virtual method that uses the trace label `CPeerWindow_CPeerWindow` (also used by the
  constructor 0x8ac5d44): trace labels are scope names and can be shared, so a label names a
  function only together with other evidence.
- Correction: the forwarding functions at 0x8af0518…0x8af06a4 belong to CHmiLayerMgrAbstract /
  COSQNXGFLayerMgr (layer manager → draw context at +12), not to the peers.

## List data (models)

- Rows come from table models: interface `ITableModel` (`_ZTV11ITableModel`, 180 B = 43 slots),
  base `CICTableModelBase` (272 B), caching templates `TCachingTableModel<…>` (212 B), and many
  app models (CICRadPresetsTableModel, CICCDAudioTableModel, CICPhoneListTableModelBase, playlists,
  DAB, TV …). Text/image data models: `IDataModel` (104 B), CTextIDDataModel, CImageIDDataModel,
  CFormatDataModel, CSIDDataModel.
- A registry exists: `THmiMap<unsigned, ITableModel*>` (`_ZTV7THmiMapIjP11ITableModelE`), i.e.
  model id → model. `CAbstractList::onValidate(ITableModel*, bool, int, int)` is exported.
- The map is built in CHmiInstrumentClusterApp code (GOT 0x12080 used at 0x82c790a, 0x82c7940,
  0x82c88a8): the instrument-cluster app keeps model id → ITableModel* to mirror CIC lists (radio,
  media, phone) on the cluster. That code already reads stock list models row by row, so it is
  the reference for the plugin's data path (which slots give the row count and the cell text).
- The ITableModel slots are now proven (see "Table model and cell text").

## List state (proven)

- Two presentation families exist for the same widgets: L6 (central screen, CPeerL6*) and IC
  (instrument cluster, CPeerIC*). An NBT skin is a third family of the same kind.
- `CPeerICList` (72-byte object, factory 0x89ebc88 returns obj+4) = IPeerList (+0) + CPeerICWindow (+4).
  Its IPeerList methods: slot 7 **setFocus(int)** (index < 0 logged as error; stores +52, sets +56),
  slot 8 **getFocus()** (returns +52), slot 14 **setOwner(obj)** (stores +48), slots 2/3 mark dirty
  (+56/+60) and invalidate the window, slot 4 clamps the focus to the row count, slots 10–13 return
  constants (IC: 30, 1, 3, 0), slot 6 returns this+4.
- The owner is the CHmiList: `CHmiList` +180 holds its IPeerList peer (0x88f0df6 stores it and calls
  peer->setOwner(list), slot 14); the peer asks the owner's vtable offset 0x118 (CHmiList slot 70,
  0x88ef674) for `*(int*)(list + 172)`: **the selected row** (correction 2026-12-22, car: not the row count; that is slot 64).
- The wheel: `CHmiList` slot 69 (0x88ef4e2 -> 0x88ef51c) stores the row at +172, tells its delegates and calls the peer's slot 4
  (main menu 0x8a288c8: asks for the list's area). The peer's setFocus (slot 7, 0x88ef4a8) is the **first visible row**, 0 in the main menu.
- CHmiList +176 is another object called with row/column-like arguments (slots 5 and 7), probably the
  model; +64 and +76 are returned by CHmiList slots 8 and 7.

## Table model and cell text (proven)

Read path the cluster list peer uses (CPeerICList paint, 0x89ebe50), checked against the generic
implementation `CDefaultTableModel` (vtable `_ZTV18CDefaultTableModel`, asserts in
`CDefaultTableModel.cpp` name the members):

| ITableModel slot (vt offset) | Meaning | Proof |
|---|---|---|
| 2 (+8) | setColumnCount(n) | writes +8 (`m_uColumnCount`) |
| 3 (+12) | getColumnCount() | 0x88fd55c returns +8 |
| 4 (+16) | setRowCount(n) | writes +4 (`m_uRowCount`) |
| 5 (+20) | getRowCount() | 0x88fd464 returns +4 |
| 6 (+24) | bool getValue(row, col, CHmiContentData& out) | 0x88fd56c: range check with slots 5/3, copies the cell, else `CHmiContentData::NULLOBJECT`, returns 1/0 |
| 12 (+48) | per-row value (row record +20) | 0x88fd898; the IC peer turns it into a 0/1 row flag; meaning not proven |

- The model of a list: `CHmiList` slot 86 (vt +0x158, 0x88f0f68) returns `*(ITableModel**)(list+176)`
  (creates a default one through vt +0x154 when empty). The IC peer `dynamic_cast`s it from
  `ITableModel` to `IICBusyModel` to ask whether the list is busy.
- The IC peer reads `rows = min(getRowCount() - first, 30)` with `first = peer+52` and then for each
  row `getValue(first + i, 0, cell)` (column 0 = the text).
- `CHmiContentData` (24 bytes, vtable `_ZTV15CHmiContentData`): ctor 0x88fb67c, dtor 0x88fba40,
  copy 0x88fc07c, **toString(cell, THmiString& out) 0x88fbcdc**: type (+4) 1 = string (+12), type 2 =
  text id (+12), resolved through the cell's resolver (+16) or through the global text lookup
  0x8ac9994; other types give `CHmiStringConstants::EMPTY`.
- `THmiString` is one pointer to a shared rep: empty ctor 0x81f98f8, dtor 0x81f9430, assign 0x81fe458.
- CIC text ids also use the 0x2000xxxx form (the IC peer resolves 0x2000a8f0 and 0x20001618 with
  0x8ac9994).

## Text database (res/ResDB.text, proven by decoding)

- Same ResDB container; every used section (0–9, 14, 17–21, 23) is a compressed index:
  u32 count, count × (u16 flags, u16 id, u32 file offset, u32 length). flags & 2: the string is a
  compressed block; flags & ~2: 16 Latin-1, 4 UTF-8, 8 UTF-16LE. Section 0 = keys, 7 = "<nicht
  übersetzt>" placeholders, the others languages in the NBT text.db slot numbering. Reader:
  `tools/cic_text.py`.
- NBT reused the CIC text ids for most texts (8242 common ids; 5087 with the same en-GB text,
  6173 with the same German text). Map CIC → NBT per id and check the text.
- Main menu row mapping: `tools/cic_menu_map.py` (German CIC text = NBT row label).

## Main menu (CMainMenuL6Controller, 49 exported symbols)

List callbacks: `onMainMenuListItem(CHmiList*, int)`, `onMainMenuListFocus(CHmiComponent*, bool)`,
`onMainMenuListAction(CHmiList*, int, int)`, `onMainMenuListInterface(CHmiList*, unsigned char)`,
`onControllerEvent(const CHmiEvent*)`. Split screen: `onBtnActionSplitScreenOnOff`,
`onSplitScreenPositionShown`, `onLstVisisbleSplitScreenSubOptions`. The main menu list is drawn by
CPeerL6MainMenuList.

## Plugin architecture

1. **Peer-level reskin (chosen, hook proven).** At start-up the plugin (an HmiMain plugin, like
   the CFW bootstrap) checks the HmiMain build, resolves the peer vtables by name and replaces their
   paint entry. The NBT paint reads the same widget state the stock peer reads (owner list, model
   rows and texts, focus) and draws into the surface of the window's layer. Functions, texts,
   language and iDrive input stay with the stock HMI. The original entry is kept to fall back.
2. **Overlay renderer** (fallback). The NBT renderer (plugin/nbtmenu) draws on a layer above the
   HMI from the same data.
3. The NBT look (panels, controller, bar, animation) comes from our renderer either way.

## Window manager, timers and plugins (proven in the PC lab, 2026-12-22)

- Look 5006 (CPeerL6ApplicationBackground) is used only by the main menu container 9001; its list 9002 has look 3041.
- One pass: background event 2 for each dirty rectangle, then the children for each, then background event 5 for each. Rectangles are not
  merged; `updateRect` 0x8ae7f28(mgr, id, out) gives {x, y, w, h} on the screen. A rectangle is painted once,
  into one of the two screen buffers (next section).
- Window record: +176 listener (window + 8), +188 child list -> node {next, ., record}. Find: 0x8ae9520(mgr + 28, &id, &record).
- Update: 0x8ae39f0(3, 0) paints, (2, 0) shows; CPeer's animations do the same (0x8ac6aec).
- Two buffers, not kept equal by anyone: HmiMain registers displayable 256 with flags 2 (0x8aec5aa). In `/usr/bin/layermanager`
  `updateVirtualFrameBuffers` 0x80514ec swaps them and copies front to back only with flag 8; 2 is "Transparent" (0x804c65a). `show`
  0x8aecb84 only calls `lmgrUpdateVfb`. A dirty rectangle goes into one list (0x8ae6d60; record + 60 + 24 * mgr[24]), is painted once and
  forgotten (0x8ae9aa6). The stock buffers do differ after a wheel step in the lab; the CIC repaints whole widgets, so it does not show.
  Who paints only differences must bring them into both buffers. An invalidate during a pass is painted before the show (mgr + 20).
- **Main loop (0x8204464 one batch, 0x8204640 for ever; both the same).** It locks the window manager (0x8ae6978(mgr, 1), word mgr + 92), works on
  all messages that wait (timers too), and unlocks it. While it is locked a wish to be painted is **dropped and only counted** (mgr + 96;
  0x8ae69f4, 0x8ae6be4). Then, if there was a wish (0x8ae698c), no animation of CPeer runs (0x8ac7780) and the last time is more than
  100 ms ago, **all of the screen** is asked for (root window 0), the count is cleared (0x8ae69e0) and update(0, 0) paints and shows, locked
  again. So the CIC never paints a part of the screen, and at most ten times a second. The lab works like this since 2026-12-23
  (`tools/sh4vm/skin.py`, `loop`); before, it painted single areas, which the car does not.
- **CPeer's global animations** (menus that come and go): add 0x8ac69c0(peer, id, param), remove 0x8ac6a8c, table 0x92e8178 (28 kinds; 6 SWITCH
  700 ms, 7 SWITCHLONG 850). A step every 50 ms (0x8ac6aec): update 2 = the other buffer is shown **whatever is in it**, the values change,
  unlock, all of the screen asked for, lock (0x8ac6de8, 0x8ac6e38), update 3 = painted, hidden until the next step. After the last one there is
  one more update 2. Who paints between two steps must unlock, and must leave the number of buffers shown even: show, paint, not show.
- **Menus** (CHmiDesktop 0x91e2348: open 0x8960b64(d, container, type), close 0x8961c64, focus 0x8961e9c, layout 0x89640ec), values sent by
  0x88f6d20: 6 = x, 7 = opacity, 8 = level 0..10. Opacity is a cap at panel + 3829; the panel's virtual 38 (0x8a47f48) stores the value asked
  for at + 68, uses the smaller one and makes the window see-through (0x8ac5428) below 255. Steps of 50 ms: main menu -> submenu: x 630 for
  200 ms, then 531, 432, 330. Submenu -> deeper: both at 330, the new one's opacity 0 until 350 ms, then 40, 84, 127, 168, 211, 255 (700 ms).
  After each event 7 the CIC calls virtual 38 of the window with a second value (0x89afcfa): that gives the opacity to the pictures in it (gauges).
  Event 7 alone only stores the cap.
  Back: the one that goes 255, 255, 255, 192, 128, 64, 0 (300 ms), taken away at 700 ms. The child list of a window goes from the front to the back.
- **The CIC greys a menu without the focus by itself.** Event 8 (level, 10 = no focus, 0 = focus; 0x8a462fc) puts virtual 13 ("in front") of the panel and
  of every list in it to 0 or 1 (0x8a46450, 0x8a4640c), and the lists then paint with their rest colour: 0x646464 = 100, the same number as NBT's
  COLOR_STATE_DEFAULT. By colour, not by opacity, so our hook_colour (everything lighter than 64 -> 100) never darkens it twice. The panel itself gets one
  of 11 colours by the level (0x8a4828c: 0x202020, 0x181818, 0x101010, 0x0c0c0c ...), the title 0x646464. Seen with the skin off, too (0.7.2, frames 2888, 2964).
- **One movement, step by step** (lab, 2026-12-23): 50 ms steps, 700 ms within an application (record kind 8), kinds 16 and 17 between the main menu and an
  application (chosen at 0x8965b5c). Every step writes the absolute x (event 6), opacity (7) and level (8) of every panel, also of those that do not move.
  Last values: in front x 330, level 0; behind an open deeper page or the options 290, level 10; waiting 630; options waiting 1190, open 330; first list 0.
  Opening the options takes a waiting page from 630 to 290 as well, closing them back to 630.
- **Window virtuals** (on the panel's window, object + 36): 23 = event(code, value), as 0x88f6d20 calls it; 38 = opacity(0..255), as 0x89afd12; 13 front, 14 is
  in front, 15 is focused. Event 8 with a level above 0 also takes the cursor and the focus bar away.
- **Window manager + 80** counts who wants no painting (0x8ae8ed4 adds, 0x8ae8f64 takes away); while it is not 0, CIC_UPDATE returns at once (0x8ae6f70), so
  update(2) shows nothing either.
- **Desktop + 24** = number of the open application (its layout compares it, 0x89644b8); a menu's node + 24 = the application it belongs to. The menus of an
  application that goes stay in the list during the movement.
- The stack of open menus: `CIC_DESKTOP` 0x895f8fc() + 32 = first node {next, previous, container, kind}: 1 main menu, 2/3 submenus, 9 options;
  panel + 28 = its container, whose virtual 21 (0x88f4ecc) says whether it has the focus. Split screen (0x89ab5cc): lists at x 40/20, options 750, split window 700.
- Timer: 0x81fbf3c(0) = CHmiTimer of this thread's process unit (+564). 0x8a729b4(timer, object, function, 0, ms >= 10, repeat, 0, 0)
  sets one; it fires on the same thread (0x8d5e498 posts the event, 0x8d5e86c calls the function).
- `bmw::PluginApp::post` runs on one of the framework's four Dispatcher threads, **not** on the painting thread; the queue has a lock.
  Posts before `PluginApp::start` are dropped.
- A page with choices: `entryButton action` -> `hmiAction target` -> `hmiState` with `radiobutton`s, each with an `raAction` and an
  `raBoolModel` (BMW's PIM.XML, page 250). `text` works without `textModel` (0x8f4aa38); the dot follows the model
  (`onBoolModelChanged` 0x8f4b1c8). In the car the text of an entry row did not follow its `raDataModel` (cause not found).
- A plugin's XML needs `<hmiStates>`; `applicationType` picks the list (Settings 21006, VehicleInformation 23004).

- Status bar: container look 5019 with label look 1028 in screen 2001, the main menu's. `CPeerL6StatusbarNormal` paints it all
  (0x8a58c58): background part +996 or +1344 (0x8acce6c, shown flag +40), hours +2440, colon +2584, minutes +2728, am/pm +2872.

- **The status bar's place is the CIC's doing.** `CPeerL6StatusbarNormal` lays itself out in 0x8a58aa0: x = max(x of the panel that holds its container, 330)
  + GFXPOS_TBLPOS_STATUSBAR_(WITHOUT_)OPTION, y 6, 452 x 44. So it is at 750 in the main menu and with one list, at 1050 when a second list waits at 630.
  Called for event 6 (0x8a58ed8, 0x8a58f2c), for events other than 9 and 38 (0x8a58f08) and by its paint (0x8a58c92). Every panel passes its events 6 and 9 on
  to it (0x8a46062..0x8a4607e and 0x8a4672a; 0x8ac1758 finds it by `CPeerContainer::m_StatusbarAddressProperty`,
  `CPeerL6TableBackground::m_StatusbarContainerProperty` names the panel that hosts it).
- When an application is chosen, the bar goes to the new menu (off the screen, x 1710) before anything else of that menu is there and before its movement begins.
- After a move the window manager gives it the area it has left as well, also where that one lies across its new place.

## Submenu panel (proven in the PC lab, 2026-12-23)

- CPeerL6TableBackground: window table 0x91f0014, paint 0x8a45020 (thunk) → 0x8a45030, object = window - 36. Event 2: panel pictures
  0x8ad3f64, title icon 0x8ace6b0, controller 0x8ad4acc, title 0x8adb95c. Event 5: overlay slot 55 (link +3068, focus frame +3072).
- Kinds of panel: first picture (+460) 0x1000da4f grey, da43 blue, da49 green, da55 brown (0x8ad073c). Others: options, split screen, speller.
- Rows: y = 70 + 58 * index, index 0..6; width of the focus at +3032 (678 on most screens; 66 = icon buttons).
- Controller part object + 1352: flags +1344, bits 16 left, 17 right, 18 up, 19 down (0x8ad4c38), 20..23 the same pressed.
- A push: panel object (window - 36), virtual slot 41 (code, value): 0 left, 1 right, 2 up, 3 down; value 1 pushed, 0 let go (0x8a4663e).
  Animations 0..3 and 20..23; the way (+1336 of the part) goes 0, 3, 6, 10 px in 150 ms, back 10, 7, 4, 0; 0x8ad4acc draws the controller that far off.
  The same code is in the split screen (0x8a49xxx) and the speller background (0x8a43048). The main menu has none.
- A picture part: +20 colour at rest, +32 in front, +40 shown (0x8ad01b0 returns it); pictures of three parts have the same head.
- CPeerL6Separator paint 0x8a30e54, object = window - 8: +800 in front, else +452. CPeerL6InputButton the same (0x8a0adec).
- `updateRect` 0x8ae7f28 gives what can be seen: 0..395 of the main menu below a panel. **It writes 18 bytes.**
- Focus frames (objects at +3068: link, frame in use, the two to choose from): 0x91fbc1c 7 rows, 0x91fbc68 8 rows (y 68 + 50 n), 0x91fbd00 owner's manual
  (window x 92). +3824 u16 height in rows 1..3, +3826 u16 width, +3828 byte row.
- Other classes with the same paint: options 0x91ef33c, full 0x91f065c (table word 71), table over the map 0x91f03fc, tools 0x91f7f40 (word 72).
  The browser 0x91f08b8 has its own (0x8a4b9d0), the letter wheel 0x91efcac and the split screens another build.
- Areas of the running pass: window record + 60 + 24 * byte(manager + 24) = {first, last, count}; node {next, previous, x, y, w, h}. What is
  asked for during the pass goes into the other list.
- Opaque panel: the CIC does not paint it again when only the main menu below is asked for; the other buffer may hold an older one.

## Open (in order)

1. How to put our pixels into the HMI surface: a source surface for the NBT images (surface
   slot 30 create / slot 15 blit), or a pixel pointer to the surface memory (text is drawn in
   software, so one exists).
2. The paint rectangle and clipping of a list window (context +8…+20) against the NBT layout.
3. Per-row flag of ITableModel slot 12 (enabled / selectable?) and the first visible row of
   CPeerL6List (the main menu peer computes it with its own slot 8 + i; not needed for the NBT
   list, which scrolls by its own rules).
4. Which peers draw each NBT screen part (main menu = CPeerL6MainMenuList, lists, labels, buttons).
5. Show/hide signal for the overlay: CPeerWindow flag at +56 (slot 12 setter → invalidateAll,
   slot 15 getter) is a candidate; offset 0x30 calls are too common to prove the caller
   statically. Controllers also get `on…Visible(CHmiComponent*, bool)` and
   `onMainMenuListFocus(CHmiComponent*, bool)` callbacks.
6. Test in IDEmu or on the parked car (backup and uninstall first).

## Wheels and split screens (2026-12-23, read in HmiMain, used by `plugin/nbt/nbt_panel.c`)

- **Event 5** (after the children) is sent by the walker 0x8ae7584 only when record + 180 is not zero.
- **CPeerL6SpellerBackground**: vtable 0x91efcac, window = object + 36, window table 0x91efd78, paint 0x8a425d4 -> 0x8a425e4, events 0x8a42efc (7: byte at
  object + 420 = greatest alpha). Title icon + 1860, text + 1952, arrows + 1492 / + 1676. Window 330,0.
- **Wheels** CPeerL6MatchSpeller (table 0x91f5d2c, paint 0x8a8952c), PhoneSpeller (0x91eed60, 0x8a3a260), Speller (0x91ee980, 0x8a36b68), window = object: stage
  + 372, controller + 376 + 92 * stage, dial + 928 / + 1020, dot + 1296, eight rings + 1388, line + 2756, 35 letters of 144 bytes + 4808.
- **CPeerL6ManFreq** (vtable 0x91ef148, window = object + 4, paint 0x8a3e18c -> 0x8a3e19c, layout 0x8a3eb3c(object, count)): controller + 360 + 92 * stage (stage
  + 4752), ring + 912, dot + 1004, dials + 1096 / + 1188, number of marks + 1288, ends of the pointer's lines + 1292..1316, frequencies + 1320, texts + 1484;
  greatest, least, step + 4756, + 4760, + 4764. Angle 36 + 288 * i / (n - 1) degrees from below, clockwise. Middle 330,200 in the window.
- **Split screens**: paints 0x8a40908 (table), 0x8a40e2c (text), 0x8a4118c (map); from x 700.
  Window events (virtual 23 of the window, 0x8a40b0c; map 0x8a41580; sent by 0x89ab5ec): 150 mode (peer + 3948, from 0x89ab744: 0 1 wide list, 2 3 beside a list,
  4 5 beside the main menu; even map, odd text), 13 kind of colour (0x8ad27b4 picks the pictures), 8 level (peer + 4056; 10 without the focus, 0 with it).
  Without the focus: straight line at x 837, controller part (+ 1352) not shown. Overlay (virtual 55): text 0x8a412dc, small picture of the application, part + 3952,
  in modes 1 and 3; map 0x8a41298, line part + 4064. The map's window fills 840..1279 with colour 0 after its paint; it has no title.
- **Kinds of panel** by the picture at object + 460: da4f, da43, da49, da55 (0x8ad073c); da52 without an edge (CPeerL6FullBackground).
- After a crash the CIC leaves `HmiMain*.core`, `*.ass` and `PidinRESET.log` in `/mnt/hbdebug/core` (cic-m-info, 2026-12-18; read with `installer/logs.plain.sh`).

- **Parking aid, screen 22102** (panel da4f, icon de5d, 1500 wide): gauges 22104 CPeerL6PDCTopView (paint 0x8a54a20; large lying car, or with a camera the small upright one at the
  right), 22105 ..TopViewVertical (parking assistant), 22106 ..PDCRearView (one end of the car, large). Events of their windows (virtual 23): 78..83 front sensors, 84..89 rear, 92 bit 0
  sensors there, bit 1 no data (hatched), 93 = 1 trailer (rear zone left out), 95 layout. CPDCRenderer 0x8aa82fc: coloured picture, grey up to the distance, mask over all. Pictures: front
  e186 e185 ea90, masks e18c e18b ea92; rear e183 e182 ea8f, masks e189 e188 ea91.

## Video memory and the chip (2026-12-23)

- HmiMain has **20 MB** of video memory of its own (zone 2 of `carmine-l6-7785-1280x480.conf` in the first IFS). Two lists of the stock HMI use
  6.2 MB of it; below about 7 MB it is refused pictures. When refused it throws away what is unused, then everything, and loads again.
- It keeps every picture it has loaded (CHmiBitmapManager: + 8 their size, + 4 the counter of paints; ceiling m_iMaxMemSize 0x91fe454 = 0xffffffff, so none) until
  a picture is refused (loadBitmap 0x8ae1d72, error 5): then all of them go (0x8ae22ec). The free memory is in pieces between them. The driver logs each refusal with the
  list of the free pieces (`sloginfo`, code 6 minor 8; `build/lab/zone2.py`).
- **The other zones** (the same configuration, in dumps/ifs1_unpacked/ifs1.img): 0: 3 MB default (video), 1: 34 layer manager, 2: 20 BMW HMI, 3: 21 map static, 4: 3 map depth, 5: 14 map 2D/3D, 6: 17 map city models, 7: 11 map
  second, 8: 0, 9: 1 assist, 10: 1 browser, 11: 1.9 unused. In the car zone 1 has 21.8 MB free in four of the five sessions with a list, `lwater` (the least since the start) the same, and 15.8 in the one with the owner's M Info open: its two screen buffers and a sheet, 6 MB, are there. Rear camera and video take theirs from zone 0. Zone 6 was never used. A process chooses with
  `gf_dev_select_zone(device, zone)`; it stays in the device (+ 0x354) until the next call. Our large pictures are in zone 1 since 0.11.9.
- `gf_dev_get_meminfo` adds up all zones: it does not say how much HmiMain has left.
- `gf_draw_finish` waits only between `gf_draw_begin` and `gf_draw_end`; outside it returns 11 at once (libgf 0x9a40). `gf_draw_begin` takes a mutex
  shared by all processes; error 8 if this one has it already.
- Copies with alpha need a row length that is a power of two, scaled copies a width and a height that are.

## Menus as they stand in the car (2026-12-23, HmiMain Rev 76617)
- Containers by type: 1 first list of an application at x 0, always there; 2 the next ones: 630 while the one before has the focus, then 330; the one before a third list at 290; 3 a wide one (Vehicle status): waits at 630, 80 with the focus, a list between it and the first one at 40; 9 options at 1190, 330 with the focus. Split screen: 0, 40 (20 when the split window has the focus), 700, options 1190.
- Window (container's, slot 48 of the container): + 28 what the last call of 0x08ac5428 said (1 = lets see through), + 104 in front, + 380 opacity of the main menu's window (event 7, 0x8a4e9ac). Panel object: + 68 opacity asked for, + 3829 its limit.
- Opening an application: main menu 192/128/64/0 at 200/250/300/350 ms; lists 0 until 400 ms, 255 at 750 ms. During an animation update(2) shows what was painted, update(3) paints without showing.
- A record's damaged area is at + 156 {x, y, w, h}. A list below a window that is called opaque gets only what is not covered by it ([0,0,66,480] for the first list below the main menu).
- Panel flags at + 3836: bit 1 title, bit 4 title icon, bit 5 the picture family without a ring. Families at + 460: da4f/da43/da49/da55 (ring), da3b/da37/da39/da3d (part + 928 == 0), da11/da0b/da0e/da14 (0x8ad1db4, no ring), da52 whole background.
- Paint 0x8a45030: background, the class's own (slot 38), icon 0x8ace6b0 only when in front (0x8a450fa), controller, title 0x8adb95c.
- A press: the panel loses the focus, the row is painted, 200 to 300 ms of work, then the next menu.
- **The key itself:** CMainMenuECController::onErgoCommanderPush (0x82461d8) takes a CHmiControllerEvent from a pool (0x82461a8), writes the code to + 24
  (8 = the controller is pressed) and down/up to the byte + 28, and posts it (CHmiProcUnit::postEvent, 0x8d5c78c; that table word lies in the read-only segment).
  `_ZTV19CHmiControllerEvent` = 0x91bc8c0 is writable; slot 8 (word 0x91bc8e8, 0x8905318) empties the event and is called on every allocation, before it is filled.
- All of the screen is painted once in 100 ms at most (main loop 0x8204464).
- Texts and one-colour icons get their colour by gf_context_set_fgcolor (import slot 0x9260dd4). Stock look: the title of a menu without the focus is (100, 100, 100), its rows stay white.

## libgf, Carmine and the split screen: what must be kept (2026-12-24)

- **Between `gf_draw_begin` and `gf_draw_end` no surface may be created, freed or attached, and nothing shown** (`lmgrUpdateVfb`): these wait for io-display or the
  layer manager, and those for the mutex of `gf_draw_begin`, which all processes share. HmiMain ends its pass first (0x8aeec5c).
- **A blit with alpha needs a source row of 2^n pixels** (`carmine_ctx_blit`); if not, libffb does it with the CPU, pixel by pixel. A scaled blit also needs a height of 2^n.
- What the chip costs (car logs of 0.9.2 and cic-m-info 0.4.12; `Chip` in tools/sh4vm/gfx.py): a plain pixel 10 ns, one that is mixed about 17. `carmine_ctx_blit` with alpha draws the WHOLE picture as a texture and clips it: 3.8 ns for every pixel that is cut away. `carmine_ctx_scaled_blit` draws only what is asked for; the last column and row of its source are the end, not a part of it. An instruction of the CPU about 9 ns, a pixel written into the video memory by the CPU 89. An earlier figure here, 250 Mpx/s for all, was wrong.
- **Status bar beside a split screen (corrected 2026-12-25; until then we had it the wrong way round)**: event 9/38 puts flags at object + 4108, bit 2 = split; then
  layout 0x8a58aa0, and 0x8a5ad0c starts a timer of 7000 ms (word at object + 4112, -1 = none) and sends event 37 value 1 to the menu it stands in: that one shows its TITLE.
  `onShowTimer` 0x8a5aeec sends 37 value 0 (no title) and sets the word to -1. The bar's paint 0x8a58c68 does nothing unless the word is -1. So: 7 s title, then the clock in
  its place. The menu keeps the answer: panel + 3836 bit 1 (0x8a46880), main menu + 7884 (0x8a4ecc4). Only the text goes, the icon stays (0x8a450f6 asks for bit 4 alone).
  Place: the right edge (700 with a split screen, 1280 without) less its width, not less than 260: x 260..712, y 6..50.
- **A list opened from the main menu beside a split screen lies under the main menu first** (seen in the lab, container 9020: the list
  is asked to paint x 0..66 only); after the focus event, some 50 ms later, it stands above (front to back: 9 split, 5 bar, 53 options, 50 next list, 6 list, 1 main menu).
  What is painted between is not to be shown.

## The desktop's own plan for its menus, the status bar's container, menus of plugins, video memory (2026-12-24, after 0.9.2 in the car)

- **Where a menu is going to be is known at once.** `CHmiDesktop` + 32: list of nodes {next, ., record at + 8}. In the record: + 0 container, + 4 kind (0 main menu, 1 first
  list, 2 next ones, 9 options), + 16 application, + 56 wanted, + 60 closing, + 76 / **+ 80 x from / to**, + 84 / **+ 88 opacity from / to**, + 104 1 goes, 2 comes. Set by
  0x89af9b8 (x at once), 0x89af9f0 (x to), 0x89afb00 (opacity to), 0x89afbd0 (opacity at once) in the layout 0x89640ec, that is before the first step of the movement:
  the key at 0 ms, the first step after 50, its picture seen after 111 (PC lab, stock).
- **Main menu beside a split screen:** its window stays at x 0; event 6 (0x8a4e9ac, 0x8a4e924) stores the place at object + 7636: 330 (`GFXPOS_DSKTBL`), 40 with a split screen
  (`GFXPOS_DSKTBL_SPLITSCREEN`), and tells its children by event 23. Its cursor is 702 wide, 567 beside a split screen (`GFXPOS_CURSOR_MAINMENU_SPLIT`, 0x8a28a70).
- **Options over a split screen (corrected 2026-12-25; until then "no split screen while they are open")**: 0x89ab5cc keeps saying 1 and the split window stays at 700; the options stand at 330 in front of it. The split screen is a menu of kind 14 in the desktop's list (to x 700, or 1290 when it is off); 0x89e24bc puts each menu of that list in front of the one before. Turned off (0x8967ecc) its window is hidden 700 ms later; until then the CIC paints the menus up to x 850 only.
- **A menu gets the focus:** event 8 to its window in steps of 50 ms, 10 (not) .. 0 (has it); the split window, too.
- **CPeerL6ScrollBar** (paint 0x8a2ef7c): object + 348 gauge (its min + 152, max + 156, first row + 176), + 376 rows of a page (event 15), + 380 kind (event 234: 0 high, 4..7, 1..3 none), window + 64 = 1: not painted. Place in the panel 584 or 882, 60 x 416.
- **Filter:** `gf_context_set_filter(context, 2)` (libgf 0x78a0) makes scaled copies mix the pixels of the source, 1 takes the nearest one; plain copies do not look at it (devg-carmine.so 0xca1a).
- **The chip draws a one-to-one textured rectangle wrong if its sides are no powers of two** (car, 2026-12-26): with 308 lines one is taken twice. Only sides that are powers of two are safe; HmiMain has no others.
- **libgf:** gf_context_set_clipping (0x6d00) compares without a sign and refuses an area that is none (the last one stays); gf_draw_rect and gf_draw_blit2 cut with the CPU; gf_draw_blitscaled hands the chip whatever clipping and target have in common, also nothing: `carmine_update_clipping` writes XMIN > XMAX.
- **Split screen on and off, the CIC alone** (PC lab, steps of 50 ms): on: its window is there at once, the options fade out in their place, then the list slides from 330 to 40 (about
  350 to 600 ms after the key) and gets its controller. Off: the same with 330 and the full width. It never fades from the one to the other. The moment with both the split screen and the
  options (its window first, the menus later) lasts for up to a tenth of a second in the lab: it is waited for, not shown.
- **Events of a timer** (`CHmiTimerEvent`, 68 bytes) are kept in a pool (`m_EventPool`): made with a count of 0; the queue (0x8d5c80c) counts itself in, releases after the handler (0x8d5c7dc,
  0x8d5a154), and at 0 slot 6 (0x8d5fa9c) puts it back. So a timer of ours costs no memory.
- **RAM:** 428 MB; free with the stock HMI 143 MB (stick v13, 2026-12-14), with the skin's pack in HmiMain 119 MB (stick 0.7.0, 2026-12-23), both soon after a start; HmiMain's data 33 and 58 MB.
- **No picture of the CIC has alpha below 255**, but for the map beside a split screen (every picture of ten actions looked at). What we leave transparent would let the layer below through.
- **Status bar:** it lies in a container. A record's x (+ 24) is relative to its parent; the place on the screen by 0x8ae5724 (manager, record, out). Its window stays "visible"
  while it paints nothing: see the timer word above.
- **Kinds of movement** (0x8963960, 0x8965a94): 8 or 9 between lists, 16 or 17 whenever one menu closes while another one opens, also inside of one application; 6/7, 14/15, 12/13.
- **Menus of plugins** (peer 5023): `CPeerL6ToolTUIBackground`, vtable 0x91f9250, paint word 72, thunk 0x8ab1184: the usual panel (0x8a45030), then, while movement 8 runs, one of two
  pairs of pictures of its own (0x1000ef41..44, parts at object + 3876, 92 apart).
- **Areas that nobody painted:** `CIC_UPDATE` returns at once while someone wants no painting, but the steps of a movement go on asking. The place a menu left is not cut to the windows in
  it, so later a text gets two rectangles and is painted twice on one ground: bolder. 0x8ae99c8 (list, node) takes one out of a record's list (+ 60, + 84).
- **Video memory:** HmiMain has 20 MB (zone 2). In the car it asked for a picture of 1024 x 410 and got none with 14 MB of ours: it needs one piece. It asks again after it threw away what it
  does not use, then everything. The map beside a menu is another program's picture; ours is transparent there (alpha 0), so mixing by pixel alpha does nothing in that place.
- **The bars with the focus are not the same in every row**: NBT's light falls from above, the lower rows are darker at the top and brighter at the bottom (up to 100 of 255).

## What the car's videos of 2026-12-25 (0.10.3) taught us

- **A split screen that is turned off:** `CHmiDesktop::setSplitscreenEnabled` (0x8967ecc) changes the state at once (`CSplitscreen` = desktop + 472, words + 20 / + 24; 0x89ab5cc answers
  for it, and the layout goes by that), but its window is hidden only at the end of the movement (0x89e2584, 0x89e24bc from 0x8966eb4), 700 ms later. Ask 0x89ab5cc, not the window.
- **The place of the map** (840..1279 of the split window) is made transparent by virtual 38 of the panel, 0x8a44f40, for each rectangle at object + 380, without clipping: whatever area of
  the window is painted, all of the place is cleared. What lies there (the scale, CPeerL6NaviMapGauge 0x8a2ac48, 440 x 480 at 140,0) is painted for the asked area only. The CIC
  never asks for a part of that window; who does loses the scale.
- **The scale of the map:** pictures 0x1000eab5..eab9 and e1e2, e1cf (capsule: ball + left end, tile 40, right end; two looks), e108 the ball with the focus, de18..de1a the line, de33 the
  bracket. NBT has the same numbers in other sizes (58 high, ball 53): not to be put in the middle of the CIC's.
- **A wish while the window manager is locked** is dropped and only counted (0x8ae6a16): the wheel's `CHmiList::select` runs like that, so what is to be painted has to be asked for later,
  from a timer of ours with the manager open.
- **HmiMain does not wait for the chip before it shows a buffer:** `gf_draw_flush`, then `lmgrUpdateVfb` (0x8aecb6e, 0x8aecb9e). Whether the layer manager waits is not known.

## Maps and films below our layer, wide pages, fonts (2026-12-26, after 0.11.6 in the car)

- **Places of a page** (panel object + 380): a list {first node}; node {next, place}; place {x, y, w, h} in the window. 16017 (map): 216,0 1280 x 480 (and 216,58 770 x 480); 27948 (film): 216,0; lists of the
  navigation (16019, 16021, 16030, 16034, 16040, 16044, 16085, 16116 ..): 736,70 420 x 410. Virtual 38 (0x8a44f40) clears all of them at every paint.
- **Where pages stand** (constants with names, `GFXPOS_TBL_*`, copied into the desktop from + 272 on by 0x895f1e8): focused 330, wide 80, left of them 290 and 40, beside a split screen 40 and 20, waiting 630 / 680,
  map on all of the screen -148, browser -148, film -216, owner's manual -92, options 1190 (off: 1280), open 330, 80 over a wide page, 40 beside a split screen that is on but hidden.
- A page with a small map hides the split screen while it is there (`CSplitscreenController` 0x89acd34, 0x89acdb4).
- **Fonts lie in the same 20 MB**: one 8 bit picture for each size, 1024 wide, 442 to 992 lines; they are never thrown away.
- **loadBitmap** (0x8ae1bf0): refused once it frees those its pass has not painted (bitmap + 12 < manager + 4, + 36 loaded, bit 3 of + 0 keeps it; 0x8ae215c), refused twice all of them, then it gives up.

## Found by the review of 0.11.7 (2026-12-27)
- CPeerL6VirtualTableBackground (window table with paint word 0x8a6b3a8 at 0x91f337c, the only one) is a list that holds others and paints nothing itself: CD, collection, handbook, 17 screens.
- HmiMain may delete a screen (0x8f33a00) and make the next one at the same address: a window is known by address and id (CIC_WINDOW_ID) together.
- A picture of a font (8 bit, 1024 wide) is asked for twice (0x8af9e30..0x8af9f2c), every other one three times.
- The numbers of a button that is on and off are two pictures (0x869f922: de5f or de5e). NBT has the check mark apart.
- The link of a row points to the middle of the controller, in the main menu and in lists.

## Sport displays (screen 23276)

- Two CPeerL6RoundGauge (table 0x91f44e0, object = window - 4, window 270 x 250) and two labels. Paint 0x8a6fa78: ring 0x8a72630(object, look, ctx), unit (+15708), five numbers (+15852, 144 each), base.
- Two looks, at +436 and +8072: 83 pictures of 92 bytes {table, x, y, .., number at +0x34}: dial, marks, 40 pieces, 41 needles. Painted: dial, pieces 0..shown - 1, marks, needle of the highest value.
- +16572 value, +16576 shown, +16580 highest, all 0..40; +16584, +16588 timers (-1 = none): 20 ms for one step (0x8a72768, 0x8a72914), each asks for all of the window.
- Event handler 0x8a6fca4 (table + 84): 0x10E unit, 0x10F scale (numbers i * 2 * scale), 0x110 percent (value = percent * 40 / 100).
- Places are set once by the layout (0x8a6fd44, 0x8a71fa4). Texts: place 0x8adb4cc, align 0x8adb3ee (6, 7, 8: left, middle, right; the bottom at y).
