#!/usr/bin/env python3
"""Menus that come and go, and the pushed controller, with HmiMain's own CHmiDesktop, its animations and its main loop (docs/CIC_HMI.md).

  python test_move.py             in the lab container, as test_sub.py

The desktop gets a main menu of its own (screen 9001), which is not shown: the one of skin.py stands in its place, as the CIC leaves the main
menu at x 0 with full opacity. Every case runs in a process of its own.
"""
import os
import sys

from test_sub import Sub, T, H, W
from vm import s32

DESKTOP, OPEN, CLOSE, FOCUS, LAYOUT = 0x895F8FC, 0x8960B64, 0x8961C64, 0x8961E9C, 0x89640EC
STEP, RUNNING, LIST, AGAIN = 0x8AC6AEC, 0x8AC7EFC, 0x9262324, 0x91FB3BC
RADIO, SEAT, LETTERS, OPTIONS = 15002, 21188, 9163, 15223
THIRD = 24108                           # a list two levels below, of another application: the lab opens any


class Desk(Sub):
    MAIN = 1                                            # kind of the main menu in the desktop's list: 0 in the car (0x8964226), test_live.py
    def brk_at(self, a, f):
        if a not in (0x895F8FC, 0x8962F00, 0x8962F84): super().brk_at(a, f)      # the real desktop, not the lab's

    def __init__(self, off=False):
        super().__init__(files={'off': b'1\n'} if off else {})
        self.start(); self.show(); self.paint(); self.run(500); self.focus(1); self.paint(); self.run(1500)
        for a in (0x8D5C930, 0x8C78B48, 0x8CE3694, 0x8D74AA4):
            o = self.nobody(); super().brk_at(a, lambda c, o=o: o)
            if a == 0x8D5C930: self.w32(o + 336, 1)
        self.desk = self.call(DESKTOP, limit=300_000_000); self.w32(self.desk + 424, self.nobody())
        self.open, self.windows, self.top, self.hidden, self.each = [], {}, 0, 0, None
        lo, hi = self.core.lo, self.core.hi
        super().brk_at(0x8D5DF60, lambda k: None if any(lo <= v < hi for v in [k.r[i] for i in range(4, 8)] + k.words(k.r[15], 4)) else 1)     # the CIC's timers: we step
        super().brk_at(0x8AC7D28, lambda k: 1)
        super().brk_at(0x8962984, lambda k: self.top or None)
        super().brk_at(0x8AE39F0, lambda k: self.order())
        o = self.load_screen(9001); self.vcall(o, 4 * 23, 1, 0, 0, limit=200_000_000)
        self.hidden = self.window(self.vcall(o, 192)); self.enter(o, self.MAIN)

    def nobody(self):
        """An object whose virtual functions do nothing."""
        t, o = self.malloc(1024), self.malloc(8192)
        for i in range(0, 1024, 4): self.w32(t + i, self.hook('nobody+%d' % i, lambda c: 0))
        for i in range(0, 8192, 4): self.w32(o + i, 0)
        self.w32(o, t); return o

    def order(self):
        """The lab has no tree of menus, which says who is in front: the panels as they were opened, above the main menu."""
        self.w32(self.hidden + 4, 0)
        bg = self.window(self.bg); n = self.u32(self.u32(self.u32(bg + 184) + 188)); nodes = []
        while n: nodes.append(n); n = self.u32(n)
        have = [self.u32(n + 8) for n in nodes]; ours = [w for w in list(self.windows.values())[::-1] if w in have and self.u32(w + 4)]
        for n, q in zip(nodes, ours + [q for q in have if q not in ours]): self.w32(n + 8, q)

    def row(self, o): return ([x for _, x, k, _, p, pk in self.controls(o) if k in ('CHmiList', 'CHmiButton') and pk != 'CPeerL6Separator'] + [o])[0]

    def moves(self, most=99):
        """The CIC's steps of 50 ms until nothing moves, or that many of them, with the main loop in between."""
        n = 0
        while s32(self.call(RUNNING, self.u32(LIST))):
            if n == most: return
            n += 1; assert n < 40, 'the movement has no end'
            s, p = self.cpu.steps, self.passes; self.log.clear()
            self.call(STEP, limit=400_000_000); self.paint(); a = self.cpu.steps - s
            self.run(50)
            if self.each: self.each(n, a, self.cpu.steps - s - a, self.log)
        for _ in range(4):
            if self.u32(AGAIN): self.call(STEP, limit=400_000_000)
        self.run(400)

    def enter(self, o, kind):
        node = self.call(0x8969CB0, self.desk + 32); it = self.malloc(8); self.w32(it, node)
        self.top = self.call(0x8969CC0, self.desk + 32, it) if self.open else 0
        self.top = self.u32(self.top) and self.top - 8 if self.top else 0
        self.call(OPEN, self.desk, o, kind, limit=200_000_000); self.call(FOCUS, self.desk, self.row(o), 0, limit=200_000_000)
        self.call(LAYOUT, self.desk, limit=400_000_000)
        self.open.append(o)
        if kind > 1:
            for _, x, k, i, p, _ in self.controls(o):
                if p: self.vcall(p, 40, 1); self.vcall(p, 72, 0)
            self.windows[o] = self.window(self.vcall(o, 192))
        self.moves()

    def go(self, cid): self.enter(self.open_screen(cid), 2)

    def leave(self):
        o = self.open.pop()
        self.call(CLOSE, self.desk, o, limit=200_000_000); self.call(FOCUS, self.desk, self.row(self.open[-1]), 0, limit=200_000_000)
        self.call(LAYOUT, self.desk, limit=400_000_000); self.moves(); del self.windows[o]

    def options(self, cid=OPTIONS):
        """The options menu of the first list, at the right edge; HmiMain asks a container whether it has the focus (0x88f4ecc), and the lab has no tree for it."""
        self.focused = self.open[-1]
        self.brk_at(0x88F4ECC, lambda k: int(k.r[4] == self.focused) if k.r[4] in self.windows or k.r[4] in self.open else None)
        o = self.open_screen(cid); self.top = 0; self.windows[o] = self.window(self.vcall(o, 192))
        self.call(OPEN, self.desk, o, 9, limit=200_000_000); self.call(LAYOUT, self.desk, limit=400_000_000)
        for _, x, k, i, p, _ in self.controls(o):
            if p: self.vcall(p, 40, 1); self.vcall(p, 72, 0)
        self.windows[o] = self.window(self.vcall(o, 192)); self.moves(); return o

    def turn_to(self, o, most=99):
        """The focus goes to this menu."""
        self.focused = o; self.call(FOCUS, self.desk, self.row(o), 0, limit=60_000_000); self.call(LAYOUT, self.desk, limit=100_000_000); self.moves(most)

    def places(self): return [s32(self.u32(w + 24)) for w in self.windows.values()]

    def panel(self): return self.vcall(self.open[-1], 192) - 36

    def event(self, code, value): self.vcall(self.panel(), 4 * 41, code, value, limit=200_000_000); self.moves()


def same(a, b, what, most=0):
    n = sum(a[i:i + 4] != b[i:i + 4] for i in range(0, len(a), 4)) if a != b else 0
    if n > most and len(a) == W * H * 4: T.save('/out/is.png', a); T.save('/out/want.png', b)
    assert n <= most, '%s: %d pixels differ' % (what, n)


def quiet(c, what):
    c.run(6000); n = c.passes; s = c.cpu.steps; c.run(3000)           # first the pictures of the rows beside, made while nothing happens
    assert c.passes == n and c.cpu.steps - s < 200000, '%s: something goes on at rest, %d passes' % (what, c.passes - n)


def film(c, seen):
    def each(n, cic, ours, log):
        seen.append((sum(x[0] == 'scaled' for x in log), cic, ours, c.picture()))
        assert not any(x[0] == 'soft' for x in log), 'a copy the chip cannot do'
    c.each = each


def way(c):
    """Down two lists of two applications and back; work and new pictures of HmiMain for each step."""
    out = []
    for f in (lambda: c.go(RADIO), lambda: c.go(SEAT), c.leave, c.leave):
        made, refused, steps = c.made, c.refused, c.cpu.steps
        f(); out.append((c.made - made, c.refused - refused, (c.cpu.steps - steps) // 1000000))
    return out


def case_memory():
    """All pictures fit into HmiMain's 20 MB with room for its own, and nothing is told to the chip that libgf refuses."""
    c = Desk(); w = way(c)
    assert not c.refused, 'no video memory: %s' % w
    ours = [int(x.split('made: ')[1].split()[0]) for x in c.log_text().splitlines() if x.startswith('made: ')]
    assert ours and ours[0] <= 16000, 'ours: %s kB' % ours
    print('   ours %s kB, most in use %d kB of 20480' % (ours, c.zone_most >> 10))
    assert c.zone_most <= 19000 << 10, '%d kB in use' % (c.zone_most >> 10)
    assert not c.wrong, 'libgf refuses: %s' % list(c.wrong.items())[:3]


def little(size):
    """HmiMain needs more than we leave: it gets ours, step by step, and does not load its pictures for ever. Ours go when it is turned off."""
    import gfx
    gfx.Lab.ZONE = size << 20
    c = Desk(); w = way(c); w2 = way(c)
    print('   %d MB: (new pictures, refused, M instructions) %s, again %s' % (size, w, w2))
    assert all(r <= 40 for _, r, _ in w), '%d MB: %s' % (size, w)            # each movement makes room for itself
    assert all(r <= 40 for _, r, _ in w2) and max(m for _, _, m in w2) < 150, '%d MB, again: %s' % (size, w2)       # ours are tried once more after 10 s, then after 20, 40 ..; three times three: page, texts, all
    assert not c.wrong, '%d MB, libgf refuses: %s' % (size, list(c.wrong.items())[:3])


def case_15_MB(): little(15)
def case_14_MB(): little(14)
def case_8_MB(): little(8)


def case_off_frees():
    c = Desk(); c.go(RADIO); before, far = c.zone_used, sum(c.far_used.values())
    c.call(c.api['toggle']); c.full(); c.run(1000)
    assert before - c.zone_used + far > 13 << 20 and not c.far_used, 'turned off, %d kB of ours stay' % (c.zone_used >> 10)
    c.full(); c.full(); assert not c.wrong, 'libgf refuses: %s' % list(c.wrong.items())[:3]


def case_turned_on_later():
    """As in the car: it starts turned off, goes on in the page of Settings, and off and on again; nothing is lost or left behind."""
    c = Desk(True); way(c); most = []
    assert 'made: ' not in c.log_text(), 'pictures made while it is off'
    for k in range(3):
        n = c.log_text().count('made: ')
        c.call(c.api['toggle']); c.full(); c.run(1500); w = way(c); c.run(1500)
        assert c.log_text().count('made: ') == n + 1, 'not made: %s' % c.log_text()[-300:]
        most.append(c.zone_used); assert not any(r for _, r, _ in w), w
        c.call(c.api['toggle']); c.full(); c.run(1500); way(c); most.append(c.zone_used)
    print('   in use, on and off by turns: %s kB, most %d' % ([m >> 10 for m in most], c.zone_most >> 10))
    assert most[2] == most[4] <= most[0] and len(set(most[1::2])) == 1 and most[1] < 9 << 20, most          # the first time HmiMain has pictures of its own left from before
    assert not c.wrong, 'libgf refuses: %s' % list(c.wrong.items())[:3]


def box(p, x1, y1, x2, y2): return b''.join(p[(y * W + x1) * 4:(y * W + x2) * 4] for y in range(y1, y2))


def texts(p): return sum(min(q[i:i + 3]) > 90 for q in (box(p, 80, 100, 330, 440),) for i in range(0, len(q), 4))


def case_push():
    """The controller pushed in four directions, and let go."""
    c = Desk(); c.go(RADIO); c.run(1500); c.full(); c.full(); rest = c.picture(); seen = []; pushed = set()
    for code in range(4):
        seen.clear(); film(c, seen); c.event(code, 1); down = c.picture(); c.event(code, 0)
        same(c.picture(), rest, 'let go'); pushed.add(down)
        d = [i for i in range(0, len(rest), 4) if rest[i:i + 4] != down[i:i + 4]]; xs, ys = [i // 4 % W for i in d], [i // 4 // W for i in d]
        assert len(d) > 5000 and min(xs) >= 320 and max(xs) < 472 and min(ys) >= 197 and max(ys) < 341, (code, len(d), min(xs), max(xs), min(ys), max(ys))
    assert len(pushed) == 4
    quiet(c, 'after it')


def case_letters():
    """From a list to the wheel of letters and back."""
    c = Desk(); c.go(RADIO); c.run(1500); c.full(); c.full(); first = c.picture(); seen = []; film(c, seen)
    c.go(LETTERS); assert max(x[0] for x in seen) > 30, 'the page does not tilt'
    for n, x in enumerate(seen): T.save('/out/t/in%02d.png' % n, x[3])
    print('   in: %d steps, the longest %.1f M' % (len(seen), max(x[1] for x in seen) / 1e6))
    quiet(c, 'letters'); p = c.picture(); c.sub_full(); same(c.picture(), p, 'letters painted again')
    seen.clear(); c.leave()
    for n, x in enumerate(seen): T.save('/out/t/out%02d.png' % n, x[3])
    quiet(c, 'back'); c.full(); c.full(); same(c.picture(), first, 'the list again', 60000)          # the lab gives the list no focus back: no bar, no scroll bar, the small button


def options(still=False):
    """List and options menu at rest: the lab, both menus, and the pictures with the focus here and there."""
    c = Desk()
    if still: c.no_scaling = True
    c.go(RADIO); lst = c.open[-1]; o = c.options(); assert c.places() == [330, 1190]
    quiet(c, 'list'); c.turn_to(o); c.turn_to(lst); closed = rest(c, [330, 1190], 'list')          # once there and back: after it the lab shows no scroll bar, with the stock look too
    return c, lst, o, closed


def near(p, q, what, step=2):
    """The same but for the rounding of the chip: a glow blended in another order is one step off."""
    if p == q: return
    bad = [i for i in range(0, len(p), 4) if p[i:i + 4] != q[i:i + 4] and max(abs(a - b) for a, b in zip(p[i:i + 4], q[i:i + 4])) > step]
    assert not bad, '%s: %d pixels differ, the first at %d, %d' % (what, len(bad), bad[0] // 4 % W, bad[0] // 4 // W)


def rest(c, places, what):
    """At its end, and it is one: the CIC's places, and what is painted again looks the same."""
    assert c.places() == places, (what, c.places())
    quiet(c, what); p = c.picture(); c.full(); near(c.picture(), p, what + ', painted again'); c.full(); near(c.picture(), p, what + ', the other buffer'); return p


def case_options():
    """The options menu comes, with the list behind it, and goes, twice; the pictures at rest are the ones before."""
    c, lst, o, closed = options(); seen = []; film(c, seen); opened = None
    for i in range(2):
        seen.clear(); c.turn_to(o); assert sum(x[0] > 30 for x in seen) > 5, 'the list does not tilt: %s' % [x[0] for x in seen]
        p = rest(c, [290, 330], 'open'); opened = opened or p; same(p, opened, 'open, once more')
        seen.clear(); c.turn_to(lst); assert any(x[0] for x in seen), 'the list does not come back'
        same(rest(c, [330, 1190], 'closed'), closed, 'closed, as before', 0)


def turn(steps):
    c, lst, o, closed = options(); c.turn_to(o); opened = rest(c, [290, 330], 'open'); c.turn_to(lst)
    for n in steps:
        c.turn_to(o, n); c.turn_to(lst); same(rest(c, [330, 1190], 'back after %d' % n), closed, 'back after %d steps' % n)
        c.turn_to(o); c.turn_to(lst, n); c.turn_to(o); same(rest(c, [290, 330], 'open after %d' % n), opened, 'open after %d steps' % n)
        c.turn_to(lst)


def case_options_turn():
    """The focus goes back while the menu still moves, at any time."""
    turn((1, 7, 13))
def case_options_turn_2(): turn((4, 10))


def case_options_still():
    """A chip that does not scale (the car's does): parts with alpha cannot be copied, so all is the CIC's own look, and it moves as the CIC does it."""
    c, lst, o, closed = options(True); c.turn_to(o); assert 'stock menu from now on: the chip does not copy' in c.log_text(), c.log_text()[-300:]
    opened = rest(c, [290, 330], 'open'); c.turn_to(lst); shut = rest(c, [330, 1190], 'closed'); c.turn_to(o); same(rest(c, [290, 330], 'open'), opened, 'open, once more')
    c.turn_to(lst); same(rest(c, [330, 1190], 'closed'), shut, 'closed, once more')


def case_options_split():
    """With a split screen the lists stand at 40 and an open options menu, too (0x89ab5cc says so): the menu moves with the CIC, and it ends."""
    c = Desk(); c.brk_at(0x89AB5CC, lambda k: 1); c.go(RADIO); lst = c.open[-1]; o = c.options(); assert c.places()[0] == 40
    c.turn_to(o); opened = rest(c, [20, 40], 'open'); c.turn_to(lst); closed = rest(c, [40, 1190], 'closed')
    c.turn_to(o); same(rest(c, [20, 40], 'open'), opened, 'open, once more'); c.turn_to(lst); same(rest(c, [40, 1190], 'closed'), closed, 'closed, once more')


def compare(what, way, step):
    """A movement of ours is not tied to the CIC's steps of 50 ms: the copies of all of it count, and no step may have more than so many times the stock ones."""
    r, w = os.pipe(); pid = os.fork()
    if not pid: s, t = way(True); os.write(w, ('%d %d %d %d' % (t, max(x[0] for x in s), max(x[1] for x in s), sum(x[1] for x in s))).encode()); os._exit(0)
    stock = [int(v) for v in os.read(r, 100).split()]; os.waitpid(pid, 0)
    s, t = way(False); ours = [t, max(x[0] for x in s), max(x[1] for x in s), sum(x[1] for x in s)]
    print('   %s: %.0f M instructions, stock %.0f M; the longest step %.1f M, stock %.1f M; copies in a step %d, stock %d; in all %d, stock %d'
          % ((what,) + tuple(v / 1e6 for v in (ours[0], stock[0], ours[1], stock[1])) + (ours[2], stock[2], ours[3], stock[3])))
    assert ours[3] <= stock[3] * 1.05 and ours[2] <= stock[2] * step, 'more copies than the stock one'
    return ours, stock


def case_options_cost():
    """The options menu there and back. Its bar and its small button are made once; the way back has more pictures than the stock one."""
    def way(off):
        c = Desk(off); s = []; c.go(RADIO); lst = c.open[-1]; o = c.options(); c.run(1500)
        c.each = lambda n, a, b, log: s.append((a + b, len(log))); total = c.cpu.steps
        c.turn_to(o); c.run(1500); c.turn_to(lst); return s, c.cpu.steps - total
    ours, stock = compare('options, there and back', way, 2.0)
    assert ours[0] <= stock[0] * 2 and ours[1] <= stock[1] * 2.5, 'more work than it was'


def case_cost():
    """All of the way in and out, twice, against the stock CIC."""
    def way(off):
        c = Desk(off); s = []; c.each = lambda n, a, b, log: s.append((a + b, len(log))); total = c.cpu.steps
        c.go(RADIO); c.go(SEAT); c.leave(); c.leave(); return s, c.cpu.steps - total
    ours, stock = compare('in and out twice', way, 2.0)       # three pictures of ours in the time of one step
    assert ours[0] <= stock[0] * 1.15 and ours[1] <= stock[1] * 1.5, 'more work than the stock one'      # a menu that opens for the first time is painted once more, so that nobody waits for it


def run(name):
    import traceback
    try: globals()[name](); return name, None
    except BaseException: return name, traceback.format_exc()


if __name__ == '__main__':
    from vm import library
    library(); T.frames(); bad = 0
    names = ['case_' + a for a in sys.argv[1:]] or [n for n in globals() if n.startswith('case_')]
    import concurrent.futures as cf
    with cf.ProcessPoolExecutor(6, max_tasks_per_child=1) as pool:                        # its processes may fork
        for name, err in pool.map(run, names):
            print('FAIL' if err else 'ok  ', name[5:].replace('_', ' '), '\n' + err[-1200:] if err else '', flush=True); bad += bool(err)
    print('ALL PASSED (%d)' % len(names) if not bad else '%d FAILED' % bad)
    sys.exit(bool(bad))
