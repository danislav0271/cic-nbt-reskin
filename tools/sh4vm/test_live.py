#!/usr/bin/env python3
"""The menus as they come in the car: the CIC's own movements run on its own timer of 50 ms, a pass takes time, the lists come one after the other, the
main menu keeps its opacity for a while, data come late, and the next key is there before the last movement has ended. Every picture that is really seen
is looked at.

  test_live.py SEED [ACTION,ACTION,..]        a walk through the menus by chance, or this one
  SPLIT=9017 test_live.py ..                  the same beside this split screen (9020: the map)"""
import math
import os, random, struct
from pathlib import Path
from gfx import png as save_png
from test_car import *
from vm import M

MAP_X = 838            # the split screen's map
MOST = 200 if os.environ.get('SLOW') else 135           # blocks: what slides passes over some of them (80; 151 when it does so in one picture of 150 ms); a wrong picture in between was 272 of 1536
OLD = os.environ.get('OLD')
BAR_TIMER = 4112                                        # of CPeerL6StatusbarNormal: -1 = it does not run, and only then the bar paints (0x8a58c82)
BX, BY, STEP_X, STEP_Y = 64, 24, W // 64, H // 24       # blocks of 20 x 20
BOX_X = 40                                              # the status bar's container: a place in a record is relative to its parent (0x8ae5724)
TITLE_X, TITLE_STATE = 2888 + 96, 2888 + 140            # of a panel: its title's place, measured when bit 0 is set
SCREENS = dict(a=RADIO, b=SEAT, o=OPTIONS, m=OPTIONS, t=THIRD, v=19004, z=23276)
NEXT = {'menu': ('in', 'in2', 'menu_opt', 'wheel'), 'one': ('fwd', 'out', 'opt1', 'late', 'wait'), 'two': ('back', 'deep', 'opt2', 'out', 'late', 'wait'), 'three': ('up', 'late', 'wait', 'swap'),
        'opt1': ('opt1b', 'wait'), 'opt2': ('opt2b', 'late', 'wait'), 'menu_o': ('menu_optb', 'wait'), 'split': ('into_b', 'into_b', 'into_o')}


def blocks(p):
    """How bright each block of a picture is, 0..255 (green)."""
    g = p[2::4]; out = []
    for y in range(BY):
        rows = [g[(y * STEP_Y + k) * W:(y * STEP_Y + k + 1) * W] for k in range(1, STEP_Y, 5)]
        out += [sum(sum(r[x:x + STEP_X]) for r in rows) // (STEP_X * len(rows)) for x in range(0, W, STEP_X)]
    return out


def flashes(film, much=12, alike=5, most=4):
    """Something is there, goes and comes back within a few pictures, or the other way round: in how many blocks at once, at the worst, and where."""
    worst = (0,)
    for i in range(len(film) - 2):
        for k in range(2, min(most, len(film) - 1 - i) + 1):
            a, z, mid = film[i], film[i + k], film[i + 1:i + k]
            bad = [b for b in range(BX * BY) if abs(a[b] - z[b]) <= alike and (all(m[b] > a[b] + much for m in mid) or all(m[b] < a[b] - much for m in mid))]
            if len(bad) > worst[0]: worst = (len(bad), 'picture %d of %d' % (i + 1, len(film)), 'first at', bad[0] % BX * STEP_X, bad[0] // BX * STEP_Y)
    return worst


class Live(Car):
    MAIN, lets_go = 0, None
    def __init__(self, seed=0, off=False):
        self.live = 0; super().__init__(off)
        self.random = random.Random(seed); self.seen = []; self.state = 'menu'; self.step_at = None; self.shown = self.look; self.live = 1
        self.turned, self.containers, self.pops, self.early = [], {}, [], not os.environ.get('LATE')
        self.chip.on = not os.environ.get('NOTIME')
        self.brk_at(0x8AC503C, self.front)                      # virtual 13 of a window: in front, or not
        self.w32(self.bg - 36 + 28, self.main)                  # the background's container
        self.add_bar(); self.bar_record = self.window(self.bar); self.in_box()
        self.brk_at(0x8A46038, lambda k: self.bar_place(k) if k.r[5] == 6 else None)
        self.brk_at(0x8A58AA0, lambda k: self.bar_place() or 1); self.set_clock()

    def set_clock(self):
        """The status bar with something in it: the title of the first list, 130 from its left end; its other texts are off."""
        obj, title = self.bar - 4, self.vcall(self.a, 192) - 36 + 2888
        for k in list(range(4, 20, 4)) + list(range(36, 148, 4)): self.w32(obj + 2440 + k, self.u32(title + k))
        for k in (2584, 2728, 2872, 3592): self.w32(obj + k + 40, 0)
        for k, v in ((4, 130), (8, 38), (48, 130), (52, 38), (140, 2)): self.w32(obj + 2440 + k, v)               # measured already
        self.put(obj + 2440 + 92, struct.pack('<4i', 20, 10, 83, 24))

    def bar_place(self, k=None):
        """It stands in the header of the last page, never left of 330 (0x8a58aa0). Every panel that is moved tells it (0x8a4607e), and its paint looks again."""
        pages = [o for o in self.open if o in self.windows and o not in (self.main, self.__dict__.get('o'), self.__dict__.get('m'))]; x = 330
        if pages: x = s32(k.r[6]) if k and self.containers.get(k.r[4] + 36) == pages[-1] else s32(self.u32(self.windows[pages[-1]] + 24))
        open_ = self.__dict__.get('focused') in [self.__dict__[n] for n in ('o', 'm') if n in self.__dict__]       # 528 instead of 469 as soon as no options wait at the right (0x8a58ba8, 0x8a58bb2; car, 2027-01-01)
        self.w32(self.bar_record + 24, max(x, 330) + 420 + 59 * open_ - BOX_X)

    def in_box(self):
        """It lies in a container of its own, and only that one is hidden (0x8a5ad0c)."""
        self.cont_peer = self.vcall(self.lookup('_ZN14CPeerContainer7FACTORYE'), 8)
        self.vcall(self.cont_peer, 4 * 6, self.screen, self.rect(BOX_X, 0, W, H), 0, 0); self.vcall(self.cont_peer, 4 * 10, 1); self.box = self.window(self.cont_peer)
        self.vcall(self.bar, 4 * 8, self.cont_peer - 36)
        self.call(0x8AC5428, self.cont_peer, 1)                 # what lies below it is seen

    def on_split(self): return False
    def is_on(self): return False
    def menu_beside(self): return 0
    def bar_at(self): return s32(self.u32(self.bar_record + 24)) + BOX_X

    def order(self):
        super().order()
        bar = self.__dict__.get('box')
        if not bar: return
        n = self.u32(self.u32(self.u32(self.window(self.bg) + 184) + 188)); nodes = []
        while n: nodes.append(n); n = self.u32(n)
        have = [self.u32(n + 8) for n in nodes]
        if bar in have:
            for n, w in zip(nodes, [bar] + [w for w in have if w != bar]): self.w32(n + 8, w)

    def look(self):
        self.ms += (0 if self.chip.on else self.random.randint(6, 25)) + int(os.environ.get("SLOW", 0)); p = self.picture()
        self.seen.append((self.ms, blocks(p), p))

    def focus_on(self, o):
        """The focus goes at once (word 56 of the container's window), its look with event 8 of the movement (0x8a463e0): only then the panel and its
        lists are in front, or no longer."""
        if not self.live: return super().focus_on(o)
        for q in self.open:
            if q in self.windows and q != self.main: self.w32(self.vcall(q, 192) + 56, int(q == o))
        self.focused = o; self.call(FOCUS, self.desk, self.row(o), 0, limit=200_000_000); self.call(LAYOUT, self.desk, limit=400_000_000)
        for q in self.open:
            if q in self.windows and q != self.main: self.long(q)                # the lab has no layout manager, which would say so

    def front(self, k):
        o = self.containers.get(k.r[4])
        if o: self.turned.append((o, k.r[5]))

    def moves(self, most=99):
        if not self.live: super().moves(most)

    def run(self, ms, each=None):
        """As Skin.run(), and the timer of CPeer's movements."""
        if not self.live: return super().run(ms, each)
        end = self.ms + ms
        while True:
            moving = s32(self.call(RUNNING, self.u32(LIST))) or self.u32(AGAIN)
            if not moving: self.step_at = None; self.stopped()
            elif self.step_at is None: self.step_at = self.ms + 50
            due = [(t, 0) for t in self.queue[:1]] + [(t, 1) for t in [self.timer_due()] if t is not None] + [(t, 4) for t, _ in self.later[:1]]
            if self.step_at is not None: due.append((self.step_at, 3))
            if self.wants(): due.append((self.painted_at + 101, 2))
            due += [(t, 5) for t, _ in self.pops[:1]] + ([(self.lets_go[0], 6)] if self.lets_go else [])
            if not due or min(due)[0] > end: break
            t, which = min(due); self.ms = max(self.ms, t)
            if which == 5: self.show_bar(self.pops.pop(0)[1])
            elif which == 6: k = self.call(0x82461A8, 0); self.w32(k + 24, self.lets_go[1]); self.w32(k + 28, self.u32(k + 28) & ~255); self.vcall(k, 4 * 9); self.put(k, b'\x5a' * 40); self.lets_go = None
            elif which == 3: self.step_at = self.ms + 50; self.call(STEP, limit=900_000_000); self.greys(); self.ms += self.random.randint(0, 8 if self.chip.on else 60)
            elif which == 2: self.loop(); self.ms += self.random.randint(0, 8 if self.chip.on else 60)
            elif which == 4: self.vcall(self.bg, 92, *self.later.pop(0)[1], limit=100_000_000)
            elif which: self.timer_run()
            else: self.queue.pop(0); self.call(self.api['tick'], limit=900_000_000)
        self.ms = max(end, self.ms)

    def stopped(self): pass

    def wheel(self):
        """The controller is turned in the main menu, faster than its background changes."""
        row = self.vcall(self.list, 4 * 70)
        for _ in range(self.random.randint(2, 5)):
            row = max(0, min(7, row + self.random.choice((-2, -1, 1, 1, 2)))); self.vcall(self.list, 4 * 69, row, 0); self.run(self.random.randint(15, 260))

    def greys(self):
        for o, yes in self.turned: self.lists_front(o, yes)
        self.turned.clear()

    def main_event(self, k):
        if k.r[4] == self.main_window and k.r[5] == 6: self.vcall(self.bg, 92, 6, k.r[6], limit=100_000_000); return          # its place, at once: 330, or 40 beside a split screen
        if k.r[4] != self.main_window or k.r[5] not in (7, 8): return
        if not self.live: return super().main_event(k)
        self.later.append((max(self.ms + self.random.choice((0, 0, 20, 90, 250)), self.later[-1][0] if self.later else 0), (k.r[5], k.r[6])))

    def paint(self):
        if self.live: self.painted_at = min(self.painted_at, self.ms - 101); self.loop()
        else: super().paint()

    def add(self, o, kind):
        super().add(o, kind); w = self.vcall(o, 192); self.w32(w + 56, 0)
        if self.live: self.containers[w] = o; self.lists_front(o, 0)          # it opens with level 10

    def long(self, o, at=12):
        """More rows than fit, as most lists of the car have: CPeerL6ScrollBar (paint 0x8a2ef7c) is seen, 584 or 882 right of the panel's left end, 416 high; its thumb is at row `at` of 30."""
        for _, _, _, _, p, name in self.controls(o):
            if name != 'CPeerL6ScrollBar': continue
            gauge = self.u32(p - 4 + 348)
            for k, v in ((152, 0), (156, 30), (176, at)): self.w32(gauge + k, v)
            self.vcall(p, 92, 15, 7, limit=100_000_000); self.vcall(p, 92, 234, 0, limit=100_000_000); self.call(0x8A2F618, p - 4, limit=60_000_000); self.vcall(p, 40, 1, limit=100_000_000); self.w32(p + 64, 0)

    def pause(self, most=60):
        if self.random.random() < 0.6: self.run(self.random.randint(1, most))

    def switch(self, app, *lists):
        """As test_car.py, with time in between: an application comes in several messages."""
        for r in self.records():
            if self.u32(r + 16) != app: self.w32(r + 60, 1)
        if app != 11 and self.early and self.random.random() < 0.6: self.vcall(self.bg, 92, 7, 0, limit=100_000_000); self.full(); self.run(self.random.randint(1, 150))        # as in the car, videos of 2026-12-24
        self.w32(self.desk + 24, app); self.app = app; old, self.open = self.open, []
        for o, kind in lists: self.add(o, kind); self.pause()
        for r in self.records():
            if self.u32(r + 16) == app: self.w32(r + 60, 0); self.w32(r + 64, 0); self.w32(r + 56, 1)
        self.pause(); self.focus_on(lists[0][0])
        for o in old:
            if o not in self.open: self.windows.pop(o, None)

    def close(self):
        t = self.open[-1]; self.focused = self.b
        self.call(CLOSE, self.desk, t, limit=200_000_000); self.open.remove(t); self.windows.pop(t, None); self.focus_on(self.b)

    def swap(self):
        """The third list closes and another one opens in its place, as from "Phone" to "External devices" in the car: the CIC's movement 16."""
        old = self.open[-1]; new = self.v if old == self.t else self.t
        self.add(new, 2); self.call(CLOSE, self.desk, old, limit=200_000_000); self.open.remove(old); self.windows.pop(old, None); self.focus_on(new)

    def late(self):
        """New data in a list."""
        for o in (self.a, self.b):
            if o in self.windows and self.random.random() < 0.7:
                self.call(0x8AC5358, self.vcall(o, 192), 0); self.pause()

    def do(self, what):
        c, lists = self, ((self.a, 1), (self.b, 2), (self.o, 9)); self.log.clear()
        key = self.call(0x82461A8, 0)                                   # what the CIC does with a key happens inside of its event (Car.key)
        way = {'fwd': 12, 'deep': 12, 'opt1': 12, 'opt2': 12, 'back': 11, 'up': 11, 'opt1b': 11, 'opt2b': 11}.get(what); slope = way and self.random.random() < 0.6     # pushed to a side, or pressed and let go
        if what not in ('late', 'wait', 'wheel'): self.w32(key + 24, way if slope else 8); self.w32(key + 28, self.u32(key + 28) & ~255 | bool(slope))
        {'in': lambda: c.switch(2, *lists), 'in2': lambda: (c.switch(2, *lists), c.pause(), c.focus_on(c.b)), 'fwd': lambda: c.focus_on(c.b), 'back': lambda: c.focus_on(c.a),
         'deep': lambda: (c.add(c.t, 2), c.pause(), c.focus_on(c.t)), 'up': c.close, 'opt1': lambda: c.focus_on(c.o), 'opt2': lambda: c.focus_on(c.o), 'opt1b': lambda: c.focus_on(c.a),
         'opt2b': lambda: c.focus_on(c.b), 'out': lambda: c.switch(11, (c.main, c.MAIN), (c.m, 9)), 'menu_opt': lambda: c.focus_on(c.m),
         'menu_optb': lambda: c.focus_on(c.main), 'late': c.late, 'wait': lambda: None, 'turn': lambda: c.turn(), 'wheel': c.wheel, 'swap': lambda: c.swap(),
         'into': lambda: c.into(), 'into_o': lambda: c.focus_on(c.m if c.came == c.main else c.o), 'into_b': lambda: c.focus_on(c.came)}[what]()
        if what not in ('late', 'wait', 'wheel'): self.vcall(key, 4 * 9); self.put(key, b'\x5a' * 40)
        if slope: self.lets_go = self.ms + self.random.choice((40, 90, 160, 400)), way
        if what == 'into': self.was = self.state
        self.state = {'into': 'split', 'into_b': self.__dict__.get('was'), 'into_o': {'menu': 'menu_o', 'one': 'opt1', 'two': 'opt2'}.get(self.__dict__.get('was')), 'turn': 'two' if self.state == 'opt2' else 'menu', 'in': 'one', 'in2': 'two', 'fwd': 'two', 'back': 'one', 'deep': 'three', 'up': 'two', 'opt1': 'opt1', 'opt2': 'opt2', 'opt1b': 'one', 'opt2b': 'two', 'out': 'menu',
                      'menu_opt': 'menu_o', 'menu_optb': 'menu'}.get(what, self.state)

    def __getattr__(self, n):
        """A screen, loaded when it is first asked for; it is seen when it is opened (add)."""
        if n not in SCREENS: raise AttributeError(n)
        self.__dict__[n] = o = self.open_screen(SCREENS[n])
        for _, _, _, _, p, _ in self.controls(o):
            if p: self.vcall(p, 40, 0)
        return o

    def settle(self):
        """Lists that open and get the focus at once: the lab's desk does not always tell the last one (event 8), with the CIC alone neither."""
        q = self.vcall(self.focused, 192) - 36; n = len(self.seen)
        if self.focused != self.main and abs(self.s32(q + TITLE_X)) > W:                # the lab's fonts: measured too early, with the CIC alone too (0x8af59ec)
            self.w32(q + TITLE_STATE, self.u32(q + TITLE_STATE) | 1); self.full(); self.run(500)
        if self.focused in self.windows and self.focused != self.main and not self.u32(q + 36 + FRONT):
            self.call(0x8A46038, q, 8, 0); self.greys(); self.call(0x8AC5358, q + 36, 0); self.run(1500)
        return len(self.seen) > n


TURN = 0x8967ECC                         # CHmiDesktop::setSplitscreenEnabled


class Split(Live):
    """With a split screen: HmiMain's own (CSplitscreen, desktop + 472). Its menu is one of the desktop's list, of kind 14: at 700, or 1290 when it is off; who comes later in that list
    lies in front (0x89e24bc), so an open options menu covers it. A menu has its title for 7 s after each change; then the status bar comes to that place and the title goes
    (0x8a5ad0c, onShowTimer 0x8a5aeec, 0x8a58aa0)."""
    def __init__(self, seed=0, off=False, cid=9017):
        super().__init__(seed, off); o = self.nobody(); self.brk_at(0x89417A0, lambda k: o); self.turning = 0
        self.split(cid, 5 - (cid == 9020)); self.text = cid != 9020; self.beside, self.beside_menu = self.back_peer, self.cont
        if cid == 9020:                                         # the scale of the map: released, and with its capsule; the car has it always
            gauge = next(r[4] for r in self.controls(self.cont) if r[5] == 'CPeerL6NaviMapGauge'); self.w32(gauge + 64, 0); self.w32(gauge - 4 + 2396, 1)
        self.call(OPEN, self.desk, self.cont, 14, limit=400_000_000); self.windows[self.cont] = self.window(self.beside)
        beside = self.cont; self.brk_at(0x88F4ECC, lambda k: int(k.r[4] == self.focused) if k.r[4] in self.windows or k.r[4] in (self.main, beside) else None)      # HmiMain asks a container whether it has the focus: the lab has no tree for it
        self.call(TURN, self.desk, 1, limit=400_000_000); self.call(LAYOUT, self.desk, limit=400_000_000); self.show_bar(0); self.run(1500); self.seen.clear()      # it has opened

    def call(self, at, *a, **k):
        """The desktop puts its menus in front of each other at every layout (0x89e24bc), before their places are worked out: later, one picture is without the split screen, with the skin off, too."""
        x = super().call(at, *a, **k)
        if at in (OPEN, LAYOUT) and 'beside_menu' in self.__dict__: self.order()
        return x

    def is_on(self): return bool(self.call(0x89AB5CC, self.u32(self.desk + 472)))
    def beside_on(self): return 'beside_menu' in self.__dict__ and self.is_on() and self.__dict__.get('focused') not in [self.__dict__.get(n) for n in 'om']
    def on_split(self): return self.beside_on() and self.u32(self.bar - 4 + BAR_TIMER) != M
    def menu_beside(self): return self.beside_on()
    def bar_place(self, k=None): self.w32(self.bar_record + 24, 260 - BOX_X if self.beside_on() else 750 - BOX_X)
    def focus_on(self, o): self.focused = o; self.show_bar(0); super().focus_on(o)
    def into(self): self.came = self.focused; self.focus_on(self.beside_menu)
    def turn(self):
        """The first row of the options menu: the split screen comes or goes (0x8967ecc), and the options menu closes."""
        self.call(TURN, self.desk, int(not self.is_on()), limit=400_000_000); self.pause(120)
        self.focus_on(self.b if self.state == 'opt2' else self.main)
    def show_bar(self, on):
        """0: the title, for 7 s (without a split screen for ever, and the bar beside it); 1: they are over."""
        beside = self.beside_on(); self.w32(self.bar - 4 + BAR_TIMER, 1 if beside and not on else M); self.bar_place()
        title = int(not on or not beside); mine = [o for o in self.windows if o not in (self.main, self.__dict__.get('m'), self.__dict__.get('beside_menu')) and (title or o == (self.came if self.focused == self.__dict__.get('beside_menu') else self.focused))]         # the menu it stands in
        for w in [self.bg] + [self.vcall(o, 192) for o in mine]: self.vcall(w, 92, 37, title, limit=100_000_000)
        self.call(0x8AC5358, self.bar, 0)

    def order(self):
        """As 0x89e24bc: each menu of the desktop's list in front of the one before; records() goes through it from its end (0x8969cb0)."""
        super().order()
        if 'beside_menu' not in self.__dict__: return
        n = self.u32(self.u32(self.u32(self.window(self.bg) + 184) + 188)); nodes = []
        while n: nodes.append(n); n = self.u32(n)
        have = [self.u32(n + 8) for n in nodes]; menus = [self.windows[o] for o in [self.u32(r) for r in self.records()] if o in self.windows]; first = [w for w in have if w == self.box]
        for n, q in zip(nodes, first + [w for w in menus if w in have] + [w for w in have if w not in menus and w not in first]): self.w32(n + 8, q)

    def switch(self, app, *lists):
        self.vcall(self.beside, 4 * 23, 150, (4 if app == 11 else 2) + self.text, limit=200_000_000)
        for r in self.records():
            if self.u32(r + 4) == 14: self.w32(r + 16, app)      # it stays with all of them
        super().switch(app, *lists)
        self.windows[self.beside_menu] = self.window(self.beside)


def sheet(film, name):
    """All of a film in one picture, a quarter of its size, five in a row: into /out, for a look at what is wrong."""
    k, w, h = 5, W // 4, H // 4; rows = (len(film) + k - 1) // k; s = bytearray(k * w * rows * h * 3)
    for i, (_, _, p) in enumerate(film):
        for y in range(h):
            q = memoryview(p[y * 4 * W * 4:(y * 4 + 1) * W * 4]).cast('I')[::4].tobytes() if y else b'\xff\xff\0\xff' * w
            at = ((i // k * h + y) * k * w + i % k * w) * 3
            for c in range(3): s[at + c:at + w * 3:3] = q[3 - c::4]
    save_png(name, k * w, rows * h, bytes(s)); print('   the film is in', name)


def same(p, q, what):
    """As near(), and with N both pictures are kept, and where they differ."""
    try: near(p, q, what, 4)                                    # the chip rounds: 4 of 255 where one half of a page lies on the other
    except AssertionError:
        if os.environ.get('N'):
            d = bytes(255 if abs(a - b) > 4 else 0 for a, b in zip(p, q))
            for k, x in enumerate((p, q, d)): Path('/out/t/%s_bad%d.raw' % (os.environ['N'], k)).write_bytes(x)
        raise


def clock_stays(c, film, before, what):
    """Where the status bar has the same place before and after a movement, it is there in all of its pictures, with its text and its edge, and once."""
    if before is None or not film or c.bar_at() != before[0]: return
    x = before[0] - 14; w = min(x + 440, 1210) - x; edge = 16                       # there the glow of a title ends, which goes with its page
    for i, (_, _, p) in enumerate(film):
        q = box(p, x, 0, x + w, 48); n = m = 0
        for k, (a, b) in enumerate(zip(q, before[1])):
            if abs(a - b) > 20:                         # a tenth darker for a few pictures when the page opens while its list comes: the CIC's bar was on its way to the list
                if k // 4 % w >= edge: n += 1
                else: m = max(m, a - b)
        assert not n and m < 24, '%s: the status bar changes in picture %d of %d, %d, at its edge %d' % (what, i, len(film), n, m)


def clock_is_whole(film, what):
    """No picture has the frame of the status bar without what belongs into it, wherever it stands."""
    for i, (_, _, p) in enumerate(film):
        for x in (750, 1050):
            left, edge, gap, text = (max(max(box(p, x + a, y1, x + b, y2)[k::4]) for k in (1, 2, 3)) for a, b, y1, y2 in ((-60, -14, 18, 40), (-6, 14, 22, 30), (18, 36, 22, 30), (50, 130, 18, 40)))
            if left > 30: continue                                                      # the text of a header that slides, no edge
            assert edge < 30 or gap > 10 or text > edge * 0.35, '%s: an empty status bar at %d in picture %d of %d' % (what, x, i, len(film))


def no_clock_back(film, what):
    """Beside a split screen there is no status bar: no line of its back, whose cut end was at 760, in any picture."""
    for i, (_, _, p) in enumerate(film):
        for y in range(50, 58):                         # below the text of a title
            a, b = (max(box(p, x, y, x + 2, y + 1)[1:4]) for x in (757, 762)); assert abs(a - b) < 16, '%s: the back of a clock in picture %d of %d, line %d: %d, %d' % (what, i, len(film), y, a, b)


def other(a, b):
    """The menus of two pictures are not the same (left of a split screen, below the title)."""
    return sum(abs(a[y * BX + x] - b[y * BX + x]) > 12 for y in range(3, BY) for x in range(0, 34)) > 6


def comes_back(film, before, after):
    """The old menu is seen again after something else was: number of the picture, or None."""
    if not other(before, after): return None
    return next((i for i in range(1, len(film)) if other(film[i - 1][1], before) and not other(film[i][1], before)), None)


def stands_between(film, before, after):
    """The longest time for which one picture stays where the menus are though it is neither what was there nor what comes, ms."""
    return max([film[i + 1][0] - film[i][0] for i in range(len(film) - 1) if other(film[i][1], before) and other(film[i][1], after)] or [0])


def bar_alone(p, what, light=92):
    """The status bar in place of a title: its text is there, and none of the title's between the icon, which stays, and it (0x8a450f6, 0x8a4512a)."""
    lit = [any(min(p[4 * (y * W + x) + 1:4 * (y * W + x) + 4]) > light for y in range(14, 36)) for x in range(60, 712)]
    print('   status bar at 260: columns with text', ''.join('#' if any(lit[i:i + 8]) else '.' for i in range(0, len(lit), 8)))
    assert OLD or (any(lit[200:]) and not any(lit[100:180])), what + ': the status bar without its text, or with the title below it'
    assert OLD or sum(lit[30:92]) > 12, what + ': the icon of the title does not stay beside the clock'          # the owner's wish, and what the CIC does


SCALE = 838, 400, 1130, 480                             # the ball on the line, and the scale of the map


def scale_stays(film, was, what):
    """The CIC clears all of the map's window whatever part of it is painted; the scale and the ball went for as long as the wheel was turned (video of 2026-12-25)."""
    for k, (_, _, p) in enumerate(film):
        q = box(p, *SCALE); n = sum(a != b for a, b in zip(q, was)); assert n < 40 or OLD, '%s: the scale of the map, or the ball, changes in picture %d of %d: %d' % (what, k, len(film), n)


def one_bar(film, beside, what):
    """One row of the main menu has the focus, over all of its width: a picture shown before the chip had finished had two halves."""
    xs = (450, 570, 700) if beside else (590, 790, 1090)
    for k, (_, _, p) in enumerate(film):
        rows = [[r for r in range(8) if (lambda c: c[3] > 60 and c[3] > 2 * c[2])(p[4 * ((114 + 50 * r) * W + x):4 * ((114 + 50 * r) * W + x) + 4])] for x in xs]
        assert (len(rows[0]) == 1 and rows[0] == rows[1] == rows[2]) or OLD, '%s: picture %d of %d has the bar in rows %s' % (what, k, len(film), rows)


def ring_goes(film, what):
    """The controller of the main menu shrinks to the small button, and the bar is gone at once together with its link (owner, 2027-01-02, as in NBT): no hole where the button was."""
    def red(p, x1, y1, x2, y2): return sum(max(0, p[4 * (y * W + x) + 3] - 2 * p[4 * (y * W + x) + 2]) for y in range(y1, y2, 3) for x in range(x1, x2, 2) if (x - 396) ** 2 + (y - 269) ** 2 > 84 ** 2)
    lit = [(bright(p, 540, 80, 720, 460), bright(p, 316, 200, 335, 340, 70), red(p, 400, 80, 488, 460), red(p, 600, 68, 1100, 470), bright(p, 372, 245, 420, 293, 30)) for _, _, p in film]
    top = max(t for t, _, _, _, _ in lit); there = [k for k, v in enumerate(lit) if v[0] > top * 0.8][:14]
    ring, link, bar, hub = ([lit[k][i] for k in there] for i in (1, 2, 3, 4))
    print('   the ring', ring, 'link', link, 'bar', bar, 'button', hub)
    if OLD: return
    assert ring[1:] == sorted(ring[1:], reverse=True) and ring[-1] < max(25, ring[0] / 4), '%s: the ring stays: %s' % (what, ring)
    assert not any(link[1:]) and not any(bar[1:]), '%s: the bar or its link stays: %s %s' % (what, link, bar)               # NBT: both are off with the first picture (selectiontable3d on leaving 0x100D)
    assert min(hub) > 20, '%s: there is a hole for the button: %s' % (what, hub)


def covers(film, what):
    """No picture lets anything shine through from below, as the CIC's own ones: only the map beside a split screen does."""
    end = MAP_X if os.environ.get('SPLIT') == '9020' else W; free = b'\xff' * end
    for k, (_, _, p) in enumerate(film):
        a = bytes(p[0::4]); y = next((y for y in range(H) if a[y * W:y * W + end] != free), None)
        assert y is None or OLD, '%s: picture %d of %d is transparent in row %d from x %d on' % (what, k, len(film), y, next(x for x in range(end) if a[y * W + x] != 255))


def slides(film, what):
    """The main menu goes to its place beside a split screen and back, as in the CIC and in NBT; 0.10.0 only faded over."""
    at = {next((x for x in range(60, 520) if any(p[4 * (y * W + x) + 2] > 150 for y in range(12, 40, 3))), 0) // 8 for _, _, p in film}
    print('   the title stood at', sorted(8 * x for x in at)); assert len(at) >= 5 or OLD, '%s: the main menu does not move' % what


def whole_panel(film, what):
    """Options that come in have their title from the first picture on (0.10.0 cut it off right of 736)."""
    for k, (_, _, p) in enumerate(film):
        x = next((x for x in range(640, W - 130) if p[4 * (95 * W + x) + 3] > 90 and p[4 * (95 * W + x) + 2] < 80), None)
        if x and x > 640: n = bright(p, x - 60, 8, x + 130, 46, 90); assert n > 100 or OLD, '%s: picture %d, the bar at %d has no title above it: %d' % (what, k, x, n)


def check_rest(c, what):
    """Nothing goes on, and a whole paint in either buffer changes nothing."""
    n, s = c.passes, len(c.seen); c.run(2500); assert c.passes == n and len(c.seen) == s, '%s: %d passes and %d pictures at rest' % (what, c.passes - n, len(c.seen) - s)
    p = c.picture()
    for t in ('painted again', 'the other buffer'):
        c.full(); c.run(300); same(c.picture(), p, '%s, %s' % (what, t))
    return p


def walk(seed, actions=None, n=9):
    c = Split(seed, cid=int(os.environ['SPLIT'])) if 'SPLIT' in os.environ else Live(seed); rests = {}; done = []; bar = scale = None; keys = []; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); c.seen.clear()
    unsure = False
    for i in range(len(actions) if actions else n):
        a = actions[i] if actions else c.random.choice(NEXT[c.state] + ('turn',) * (2 * ('SPLIT' in os.environ and c.state in ('opt2', 'menu_o'))) + ('into',) * (c.is_on() and c.state in ('menu', 'one', 'two')))
        if a == 'menu_opt' and done[-2:] == ['out', '+']: c.run(1500)       # the lab's desktop forgets the main menu while its movement runs, with the skin off, too
        done.append(a); keys.append(a); print(a, end=' ', flush=True); c.do(a); film = c.seen
        unsure = (a == 'in2' or a == 'fwd' and done[-3:-1] == ['in', '+']) and c.is_on() or unsure and a in ('late', 'wait')            # the lab's desk does not give it the focus (settle()): the CIC's bar has not its width beside a split screen yet
        if c.random.random() < 0.35 and not actions and i < n - 1:
            c.run(c.random.randint(30, 700)); done.append('+'); bar = None; continue           # the next key comes before it is there
        c.run(3500); film = list(film); t = '%s after %s' % (c.state, ' '.join(done))
        if film: c.full(); c.run(300); same(c.picture(), film[-1][2], t + ', painted once more'); c.seen[:] = film        # its last picture is the right one
        late = c.settle()
        worst = flashes([rests['last']] + [f[1] for f in film]) if 'last' in rests and film else (0,)
        print('%3d pictures, %4d ms, worst block %s' % (len(film), film[-1][0] - film[0][0] if film else 0, worst), flush=True)
        if os.environ.get('N'): sheet(film, '/out/t/%s_%s_%d.png' % (os.environ['N'], a, i))
        again = {'menu_optb': ('menu_opt',), 'opt1b': ('opt1',), 'opt2b': ('opt2',), 'fwd': ('back',), 'back': ('fwd',), 'deep': ('up',), 'in': ('out',), 'in2': ('out',), 'out': ('in', 'in2')}
        quick = any(x + 'b' in keys[k:] or any(y in keys[k:] for y in again.get(x, ())) for k, x in enumerate(keys)) or 'wheel' in keys; keys = []         # opened and closed again by keys that did not wait: rightly seen for a moment
        covers(film, t)
        if 'SPLIT' in os.environ and a in ('menu_opt', 'menu_optb') and c.is_on() and done[-2:-1] != ['+'] and film and not {'SLOW', 'ZONE'} & set(os.environ): slides(film, t)          # without the memory for it there is no movement
        if a == 'opt1' and done[-2:-1] != ['+']: whole_panel(film, t)
        quick |= bool(os.environ.get('SLOW') or os.environ.get('ZONE')) and done[-2:-1] == ['+']         # some 150 ms a picture: each menu that was asked for is there for one or two of them
        assert worst[0] <= MOST or OLD or quick, '%s: it flashes, %s' % (t, worst)
        if 'SPLIT' not in os.environ: clock_stays(c, film, bar, t); clock_is_whole(film, t) if done[-2:-1] != ['+'] else None         # another key in a movement: for a tenth of a second the CIC has its clock at the old place; to wait for it would cost time after every key
        elif a in ('deep', 'up') and done[-2:-1] != ['+'] and c.beside_on(): no_clock_back(film, t)      # in the others a page's own edge comes past there
        p = check_rest(c, t); beside(c, p, t); x = c.bar_at(); bar = x, box(p, x - 14, 0, min(x + 426, 1210), 48)
        place = c.state, c.state == 'split' and c.was, c.is_on(), c.open[-1] == c.__dict__.get('v'), c.vcall(c.list, 4 * 70), c.on_split()
        measured = not unsure and (c.focused == c.main or abs(c.s32(c.vcall(c.focused, 192) - 36 + TITLE_X)) <= W)          # else the CIC has the title at x -8454026, alone, too: the lab's fonts
        if place in rests and measured: same(p, rests[place], t + ': not as it was the last time')
        one = 'last' in rests and film and done[-2:-1] != ['+']                   # one key only: between two of them the menu of the first is rightly seen
        # NBT has 333 ms of background alone between two menus
        gap = stands_between(film, rests['last'], blocks(p)) if one and a != 'wheel' and 'ZONE' not in os.environ else 0        # the wheel may stand on a row in between; without the memory for a movement a line of the background comes 0.8 s after the menu (PROGRESS 2026-12-25)
        back = comes_back(film, rests['last'], blocks(p)) if one and a != 'wheel' else None         # the wheel goes back to a row, too
        print('   half done for %d ms, the old menu again: %s' % (gap, back)); assert back is None or OLD, '%s: the old menu comes back in picture %s' % (t, back)
        assert gap <= 350 or late or OLD or os.environ.get('SLOW'), '%s: a picture that is neither the old nor the new menu stays for %d ms' % (t, gap)
        if a == 'wheel' and done[-2:-1] != ['+']: one_bar(film, bool(c.menu_beside()), t)
        if a in ('in', 'in2') and done[-2:-1] != ['+'] and not c.menu_beside() and 'ZONE' not in os.environ and 'SLOW' not in os.environ and len(film) > 20 and a == 'in' and c.vcall(c.list, 4 * 70) == 1: ring_goes(film, t)       # fewer: the second list came in the middle, and all is mixed over to it
        if scale and c.beside_on() and done[-2:-1] != ['+'] and 'into' not in a: scale_stays(film, scale, t)
        rests.update({place: p} if measured else {}); scale = box(p, *SCALE) if c.on_split() and os.environ.get('SPLIT') == '9020' else None
        if 'SPLIT' in os.environ and c.beside_on() and c.random.random() < 0.4:            # the 7 s are over; the next key finds it so, or not
            c.show_bar(1); c.run(1500); q = check_rest(c, t + ', with the status bar')
            p = q; bar_alone(p, t, 40 if c.state == 'split' else 92)
            if os.environ.get('N'): Path('/out/t/%s_bar.raw' % os.environ['N']).write_bytes(p)
            if c.random.random() < 0.5: c.show_bar(0); c.run(1500); p = check_rest(c, t + ', with its title again')
        c.seen.clear(); rests['last'] = blocks(p); done = done[-3:]
    text = c.log_text(); bad = [x for x in text.splitlines() if 'movements: ' not in x and any(k in x for k in ('movement', 'no buffer', 'cannot', 'gives up', 'was not painted'))]
    assert not c.chip.early or OLD, 'shown before they were done, by so many ms: %s' % c.chip.early[:20]
    assert not bad and not c.wrong and not c.soft and not c.outside, (bad, list(c.wrong.items())[:3], 'pixels the driver leaves to the CPU', c.soft, 'copied from beside a picture', c.outside)
    print('seed %s: ok' % seed)


def beside(c, p, what):
    """Beside a split screen: the main menu stands at 40, as the CIC has it, with a bar of 567, and every menu has its title (both were wrong in the car with 0.9.2)."""
    if not c.on_split(): return
    lit = lambda x1, x2, y1, y2: bright(p, x1, y1, x2, y2, 90)
    assert lit(100, 480, 8, 46) > 250, '%s: no title, %d' % (what, lit(100, 480, 8, 46))
    if c.state == 'menu':
        y = 93 + 50 * c.vcall(c.list, 4 * 70); red = [x for x in range(0, 836) if p[4 * (y * W + x) + 3] > 90 and p[4 * (y * W + x) + 2] < 80]
        assert lit(255, 520, 80, 460) > 3000 and red and max(red) < 790, '%s: the main menu is not at its place: %d, bar to %s' % (what, lit(255, 520, 80, 460), red and max(red))


def speed():
    """How long until something moves after a key, and how long one picture takes, by the car's own figures (gfx.Chip). The CIC alone needs 111 ms for the first one."""
    c = Live(3); T = []; c.pause = lambda most=60: None
    def look(): T.append((c.clock_ms, c.picture())); c.seen.append((c.ms, None, None))
    c.look = c.shown = look; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); every = []; wait = []
    for turn in range(2):
        for a in ('in', 'fwd', 'opt2', 'opt2b', 'back', 'out'):
            old = c.picture(); T.clear(); at = c.clock_ms; c.do(a); c.run(3500); t = [x for x, _ in T]; first = next((x for x, p in T if p != old), at) - at
            move = [b - a for a, b in zip(t, t[1:]) if b - a < 90]; every += move if turn else []; print('   %-5s first other picture after %3.0f ms, %2d pictures' % (a, first, len(t)))
            if turn and a != 'in': wait.append((round(first), a))                       # the lab loads its screens in one piece
    every.sort(); n = len(every); print('   %d pictures: half within %.0f ms, 9 of 10 within %.0f; the longest wait %s' % (n, every[n // 2], every[n * 9 // 10], max(wait)))
    assert every[n // 2] < 25 and every[n * 9 // 10] < 40, 'it is not smooth'
    assert max(wait)[0] <= 175 and sorted(wait)[len(wait) // 2][0] <= 140, ('too late', wait); print('speed: ok')


def hides_split(c):
    """A page with a small map takes the split screen away as long as it is there (CSplitscreenController 0x89acd34, 0x89acdb4): the lab has not told that one of its split screen."""
    def knows(k):
        if not k.u32(k.r[4] + 48): k.w32(k.r[4] + 48, k.u32(k.desk + 472))
    c.brk_at(0x89ACD34, knows); c.brk_at(0x89ACDB4, knows); c.brk_at(0x89AC904, lambda k: 0)


def big(c, w=1024, h=410):
    """HmiMain gets a picture of 1.6 MB for itself, as in the vehicle information (car log of 0.9.2): it asks up to three times (0x8ae1d8a)."""
    at = c.malloc(16); c.w32(at, 0)
    for _ in range(3):
        if not c.call(c.u32(0x0926115C), at, 0x600D0001, w, h, 0x1420, 0, 2, limit=400_000_000): return c.u32(at)
    return 0


def memory():
    """Its pictures come first: the movements rest, then the menus have the stock look for a while; and all of ours comes back when there is room again."""
    c = Live(3); c.add(c.m, 9); c.focus_on(c.main); c.run(3000); ours = lambda: c.u32(0x91F0BE4 + 36) != 0x8A4E3C4 and 'x'
    def walk(what, most, least):
        for a in ('in', 'fwd', 'back', 'out'): c.seen.clear(); c.do(a); c.run(3500); n = len(c.seen); print('  ', what, a, n, 'pictures'); assert least <= n <= most, (what, a, n)
        return c.picture()
    p = walk('all there', 99, 12); have = []
    for n in range(12):
        h = big(c)
        if not h: break
        have.append(h)
    print('   the CIC got %d of 1.6 MB; %s' % (len(have), [x for x in c.log_text().splitlines() if 'memory' in x])); assert len(have) >= 3, have
    c.run(3000); walk('hardly any left', 56, 1)            # the way out may still move
    for h in have: c.call(c.names['gf_surface_free'], h)
    c.run(20000); c.do('late'); c.full(); c.run(6000); q = walk('again', 99, 12); same(p, q, 'as before')
    assert not c.wrong, list(c.wrong.items())[:3]; print('memory: ok')


def room():
    """The rear camera in the car, 0.11.3: HmiMain takes more memory than there is, and gets PAGE. When the camera has gone it keeps those pictures, and in what is left there is no piece of
    2 MB: no movement until the look was turned off and on. It lets go of them only when it forgets all of its pictures (0x8ae22ec), for which it waits until it is refused one."""
    c = Live(3); kept = []; c.add(c.m, 9); c.focus_on(c.main); c.run(3000)
    def forgets(k):
        while kept: k.zone_used -= k.used.pop(k.surf.pop(kept.pop()).addr)
    c.brk_at(0x8AE22EC, forgets)
    def walk(what):
        for a in ('in', 'fwd', 'back', 'out'):
            c.seen.clear(); c.do(a); c.run(3500); n = len(c.seen); print('  ', what, a, n, 'pictures', flush=True); assert n >= 12, (what, a, n)
        return c.picture()
    p = walk('before')
    for turn in range(3):
        used, before = [], 0; c.do('in'); c.run(200)           # its page opens, and is one of our menus
        while c.zone_used >= before: before = c.zone_used; used.append(big(c, 320, 484)); assert used[-1], 'no memory for the camera'
        c.run(3000); made = len(c.surf); c.brk_at(0x8AE22EC, lambda k: k.bad('forgets the pictures it shows'))
        for _ in range(4): c.full(); c.run(6000)
        assert len(c.surf) == made, 'taken back while the camera is seen'
        c.brk_at(0x8AE22EC, forgets); kept += used; print('   the camera goes: %d pictures of it stay, %d kB free' % (len(used), (c.ZONE - c.zone_used) >> 10), flush=True)
        if turn == 2: c.ms += 40 * 60000                        # 40 minutes: a difference of two times in us is negative then
        c.do('out'); c.run(3500); same(p, walk('after camera %d' % (turn + 1)), 'as before')
    assert not c.wrong, list(c.wrong.items())[:3]; print('room: ok')


def taken(cid=9017):
    """HmiMain needs memory just before a split screen comes or goes, or in the middle of it: the movement may end, nothing else."""
    c = Split(5, cid=cid); c.news = lambda: None; c.add(c.m, 9); c.focus_on(c.main); c.run(3000); n = 0
    def free(have):
        for h in have: c.call(c.names['gf_surface_free'], h)
        c.run(22000); c.full(); c.run(6000)
    for way, back in ((('menu_opt',), 'menu_optb'), (('in', 'fwd', 'opt2'), 'opt2b'), (('opt1',), 'opt1b')):
        for a in way[:-1]: c.do(a); c.run(3500)
        if way[-1] == 'opt1': c.do('back'); c.run(3500)
        for a, wait in ((way[-1], (0, 150, 420)[n % 3]), (back, (330, 0, 200)[n % 3])):
            have = []; h = 1
            if not wait:
                while h and len(have) < 9: h = big(c); have += [h] * bool(h)
            c.do(a); c.run(wait)
            while h and len(have) < 9: h = big(c); have += [h] * bool(h)
            c.run(3000); free(have); check_rest(c, '%s, memory taken after %d ms' % (a, wait)); print('  ', a, wait, len(have), 'pictures for the CIC', flush=True)
        n += 1
    assert not c.wrong, list(c.wrong.items())[:3]; print('taken: ok')


def foreign():
    """A window that our look does not know: a page as large as the screen when the menus go (the parking pictures), and a pop-up in the middle of a movement."""
    import re
    c = Live(3); c.news = lambda: None; c.pause = lambda most=60: None; order, front = c.order, []
    surface = int(re.search(r'CIC_IDRAW_SURFACE\s+(0x[0-9a-fA-F]+|\d+)', (Path(__file__).parent.parent.parent / 'plugin/nbt/nbt_cic.h').read_text(encoding='utf-8')).group(1), 0)
    word = next(i for i in range(60) if c.core.lo <= c.u32(c.u32(c.bg) + 4 * i) < c.core.hi)
    def window(x, y, w, h):
        peer = c.vcall(c.lookup('_ZN14CPeerContainer7FACTORYE'), 8); c.vcall(peer, 24, c.screen, c.rect(x, y, w, h), 0, 0)
        c.brk_at(c.u32(c.u32(peer) + 4 * word), paint); front.append((peer, x, y, w, h)); see(peer, 0); return peer
    def paint(m):
        for peer, x, y, w, h in front:
            if m.r[4] == peer: m.fill(dict(surf=m.u32(m.idraw + surface), clip=None, alpha=None, fg=0xffff00ff), x, y, x + w - 1, y + h - 1); return 0
    def see(peer, on): c.vcall(peer, 40, on); c.call(0x8AC5358, peer, 0) if on else None
    def in_front():
        order(); mine = [c.window(q[0]) for q in front]; n = c.u32(c.u32(c.u32(c.window(c.bg) + 184) + 188)); nodes = []
        while n: nodes.append(n); n = c.u32(n)
        have = [c.u32(n + 8) for n in nodes]
        for n, q in zip(nodes, [w for w in mine if w in have] + [q for q in have if q not in mine]): c.w32(n + 8, q)
    def there(p, x, y, w, h): return all(p[4 * (b * W + a) + 3] > 200 and p[4 * (b * W + a) + 1] > 200 and p[4 * (b * W + a) + 2] < 60 for a in range(x + 4, x + w, 90) for b in range(y + 4, y + h, 40))
    c.order = in_front; page, small = window(0, 0, W, H), window(430, 140, 420, 180); T = []; c.look = c.shown = lambda: T.append((c.clock_ms, c.picture()))
    c.add(c.m, 9); c.focus_on(c.main); c.run(3000); c.do('in'); c.run(3500)
    for a, wait in ((None, 0), ('fwd', 250), ('back', 500), ('opt1', 350)):
        if a: c.do(a); c.run(wait)
        T.clear(); at = c.clock_ms; open_ = [o for o in c.open if o in c.windows]
        for o in open_: c.vcall(c.vcall(o, 192), 40, 0)
        see(page, 1); c.run(1500); t = next((t - at for t, p in T if there(p, 0, 0, W, H)), 9999); print('   a page of another kind, %s: seen after %d ms' % (a or 'at rest', t)); assert t <= 150 or OLD, (a, t)
        see(page, 0)
        for o in open_: c.vcall(c.vcall(o, 192), 40, 1)
        c.full(); c.run(2500)
    c.do('opt1b'); c.run(3000)
    for a, wait in (('fwd', 260), ('back', 300), ('opt1', 400), ('opt1b', 200)):
        c.do(a); c.run(wait); T.clear(); at = c.clock_ms; see(small, 1); c.run(1500); film = [there(p, *front[1][1:]) for _, p in T]; first = film.index(True); t = T[first][0] - at
        print('   a pop-up in %s: whole after %d ms' % (a, t)); assert (t <= 200 and all(film[first:])) or OLD, (a, t, film); see(small, 0); c.full(); c.run(2500)
    assert not c.wrong and not c.soft; print('foreign: ok')


def first():
    """The first key into an application after the start, in several messages as in the car, and beside a split screen: it has to move soon, and slide. 0.10.2 needed up to 1287 ms, and cut its movements beside a split screen."""
    def entry(seed):
        c = Live(seed); T = []; c.look = c.shown = lambda: T.append(c.clock_ms); c.add(c.m, 9); c.focus_on(c.main); c.run(4000); T.clear(); at = c.clock_ms; c.do('in'); c.run(3000)
        print('   seed %d: first picture after %d ms, %d pictures' % (seed, T[0] - at, len(T)), flush=True); assert (T[0] - at <= 530 and len(T) >= 30) or OLD, (seed, T[0] - at, len(T))
    def split(seed):
        c = Split(seed); T = []; c.look = c.shown = lambda: T.append(c.clock_ms); c.news = lambda: None; c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); c.do('in'); c.run(3000)
        for a in ('fwd', 'opt2', 'opt2b', 'deep', 'up', 'back', 'out', 'menu_opt'):        # the options for the first time: they wait outside of the screen, and nobody knows them (0.11.0: no movement)
            T.clear(); c.do(a); c.run(2500); print('   beside a split screen, %s: %d pictures' % (a, len(T)), flush=True); assert len(T) >= 15 or OLD, (a, len(T))
    from vm import library; library(); jobs = []           # made once, before the others need it
    for what, seed in ((entry, 4), (entry, 5), (entry, 7), (entry, 8), (split, 3)):          # one lab in a process
        jobs.append(os.fork())
        if not jobs[-1]:
            try: what(seed); os._exit(0)
            except BaseException as e: print('   FAIL', repr(e)[:300], flush=True); os._exit(1)
    assert not any([os.waitpid(j, 0)[1] for j in jobs]); print('first: ok')


def still():
    """A page that has come to its place looks as it does at rest: no piece of the menu below it, no line cut off (0.10.3: the bar of the main menu beside the options, video of 2026-12-25)."""
    c = Live(7) if 'SPLIT' not in os.environ else Split(7, cid=int(os.environ['SPLIT'])); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000)
    for row in (4, 7):
        c.vcall(c.list, 4 * 69, row, 0); c.run(1500)
        for a in ('menu_opt', 'menu_optb'):
            c.seen.clear(); c.do(a); c.run(2500); q = box(c.picture(), 480, 64, 1180, 480); n = [sum(abs(x - y) > 24 for x, y in zip(box(p, 480, 64, 1180, 480)[1::4], q[1::4])) for _, _, p in c.seen]
            there = next(i for i, v in enumerate(n) if v < 9000); print('   row %d, %s:' % (row, a), n[-14:]); assert OLD or (all(v <= u + 400 for u, v in zip(n[there:], n[there + 1:])) and n[-1] < 200), (row, a, n)
    print('still: ok')


def line():
    """HmiMain has the memory for a moment when a split screen comes back: its line is there again by itself (0.10.3 never tried again)."""
    c = Split(5, cid=9020); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); ref = c.picture()
    c.do('menu_opt'); c.run(3500); h = big(c); assert h; c.do('menu_optb'); c.run(3500); c.call(c.names['gf_surface_free'], h); c.run(14000); same(c.picture(), ref, 'the line of the split screen'); print('line: ok')


class Dials:
    """The CIC's sport displays (screen 23276), with the timers of their needles, which the lab's desktop does not have."""
    BAR, NEEDLE, SHOWN = 0x8A72818, 0x8A72914, 16576

    def __init__(self, c):
        self.c = c; c.switch(2, (c.a, 1), (c.z, 2)); c.run(300); c.focus_on(c.z); c.run(3500); self.g = [r[4] - 4 for r in c.controls(c.z) if r[5] == 'CPeerL6RoundGauge']

    def to(self, percent, ms=1000):
        c = self.c
        for i, o in enumerate(self.g): c.vcall(o, 76, 0x10E, i + 2); c.vcall(o, 76, 0x10F, (60, 80)[i]); c.vcall(o, 76, 0x110, percent)      # scale, and the value in percent of it
        for _ in range(ms // 20):
            for o in self.g:
                for word, f in ((16584, self.BAR), (16588, self.NEEDLE)):
                    if c.u32(o + word) != 0xFFFFFFFF: c.call(f, o, 0, 0, 0)
            c.run(20)
        c.full(); c.run(200)
        return c.picture()


def dials():
    """NBT's red M gauges on the CIC's data: so many of 40 pieces are lit as it says, with as many pictures as the stock ones; off: these to the pixel, on: ours again."""
    c = Live(3); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(1500); s = Dials(c); at = [(668, 271), (992, 271)]; work = []
    def lit(p, i):
        def red(a): x, y = round(at[i][0] + 108 * math.cos(math.radians(a))), round(at[i][1] + 108 * math.sin(math.radians(a))); return p[(y * W + x) * 4 + 3] > 150 and p[(y * W + x) * 4 + 2] < 60
        return sum(any(red(151.5 + 6 * k + 1.5 * j) for j in range(3)) for k in range(40))           # the scale has black lines
    def turn(on):
        if bool(c.call(c.api['is_on'])) != on: c.call(c.api['toggle'])
        c.do('back'); c.run(2500); c.focus_on(c.z); c.run(2500); s.to(0); c.seen.clear(); at = c.cpu.steps, c.chip.busy; up = s.to(80); n = len(c.seen); work.append(((c.cpu.steps - at[0]) / 1e6, c.chip.busy - at[1])); s.to(0)
        return s.to(45), up, n
    stock = turn(False); ours = turn(True); assert not any(lit(p, i) for p in stock[:2] for i in (0, 1)) and ours[2] <= stock[2] + 2, (stock[2], ours[2])
    print('  0 to 80 %%: stock %d pictures, %.1f M instructions, chip %.0f ms; ours %d, %.1f, %.0f' % (stock[2], *work[0], ours[2], *work[1])); Path('/out/t/dials.raw').write_bytes(b''.join(map(bytes, (stock[0], *ours[:2]))))
    for p, want in ((ours[0], 18), (ours[1], 32), (s.to(100), 40), (s.to(3), 1), (s.to(0), 0)): got = lit(p, 0), lit(p, 1); assert got[0] == got[1] and want <= got[0] <= want + 1, (want, got)       # the mark of the highest value is red, too, and lies on the next piece
    def ink(p, x1, y1, x2, y2): return max(tuple(p[(y * W + x) * 4 + k] for k in (3, 2, 1)) for y in range(y1, y2) for x in range(x1, x2))
    for x in (668, 992): assert ink(ours[0], x - 70, 368, x + 70, 404) == (164, 172, 180) == ink(ours[0], x + 30, 285, x + 75, 312), 'AppColor of the vehicle application'
    unit = [ink(ours[0], x - 28, 262, x + 28, 296) for x in (668, 992)]; print('   the units', unit); assert unit == [(164, 172, 180)] * 2, unit
    film = [ink(p, 600, 368, 736, 404) for _, _, p in c.seen]; assert (252, 252, 252) not in film, 'the names were white for a moment'
    same(turn(False)[0], stock[0], 'off again'); same(turn(True)[0], ours[0], 'on again'); assert not c.wrong, c.wrong
    print('dials: ok')


def rows():
    """The wheel in the main menu moves the bar alone: every row stays where the CIC has it, 50 from one to the next (separators of the stock menu: 118, 168 ..)."""
    c = Live(3) if 'SPLIT' not in os.environ else Split(3, cid=int(os.environ['SPLIT'])); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); n = 0
    x = (330 if 'SPLIT' not in os.environ else 40) + 205
    for step in (*range(1, 8), *range(6, -1, -1)):
        c.seen.clear(); c.vcall(c.list, 4 * 69, step, 0); c.run(700)
        for _, _, p in c.seen:
            n += 1; white = [sum(min(p[k + 1], p[k + 2], p[k + 3]) > 200 for k in range((y * W + x) * 4, (y * W + x + 330) * 4, 4)) > 3 for y in range(64, 480)]; out = []; on = None
            for y, w in enumerate((*white, False)):
                if w and on is None: on = y
                if not w and on is not None: out.append((on + 64, y + 64)) if y - on > 20 else None; on = None
            assert out == [(81 + 50 * k, 107 + 50 * k) for k in range(8)], (step, out)
        p = c.picture(); lines = [y for y in range(60, 479) if min(p[(y * W + x + 275) * 4 + k] for k in (1, 2, 3)) > 170]       # the bar's own: exactly where the separators are, or each line jumps when the wheel is turned (car, 0.11.0)
        assert lines == [69 + 50 * step, 119 + 50 * step] or OLD, 'row %d: the lines of the bar are at %s' % (step, lines)
    for step in range(8):                                                       # every separator where it is without the focus, and none under the bar: its lower line is the same from end to end (car, 0.11.1)
        c.vcall(c.list, 4 * 69, step, 0); c.run(700); p = c.picture(); at = [y for y in range(110, 479) if y % 50 in range(15, 24) and min(p[(y * W + x + 175) * 4 + k] for k in (1, 2, 3)) in range(100, 180)]
        assert at == [y for k in range(8) if k not in (step - 1, step) for y in (118 + 50 * k, 119 + 50 * k) if y < 479] or OLD, 'row %d: the separators are at %s' % (step, at)
        low = [tuple(p[((117 + 50 * step + d) * W + xx) * 4 + 1:((117 + 50 * step + d) * W + xx) * 4 + 4] for d in range(3)) for xx in (x + 310, x + 350)] if step < 7 else []
        assert not low or all(abs(u - v) < 40 for a, b in zip(*low) for u, v in zip(a, b)) or OLD, 'row %d: the lower line of the bar is another one where the separator ends: %s' % (step, low)
    print('rows: ok (%d pictures)' % n)


def bars():
    """The thumb of a scroll bar crosses line 240, where the background's lines begin, and is never cut there while its page moves (car, 0.11.0: video of 2026-12-25). What ends there in any
    list is letters and separators."""
    c = Live(7); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000)
    for a in ('in', 'opt1', 'opt1b', 'fwd', 'back', 'out', 'menu_opt', 'menu_optb'):
        c.seen.clear(); c.do(a); c.run(3500); cut = whole = 0; where = []
        for _, _, p in c.seen:
            lit = lambda y: [x for x in range(600, 1278) if min(p[(y * W + x) * 4 + 1:(y * W + x) * 4 + 4]) > 110]
            red = [x for x in range(600, 1278) if p[(239 * W + x) * 4 + 3] > p[(239 * W + x) * 4 + 2] + 60]             # the link and the light on the rim: they end at the button
            near_ = lambda x, l, n: any(abs(x - z) < n for z in l)
            up, a1, a2 = [x for x in lit(239) if near_(x, lit(236), 4) and not near_(x, red, 6)], lit(241), lit(244)
            ball = [x for x in range(600, 1278) if any(p[(y * W + x) * 4 + 3] > p[(y * W + x) * 4 + 1] + 60 and p[(y * W + x) * 4 + 3] > 120 for y in (290, 300, 310))]           # the controller of a page that goes: the rim is bright, too
            for x in up:
                if sum(abs(x - z) < 12 for z in up) > 8: continue
                if near_(x, a1, 5) and near_(x, a2, 5): whole += 1
                elif not near_(x, ball, 70): cut += 1; where.append((len(where), x))
        print('   %-9s whole %d, cut %d' % (a, whole, cut), where[:30]); assert whole > 12 and cut < 14 and cut * 6 < whole, 'the scroll bar is cut'
    print('bars: ok')


def leftover():
    """What stays right of column 850 when the split screen has gone (car, 0.11.0: a piece of the options) is painted over within two seconds."""
    c = Split(1, cid=int(os.environ.get('SPLIT', 9017))); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(3000)
    for a in ('menu_opt', 'turn', 'menu_opt', 'turn'):
        c.do(a); c.run(1300)
        if a == 'turn':
            for b in c.vfb:
                for y in range(100, 200): c.put(b.addr + (y * W + 900) * 4, b'\xff\xff\xff\x00' * 200)
        c.run(2500); p = c.picture(); n = sum(p[(y * W + x) * 4 + 1] > 200 for y in range(100, 200, 5) for x in range(900, 1100, 5)); print('   %s: %d' % (a, n)); assert n == 0 or a != 'turn'
    print('leftover: ok')


def into():
    """The focus goes into the split screen: the button there comes little by little while the menu loses its own (0.11.0: all at once at the end), and only one of them has a large one."""
    c = Split(7, cid=int(os.environ.get('SPLIT', 9017))); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000)
    for came in ('menu', 'one'):
        if came == 'one': c.do('in'); c.run(3000)
        x = 106 if came == 'menu' else 66
        def light(p, x): return sum(max(p[((269 + round(r * math.sin(a / 9))) * W + x + round(r * math.cos(a / 9))) * 4 + k] for k in (1, 2, 3)) for r in range(40, 56, 3) for a in range(57)) / 342
        for a in ('into', 'into_b'):
            c.seen.clear(); old = light(c.picture(), 765), light(c.picture(), x); c.do(a); c.run(2500); new = light(c.picture(), 765), light(c.picture(), x)
            L = [light(p, 765) for _, _, p in c.seen]; between = [v for v in L if min(old[0], new[0]) + 4 < v < max(old[0], new[0]) - 4]
            print('   %s %s: the split screen\'s button %.0f -> %.0f, the menu\'s %.0f -> %.0f, %d pictures in between' % (came, a, old[0], new[0], old[1], new[1], len(between)))
            assert len(between) >= 4 and (new[0] > old[0]) == (a == 'into') and (new[1] < old[1] * .7) == (a == 'into'), 'no movement, or two buttons'
    print('into: ok')


def cold():
    """The look comes on beside a split screen whose title's 7 s are over, before any menu has been painted with it, as after a start of the car; then only a key, or the bar alone."""
    def start(key, bar=0):
        c = Split(7, off=True, cid=int(os.environ.get('SPLIT', 9017))); c.pause = lambda most=60: None; c.news = lambda: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000)
        if key == 'fwd': c.do('in'); c.run(3000)
        c.show_bar(1); c.run(1500); c.call(c.api['toggle'], limit=900_000_000); c.fresh = False; c.run(2000)
        if bar: c.call(0x8AC5358, c.bar, 0); c.run(300)
        c.do(key); c.run(3000); p = c.picture(); c.full(); c.run(300); same(c.picture(), p, key); print('   %s: lives' % key, flush=True)
    from vm import library; library(); jobs = []
    for how in (('wheel',), ('in',), ('menu_opt', 1), ('fwd',), ('into', 1)):
        jobs.append(os.fork())
        if not jobs[-1]:
            try: start(*how); os._exit(0)
            except BaseException as e: print('   FAIL', how, repr(e)[:200], flush=True); os._exit(1)
    assert not any([os.waitpid(j, 0)[1] for j in jobs]); print('cold: ok')


def ends():
    """A page that comes to rest: once its texts stand where they stay, no later picture has them elsewhere (one point to the left for one or two pictures; review of 2026-12-26)."""
    c = Live(7) if 'SPLIT' not in os.environ else Split(7, cid=int(os.environ['SPLIT'])); c.pause = lambda most=60: None; c.news = lambda: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); dx = -290 if 'SPLIT' in os.environ else 0; bad = []
    def shift(p, q, x1, y1, x2, y2):
        cost = lambda d: sum(abs(a - b) for y in range(y1, y2, 2) for a, b in zip(p[(y * W + x1 + d) * 4 + 2:(y * W + x2 + d) * 4 + 2:4], q[(y * W + x1) * 4 + 2:(y * W + x2) * 4 + 2:4]))
        return min(range(-6, 7), key=lambda d: (cost(d), abs(d)))
    for a in ('in', 'out', 'menu_opt', 'menu_optb', 'in', 'fwd', 'opt2', 'opt2b', 'back', 'out'):
        c.seen.clear(); c.do(a); c.run(3000); q = bytes(c.picture()); x = 330 if a == 'in' else 546 + dx if a in ('out', 'menu_optb') else None
        if x is None: continue
        if a == 'in': x = 160 if dx else 210
        at = [tuple(shift(p, q, x + k, y, x + k + 104, y + 40) for k, y in ((0, 80), (0, 425), (90, 230))) for _, _, p in c.seen[-34:]]; print('  ', a, at)
        far = [sum(map(abs, v)) for v in at]; assert not far[-1], (a, at)
        bad += [(a, i, at[i:i + 2]) for i in range(len(at) - 1) if max(map(abs, at[i])) <= 1 and max(map(abs, at[i + 1])) <= 2 and far[i + 1] > far[i]]          # nearly there, and away again
    assert not bad, bad
    print('ends: ok')


def behind(cid=9017):
    """Beside a split screen the first list stays behind the next ones: its edge went at the end of the movement (car, 0.11.3), that of the second one behind the third did not."""
    c = Split(5, cid=cid); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(3000); c.do('in'); c.run(3500)
    def edge(p): return min(max(p[4 * (y * W + x) + 2] for x in range(40, 72)) for y in range(120, 180, 6))        # its line in each of these rows
    for a in ('fwd', 'deep', 'up', 'into', 'into_b'):
        c.seen.clear(); c.do(a); c.run(3500); e = [edge(p) for _, _, p in c.seen] + [edge(c.picture())]; e = e[-9:] if a == 'fwd' else e
        print('  ', a, e, flush=True); assert min(e) > 44, (a, e)
    print('behind: ok')


def lit(p):
    """The brightest text of the first list, left of a page that slides (x 170 .. 330)."""
    return max(p[4 * (y * W + x) + 1] for y in range(140, 470, 2) for x in range(170, 330, 2))


def wide():
    """A menu of kind 3 (Vehicle status) stands at 80, not at 330: it jumped (car, 0.11.4), only went over into the other one (0.11.9), or slid over a list that stood still (0.11.10). It comes and
    goes as every other menu: from the right to its own place, one way, while the first list turns."""
    c = Live(3); hides_split(c); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(3000)
    w = c.open_screen(24108); [c.vcall(p, 40, 0) for _, _, _, _, p, _ in c.controls(w) if p]
    c.switch(2, (c.a, 1), (w, 3), (c.o, 9)); c.run(3500); c.focus_on(c.a); c.run(3500); page = 0
    for o in (w, c.a, w):
        c.seen.clear(); c.focus_on(o); c.run(3500); page = page or c.picture(); x1 = 235; rows = [4 * (y * W + x1 + k) for y in range(70, 470, 9) for k in range(0, 60, 3)]; want = [page[i:i + 3] for i in rows]; at, light = [], []
        for _, _, p in c.seen:
            best = min((sum(abs(p[i + 4 * q + 1] - v[1]) + abs(p[i + 4 * q + 2] - v[2]) for i, v in zip(rows, want)), q) for q in range(0, 700))
            if best[0] < 3 * len(rows): at.append(best[1]); light.append(lit(p)) if 250 < best[1] < 500 else None
        go = at[::-1] if o == w else at; print('   places', at, 'light of the list', light, flush=True)
        assert len(set(at)) >= 8 and go == sorted(go) and max(q - p for p, q in zip(go, go[1:])) < 130 and min(at) == 0, ('no movement, or it jumps', at); assert light and max(light) < 170, ('the list does not turn away', light)
        assert all(p[4 * (y * W + x)] == 255 for _, _, p in c.seen for y in range(0, H, 40) for x in range(0, W, 40)), 'something is seen through'
    assert s32(c.u32(c.windows[c.a] + 24)) == 0 and not c.beyond and not c.wrong, (list(c.beyond.items())[:3], list(c.wrong.items())[:3]); print('wide: ok')


def wide_bar():
    """Music search (27399), as Check Control, at 80 has rows of 928 and a scroll bar at 1180: the bar of the focus ends before it, as the CIC asks (car, 0.11.17: it went on to the options menu), and it runs out there as every other one (0.11.19: cut off)."""
    c = Live(3); hides_split(c); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(2000)
    w = c.open_screen(27399); [c.vcall(p, 40, 0) for _, _, _, _, p, _ in c.controls(w) if p]
    c.switch(2, (c.a, 1), (w, 3), (c.o, 9)); c.run(2500); c.focus_on(w); c.run(3000); o = c.vcall(w, 192) - 36
    assert c.u32(o + 3824) >> 16 == 928; p = c.picture()
    row = [max(p[4 * (95 * W + x) + k] for k in (1, 2, 3)) for x in range(700, 1170)]; top = row[:60]; step = max(abs(a - b) for a, b in zip(row, row[1:])); end = 700 + max(i for i, v in enumerate(row) if v > 12)
    print('   light of the bar at 700, 950, 1100, 1140:', row[0], row[250], row[400], row[440], 'largest step', step, 'ends at', end)
    assert row[0] > 60 and row[250] > 60 and max(top) - min(top) < 4 and 1090 < end < 1157 and row[440] < row[400] < row[250] and step < 12, 'the bar does not run out before the scroll bar'; print('wide_bar: ok')


def small_link():
    """The link to a small button ends at its corner. Beside the controller (row 3 of 7, as in the player) its last 8 pixels lay on the button, one line lower than that one's own (car, 0.11.19)."""
    c = Live(3); hides_split(c); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(2000)
    w = c.open_screen(30066); [c.vcall(p, 40, 0) for _, _, _, _, p, _ in c.controls(w) if p]
    c.switch(2, (c.a, 1), (w, 3), (c.o, 9)); c.run(2500); c.focus_on(w); c.run(3000); o = c.vcall(w, 192) - 36; n = 0
    seven = next(c.u32(c.vcall(q, 192) - 36 + 3068 + 4 * i) for q in (c.a, c.o) for i in range(4) if c.u32(c.u32(c.vcall(q, 192) - 36 + 3068 + 4 * i)) == 0x91fbc1c)
    for i in range(4): c.w32(o + 3068 + 4 * i, seven)                       # its buttons stand for 8 rows: the frame of a page with 7
    for row in (3, 4):
        c.w32(o + 3828, c.u32(o + 3828) & ~255 | row); c.full(); c.run(600); c.full(); p = c.picture(); y = 70 + 58 * row + 50
        tip = max(p[4 * (v * W + x) + k] for v in range(y - 2, y + 3) for x in range(224, 228) for k in (1, 2, 3)); on = [max(p[4 * (v * W + x) + k] for k in (1, 2, 3)) for v in (y, y + 1) for x in range(230, 236)]
        print('   row', row, 'link', tip, 'right of its end', on); assert tip > 200; n += max(on) > 120
        low = [max(max(p[4 * (v * W + x) + k] for k in (1, 2, 3)) for x in (225, 226, 227)) for v in (y - 2, y - 1, y, y + 1)]; print('      lines 48 to 51 of the button at its corner', low); assert low[1] > 200 and low[2] < 130 and low[3] < 90, 'the link ends below the button (car, 0.11.20)'
    assert not n, 'the link goes on over the button'; print('small_link: ok')


def strip_top():
    """The options that wait at the right reach up beside the clock: their top goes when they go, as they go, and stays whole while two lists change places (car, 0.11.23: it stayed in the header, or was cut off)."""
    def part(p, y1, y2): return [p[4 * (y * W + x) + k] for y in range(y1, y2, 2) for x in range(1222 if a[:3] == 'opt' else 1250, W, 2) for k in (1, 2, 3)]
    def off(a, b): return max(abs(x - y) for x, y in zip(a, b))
    c = Live(5); hides_split(c); c.pause = lambda most=60: None; c.focus_on(c.main); c.run(2500); bad = []
    for a in ('in', 'fwd', 'opt2', 'opt2b', 'back', 'fwd', 'menu'):
        was = c.picture(); c.seen.clear()
        if a == 'menu': c.switch(11, (c.main, c.MAIN))                          # the main menu has no options there, as in the car
        else: c.do(a)
        c.run(2500); film = [p for _, _, p in c.seen]; c.full(); c.run(600); c.full(); end = c.picture()
        top, low = [[(off(part(p, *y), part(was, *y)), off(part(p, *y), part(end, *y))) for p in film] for y in ((0, 58), (62, 90))]
        print('  ', a, [t for _, t in top], [l for _, l in low], flush=True); assert len(film) > 9
        if a in ('fwd', 'back') and max(t for _, t in top[1:]) > 4: bad.append(a)
        if a == 'opt2' and any(t[1] > 4 for t, l in zip(top, low) if l[1] <= 4): bad.append(a)          # gone when the options stand; before that their own header goes by there: own_header()
        if a == 'opt2b' and any(t[1] > 4 for t, l in zip(top[9:], low[9:]) if l[1] <= 4): bad.append(a)          # there as soon as the rest of it is
        if a == 'menu' and any(t[1] > l[1] + 4 for t, l in zip(top, low)): bad.append(a)                       # both go dark together
    assert not bad, bad; print('strip_top: ok')


def grows():
    """NBT: link, lines and bar are gone with the first picture of a movement; what comes has its small button alone, and when it stands the controller grows from a half, the bar is there, and then the link and both lines are
    drawn up to the end of the bar. Another key, or the wheel: all of it at once. (Times: selectiontable3d and the others on entering 0x100D.)"""
    def dot(p, x, y): return p[4 * (y * W + x) + 3], p[4 * (y * W + x) + 2], p[4 * (y * W + x) + 1]
    def red(p, x, y): r, g, b = dot(p, x, y); return r - b
    def film(act):
        c.seen.clear(); act(); c.run(3000); F = [(t, p) for t, _, p in c.seen]; c.full(); c.run(600); c.full(); assert F[-1][1] == c.picture(), 'the last picture is not the one at rest'; return F
    def comes(F, what, x, y, h, low, cx, r):
        """x, y, h: of the row; low: its lower line; cx, r: the controller"""
        since = lambda f: next((t for t, p in F if f(p)), None); rim = F[-1][1]
        def stays(f):                                   # from when to the end: what goes crosses these places, too
            k = len(F)
            while k and f(F[k - 1][1]): k -= 1
            return F[k][0] if k < len(F) else None
        ring = [(cx + dx, 269 + dy) for dx, dy in ((0, -r), (0, r), (-r, 0) if cx > r else (0, r))]
        bar = since(lambda p: red(p, x + 330, y + h // 2) > 60); line = stays(lambda p: max(dot(p, x + 40, low)) > 150); end = stays(lambda p: max(dot(p, x + 300, low)) > 150)
        if None in (bar, line, end):
            open('/out/t/grows.ppm', 'wb').write(b'P6 %d 480 255\n' % W + bytes(rim[4 * i + k] for i in range(W * 480) for k in (3, 2, 1)))
            raise AssertionError((what, 'never seen', bar, line, end, 'pictures', len(F), 'at rest', red(rim, x + 330, y + h // 2), dot(rim, x + 40, low), dot(rim, x + 300, low)))
        large = since(lambda p: all(max(abs(a - b) for a, b in zip(dot(p, *q), dot(rim, *q))) < 12 for q in ring)); print('  ', what, 'bar', bar - F[0][0], 'line begins', line - F[0][0], 'and ends', end - F[0][0], 'of', F[-1][0] - F[0][0], flush=True)
        assert bar <= line < end, (what, 'the order', bar, line, end); assert 30 <= end - line <= 260, (what, 'how long the line takes', end - line)
        assert all(red(p, x + 330, y + h // 2) > 60 for t, p in F if t >= bar), (what, 'the bar goes again'); assert F[-1][0] - bar < 700, (what, 'too long', F[-1][0] - bar)
        ax, ay = (x - 2 if r < 70 else 490) - cx, y + h + 2 - 269; size = (ax * ax + ay * ay) ** 0.5; far = lambda u, v: abs(u * ay - v * ax) > 9 * size       # beside the link all is there when the controller has its size
        near = [(u, v) for v in (range(ay + 6, -20, 3) if ay < 0 else range(20, ay - 6, 3)) for u in range(8, ax - 8, 3) if far(u, v)]; worst = max((max(abs(a - b) for a, b in zip(dot(p, cx + u, 269 + v), dot(rim, cx + u, 269 + v))), u, v, t - bar) for t, p in F if t >= bar + 40 for u, v in near)
        assert worst[0] <= 12, (what, 'a hole beside the link', worst); return bar
    def leaves(F, what, x, y):
        assert all(red(p, x, y) < 30 for _, p in F), (what, 'the bar stays', [red(p, x, y) for _, p in F][:8])
    c = Live(5); hides_split(c); c.pause = lambda most=60: None; c.focus_on(c.main); c.run(2500); row = c.vcall(c.list, 4 * 70); top = 68 + 50 * row
    assert red(c.picture(), 834, top + 25) > 60, 'no bar in the main menu'
    F = film(lambda: c.do('in')); gone = next(k for k, (_, p) in enumerate(F) if sum(dot(p, 600, top + 60)) < 30 and k > 3); leaves(F[:gone], 'the main menu goes', 834, top + 25); comes(F, 'the first list', 150, 70, 50, 122, 66, 60)
    F = film(lambda: c.do('fwd')); leaves(F[:6], 'the first list goes', 380, 97)
    F = film(lambda: c.do('back')); comes(F, 'the first list again', 150, 70, 50, 122, 66, 60)
    F = film(lambda: c.do('opt1')); leaves(F[:6], 'the first list goes', 380, 97); comes(F, 'the options', 480, 70, 50, 122, 396, 60)
    F = film(lambda: c.do('opt1b')); leaves(F[:6], 'the options go', 1000, 97); comes(F, 'the first list, without the options', 150, 70, 50, 122, 66, 60)
    F = film(lambda: c.switch(11, (c.main, c.MAIN))); comes(F, 'the main menu', 504, top, 50, top + 51, 396, 78)
    c.do('in'); c.run(3000); c.seen.clear(); c.switch(11, (c.main, c.MAIN)); c.run(500); other = (row + 3) % 8
    for _ in range(300):
        c.run(10)
        if c.seen and red(c.seen[-1][2], 834, top + 25) > 60: break
    assert max(dot(c.seen[-1][2], 800, top + 51)) < 150, ('it was there already', [(t - c.seen[0][0], red(p, 834, top + 25), dot(p, 800, top + 51)) for t, _, p in c.seen][-12:])
    c.seen.clear(); at = c.ms; c.vcall(c.list, 4 * 69, other, 0); c.run(1500); new = 68 + 50 * other; when = next(t for t, _, p in c.seen if red(p, 834, new + 25) > 60) - at
    print('   the wheel while it grows: seen after', when, 'ms'); assert when <= 200 and red(c.picture(), 834, top + 25) < 30
    c.run(3000); c.do('in'); c.run(3000); c.full(); c.do('fwd'); c.run(3000); c.seen.clear(); c.do('back')
    c.run(900); assert red(c.seen[-1][2], 480, 95) > 60             # the CIC's own movement is over: before that no version shows the next row
    lst = next(x for _, x, k, _, _, _ in c.controls(c.focused) if k == 'CHmiList')
    c.seen.clear(); at = c.ms; c.vcall(lst, 4 * 69, 1, 0); c.run(1500); q = c.picture(); when = next((t for t, _, p in c.seen if red(p, 480, 153) > 60), None)
    assert when and red(q, 480, 95) < 30, ('the wheel in a list', when, red(q, 480, 95), red(q, 480, 153)); print('   and in a list:', when - at, 'ms'); assert when - at <= 200
    print('grows: ok')


def frames(c, p):
    """The slanted lines left of the clock, in one row."""
    lit = [x for x in range(c.bar_at() - 62, c.bar_at() + 40) if min(p[4 * (22 * W + x) + k] for k in (1, 2, 3)) > 70]; return sum(1 for k, x in enumerate(lit) if not k or x - lit[k - 1] > 12)


def own_header():
    """The options come with their own header and clock over the one that is there, and take them away again: nothing is moved or mixed in between (owner, 2027-01-02). One frame beside the clock, over a map too, and
    no rest of a long bar when they go (own_header_map)."""
    def head(p): return [p[4 * (y * W + x):4 * (y * W + x) + 4] for x in range(752, 1196) for y in (20, 34, 44, 51)]
    def edge(a, b): return next((752 + k // 4 for k, (u, v) in enumerate(zip(a, b)) if max(abs(m - n) for m, n in zip(u, v)) > 6), W)
    c = Live(5); hides_split(c); c.pause = lambda most=60: None; c.focus_on(c.main); c.run(2500); c.do('in'); c.run(2500); c.do('fwd'); c.run(2500); c.full(); c.run(600); c.full(); rest = head(c.picture())
    for a in ('opt2', 'opt2b', 'opt2', 'opt2b'):
        c.seen.clear(); c.do(a); c.run(3000); film = [head(p) for _, _, p in c.seen]; c.full(); c.run(600); c.full(); E = [edge(f, rest) for f in film]; print('  ', a, 'the old header ends at', E, flush=True)
        on = [x for x in E if x < W]; assert E == sorted(E, reverse=a == 'opt2') and sum(1 for x in on if 780 < x < 1190) >= 2, (a, 'it does not go over it')
        there = head(c.picture()); last = [k for k, f in enumerate(film) if edge(f, there) < W]; assert not last or len(film) - last[-1] > 20, (a, 'it changes at the end', len(film), last[-1]); assert frames(c, c.picture()) == 1, (a, 'frames', frames(c, c.picture()))
    print('own_header: ok')


def own_header_map():
    SCREENS['b'] = 16017; c = Live(7); hides_split(c); c.pause = lambda most=60: None; add, call = c.add, c.call; c.add = lambda o, kind: add(o, 4 if o == c.b and kind == 2 else kind)
    def where(at, *a, **k):                                # as in nav_full
        x = call(at, *a, **k)
        if at == LAYOUT and c.focused in (c.b, c.o):
            for r in c.records():
                if c.u32(r) == c.b: c.w32(r + 80, -148 & M)
        return x
    c.call = where; c.focus_on(c.main); c.run(3000)
    for a in ('in', 'fwd', 'opt2'): c.do(a); c.run(3000)
    p = c.picture(); print('   over a map: frames', frames(c, p)); assert frames(c, p) == 1, 'two frames'
    red = lambda p: sum(1 for y in range(72, 124, 4) for x in range(200, 1260, 6) if p[4 * (y * W + x) + 3] > p[4 * (y * W + x) + 1] + 60); assert red(p) > 600, red(p)
    c.seen.clear(); c.do('opt2b'); c.run(3000); n = [red(p) for _, _, p in c.seen][:6]; print('   its bar', red(p), n); assert max(n) < 40, 'a rest of the bar'
    print('own_header_map: ok')


def cut_short():
    """An application opens its list and then, while that comes, the page on it, or another key is pressed: the old menu goes as a whole, no piece of it stays around the row or the controller of the new one (2027-01-02: the
    growth took what was seen then for the new page)."""
    c = Live(11); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(2500); cells = [(x, y) for y in range(70, 470, 3) for x in range(500, 720, 3)]; seen = 0
    white = lambda p: [min(p[4 * (y * W + x) + k] for k in (1, 2, 3)) for x, y in cells]; was = white(c.picture())          # the letters of the menu; the bar of the new row is red
    for wait in (29, 60, 78, 90, 120, 160, 210, 300):
        c.seen.clear(); c.pause = lambda most=60: c.run(wait); c.do('in2'); c.pause = lambda most=60: None; c.run(2600); film = [white(p) for _, _, p in c.seen]; end = white(c.picture())
        top = [k for k, (x, y) in enumerate(cells) if y < 110 and was[k] > 150 and end[k] < 20]; rest = [k for k, (x, y) in enumerate(cells) if 240 < y < 420 and was[k] > 150 and end[k] < 20]; assert len(top) > 20 and len(rest) > 40, (len(top), len(rest))
        part = [(round(sum(v[k] for k in top) / sum(was[k] for k in top), 2), round(sum(v[k] for k in rest) / sum(was[k] for k in rest), 2)) for v in film]; worst = max(b - a for a, b in part); seen += len(film) < 48
        print('   the page after', wait, 'ms:', len(film), 'pictures, more left of the old menu at the row than above it', round(worst, 2), flush=True); assert worst < 0.2, (wait, part)
        c.do('out'); c.run(2600)
    assert seen, 'no movement was cut short'; print('cut_short: ok')


def clock_full():
    """The CIC makes the status bar's texts come step by step with the main menu (virtual 38 of its window), long after our movement began: they are whole in every picture (car, 0.11.23: grey for 0.2 s)."""
    def text(p): x = c.bar_at(); return max(max(box(p, x + 20, 16, x + 200, 44)[k::4]) for k in (1, 2, 3))
    c = Live(5); hides_split(c); c.pause = lambda most=60: None; c.focus_on(c.main); c.run(2500); c.do('in'); c.run(2500); c.do('fwd'); c.run(2500); rest = text(c.picture()); c.seen.clear()
    c.switch(11, (c.main, c.MAIN)); steps = [0]
    for v in (40, 84, 127, 127, 168, 168, 211, 211, 255): c.vcall(c.bar, 4 * 38, v); c.run(120)
    c.run(1500); film = [text(p) for _, _, p in c.seen]; print('   the clock', rest, film); assert len(film) > 20 and min(film) >= rest - 3, 'it goes grey'
    for v in (127, 255, 1, 254): c.vcall(c.bar, 4 * 38, v); c.full(); c.run(300); c.full(); assert text(c.picture()) == rest, v
    c.vcall(c.bar, 4 * 38, 0); c.full(); c.run(300); c.full(); assert text(c.picture()) < 60, 'the CIC hides it'
    print('clock_full: ok')


def over_map(beside=0):
    """The page of a destination (16432) at 40 over the map (16017), as in the owner's films: the map goes dark with what lies on it, the menu comes as every other one, and never do both move (0.11.10);
    beside its edge nothing of the map is seen, and the lines of the background are not there twice (0.11.9)."""
    SCREENS['b'] = 16017; SCREENS['t'] = 16432; c = Split(5, cid=9020) if beside else Live(5); hides_split(c); c.pause = lambda most=60: None; add, call = c.add, c.call
    c.add = lambda o, kind: add(o, 4 if o == c.__dict__.get('b') and kind == 2 else kind)
    def where(at, *a, **k):
        r = call(at, *a, **k)
        if at == LAYOUT and 't' in c.__dict__ and c.__dict__.get('focused') == c.t:
            for q in c.records():
                if c.u32(q) in (c.b, c.t): c.w32(q + 80, (-148 if c.u32(q) == c.b else 40) & M)
        return r
    c.call = where; add(c.m, 9); c.focus_on(c.main); c.run(2500); c.do('in'); c.run(2300); c.do('fwd'); c.run(2300); spots = [(x, y) for x in (420, 560, 700, 790) for y in (150, 300, 400)]
    for a in ('deep', 'up'):
        c.seen.clear(); c.do(a); c.run(2500); page = c.picture() if a == 'deep' else page; film = [[p[4 * (y * W + x)] for x, y in spots] for _, _, p in c.seen]; print('  ', a, [f[0] for f in film], flush=True)
        for f in film: assert max(f) - min(f) <= 3, ('a piece of the map', a, f)
        line = [f[0] for f in film]; assert all((x <= y + 2 if a == 'deep' else x >= y - 2) for x, y in zip(line, line[1:])) and sum(20 < x < 235 for x in line) >= 2, ('the map, to and fro or at once', a, line)
        assert len(film) >= 18, ('no movement', a, len(film))
    assert not sum(page[4 * (y * W + q)] < 250 for y in range(0, H, 7) for q in range(0, 700)), 'the map beside the page'
    n = max(page[4 * (y * W + q) + 2] for y in range(256, 292) for q in range(780, 812 if beside else 1000)); assert n < 24, ('the lines are there twice', n)
    assert not c.wrong and not c.soft and not c.beyond, (list(c.wrong.items())[:3], list(c.beyond.items())[:3]); print('over_map: ok')
def over_map_split(): over_map(1)


def ball():
    """The ball on the line of a split screen with texts lies half on the page beside it; over a map on all of that page this half was not seen (car, 0.11.11)."""
    SCREENS['b'] = 16017; c = Split(5, cid=9017); hides_split(c); c.pause = lambda most=60: None; add = c.add; c.add = lambda o, k: add(o, 4 if o == c.__dict__.get('b') and k == 2 else k)
    add(c.m, 9); c.focus_on(c.main); c.run(2500); c.do('in'); c.run(2300); c.do('fwd'); c.run(2600); p = c.picture(); a = [p[4 * (443 * W + x)] for x in range(816, 856, 4)]; print('  ', a, 'the map', p[4 * (300 * W + 700)])
    assert p[4 * (300 * W + 700)] == 0 and min(a) == 255, a; print('ball: ok')


def smooth():
    """The texts of the turned list are copied with the chip's filter where it stands, never in a movement: the car's chip is slower with it (0.11.16). HmiMain has the same context: the filter is off
    whenever anybody else draws, and at every show."""
    c = Live(5); c.pause = lambda most=60: None; scaled, blit, seen = c.copy_scaled, c.copy_blit, []; on = [0, 0]
    def cs(ctx, src, x1, y1, x2, y2, X1, Y1, X2, Y2):
        f = bool(ctx.get('filter')); on[f] += 1
        if f: assert X2 - X1 not in (11, 31), ('the filter in a movement, or for others', src.w, X1, X2)       # those of a movement are 12 and 32 wide
        return scaled(ctx, src, x1, y1, x2, y2, X1, Y1, X2, Y2)
    def cb(ctx, *a): assert not ctx.get('filter'), 'a plain copy with the filter'; return blit(ctx, *a)
    def shown(): seen.append(any(x.get('filter') for x in c.ctx.values()))
    c.copy_scaled = cs; c.copy_blit = cb; look = c.shown; c.shown = lambda *a: (shown(), look(*a))[1]
    c.add(c.m, 9); c.focus_on(c.main); c.run(2500)
    for a in ('in', 'fwd', 'deep', 'back'): c.do(a); c.run(2300)
    print('   scaled copies without and with the filter', on, 'shows', len(seen)); assert on[1] > 20 and len(seen) > 40 and not any(seen), (on, sum(seen)); assert not c.wrong and not c.soft; print('smooth: ok')


def plugin_waits():
    """Vehicle Info after M Info (car, 0.11.15): the menu of a plugin that waits at the right has a place for the plugin's picture, and counted as a map. The first list only faded over the main menu, and the
    main menu was black at the right until the CIC had closed the other one. Not real: a usual list with the class and the place of a plugin's."""
    c = Live(5); hides_split(c); c.pause = lambda most=60: None; w = c.vcall(c.b, 192); table = c.u32(w); c.w32(table + 36, c.u32(0x091F9250 + 4 * 72)); c.brk_at(0x8AB11BA, lambda k: (k.cpu.__setattr__('pc', 0x8AB125C), None)[1])
    m = c.malloc(64); c.put(m, b'\0' * 64); [c.w32(m + 4 * i, v) for i, v in enumerate((m + 16, m + 16, 1, 0, 0, m + 32, 0, 0, 203, 0, 950, 480))]; c.w32(w - 36 + 380, m)
    clear = lambda p: sum(p[4 * (y * W + x)] < 250 for y in range(4, H, 40) for x in range(0, W, 20))
    c.add(c.m, 9); c.focus_on(c.main); c.run(2500); menu = c.picture(); assert not clear(menu)
    for a in ('in', 'out'):
        c.seen.clear(); c.do(a); c.run(2300); film = [p for _, _, p in c.seen]; print('  ', a, len(film), 'pictures, transparent at', [clear(p) for p in film]); assert len(film) > 24, ('no movement', a, len(film)); assert not any(clear(p) for p in film), ('black', a)
    assert not c.wrong and not c.soft; print('plugin_waits: ok')


def to_menu(screen=9079, at=80, kind=3):
    """From a wide page, or a map, to the main menu: it swings in as from every other menu (car, 0.11.15: faded over)."""
    if screen:
        SCREENS['b'] = screen; c = Live(5); hides_split(c); c.pause = lambda most=60: None; add, call = c.add, c.call; c.add = lambda o, k: add(o, kind if o == c.__dict__.get('b') and k == 2 else k)
        def where(at_, *a, **k):
            r = call(at_, *a, **k)
            if at_ == LAYOUT and c.__dict__.get('focused') == c.__dict__.get('b'): [c.w32(q + 80, at & M) for q in c.records() if c.u32(q) == c.b]
            return r
        c.call = where; add(c.m, 9); c.focus_on(c.main); c.run(2500); menu = c.picture(); c.do('in'); c.run(2300); c.do('fwd'); c.run(2500); c.seen.clear(); c.do('out'); c.run(2500); film = [p for _, _, p in c.seen]
        print('  ', screen, len(film), 'pictures'); assert len(film) > 24, ('no movement', screen, len(film)); near(box(film[-1], 380, 0, 1000, H), box(menu, 380, 0, 1000, H), 'the main menu after %d' % screen)
        assert not c.wrong and not c.soft
    print('to_menu: ok')
def map_to_menu(): to_menu(16017, -148, 4)


def beside_map():
    """The page of a destination over the map, as in the car (photos of 0.11.9 to 0.11.12): the places of the map are not as high as the screen there, and of the two pages this one alone is painted when
    the controller is pushed. Nothing is seen through beside its edge, and the buttons of the map stay whole."""
    SCREENS['b'] = 16017; SCREENS['t'] = 16432; c = Split(5, cid=9020); hides_split(c); c.pause = lambda most=60: None; add, call = c.add, c.call
    c.add = lambda o, kind: add(o, 4 if o == c.__dict__.get('b') and kind == 2 else kind)
    def low():
        w = c.vcall(c.b, 192) - 36; node = c.u32(w + 380) and c.u32(c.u32(w + 380))
        while node: q = c.u32(node + 4); c.w32(q + 12, 470 - c.u32(q + 4)); node = c.u32(node)
    def where(at, *a, **k):
        r = call(at, *a, **k)
        if at == LAYOUT and 't' in c.__dict__ and c.__dict__.get('focused') == c.t:
            for q in c.records():
                if c.u32(q) in (c.b, c.t): c.w32(q + 80, (-148 if c.u32(q) == c.b else 40) & M)
            low()
        return r
    c.call = where; add(c.m, 9); c.focus_on(c.main); c.run(2500)
    os.environ['STALE'] = '1'                                # the chip as the car's: gfx.py, copy_scaled
    for a in ('in', 'fwd', 'deep'): c.seen.clear(); c.do(a); c.run(2300)
    film = [min(p[4 * (y * W + x)] for y in range(4, H, 40) for x in range(42, 106, 6)) for _, _, p in c.seen]; print('   the edge while the buttons come', film); assert min(film[len(film) // 2:]) == 255, ('seen through while the buttons come', film)
    def wipe(k):                                             # whoever makes it transparent in the car, after all of ours: just before it is shown (0x8aecb84)
        q = c.vfb[c.back]; c.work()
        for y in range(0, H, 3): c.put(q.addr + y * q.stride + 4 * 68, bytes(4 * 38))
    c.brk_at(0x8AECB84, wipe)
    low(); c.full(); c.run(600); w = c.vcall(c.t, 192); o = w - 36; rest = c.picture(); arrows = c.u32(o + 2696)
    def through(p): return sum(p[4 * (y * W + x)] < 250 for y in range(0, H, 3) for x in range(0, 700))
    def bar(p, to=36): return sum(abs(p[4 * (y * W + x) + k] - rest[4 * (y * W + x) + k]) > 24 for y in range(197, 341, 2) for x in range(24, to) for k in (1, 2, 3))
    n = [(through(rest), 0)]; c.w32(o + 2696, arrows & ~(15 << 20) | 1 << 20)
    for way in (3, 6, 10): c.w32(o + 2688, way); c.call(0x8AC5358, w, 0); c.run(200); p = c.picture(); n.append((through(p), bar(p)))
    cut = sum(p[4 * (y * W + 38) + 3] > 90 for y in range(255, 285)); print('   red of the controller out of its window', cut); assert cut > 20, 'its left side is cut off'; c.w32(o + 2696, arrows); c.w32(o + 2688, 0)
    for _ in range(5): c.call(0x8AC5358, w, 0); c.run(200)
    p = c.picture(); n.append((through(p), bar(p, 42))); print('   seen through, changed beside it', n); assert not any(a or b for a, b in n), n; print('beside_map: ok')


def option():
    """The options menu at the edge: its strip keeps its button until it moves (a hole stood there, car, 0.11.4), and beside a map with the focus the button is all there, not only right of the hole
    for the map."""
    c = Live(3); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(3000); c.do('in'); c.run(3500); c.do('fwd'); c.run(3500)
    def button(p): return b''.join(p[4 * (y * W + 1232):4 * (y * W + W)] for y in range(236, 300))
    for a in ('opt2', 'opt2b'):
        c.seen.clear(); p = c.picture(); c.do(a); c.run(3500); ref = button(p if a == 'opt2' else c.picture()); n = sum(max(abs(x - y) for x, y in zip(button(f), ref)) < 60 for _, _, f in c.seen)
        print('  ', a, n, 'of', len(c.seen), 'pictures with the button', flush=True); assert n >= 3, (a, n)
    print('option: ok')


def short():
    """The car's fonts take 2 to 3 MB more than the lab's, and HmiMain keeps each picture: hardly a page is without a refusal (0.11.6). Every movement has its pictures all the same, and the look stays."""
    c = Live(7); c.pause = lambda most=60: None; c.news = lambda: None; n = [0]
    def look(): n[0] += 1
    c.look = c.shown = look; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); assert big(c, 1024, 312) and big(c, 1024, 312)
    for a in ('in', 'fwd', 'opt2', 'opt2b', 'deep', 'up', 'back', 'out', 'in2', 'out'):
        n[0] = 0; c.do(a); c.run(2600); print('  ', a, n[0], 'pictures', flush=True); assert n[0] >= 12 and c.ours(), (a, n[0], c.ours())
    assert not c.wrong and 'stock look' not in c.log_text(), list(c.wrong.items())[:3]; print('short: ok')


def refused():
    """Pictures that HmiMain gets with its second try, one after the other: ours stay (0.11.6 counted them together, and with the third one the look was gone)."""
    c = Live(3); c.add(c.m, 9); c.focus_on(c.main); c.run(3000); slot, at, used = c.u32(0x0926115C), c.malloc(16), c.zone_used
    for _ in range(8):
        c.deny = 1; rc = [c.call(slot, at, 0x600D0001, 64, 64, 0x1420, 0, 2, limit=400_000_000) for _ in range(2)]; assert rc[0] and not rc[1], rc
        used += 64 * 64 * 4; c.ms += 60
    assert c.zone_used == used and 'stock look' not in c.log_text(), (c.zone_used, used); print('refused: ok')


def count(c, act, ms=3500):
    """How many pictures an action has, by the car's times."""
    film = []; c.look = c.shown = lambda: film.append(c.ms); c.do(act); c.run(ms); return len(film)


def ready(seed=5):
    c = Live(seed); c.pause = lambda most=60: None; c.news = lambda: None; c.add(c.m, 9); c.focus_on(c.main); c.run(5000); return c


def press():
    """An application is chosen by its row (link up, level, down in the last one) while the options wait at the right: ring_goes(), and the strip there stays whole."""
    row, SCREENS['a'] = {'3': (3, 16729), '7': (7, 21188)}.get(os.environ.get('N', '')[-1:], (1, RADIO))
    c = ready(); film = []
    for act in ('in', 'out'): c.do(act); c.run(2500)
    for row in (row,):
        c.vcall(c.list, 4 * 69, row, 0); c.run(2500); before = c.picture(); film.clear()
        c.look = c.shown = lambda: film.append((c.ms, 0, c.picture()))
        c.do('in'); c.run(2500); c.look = c.shown = lambda: None; print('  row', row, end='')
        ring_goes([(0, 0, before)] + film, 'row %d' % row); old = box(before, 1219, 80, 1280, 470)
        for i, (_, _, p) in enumerate(film[:8]): assert box(p, 1219, 80, 1280, 470) == old, 'row %d, picture %d: the strip of the options is not whole' % (row, i)
        c.do('out'); c.run(2500)
    print('press: ok')


def beside_ours():
    """Our large pictures lie in the zone of the layer manager: HmiMain has 17 of its 20 MB for itself and is never refused, however large its pages are; every movement has its memory. 8 MB are left there."""
    c = ready(); far = sum(c.far_used.values()) >> 10; print('   ours: %d kB there, HmiMain and ours %d kB here' % (far, c.zone_used >> 10)); assert 12000 < far <= 13824 and c.zone_used < 6500 << 10, (far, c.zone_used >> 10)
    theirs = [big(c, 1024, h) for h in (624, 512, 312, 512)] + [big(c, 512, 242)]; assert all(theirs), theirs         # 8 MB: fonts, and the pictures of a page of the car
    for a in ('in', 'fwd', 'deep', 'up', 'opt2', 'opt2b', 'back', 'out'): n = count(c, a); print('  ', a, n, end=''); assert n >= 12, (a, n)
    print('  most in use %d kB' % (c.zone_most >> 10)); assert 'no video memory' not in c.log_text() and not c.refused, c.log_text()[-500:]
    c.call(c.api['toggle']); c.full(); c.run(1500); assert not c.far_used, 'turned off, and something stays'; print('beside_ours: ok')


def twice():
    """HmiMain is refused twice while a page is painted, gets it with the third try, and in the same pass we make pictures of our own (the line of a split screen): never while we have the chip."""
    c = Split(3, cid=9017); c.pause = lambda most=60: None; c.news = lambda: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); c.do('in'); c.run(3000)
    c.do('opt1'); c.run(2500); c.state = 'menu_o'; c.call(TURN, c.desk, 0, limit=400_000_000); c.pause(120); c.focus_on(c.a); c.run(3500); at, n = c.malloc(16), []
    def paint(k):                                       # as 0x8aeec5c: out of the chip, create, into it again
        if not k.begun: return
        ctx = k.u32(k.idraw + 16); k.call(k.names['gf_draw_end'], ctx)
        for i in range(3):
            k.deny = int(i < 2); k.w32(at, 0)
            if not k.call(k.u32(0x0926115C), at, k.dev, 256, 122, 0x1420, 0, 2, limit=400_000_000): n.append(k.u32(at)); break
        if len(n) > 8: k.call(k.names['gf_surface_free'], n.pop(0))
        k.call(k.names['gf_draw_begin'], ctx)
    c.brk_at(0x8A45020, paint); c.call(TURN, c.desk, 1, limit=400_000_000); c.pause(120); c.focus_on(c.a); c.run(3500)
    assert len(n) > 3 and not c.wrong, (len(n), list(c.wrong)[:3]); print('twice: ok')


def lost():
    """A timer of a movement never comes: the CIC paints again after a while, and the movements after it are as before (0.11.7: each of them hung)."""
    c = ready(); seen, drop = [], []
    c.brk_at(0x8A729B4, lambda k: seen.append(k.arg(2)) if c.core.lo <= k.cpu.pr < c.core.hi else None)
    count(c, 'in'); tick = max(set(seen), key=seen.count); assert seen.count(tick) > 12, seen
    c.brk_at(tick, lambda k: (drop.pop(), 0)[1] if drop else None)
    drop.append(1); count(c, 'fwd', 12000); assert not drop and c.log_text().count('a movement hangs') == 1, c.log_text()[-600:]
    n = [count(c, a) for a in ('back', 'fwd', 'back')]; assert min(n) >= 12 and c.log_text().count('a movement hangs') == 1, n; print('lost: ok', n)


def once():
    """The driver refuses one call in the middle of a movement: only this one ends early (0.11.7: no movements until the look is made again)."""
    c = ready(); left = [0]; count(c, 'in')
    def refuse(name):
        old = c.hooks[(c.names[name] - c.HOOKS) >> 2][1]
        def f(k):
            if left[0] and left[1] == name and c.core.lo <= k.cpu.pr < c.core.hi:
                left[0] -= 1
                if not left[0]: return 5
            return old(k)
        c.replace(name, f)
    for name in ('gf_surface_attach_by_sid', 'gf_draw_begin', 'gf_draw_blit2', 'gf_draw_blitscaled'): refuse(name)
    for name, at in (('gf_surface_attach_by_sid', 1), ('gf_draw_begin', 5), ('gf_draw_blit2', 1), ('gf_draw_blit2', 20), ('gf_draw_blitscaled', 3)):
        c.run(300); c.ms += 10000
        left[:] = [at, name]; count(c, 'fwd'); hit = not left[0]; left[:] = [0]
        n = [count(c, a, 2500) for a in ('back', 'fwd', 'back')]; print('  ', name, at, 'refused' if hit else 'was not called so often', n); assert min(n) >= 12, (name, n)
    assert c.ours() and not any(w in c.log_text() for w in ('no movements', 'does not copy')), c.log_text()[-400:]; print('once: ok')


def held_down(c):
    """The controller is pressed on a button: its input handler (0x88eaf64) tells it, after the key itself (Car.key)."""
    c.key(1); b = [x for _, x, k, _, p, pk in c.controls(c.focused) if k == 'CHmiButton' and pk in ('CPeerL6Button', 'CPeerL6ControlButton')][0]
    c.vcall(c.u32(b + 60), 4 * 3, 8, 1, 0, c.malloc(4), limit=200_000_000); assert c.vcall(b, 248) == 1, 'not held'; c.run(120); c.full(); c.run(300)


def held():
    """A button of a page is held down: CPeerL6Button fills its row, and nothing was left of our bar but its edges and the link (car, 0.11.8). Only the controller changes. And that is whole over a map,
    on a page at 40 above one with a map at -148 (car, the left half was seen through)."""
    SCREENS['b'] = 27973; c = ready(); [c.brk_at(a, lambda k: 0) for a in (0x8974CF4, 0x89AB0B8, 0x8975234, 0x8D0DCD4)]
    for a in ('in', 'fwd'): c.do(a); c.run(3000)
    c.settle(); a = c.picture(); held_down(c); b = c.picture(); n = [red(p, 396, 269) for p in (a, b)]; print('   red at the button', n); assert n[1] > n[0] + 500, n
    same(box(b, 486, 0, W, H), box(a, 486, 0, W, H), 'held: more than the controller changes'); print('held: ok')


def held_map():
    SCREENS['b'] = 16017; c = ready(); add, call = c.add, c.call
    c.add = lambda o, kind: add(o, 4 if o == c.b and kind == 2 else kind)
    def where(at, *a, **k):
        x = call(at, *a, **k)
        if at == LAYOUT and c.focused == c.t:
            for r in c.records():
                if c.u32(r) in (c.b, c.t): c.w32(r + 80, (-148 if c.u32(r) == c.b else 40) & M)
        return x
    c.call = where
    for a in ('in', 'fwd', 'deep'): c.do(a); c.run(3000)
    c.settle(); a = c.picture(); held_down(c); b = c.picture(); alpha = [[p[4 * (y * W + x)] for x in range(60, 150, 6) for y in range(230, 310, 8)] for p in (a, b)]
    print('   least alpha at the button', [min(x) for x in alpha], 'red', [red(p, 106, 269) for p in (a, b)])
    assert min(alpha[0]) == min(alpha[1]) == 255, 'the button is seen through'; print('held_map: ok')


def heavy():
    """A page with 6 MB of pictures of its own (car information, a map): it has all of them, the look stays, and movements go on there and back. As HmiMain does it: three tries for each, and it
    loads again what it was made to forget."""
    c = Live(7); c.pause = lambda most=60: None; c.news = lambda: None; n, own, page = [0], [], c.vcall(c.b, 192)
    def look(): n[0] += 1
    def outside(k, f):                                     # of the chip, as HmiMain does it (0x8aeec5c)
        ctx, inside = k.u32(k.idraw + 16), k.begun
        if inside: k.call(k.names['gf_draw_end'], ctx)
        f()
        if inside: k.call(k.names['gf_draw_begin'], ctx)
    def forget(k): outside(k, lambda: [k.call(k.names['gf_surface_free'], own.pop()) for _ in range(len(own))] and None)
    def load():
        while len(own) < 5:
            h = big(c, 1024, 300); assert h or OLD, 'the page has no memory'
            if not h: break
            own.append(h)
    def paint(k):
        if k.r[4] == page: outside(k, load)
    c.brk_at(0x8AE22EC, forget); c.brk_at(0x8A45020, paint)
    c.look = c.shown = look; c.add(c.m, 9); c.focus_on(c.main); c.run(4000)
    for a in ('in', 'fwd', 'opt2', 'opt2b', 'back', 'out', 'in2', 'out'):
        n[0] = 0; c.do(a); c.run(2600); print('  ', a, n[0], 'pictures,', len(own), 'of the page', flush=True); assert n[0] >= 12 and c.ours(), (a, n[0], c.ours())
    assert not c.wrong and 'stock look' not in c.log_text(), list(c.wrong.items())[:3]; print('heavy: ok')


def nav(full=0):
    """The map (screen 16017, kind 4): at 80, or on all of the screen at -148. It comes and goes through our picture little by little; behind the options nothing of it is left; the strip of the options
    lies on it as a whole."""
    SCREENS['b'] = 16017; c = Live(7); c.pause = lambda most=60: None; add, call = c.add, c.call
    c.add = lambda o, kind: add(o, 4 if o == c.b and kind == 2 else kind)
    def where(at, *a, **k):                                # HmiMain puts it there itself, with desktop + 304 (GFXPOS_TBL_FULLSCREENMAP)
        x = call(at, *a, **k)
        if full and at == LAYOUT and c.focused in (c.b, c.o):
            for r in c.records():
                if c.u32(r) == c.b: c.w32(r + 80, -148 & M)
        return x
    c.call = where; c.add(c.m, 9); c.focus_on(c.main); c.run(3000); spots = [(x, y) for x in range(420, 1200, 97) for y in range(150, 470, 61)]
    def seen(p): return [p[4 * (y * W + x)] for x, y in spots]
    for a, comes in (('in', None), ('fwd', 1), ('opt2', 0), ('opt2b', 1), ('back', None), ('fwd', 1), ('out', 0)):
        c.seen.clear(); c.do(a); c.run(3000); film = [seen(p) for _, _, p in c.seen]; p = c.picture(); print('  ', a, len(film), 'pictures', flush=True)
        if comes is not None:
            for k in range(len(spots)):
                line = [f[k] for f in film]
                if a == 'fwd': top = len(line) - 1 - line[::-1].index(max(line)); assert line[:top] == sorted(line[:top]), ('to and fro', a, spots[k], line); line = line[top:]         # the piece of it beside the list goes dark first, then the menu moves
                assert all((x >= y - 2 if comes else x <= y + 2) for x, y in zip(line, line[1:])), ('not little by little', a, spots[k], line)
            assert all(v == (0 if comes else 255) for v in film[-1]), (a, film[-1]); assert sum(1 for f in film if 20 < f[-1] < 235) >= 2 or a == 'fwd', (a, [f[-1] for f in film])
        if a in ('opt2', 'out'): assert min(p[0::4]) == 255, 'something shines through'
        if a == 'opt2': assert bright(p, 200, 70, 900, 460, 150) > 4000, 'no options menu'
        if a in ('in', 'back'): assert all(p[4 * (y * W + x)] == 255 for y in range(262, 276) for x in range(1246, 1280)), 'the button of the options is cut'
    assert not c.wrong and not c.soft, list(c.wrong.items())[:3]; print('nav: ok')
def nav_full(): nav(1)


def nav_small(on=1):
    """A list with a small map at its right (screen 16030: 420 x 410 at 736,70; most lists of the navigation have one). It goes dark as a whole, the menu moves without it, and it comes as a whole
    (0.11.6 moved a cut-off piece of it with the page, and all of it jumped in at the end)."""
    SCREENS['b'] = 16030; c = Live(7); c.pause = lambda most=60: None
    if on: hides_split(c)
    else:                                                  # no split screen at all: the page stands at 330
        for at in (0x89AB4FC, 0x89AB534, 0x89AB774): c.brk_at(at, lambda k: None if k.r[4] else 0)
        c.brk_at(0x89AC904, lambda k: 0)
    c.add(c.m, 9); c.focus_on(c.main); c.run(3000); inside = [(x, y) for x in (1070, 1100, 1130, 1160, 1190) for y in range(74, 476, 40)]        # it ends at 1196 when the split screen is on and only hidden: the page stands at 40 then
    for a, comes in (('in', None), ('fwd', 1), ('opt2', 0), ('opt2b', 1), ('back', 0), ('fwd', 1), ('out', 0)):
        c.seen.clear(); c.do(a); c.run(3000); print('  ', a, len(c.seen), 'pictures', flush=True); was = None
        for ms, _, p in c.seen:
            v = [p[4 * (y * W + x)] for x, y in inside]; assert max(v) - min(v) <= 2, ('a piece of the map', a, v)
            assert min(p[4 * (y * W + x)] for y in range(0, H, 24) for x in range(0, 770, 20)) == 255, 'something else shines through'
            assert was is None or (v[0] <= was + 2 if comes else v[0] >= was - 2), ('to and fro', a, was, v[0]); was = v[0]
        if a == 'opt2': assert bright(c.picture(), 200, 70, 700, 460, 150) > 4000, 'no options menu'
        if comes is not None: assert was == (0 if comes else 255), (a, was); assert len(c.seen) >= 8 and sum(1 for _, _, p in c.seen if 20 < p[4 * (100 * W + 1100)] < 235) >= 2, (a, 'it jumps')
    assert not c.wrong and not c.soft, list(c.wrong.items())[:3]; print('nav_small: ok')
def nav_small_off(): nav_small(0)


def on_map():
    c = Split(5, cid=9020); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(3000); c.do('in'); c.run(3500); c.do('into'); c.run(3500); p = c.picture()
    a = [p[4 * (269 * W + x)] for x in (1000, 1180, 1240, 1250, 1262)]; print('   covers', a); assert a[:2] == [0, 0] and min(a[2:]) > 200, a; print('on_map: ok')


def quick():
    """A direct key (CD, RADIO, TEL ..) while another row of the main menu has the focus: the CIC goes to the row of that application and opens it at once. The button that is seen is the old one
    (car, 0.11.1: the new one with its link and its background over it, video 136e52bd)."""
    c = Live(7) if 'SPLIT' not in os.environ else Split(7, cid=int(os.environ['SPLIT'])); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); dx = -290 if 'SPLIT' in os.environ else 0
    for row, new, a in ((3, 0, 'in2'), (7, 1, 'in'), (0, 6, 'in2')):
        c.vcall(c.list, 4 * 69, row, 0); c.run(1500); old = c.picture(); c.seen.clear(); c.vcall(c.list, 4 * 69, new, 0); c.do(a); c.run(3500)
        text = lambda p: sum(p[(y * W + x) * 4 + 2] > 150 for y in range(76, 470, 3) for x in range(546 + dx, 700 + dx, 3)); full = text(old); worst = 0; n = 0
        for _, _, p in c.seen:
            if text(p) < full * .8: break
            n += 1; worst = max(worst, sum(p[(y * W + x) * 4 + k] > old[(y * W + x) * 4 + k] + 50 for y in range(60, 478, 2) for x in range(max(0, 200 + dx), 540 + dx, 2) for k in (2,)))
        print('   row %d, then %d: %d pictures with the menu, at most %d points that were not there' % (row, new, n, worst)); assert worst < 30, 'another button over the menu'
        c.do('out'); c.run(4000)
    print('quick: ok')


def blocked():
    """A window in the place of the split screen that the CIC counts and that paints nothing (it is locked: window + 64), as in the car when the split screen is turned off from the options of the main
    menu: nothing of the options may stay right of column 850 (0.9.2 to 0.11.1, video 15b5be89)."""
    c = Split(7, cid=9017); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000)
    for state, opts, back in (('menu', 'menu_opt', c.main), ('two', 'opt2', None)):
        if state == 'two': c.call(TURN, c.desk, 1, limit=400_000_000); c.do('in2'); c.run(4000); back = c.b
        c.do(opts); c.run(3000); old = c.picture(); order = type(c).order
        o = c.open_screen(9229); q = c.back_peer; w = c.window(q); c.w32(w + 24, 700); c.w32(w + 4, 1)
        for x in [q] + [r[4] for r in c.controls(o) if r[4]]: c.w32(x + 64, 1)
        def there(self=c):
            order(self); n = self.u32(self.u32(self.u32(self.window(self.bg) + 184) + 188)); nodes = []
            while n: nodes.append(n); n = self.u32(n)
            have = [self.u32(n + 8) for n in nodes]; self.w32(w + 24, 700); m = self.windows.get(self.o if state == 'two' else self.m); rest = [r for r in have if r != w]; at = rest.index(m) + 1 if m in rest else 1
            for n, r in zip(nodes, rest[:at] + [w] + rest[at:]): self.w32(n + 8, r)
        c.order = there; c.seen.clear(); c.call(TURN, c.desk, 0, limit=400_000_000); c.focus_on(back); c.state = state; c.run(1500)
        light = lambda p: sum(p[(y * W + x) * 4 + 1] > 150 and old[(y * W + x) * 4 + 1] > 150 for y in range(70, 470, 3) for x in range(860, 1200, 3)); film = [light(p) for _, _, p in c.seen]; last = film[-1]
        c.w32(w + 4, 0); del c.order; c.vcall(q, 40, 0, limit=100_000_000); c.run(3000); clean = light(c.picture()); print('   %s: %s points of the options at the right, %d when all is over' % (state, film[-6:], clean)); assert last <= clean + 8, 'the options stay at the right'
        if state == 'menu': c.state = 'menu'
    print('blocked: ok')


def fresh():
    """The split screen is turned on for the first time since the start: its window has never been painted with our look. One movement to it, and no picture of a menu without it in between."""
    c = Split(7, off=True, cid=int(os.environ.get('SPLIT', 9017))); c.pause = lambda most=60: None; c.news = lambda: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); c.do('menu_opt'); c.run(3000); c.do('turn'); c.run(3000)
    c.call(c.api['toggle'], limit=900_000_000); c.fresh = False; c.full(); c.run(6000); c.do('menu_opt'); c.run(3500); c.seen.clear(); at = c.ms; c.do('turn'); c.run(4000); end = box(c.seen[-1][2], 790, 0, 1190, H)
    L = [(t - at, sum(abs(a - b) > 12 for a, b in zip(box(p, 790, 0, 1190, H)[1::8], end[1::8]))) for t, _, p in c.seen]; there = next(t for t, n in L if n < 300); print('   there after %d ms, %d pictures' % (there, len(L)), [n for _, n in L][:24])
    assert there < 800 and all(n < 300 for t, n in L if t >= there), 'two movements'
    print('fresh: ok')


def late():
    """The answer to a key in the middle of a movement is as quick as at rest: the one that turns it round, and any right after a split screen has been turned off, before the
    CIC has hidden its window (0.10.3 waited until the CIC had finished, up to 850 ms)."""
    split = 'SPLIT' in os.environ; c = Split(5, cid=int(os.environ['SPLIT'])) if split else Live(5); c.pause = lambda most=60: None; c.add(c.m, 9); c.focus_on(c.main); c.run(4000); T = []; look = c.look; worst = []
    def see(): T.append(c.clock_ms); look()
    c.look = c.shown = see
    def key(first, ms, second):
        c.do(first); c.run(ms); T.clear(); at = c.clock_ms; c.do(second); c.run(3500); wait = next((t - at for t in T if t - at > 20), 9999)
        worst.append((round(wait), first, ms, second)); p = c.picture(); c.full(); c.run(300); same(c.picture(), p, '%s, %d ms, %s: painted once more' % (first, ms, second))
    if split:
        for ms in (300, 700, 800, 900):
            if not c.is_on(): c.do('menu_opt'); c.run(3500); c.do('turn'); c.run(6000)
            c.do('menu_opt'); c.run(3500); key('turn', ms, 'menu_opt'); c.do('menu_optb'); c.run(6000)
        c.do('menu_opt'); c.run(3500); c.do('turn'); c.run(6000)
    for before, first, second, after in (((), 'menu_opt', 'menu_optb', ()), ((), 'in', 'out', ()), (('in',), 'fwd', 'back', ('out',)), (('in', 'fwd'), 'opt2', 'opt2b', ('out',)), (('in', 'fwd'), 'back', 'fwd', ('out',))):
        for ms in (300,) if split else (120, 300, 500):
            for a in before: c.do(a); c.run(3500)
            key(first, ms, second)
            for a in after: c.do(a); c.run(3500)
    print('  the longest', sorted(worst)[-3:]); assert max(worst)[0] < 240, sorted(worst)[-6:]; print('late: ok')


def leak():
    """What is taken is given back: the same menus again and again, the look off and on, video memory lost. HmiMain's own part is what it takes with ours in it."""
    c = Live(3); lo, hi, have = c.core.lo, c.core.hi, {}; c.look = c.shown = lambda: None; c.news = lambda: None; c.pause = lambda most=60: None
    old = {n: c.hooks[(c.names[n] - c.HOOKS) >> 2][1] for n in ('malloc', '_Znwj', '_Znaj', 'calloc', 'mmap')}
    def take(n, size):
        def f(k):
            many, ours = size(k), lo <= k.cpu.pr < hi; at = old[n](k); have[at] = many, ours; return at
        c.replace(n, f)
    for n in ('malloc', '_Znwj', '_Znaj'): take(n, lambda k: k.r[4])
    take('calloc', lambda k: k.r[4] * k.r[5]); take('mmap', lambda k: k.r[5])
    for n in ('free', '_ZdlPv', '_ZdaPv'): c.replace(n, lambda k: (have.pop(k.r[4], 0), 0)[1])
    def now(): return [sum(m for m, ours in have.values() if ours == who) >> 10 for who in (True, False)] + [len(c.surf), c.zone_used >> 10, sum(map(sum, c.views.values())) >> 10]
    c.add(c.m, 9); c.focus_on(c.main); c.run(4000); seen = []
    for turn in range(4):
        for a in ('in', 'fwd', 'deep', 'up', 'opt2', 'opt2b', 'back', 'out', 'menu_opt', 'menu_optb'): c.do(a); c.run(1700)
        c.call(c.api['toggle'], limit=900_000_000); c.full(); c.run(1500); c.call(c.api['toggle'], limit=900_000_000); c.full(); c.run(5000)
        seen.append(now()); print('   round %d: ours %d kB, HmiMain %d kB, %d pictures, %d kB of video memory, %d kB of views of it' % (turn + 1, *seen[-1]), flush=True)
    a, b = seen[1], seen[3]; assert b[0] <= min(a[0] + 600, 17 << 10) and b[1] <= a[1] + 12 and b[2] <= a[2] + 1 and b[3] <= a[3] + 300 and b[4] <= a[4] + 100, seen
    print('leak: ok')


if __name__ == '__main__':
    ALL = {f.__name__: f for f in (plugin_waits, to_menu, map_to_menu, smooth, memory, room, speed, taken, leak, foreign, first, still, line, dials, rows, bars, leftover, into, cold, quick, blocked, fresh, late, ends, behind, wide, wide_bar, small_link, strip_top, clock_full, cut_short, grows, own_header, own_header_map, over_map, over_map_split, ball, beside_map, option, on_map, short, refused, heavy, nav, nav_full, nav_small, nav_small_off, lost, once, press, held, held_map, beside_ours, twice)}
    ALL[sys.argv[1]]() if sys.argv[1] in ALL else walk(int(sys.argv[1]), sys.argv[2].split(',') if len(sys.argv) > 2 else None)
