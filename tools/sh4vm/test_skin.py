"""core.so in the car's HmiMain (PC lab): what is on the screen, to the bit, and what happens when something is wrong.
Every case runs in its own machine.
test_skin.py [chip|cpu] [case ...]"""
import ctypes as C
import os
import random
import sys
import traceback
from multiprocessing import Pool

from vm import library
from skin import nbt_zip, HOME, H, ROWS, TITLE, VRAM, W, Skin, frames, save  # noqa: F401

F = None


class Want:
    """The frame that should be on the screen."""
    def __init__(self, c, rows=ROWS):
        global F
        F = F or frames()
        self.c, self.rows = c, rows
        if F.frame_open(c.raw, len(c.raw)): raise SystemExit('pack')
        self.out = (C.c_uint32 * (W * H))()
        self.texts(rows[:8])
    def texts(self, rows):
        for i, t in enumerate(rows + [''] * (8 - len(rows)) + [TITLE]):
            u = t.encode('utf-16-le'); F.frame_text(len(rows), i, u, len(u) // 2)
    def __call__(self, row, app=None, old=-2, ms=999, icon=None):
        app = row if app is None else app
        F.frame(row, app if icon is None else icon, app, old, ms, self.out)
        return bytes(self.out)


TOL = 3                                                  # the chip's rounding is not known, and the parts have rounded colours


def differ(a, b):
    """None = the same, but for TOL."""
    if a == b: return None
    if TOL:
        most = C.c_int(); library().sh4_differ(a, b, len(a) // 4, TOL, C.byref(most))
        if most.value <= TOL: return None
    if len(a) < W * H * 4: return 'a part'
    rows = [y for y in range(H) if a[y * W * 4:(y + 1) * W * 4] != b[y * W * 4:(y + 1) * W * 4]]
    xs = [x for y in rows for x in range(W) if a[(y * W + x) * 4:(y * W + x) * 4 + 4] != b[(y * W + x) * 4:(y * W + x) * 4 + 4]]
    return 'x %d..%d y %d..%d, %d pixels' % (min(xs), max(xs), rows[0], rows[-1], len(xs))


def same(a, b, what):
    d = differ(a, b)
    if d: save('/out/is.png', a); save('/out/want.png', b); raise AssertionError('%s: %s' % (what, d))


def begin(**kw):
    c = Skin(**kw); assert c.start() == 0
    return c


def menu(**kw):
    c = begin(**kw); assert c.ours(), c.log_text()
    c.show(); c.paint()
    return c


def stock_picture(rows=ROWS, focus=()):
    """In a process of its own: the interpreter has one memory per process."""
    name = '/tmp/stock%d' % os.getpid(); pid = os.fork()
    if not pid:
        try:
            c = Skin(rows); c.show(); c.paint()
            for r in focus: c.focus(r); c.paint()
            c.full(); open(name, 'wb').write(c.picture())    # the stock background settles with its second paint
        finally: os._exit(0)
    os.waitpid(pid, 0)
    return open(name, 'rb').read()


def case_first_paint():
    c = menu(); w = Want(c); same(c.picture(), w(0), 'first paint')
    b = c.updates; s = c.cpu.steps
    c.paint(); assert c.updates == b and c.cpu.steps - s < 3000, 'an idle menu costs something'
    c.run(5600)
    assert not c.queue, 'ticks go on for ever: %s' % c.queue
    assert 'guard_paint' not in c.disk and 'the main menu is ours' in c.log_text()
    assert not c.soft, 'the driver leaves copies to the CPU'


def case_all_rows():
    c = menu(); w = Want(c)
    for r in (1, 2, 3, 4, 5, 6, 7, 6, 0, 7, 0):
        c.focus(r); c.paint(); c.run(400)
        same(c.picture(), w(r), 'row %d' % r)
        assert c.u32(c.list + 172) == r and c.u32(c.menu - 4 + 0x178) == 0


def case_change_steps():
    c = menu(); w = Want(c); c.run(6000)
    c.focus(5); t = c.ms                                # bar and icon come with the first step of the background
    seen, n = [], [c.updates]
    def each(k, at):
        if c.updates == n[0]: return                    # not a frame: the next pictures are made
        n[0] = c.updates; seen.append(at - t); same(c.picture(), w(5, old=0, ms=at - t), '%d ms' % (at - t))
    c.run(400, each)
    assert 5 <= len(seen) <= 8 and seen[0] <= 20 and seen[-1] >= 150, seen
    same(c.picture(), w(5), 'end')


def case_whole_repaint_while_changing():
    """The CIC asks for the whole screen while the background still changes."""
    c = menu(); w = Want(c); c.run(6000)
    old = 0
    for r in (2, 5, 6):
        c.focus(r); c.call(0x8AC5358, c.bg, 0); c.paint(); same(c.picture(), w(r, app=old, icon=r), 'at once'); old = r
        c.run(60); c.full(); assert c.picture() != w(r), 'the change was cut off'
        c.run(400); c.full(); same(c.picture(), w(r), 'row %d' % r)


def case_fast_wheel():
    c = menu(); w = Want(c); rnd = random.Random(4)
    row = 0
    for _ in range(40):
        row = max(0, min(7, row + rnd.choice((-2, -1, 1, 1, 1, 2)))); c.focus(row)
        if rnd.random() < .8: c.paint()
        c.run(rnd.choice((0, 5, 12, 40, 90)))
    c.paint(); c.run(500); same(c.picture(), w(row), 'after a fast wheel, row %d' % row)


def case_status_bar():
    """The stock status bar on our menu: all its parts are painted but its background, NBT's is in our picture; elsewhere all stock."""
    c = menu(); w = Want(c); c.run(6000); obj = c.add_bar(); backs, parts = [], []
    c.brk_at(0x8ACCE6C, lambda m: m.r[4] - obj in (996, 1344) and backs.append(m.u32(m.r[4] + 40)) or None)
    c.brk_at(0x8ADB95C, lambda m: parts.append(m.r[4] - obj))                                    # a text
    def check(what, stock):
        assert backs and all(bool(v) == stock for v in backs), (what, backs)
        assert {2440, 2584, 2728, 2872} <= set(parts), (what, parts)                             # hours, colon, minutes, am/pm
        assert [c.u32(obj + k + 40) for k in (996, 1344)] == [1, 1], what                        # its flags are as before
        backs.clear(); parts.clear()
    c.paint(); check('first', False); same(c.picture(), w(0), 'under the bar')
    c.call(0x8AC5358, c.bar, 0); c.paint(); check('the clock changes', False); same(c.picture(), w(0), 'the clock changes')
    c.focus(3); c.paint(); c.run(400); c.full(); check('wheel', False); same(c.picture(), w(3), 'wheel')
    c.run(1000); assert 'status bar: ' in c.log_text(), c.log_text()
    backs.clear(); parts.clear(); c.show(0); c.call(0x8AC5358, c.bar, 0); c.paint(); check('another screen', True)
    c.show(1); c.paint(); c.run(1500); check('menu again', False);          # after its movement
    c.run(400); same(c.picture(), w(3), 'menu again')
    backs.clear(); parts.clear()
    c.call(c.api['toggle']); c.full(); check('turned off', True)
    c.call(c.api['toggle']); c.full(); backs.clear(); parts.clear(); c.full(); check('turned on', False)      # stock until our pictures are made


def both(c, want, what):
    """At rest both buffers of the screen are the same picture, and nothing runs any more."""
    c.run(600)
    for i, s in enumerate(c.vfb): same(c.get(s.addr, W * H * 4), want, '%s: buffer %d' % (what, i))
    n, k = c.updates, c.cpu.steps; c.run(3000); assert c.updates == n, '%s: paints at rest' % what


def case_both_buffers():
    c = menu(); w = Want(c); c.run(6000); both(c, w(0), 'first paint'); rnd = random.Random(3)
    for r in (1, 2, 7, 6): c.focus(r); c.paint(); both(c, w(r), 'row %d' % r)
    for _ in range(12): r = rnd.randrange(8); c.focus(r); c.paint(); c.run(rnd.choice((0, 15, 50, 120)))
    both(c, w(r), 'fast wheel')
    for q in ((300, 100, 400, 200), (0, 0, W, 50), (5, 5, 1, 1), (900, 300, 380, 180)):       # a popup went away: its area, in both
        for s in c.vfb:
            for v in range(q[1], q[1] + q[3]): c.put(s.addr + v * s.stride + 4 * q[0], b'\x55' * 4 * q[2])
        c.call(0x8AC52EC, c.bg, c.rect(*q), 0); c.paint(); both(c, w(r), 'area %s' % (q,))
    for i in range(20): c.call(0x8AC52EC, c.bg, c.rect(20 * i, 9 * i, 300, 200), 0); c.paint()  # more than a buffer remembers
    both(c, w(r), 'many areas')
    c.show(0); c.paint()                                # another screen, in both
    for s in c.vfb: c.put(s.addr, b'\x33' * (W * H * 4))
    c.show(1); c.paint(); same(c.picture(), w(r), 'back at once'); both(c, w(r), 'back')
    c.show(0); c.paint()
    for s in c.vfb: c.put(s.addr, b'\x33' * (W * H * 4))
    c.show(1); c.paint(); c.focus(3); c.paint()         # the wheel before the other buffer had its turn
    both(c, w(3), 'wheel right after')


def case_wheel_never_goes_back():
    """What the first car run with a moving bar showed: the old row again between two frames of the new one."""
    c = menu(); w = Want(c); c.run(6000); old = 0
    for r in (1, 2, 1, 5):
        c.focus(r); t = c.ms; n = [0]; u = [c.updates]
        def each(k, at):
            if k and c.updates != u[0]: assert n[0] or at - t <= 20, 'the first picture after %d ms' % (at - t); u[0] = c.updates; n[0] += 1; same(c.picture(), w(r, old=old, ms=at - t), 'row %d, %d ms' % (r, at - t))
        c.run(500, each); assert n[0] >= 6; old = r


def copies(one):
    c = menu(); w = Want(c)
    if one: c.vfb[1] = c.vfb[0]
    def update(m): m.updates += 1; m.put(m.vfb[m.back ^ 1].addr, m.get(m.vfb[m.back].addr, W * H * 4)); m.back ^= 1; return 0
    c.replace('lmgrUpdateVfb', update); c.full(); c.run(6000)
    for r in (3, 4, 0): c.focus(r); c.paint(); both(c, w(r), 'row %d' % r)


def case_server_that_copies():
    """The same with a layer manager that copies the picture into the other buffer (its flag 8)."""
    copies(0)


def case_one_buffer(): copies(1)


def case_real_timer():
    """One step of the change, one of the idle work and one beat at a time in HmiMain's timer (a list that grows, 0x8d5e078), none left at the end, no assert of HmiMain."""
    c = menu(); n = len(c.asserts); most = 0
    for r in (1, 2, 3, 2, 5):
        c.focus(r); c.paint(); most = max(most, c.u32(c.timer + 316)); c.run(20)
    c.run(3000); assert 1 <= most <= 3 and c.timer_due() is None and len(c.asserts) == n, (most, c.asserts[n:])


def case_threads():
    """core_tick, the pack's loader and the on/off call run on other threads: none may call HmiMain."""
    c = Skin(); bad = []; lo, hi = 0x81F4000, 0x8FD0000
    stop = lambda m, a: (bad.append(m.where(a)), None)[1]
    for a in (0x81FBF3C, 0x8A729B4, 0x8AC5358, 0x8AC52EC, 0x8AE5524, 0x8AE9520, 0x8AE39F0, 0x8AECE20, 0x8AE7F28, 0x88FBCDC):
        old = c.breaks.get(a) if hasattr(c, 'breaks') else None
        c.brk_at(a, lambda m, a=a, old=old: (stop(m, a), old(m) if old else None)[1])
    c.start(); c.call(c.api['toggle']); c.call(c.api['toggle']); c.run(6000); assert c.ours() and not bad, bad


def case_same_focus():
    c = menu(); c.focus(2); c.paint(); c.run(400); b = c.updates
    c.focus(2); c.paint(); c.run(400); assert c.updates == b, 'the same row again paints'


def case_any_rectangle():
    """Areas other windows ask for: any place, any size; nothing outside is touched, inside is what was there."""
    c = menu(); w = Want(c); c.focus(6); c.paint(); c.run(6000); want = w(6); rnd = random.Random(7)
    for i in range(60):
        x, y = rnd.randrange(W), rnd.randrange(H)
        q = (x, y, min(W - x, rnd.choice((1, 3, 8, 9, 64, 501, W))), min(H - y, rnd.choice((1, 2, 7, 60, H))))
        for s in c.vfb:                                 # dirt: exactly this area must be painted again
            for v in range(q[1], q[1] + q[3]): c.put(s.addr + v * s.stride + 4 * q[0], b'\x55' * 4 * q[2])
        c.call(0x8AC52EC, c.bg, c.rect(*q), 0); c.paint()
        same(c.picture(), want, 'rectangle %s' % (q,))
        for s in c.vfb: c.put(s.addr, want)


def case_only_its_area():
    """A dirty area writes no pixel outside of it (other windows may lie there)."""
    c = menu(); c.run(6000); rnd = random.Random(9)
    for i in range(30):
        c.run(200)                                      # the other buffer has got the area before
        q = (rnd.randrange(900), rnd.randrange(300), rnd.randrange(1, 300), rnd.randrange(1, 100))
        for s in c.vfb: c.put(s.addr, b'\x55' * (W * H * 4))
        c.open_manager(); c.call(0x8AC52EC, c.bg, c.rect(*q), 0); c.paint_areas(); c.loop()     # the CIC itself paints all of the screen
        p = c.picture()
        for y in range(H):
            row = p[y * W * 4:(y + 1) * W * 4]
            if q[1] <= y < q[1] + q[3]: row = row[:q[0] * 4] + row[(q[0] + q[2]) * 4:]
            assert row == b'\x55' * len(row), 'outside of %s in line %d' % (q, y)


def case_hidden_while_changing():
    c = menu(); w = Want(c); c.focus(4); c.paint(); c.run(40); c.show(0); c.paint(); b = c.updates
    c.run(400); assert c.updates == b, 'paints a hidden menu'
    c.show(1); c.paint(); c.run(400); same(c.picture(), w(4), 'shown again')


def case_focus_while_hidden():
    c = menu(); w = Want(c); c.show(0); c.paint(); c.focus(3); c.paint(); c.run(400)
    c.show(1); c.paint(); c.run(400); same(c.picture(), w(3), 'shown with another row')


def case_window_gone():
    """The window is destroyed in the middle of a change: no tick may touch it."""
    c = menu(); c.focus(4); c.paint(); c.run(20)
    c.w32(c.u32(c.u32(c.mgr + 28) if 0 else c.mgr + 28), c.u32(c.u32(c.mgr + 28)))      # memory stays; the record is not ours:
    key = c.malloc(8); c.w32(key, c.u32(c.bg + 16)); c.call(0x8AE9520, c.mgr + 28, key, key + 4)
    c.w32(c.u32(key + 4) + 176, 0x30000100); b = c.updates
    c.run(400); assert c.updates == b


def case_text_changes():
    c = menu(); w = Want(c); c.texts[2] = 'Phone'; c.texts[0] = 'Media'
    c.call(0x8AC5358, c.menu, 0); c.paint(); c.run(400)
    w.texts(['Media', 'Radio', 'Phone'] + ROWS[3:]); same(c.picture(), w(0), 'new texts')


def case_text_ids():
    """Rows with CIC text ids: the application comes from the id, not from the place."""
    c = menu(texts=[29216, 0x20000000 + 29240, 29224]); w = Want(c)
    log = c.log_text(); c.run(6000)
    assert 'row 0: type 2 id 00007220 application 1' in c.log_text(), c.log_text()
    c.focus(1); c.paint(); c.run(400)
    shown = c.picture(); c.texts[:] = ['', '', '']; c.call(0x8AC5358, c.menu, 0)
    assert 'row 1: type 2 id 20007238 application 6' in c.log_text() and shown[:330 * 4] == w(1, app=6)[:330 * 4], log


def case_ten_rows():
    rows = ['Eins', 'Zwei', 'Drei', 'Vier', 'Fünf', 'Sechs', 'Sieben', 'Acht', 'Neun', 'Zehn']
    c = menu(texts=rows); w = Want(c, rows)
    same(c.picture(), w(0, app=-1), 'ten rows')
    for r in (7, 8, 9): c.focus(r); c.paint()
    c.run(400); w.texts(rows[2:]); same(c.picture(), w(7, app=-1), 'scrolled down')
    c.focus(3); c.paint(); c.run(400); same(c.picture(), w(1, app=-1), 'up again')
    for r in (2, 1): c.focus(r); c.paint()
    c.run(400); w.texts(rows[1:9]); same(c.picture(), w(0, app=-1), 'scrolled up')


def case_turned_off_and_on():
    want = stock_picture(focus=(3,)); c = menu(); w = Want(c)
    c.focus(3); c.paint(); c.run(400)
    c.show(0); c.paint(); assert c.call(c.api['toggle']) == 0; c.show(); c.paint(); c.full(); same(c.picture(), want, 'turned off: the stock menu'); assert 'off' in c.disk
    c.focus(4); c.paint(); c.focus(3); c.paint(); c.run(400); c.full(); same(c.picture(), want, 'stock focus')
    c.show(0); c.paint(); assert c.call(c.api['toggle']) == 1; c.show(); c.paint(); c.run(400); same(c.picture(), w(3), 'on again'); assert 'off' not in c.disk
    c.call(c.api['toggle']); c.call(0x8AC52EC, c.bg, c.rect(5, 5, 9, 9), 0); c.paint(); c.paint(); c.full(); same(c.picture(), want, 'turned off on the screen')
    c.call(c.api['toggle']); c.call(0x8AC52EC, c.bg, c.rect(5, 5, 9, 9), 0); c.paint(); c.paint(); c.run(400); same(c.picture(), w(3), 'turned on on the screen')
    c.call(c.api['close']); assert not c.ours(); c.full(); same(c.picture(), want, 'closed')


def case_starts_turned_off():
    c = menu(files={'off': b'1\n'}); c.full(); same(c.picture(), stock_picture(), 'off from the start')


def refused(c, why, hooked=False):
    if not hooked: assert not c.ours(), 'hooked'
    c.show(); c.paint(); c.run(600); c.full()
    same(c.picture(), stock_picture(), 'stock menu')
    c.focus(3); c.paint(); c.full(); same(c.picture(), stock_picture(focus=(3,)), 'stock focus')
    c.run(6000); assert why in c.log_text(), c.log_text(); assert not c.queue


def case_bad_pack():
    c = Skin(); p = bytearray(c.raw); p[5_000_000] ^= 1; c.pack = nbt_zip.squeeze(bytes(p)); c.start(); refused(c, 'not usable (2)')


def case_light_start():
    """While the CIC starts, the CPU has next to no time for us: all the loader has to do (deflate, up to 0.11.21: 497 M instructions)."""
    c = Skin(); c.open(); was = c.cpu.steps
    for f, a in c.threads: c.call(f, a, limit=4_000_000_000)
    work = c.cpu.steps - was; assert work < 160e6, work
    c.threads = []; due = c.queue[0] - c.ms; assert due <= 20, 'core_tick waits %d ms more' % due


def case_old_pack():
    c = Skin(); c.pack = b'NBZ1' + c.pack[4:]; c.start(); refused(c, 'not one of ours')


def case_bad_stream():
    c = Skin(); p = bytearray(c.pack); p[2_000_000] ^= 1; c.pack = bytes(p); c.start(); refused(c, 'not usable')


def case_short_pack():
    c = Skin(); c.pack = c.pack[:-4]; c.start(); refused(c, 'not one of ours')


def case_no_pack():
    c = Skin(); c.pack = None; c.start(); refused(c, 'cannot open')


def case_two_crashes():
    refused(begin(files={'guard_paint': b'4\n'}), 'ended early')         # with 2 it comes back by itself: lives_again


def case_turned_off_is_no_crash():
    """Turned off before the guard was dropped: the next start must not take it for an end of HmiMain."""
    c = menu(); assert 'guard_paint' in c.disk; c.call(c.api['toggle']); c.full(); c.run(3000); assert 'guard_paint' not in c.disk, list(c.disk)


def apart(f, *a):
    """f in a process of its own (the interpreter has one memory per process): the guard files it leaves."""
    r, w = os.pipe(); pid = os.fork()
    if not pid:
        try: os.write(w, repr({k: v for k, v in f(*a).disk.items() if k.startswith('guard')}).encode())
        except BaseException: traceback.print_exc()
        finally: os._exit(0)
    os.close(w); out = b''
    while True:
        more = os.read(r, 4096)
        if not more: break
        out += more
    os.waitpid(pid, 0); assert out, 'it failed'
    return eval(out)


def on_again(n):
    c = begin(files={'guard_paint': n, 'guard_panel': b'2\n'}); assert 'ended early' in c.log_text() and not c.ours() and not c.call(c.api['is_on']); c.run(1500)
    assert c.call(c.api['toggle']) == 1
    for f, x in c.threads: c.call(f, x, limit=4_000_000_000)
    c.run(6000); assert c.call(c.api['is_on']) and c.ours() and 'off' not in c.disk and 'submenus too' in c.log_text(), c.log_text()
    c.show(); c.paint(); c.run(9000)
    return c


def case_wanted_again():
    """It gave up after early ends; the page in Settings says Off, and On starts it at once (car 2026-12-25: On did nothing)."""
    for n in (b'2\n', b'4\n', b'5\n'): assert apart(on_again, n) == {}


def case_lives_again():
    """Two starts ended early; this one lives without ours for five seconds: then the look comes, not only with the next start."""
    c = begin(files={'guard_paint': b'2\n'}); assert not c.ours(); n = len(c.threads); c.run(6000); assert c.disk['guard_paint'] == b'3\n' and len(c.threads) == n + 1, c.log_text()
    for f, x in c.threads[n:]: c.call(f, x, limit=4_000_000_000)
    c.run(6000); c.show(); c.paint(); c.run(9000); assert c.ours() and c.call(c.api['is_on']) and 'guard_paint' not in c.disk, (c.log_text()[-500:], list(c.disk))


def power_cut(files, ms, ours=True):
    c = begin(files=files); assert bool(c.ours()) == ours, c.log_text(); c.show(); c.paint(); c.run(ms)
    return c


def case_power_cuts():
    """The CIC goes off some seconds after each start: that is no crash. guard_load goes as soon as nothing of ours runs or guard_paint counts; a start that
    was refused and lives lets the next one try; only one more early end keeps it off."""
    left = apart(power_cut, {'guard_load': b'1'}, 600); assert left['guard_paint'] == b'1\n', left
    left = apart(power_cut, left, 600); assert left['guard_paint'] == b'2\n', left
    left['guard_load'] = b'3'; assert apart(power_cut, left, 1000, False) == {'guard_paint': b'2\n'}
    left = apart(power_cut, left, 6000, False); assert left == {'guard_paint': b'3\n'}, left
    assert apart(power_cut, left, 9000) == {}
    left = apart(power_cut, left, 600); assert left['guard_paint'] == b'4\n', left
    left = apart(power_cut, left, 9000, False); assert left == {'guard_paint': b'5\n'}, left           # until On: on_again()
    assert apart(power_cut, left, 9000, False) == left


def case_other_hmi():
    c = Skin(); c.put(0x8AC5358 + 20, b'\x09\x00'); a = c.get(0x91F0BE4, 40); c.start()
    assert 'function at 08ac5358' in c.log_text() and c.get(0x91F0BE4, 40) == a and not c.ours()


def case_already_hooked():
    c = Skin(); c.w32(0x91EC758 + 36, 0x8A28200); c.start(); assert 'table word' in c.log_text() and not c.ours()


def case_wrong_address():
    """The second view shows other memory than GF's: nothing may be written through it."""
    c = begin(); at, n = VRAM + 0x04000000, 0x02000000; c.wrong_view = at - VRAM; before = c.get(at, n)      # above all that is used
    c.show(); c.paint(); c.paint(); assert c.vram <= at and c.get(at, n) == before, 'wrote to a wrong address'
    c.run(6000); c.full(); same(c.picture(), stock_picture(), 'stock menu'); assert 'not certain' in c.log_text(), c.log_text()


def case_linear_surface():
    c = begin()
    for s in c.vfb: s.flags |= 4
    refused(c, 'another kind of screen buffer', True)


def case_letter_missing():
    rows = ROWS[:7] + ['設定']; c = begin(texts=rows); c.show(); c.paint(); c.run(6000); c.full()
    assert 'not in NBT' in c.log_text(); same(c.picture(), stock_picture(rows), 'stock menu')


def case_guard_is_written_first():
    """The guard file is on the disk before the first pixel of ours."""
    c = begin(files={'guard_paint': b'1\n'}); seen = []
    c.replace('mmap64', lambda m: (seen.append(m.disk.get('guard_paint')), VRAM + m.arg(5))[1])
    c.show(); c.paint(); assert seen and seen[0] == b'2\n', seen
    c.run(6000); assert 'guard_paint' not in c.disk


def case_hang():
    """The chip never finishes: the HMI thread stands still, only core_tick runs. Then it was only slow after all."""
    c = begin(files={'nbt.log': b'before'}); c.show(); c.fresh = False; c.paint(); first = c.picture(); due = c.timer_due
    while c.picture() == first: c.run(10); assert c.ms < 60000                                    # our pictures are made, then the first pass of ours
    c.timer_due = lambda: None
    c.run(9000); assert 'hung' not in c.disk and 'guard_paint' in c.disk, list(c.disk)
    c.run(6000); log = c.disk['nbt.log'].decode()
    assert c.disk['off'] == b'1\n' and b'last step: ' in c.disk['hung'] and 'guard_paint' in c.disk and 'HmiMain hangs for' in log, (list(c.disk), log)
    assert c.disk['nbt.log.1'] == b'before'
    c.timer_due = due; c.run(8000)
    assert not {'hung', 'off', 'guard_paint'} & set(c.disk) and 'HmiMain goes on' in c.log_text(), list(c.disk)
    assert not c.queue, 'ticks go on for ever'


def case_moved_window():
    """The CIC never moves the window of the main menu. If it did: the stock paint, nothing of ours in a wrong place."""
    c = menu(); c.run(6000); ctx, ev = c.malloc(64), c.malloc(32); seen = []; c.brk_at(0x8A4E3D4, lambda k: (seen.append(1), 0)[1])
    c.w32(ctx, 250); c.w32(ctx + 16, W); c.w32(ctx + 20, H); c.w32(ctx + 40, c.u32(c.bg + 16)); before = c.picture()
    for kind in (2, 5): c.put(ev + 9, bytes([kind])); c.call(c.u32(0x91F0BE4 + 36), c.bg, ctx, ev, 0, limit=400_000_000)
    assert seen and c.picture() == before


def case_no_memory():
    """HmiMain has it all: the stock look, and ours when there is room."""
    c = Skin(); c.memory = False; c.start(); c.show(); c.paint(); c.run(500); c.full(); assert 'the stock look for now' in c.log_text(); same(c.picture(), stock_picture(), 'stock menu')
    c.memory = True; c.run(12000); c.full(); c.run(2500); c.full(); c.run(300); same(c.picture(), Want(c)(0), 'ours again'); c.run(6000); n = c.passes; c.run(3000); assert c.passes == n, 'painted for ever'; assert not c.wrong, c.wrong


def case_cost():
    c = menu(); c.run(6000); s = c.cpu.steps; c.focus(5); c.paint(); a = c.cpu.steps - s; most = []; last = [c.cpu.steps]
    def each(k, t): most.append(c.cpu.steps - last[0]); last[0] = c.cpu.steps
    c.run(400, each); s = c.cpu.steps; c.paint(); idle = c.cpu.steps - s
    print('   instructions: key %.1f M, step of a change %.1f M, idle %d' % (a / 1e6, max(most) / 1e6, idle))
    # the first step brings the bar into the second buffer, too
    assert a < 14e6 and max(most) < 24e6 and max(most[1:]) < 18e6 and idle < 3000


def run(name):
    try: globals()[name](); return name, None
    except BaseException: return name, traceback.format_exc()


if __name__ == '__main__':
    names = ['case_' + a for a in sys.argv[1:]] or [n for n in globals() if n.startswith('case_')]
    bad = 0
    library(); frames()
    with Pool(8, maxtasksperchild=1) as pool:
        for name, err in pool.imap_unordered(run, names, 1):
            print('ok  ' if not err else 'FAIL', name.replace('case_', '').replace('_', ' '), '' if not err else '\n' + err[-1500:], flush=True); bad += bool(err)
    print('ALL PASSED (%d)' % len(names) if not bad else '%d FAILED' % bad)
    sys.exit(bool(bad))
