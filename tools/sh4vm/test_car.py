#!/usr/bin/env python3
"""The menus as they stand in the car (seen on its video, 2026-12-23): the first list of an application is a container of type 1 at x 0 and stays there,
the next one waits at 630 until it has the focus, the options menu at 1190. Entering an application closes the main menu's record: its window gets the
opacity by event 7. Every movement is a film: no picture of it may lose what the one before had, and at its end a whole paint changes nothing."""
import re
import math
from test_move import *

FRONT = 104                                             # word in a container's window: it is in front


class Car(Desk):
    def __init__(self, off=False):
        super().__init__(off)
        self.app = 11; self.main = self.open[0]; self.focused = 0; self.later = []; self.film = []; self.main_window = self.vcall(self.main, 192)
        super().brk_at(0x8A4E99C, self.main_event)
        super().brk_at(0x88F4ECC, lambda k: int(k.r[4] == self.focused) if k.r[4] in self.windows or k.r[4] == self.main else None)
        self.each = lambda *x: self.film.append(self.picture())

    def __getattr__(self, n):                           # opened when it is needed first, as the CIC does
        if n not in ('a', 'b', 'o'): raise AttributeError(n)
        self.__dict__[n] = v = self.open_screen(dict(a=RADIO, b=SEAT, o=OPTIONS)[n]); return v

    def key(self, down, code=8):
        """As CMainMenuECController::onErgoCommanderPush fills it (0x82461d8); the list with the focus gets it (its input handler, slot 3), and then it is gone
        (0x8905360: slot 9, delete) and its memory is somebody else's."""
        e = self.call(0x82461A8, 0); self.w32(e + 24, code); self.w32(e + 28, self.u32(e + 28) & ~255 | down)
        self.brk_at(0x8998418, lambda k: 0)              # what the row does, when it is let go: not here
        row = [x for _, x, k, _, p, pk in self.controls(self.focused or self.main) if k in ('CHmiList', 'CHmiButton', 'CHmiGauge') and pk != 'CPeerL6Separator'][0]
        self.vcall(self.u32(row + 60), 4 * 3, code, down, 0, self.malloc(4), limit=200_000_000)
        self.vcall(e, 4 * 9); self.put(e, b'\x5a' * 40)
        self.run(120)              # the CIC paints all of the screen once in 100 ms at most

    def main_event(self, k):
        if k.r[4] == self.main_window and k.r[5] in (7, 8): self.later.append((k.r[5], k.r[6]))

    def paint(self):
        while getattr(self, 'later', []): self.vcall(self.bg, 92, *self.later.pop(0), limit=100_000_000)
        super().paint()

    def records(self):
        out, it = [], self.malloc(8); self.w32(it, self.call(0x8969CB0, self.desk + 32))
        while self.u32(it) and len(out) < 12: out.append(self.call(0x8969CC0, self.desk + 32, it))
        return out

    def add(self, o, kind):
        """kind 1 first list, 2 the next ones, 9 options: these stay above all lists."""
        R = [r for r in self.records() if kind == 9 or self.u32(r + 4) != 9]; self.top = R[0] - 8 if R else 0
        self.call(OPEN, self.desk, o, kind, limit=200_000_000); self.open.append(o)
        for _, _, _, _, p, _ in self.controls(o):
            if p: self.vcall(p, 40, 1); self.vcall(p, 72, 0)
        self.w32(self.vcall(o, 192) + FRONT, 0); self.windows[o] = self.window(self.vcall(o, 192))

    def lists_front(self, o, yes):
        """Event 8 of a panel does it for all lists in it (0x8a4640c, 0x8a46450: virtual 13); the lab's panels do not know them. Without it: 0x646464."""
        for _, _, k, _, p, _ in self.controls(o):
            if p and k != 'CHmiContainer': self.vcall(p, 52, yes)

    def focus_on(self, o):
        self.film.clear()
        for q in self.open:
            if q in self.windows and q != self.main: self.w32(self.vcall(q, 192) + FRONT, int(q == o))
            if q in self.windows and q != self.main: self.lists_front(q, int(q == o))
        self.focused = o; self.call(FOCUS, self.desk, self.row(o), 0, limit=200_000_000); self.call(LAYOUT, self.desk, limit=400_000_000); self.moves()

    def switch(self, app, *lists):
        for r in self.records():
            if self.u32(r + 16) != app: self.w32(r + 60, 1)
        self.w32(self.desk + 24, app); self.app = app; old, self.open = self.open, []
        for o, kind in lists: self.add(o, kind)
        for r in self.records():
            if self.u32(r + 16) == app: self.w32(r + 60, 0); self.w32(r + 64, 0); self.w32(r + 56, 1)
        self.focus_on(lists[0][0])
        for o in old:
            if o not in self.open: self.windows.pop(o, None)

    def enter_app(self): self.switch(2, (self.a, 1), (self.b, 2), (self.o, 9))
    def to_menu(self): self.switch(11, (self.main, self.MAIN))


def bright(p, x1, y1, x2, y2, least=90): q = box(p, x1, y1, x2, y2); return sum(min(q[i + 1:i + 4]) > least for i in range(0, len(q), 4))
def rest(c, what, step=2):
    c.run(1500); quiet(c, what); p = c.picture()
    for n in ('painted again', 'the other buffer'): c.full(); near(c.picture(), p, '%s, %s' % (what, n), step)
    return p
FIRST_LIST = (66, 100, 396, 440)                        # texts of the first list; in front or tilted
def never_less(film, area, what, share=0.4):
    """From its first picture on it never goes for one. The texts of a menu without the focus are grey, 100 of 252."""
    n = [bright(p, *area, 45) for p in film]; most = 0
    for i, v in enumerate(n):
        assert v >= most * share, '%s: picture %d of %d has lost it: %s' % (what, i, len(n), n)
        most = max(most, v)
    assert most > 300, (what, n)


def case_enter():
    c = Car(); c.enter_app()
    tail = c.film[12:]; never_less(tail, FIRST_LIST, 'the first list comes'); rest(c, 'two lists')
    c.to_menu(); lists = [bright(p, 540, 80, 900, 470) for p in c.film]; k = lists.index(min(lists)); assert lists[-1] > 3000 and lists[k] < 300 and lists[k:] == sorted(lists[k:]), lists       # one goes, then the other comes
    rest(c, 'main menu again')


def case_next_list():
    c = Car(); c.enter_app(); rest(c, 'two lists')
    c.focus_on(c.b); never_less(c.film, (66, 100, 330, 440), 'the first list gets tilted'); p = rest(c, 'the next list')
    never_less(c.film, (400, 10, 640, 50), 'title that comes', 0.0)
    c.focus_on(c.a); never_less(c.film, (66, 100, 330, 440), 'the first list comes back'); rest(c, 'the first list')


def case_title_icons():
    """title2d has its icon in every state; the CIC with the focus only."""
    c = Car(); c.enter_app(); p = rest(c, 'two lists')
    assert bright(p, 694, 8, 734, 46) > 150, 'no icon beside the title that waits'
    c.focus_on(c.b); assert all(bright(q, 60, 0, 120, 80, 60) > 100 for q in c.film), 'the icon of the tilted list'
    p = rest(c, 'the next list'); assert bright(p, 70, 40, 116, 84, 60) > 60, 'no icon beside the tilted title'


def case_options():
    """The options menu waits as optionentrytable3d, with OPT, in front or not of whoever has the focus; it comes and goes."""
    c = Car(); c.enter_app(); opt = lambda p: [min(v) > 90 for q in (box(p, 1238, 240, 1278, 294),) for v in (q[i:i + 3] for i in range(0, len(q), 4))]; strip = opt(rest(c, 'two lists')); assert 150 < sum(strip) < 900, sum(strip)
    c.focus_on(c.b); now = opt(rest(c, 'the next list')); assert sum(a != b for a, b in zip(now, strip)) < 12, 'OPT'
    c.focus_on(c.o); never_less(c.film, (66, 100, 330, 440), 'options come'); rest(c, 'options')
    c.focus_on(c.b); never_less(c.film, (66, 100, 330, 440), 'options go'); rest(c, 'options gone')


def case_options_on_menu():
    """The options menu over the main menu: that one goes behind it as a list does (mainmenutable3d 0x100D -> 0x1004): its large controller shrinks before the options are there, and
    grows again when they have gone; then the main menu is as it was."""
    c = Car(); menu = rest(c, 'main menu'); c.add(c.o, 9); c.focus_on(c.main); waits = rest(c, 'with options'); same(box(menu, 0, 0, 1180, H), box(waits, 0, 0, 1180, H), 'main menu beside options')
    text = lambda q: sum(q[(y * W + x) * 4 + 2] > 60 for y in range(70, 470, 3) for x in range(540, 700, 3))
    c.film.clear(); c.focus_on(c.o); rest(c, 'options'); size = [controller(q) for q in c.film]; k = next(i for i, n in enumerate(size) if n < 44)
    assert size[0] >= 66 and size[1] >= 62 and size[:k + 1] == sorted(size[:k + 1], reverse=True) and text(c.film[k]) > text(waits) / 4, ('it does not shrink before the options are there', size)
    c.film.clear(); c.focus_on(c.main); film = list(c.film); near(rest(c, 'main menu again'), waits, 'main menu again')
    size = [controller(q) for q in film]; k = size.index(min(size)); assert size[k:] == sorted(size[k:]) and size[-1] >= 66 and any(46 < n < 64 for n in size[k:]), ('it does not grow', size)


def controller(p, x=396):
    """How large the controller at x is seen: its rim is the last bright circle round the middle."""
    def light(r): return sum(max(p[((269 + round(r * math.sin(a / 20))) * W + x + round(r * math.cos(a / 20))) * 4 + k] for k in (1, 2, 3)) for a in range(126)) / 126
    return max((r for r in range(24, 76, 2) if light(r) > 60), default=0)


def case_controller_goes():
    """An application opens: the controller of the main menu shrinks from its own size, and nothing changes beside it until the texts go."""
    c = Car(); menu = rest(c, 'main menu'); c.film.clear(); c.enter_app(); size = [controller(q) for q in c.film]; k = next(i for i, n in enumerate(size) if n < 44)
    assert size[1] >= 62 and size[:k + 1] == sorted(size[:k + 1], reverse=True), size
    for i, q in enumerate(c.film[:k]): near(box(q, 456, 326, 760, H), box(menu, 456, 326, 760, H), 'beside the controller, picture %d' % i, 14 if i else 0)         # HoleBig 1 -> 0: its mould is a little lighter than the panel


def case_plugin_menu():
    """CPeerL6ToolTUIBackground, the menus of plugins (peer 5023): exactly as any other list. Not real: the object is that of a usual list, so the CIC's own four pictures are left out."""
    c = Car(); c.enter_app(); c.focus_on(c.b); p = rest(c, 'the next list'); table = c.u32(c.vcall(c.b, 192)); c.w32(table + 36, c.u32(0x091F9250 + 4 * 72))
    c.brk_at(0x8AB11BA, lambda k: (k.cpu.__setattr__('pc', 0x8AB125C), None)[1]); near(rest(c, 'as a plugin'), p, 'a plugin\'s menu'); c.focus_on(c.a); rest(c, 'back'); c.focus_on(c.b); near(rest(c, 'again'), p, 'a plugin\'s menu after a movement')


def case_options_on_first():
    """The options menu over the first list alone: that one gets tilted, and comes back."""
    c = Car(); c.switch(2, (c.a, 1), (c.o, 9)); flat = rest(c, 'one list'); c.film.clear(); c.focus_on(c.o); p = rest(c, 'options')
    assert box(p, 80, 100, 320, 440) != box(flat, 80, 100, 320, 440), 'it does not tilt'
    c.focus_on(c.a); near(rest(c, 'one list again'), flat, 'one list again')


def red(p, x, y): return sum(p[i + 3] > 150 and p[i + 2] < 110 and p[i + 1] < 110 for i in ((yy * W + xx) * 4 for yy in range(y - 80, y + 80) for xx in range(max(0, x - 80), x + 80)))


def case_pressed():
    """controller3d, signals 9 and 10: the rim is red while the controller is held down, in every menu; another key does nothing."""
    c = Car()
    def press(what, x):
        a = rest(c, what); n = red(a, x, 269); c.key(1, 4); near(c.picture(), a, what + ': another key'); s = c.cpu.steps
        c.key(1); b = c.picture(); m = (c.cpu.steps - s) / 1e6; assert red(b, x, 269) > n + 500, '%s: %d red pixels, %d before' % (what, red(b, x, 269), n)
        same(box(b, x + 90, 0, W, H), box(a, x + 90, 0, W, H), what + ': more than the controller changes'); c.run(400); near(c.picture(), b, what + ': held'); c.key(0); near(c.picture(), a, what + ': let go'); print('   pressed, %s: %.1f M' % (what, m)); assert m < 12
    press('main menu', 396); c.enter_app(); press('first list', 66); c.focus_on(c.b); press('next list', 396); c.focus_on(c.o); press('options', 396)


def case_tilted_left():
    """The controller held to the left: from x 327 on, 3 pixels out of the window of its list, which cut them off (the owner, 2026-12-25). Then all is as before."""
    c = Car(); c.enter_app(); c.focus_on(c.b); before = rest(c, 'the next list'); o = c.vcall(c.b, 192) - 36; arrows = c.u32(o + 2696)
    c.w32(o + 2696, arrows & ~(15 << 20) | 1 << 20); c.w32(o + 2688, 10); c.full(); c.run(400); p = c.picture()
    lit = [max(p[4 * (y * W + x) + 3] for y in range(230, 310)) for x in (325, 327, 328, 329, 330)]; assert lit[0] < 60 and min(lit[2:]) > 150, lit
    c.w32(o + 2696, arrows); c.w32(o + 2688, 0); c.full(); c.run(600); near(rest(c, 'let go again'), before, 'let go again', 2)


def case_grey():
    """FadeValue: the texts of a menu without the focus are COLOR_STATE_DEFAULT 100, title and icon, too; with it they are 252 again."""
    c = Car(); c.enter_app(); p = rest(c, 'two lists')
    def top(p, *area): q = box(p, *area); return max(min(q[i + 1:i + 4]) for i in range(0, len(q), 4))
    print('  ', top(p, 100, 100, 330, 440), top(p, 1015, 255, 1200, 283), top(p, 750, 10, 960, 50))
    assert top(p, 100, 100, 330, 440) > 240 and 90 < top(p, 1015, 255, 1200, 283) < 125 and top(p, 750, 10, 960, 50) < 115, 'the first list has the focus'
    c.film.clear(); c.focus_on(c.b); film = [top(p, 200, 130, 300, 190) for p in c.film]; p = rest(c, 'the next list'); print('   the first list gets grey:', film)
    assert 60 < top(p, 100, 130, 300, 440) < 112 and top(p, 100, 40, 200, 90) < 112, 'the first list is not grey: %d' % top(p, 100, 130, 300, 440)
    assert sum(a > b + 4 for a, b in zip(film, film[1:])) >= 2, 'at once: %s' % film
    c.focus_on(c.a); p = rest(c, 'back'); assert top(p, 100, 100, 330, 440) > 240 and top(p, 750, 10, 960, 50) < 115, 'the first list stays grey'


def case_deeper():
    c = Car(); c.enter_app(); c.focus_on(c.b); rest(c, 'the next list')
    t = c.open_screen(THIRD); c.film.clear(); c.add(t, 2); c.focus_on(t); never_less(c.film, (66, 100, 300, 440), 'a third list'); rest(c, 'three lists')
    c.call(CLOSE, c.desk, t, limit=200_000_000); c.open.remove(t); c.windows.pop(t); c.focus_on(c.b)
    never_less(c.film, (66, 100, 300, 440), 'the third list goes'); rest(c, 'two again')


def case_no_scaling():
    """A chip that does not scale: nothing tilts, and nothing is left behind."""
    c = Car(); c.no_scaling = True; c.enter_app(); rest(c, 'two lists', 4); c.focus_on(c.b); rest(c, 'the next list', 4); c.focus_on(c.o); rest(c, 'options', 4)
    c.focus_on(c.b); rest(c, 'options gone', 4); c.focus_on(c.a); rest(c, 'the first list', 4); c.to_menu(); rest(c, 'main menu', 4)


def case_twice():
    """All of the way again: at every place it is the picture of the first time."""
    c = Car(); first = []
    for n in range(2):
        now = []
        for what, f in (('two lists', c.enter_app), ('the next list', lambda: c.focus_on(c.b)), ('options', lambda: c.focus_on(c.o)), ('options gone', lambda: c.focus_on(c.b)),
                        ('the first list', lambda: c.focus_on(c.a)), ('main menu', c.to_menu)): f(); now.append((what, rest(c, what)))
        for (what, p), (_, q) in zip(first, now): near(p, q, what + ', the second time')
        first = first or now


def case_nothing_for_ever():
    """Lists of two applications on one screen: nothing is made or painted again when nothing changes."""
    c = Car(); c.enter_app(); c.run(2500); n, s = c.passes, c.cpu.steps; c.run(2000)
    assert c.passes - n <= 2, 'painted %d times at rest' % (c.passes - n)
    c.sub_whole = [c.full() for _ in range(2)]; s = c.cpu.steps; c.full(); m = (c.cpu.steps - s) / 1e6
    assert m < 25, 'a whole paint takes %.0f M instructions: something is made every time' % m


def case_bar_colour():
    """Clock and source are COLOR_TEXT_STATUSBAR_WHITE (172), whatever the colour of the application."""
    c = Car(); obj = c.add_bar(); c.paint(); c.run(1500)
    for v in (0xFFB0BCC0, 0xFFCCB484, 0xFF7CD09C, 0xFF80B0DC):
        for off in (2440, 2584, 2728, 2872):
            for k in range(20, 36, 4): c.w32(obj + off + k, v)
        c.log.clear(); c.call(0x8AC5358, c.bar, 0); c.paint(); seen = {e[5] for e in c.log if e[0] == 'rect' and e[1] >= 750 and e[2] < 60}
        assert seen == {'0xffacacac'}, (hex(v), seen)


def split(sid, x):
    """With a split screen there is no clock: no back for one either, on no list."""
    c = Sub(); c.start(); c.show(); c.paint(); c.run(500); c.focus(1); c.paint(); c.run(1500)
    c.sub(RADIO, 0, x); c.paint(); c.run(500); c.split(sid, (0 if x == 0 else 2) + (sid != 9020)); c.paint(); c.run(500); c.full(); c.full()
    p = c.picture(); n = bright(p, 540, 0, 690, 60, 60); assert n < 20, 'the back of a clock: %d' % n
def case_split_map(): split(9020, 40)
def case_split_first(): split(9020, 0)
def case_split_computer(): split(9017, 40)


def run(name):
    import traceback
    try: globals()[name](); return name, None
    except BaseException: return name, traceback.format_exc()


def case_parking():
    """The page of the parking aid with the rear camera (22102): the large zone behind the car, and both zones of the small car at the right. The rear one was missing there: our mask hid it."""
    c = Car(); c.brk_at(0x8A544D2, lambda k: k.r.__setitem__(0, 1))                   # as coded in the owner's car: there is a camera
    for n in ('__udivsi3_i4', '__sdivsi3_i4'):                                          # its gauges have no range yet
        old = c.hooks[(c.names[n] - c.HOOKS) >> 2][1]; c.replace(n, lambda k, old=old: old(k) if k.r[5] else setattr(k.cpu, 'fpul', 0))
    page = {k: p for _, _, _, k, p, _ in c.controls(c.open_screen(22102))}
    for k, p in page.items():
        if k not in (22102, 22104, 22106, 22126, 22127, 22128, 22130, 22131): c.vcall(p, 40, 0)
    for k in (22104, 22106):
        for e, v in [(78 + i, 255) for i in range(6)] + [(84 + i, 60) for i in range(6)] + [(92, 1), (93, 0), (94, 1), (95, 1)]: c.vcall(page[k], 4 * 23, e, v)     # distances, what there is, layout
        c.call(0x8AC5358, page[k], 0)
    for _ in range(3): c.paint(); c.run(600)
    p = c.picture(); out = {n: tuple(p[4 * (y * W + x) + 1:4 * (y * W + x) + 4]) for n, x, y in (('large', 580, 200), ('front', 1087, 122), ('rear', 1087, 358))}      # next to the car it is red
    print('   ', out); assert all(v[2] > 150 and v[0] < 90 for v in out.values()), out
    edge = [p[4 * (y * W + x):4 * (y * W + x) + 4] for x, y in ((217, 300), (221, 20), (400, 1), (1200, 3))]; print('    the edge of the camera\'s picture', edge); assert all(q == b'\xff\0\0\0' for q in edge), edge       # covered (car, 0.11.15)
    # the label of a button over the picture of the camera, where ours is transparent: only its letters covered it (car, 0.11.4)
    surface = int(re.search(r'CIC_IDRAW_SURFACE\s+(0x[0-9a-fA-F]+|\d+)', open('/work/plugin/nbt/nbt_cic.h').read()).group(1), 0)
    first = []; c.brk_at(0x8A0DD1E, lambda k: first.append(k.r[4]) or (k.w32(first[0] + 636 + 40, 1) if k.r[4] == first[0] else None))
    c.brk_at(0x8ADF340, lambda k: k.fill(dict(surf=k.u32(k.idraw + surface), clip=None, alpha=None, fg=0), 219, 62, 960, 130) and None)
    c.full(); c.run(600); p = c.picture(); a = [p[4 * (y * W + x)] for y in (74, 112) for x in (240, 360, 500)]; print('    label covers', a); assert min(a) > 200, a


if __name__ == '__main__':
    from vm import library
    import concurrent.futures as cf
    library(); T.frames(); bad = 0
    names = ['case_' + a for a in sys.argv[1:]] or [n for n, f in list(globals().items()) if n.startswith('case_') and f.__module__ == '__main__']
    with cf.ProcessPoolExecutor(6, max_tasks_per_child=1) as pool:
        for name, err in pool.map(run, names):
            print('FAIL' if err else 'ok  ', name[5:].replace('_', ' '), '\n' + err[-900:] if err else '', flush=True); bad += bool(err)
    print('ALL PASSED (%d)' % len(names) if not bad else '%d FAILED' % bad)
    sys.exit(bool(bad))
