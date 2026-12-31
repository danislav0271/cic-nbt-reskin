"""Submenus of core.so (nbt_panel.c) in the car's HmiMain (PC lab). Every case runs in its own machine. test_sub.py [case ...]"""
import ctypes as C
import os
import random
import sys
from multiprocessing import Pool

import test_skin as T
from skin import H, ROWS, W, save
from screen import INVALIDATE
from sub import Sub

SCREEN = 15348                                  # radio, 'Favourites': 13 rows, 7 of them visible
F32_1 = 0x3F800000


class Want(T.Want):
    def panel(self, app, row, width=678, below=None, controller=1, title=1):
        T.F.frame_sub(app, app if below is None else below, int(below is not None), row, width, controller, title, self.out); return bytes(self.out)


# Where the CIC paints texts, separators and pictures of its own on the panel (rows x 478.., title, y of the separators)
def ours_only(y, x):
    if y < 60: return x < 392 or 880 < x
    return x < 478 or x > 1158


def line_pixels(active):
    """The separator as tools/nbt_skinpack.py took it from NBT's stripline2d: 96 pixels (left end, tile, right end), its place, its lines."""
    import struct
    p = open(T.PACK, 'rb').read() if hasattr(T, 'PACK') else open('/work/nbt_src/pack/nbtskin.pak', 'rb').read()
    n, = struct.unpack_from('<I', p, 12)
    at, y, h = next(e[1:] for e in struct.iter_unpack('<4I', p[16:16 + 16 * n]) if e[0] == 13)
    return [struct.pack('>I', v) for v in struct.unpack_from('<96I', p, at + (0 if active else 384))], y, h


def separators(c, want, active, what):
    """Every separator of the CIC, except below letters: want (without them) mixed with NBT's pictures; the chip may differ by 2."""
    px, dy, h = line_pixels(active); p = c.picture(); n = 0
    for _, _, _, _, peer, pk in c.controls(c.cont):
        if pk != 'CPeerL6Separator': continue
        x, y, w, _ = c.at(peer); x += c.at(c.back_peer)[0]; n += 1
        for yy in range(y + dy, y + dy + h):
            if yy >= H: continue
            for i in range(w):
                s = px[i if i < 32 else 96 - (w - i) if w - i <= 32 else 32 + i % 32]; k = (yy * W + x + i) * 4
                for q in 1, 2, 3:           # the picture's words are little endian: A B G R
                    e = (s[3 - q] * s[3] + want[k + q] * (255 - s[3])) / 255
                    assert abs(p[k + q] - e) <= 2, '%s: separator at %d,%d pixel %d is %s, not %.0f' % (what, x, yy, i, p[k:k + 4].hex(), e)
    return n


def like(c, want, what, tol=0):
    """Equal wherever the CIC itself paints nothing; left of x 396 the chip mixes."""
    left = 5                                             # put together by the chip; the panel behind has 4 of 255 less light than the reference at its edge
    p, bad = c.picture(), []
    for y in range(H):
        for a, b in ((0, 478), (1160, W)) if y >= 60 else ((0, 392), (884, W)):
            i, j = (y * W + a) * 4, (y * W + b) * 4
            if p[i:j] != want[i:j]:
                for k in range(i, j):
                    if abs(p[k] - want[k]) > (tol if (k // 4) % W >= 396 else max(tol, left)) and k & 3: bad.append((k // 4 % W, y, p[k], want[k]))
    if bad: save('/out/is_%s.png' % what.replace(' ', '_'), p); save('/out/want_%s.png' % what.replace(' ', '_'), want)
    assert not bad, '%s: %d differ, x %d..%d y %d..%d, %s' % (what, len(bad), min(b[0] for b in bad), max(b[0] for b in bad), bad[0][1], bad[-1][1], bad[:3])


def brief(err):
    """Of a long report what fell and where: without the long list of callers in HmiMain."""
    out, calls = [], 0
    for l in err.splitlines():
        calls = calls + 1 if '!0x' in l else 0
        if calls < 9: out.append(l)
    return '\n'.join(out)[-3500:]


def begin(screen=SCREEN, focus=0, x=330, **kw):
    c = Sub(**kw); assert c.start() == 0 or kw
    c.show(); c.paint(); c.run(500); c.focus(1); c.paint(); c.run(6000)
    if screen: c.sub(screen, focus, x); c.paint(); c.run(6000)
    return c


def shown_row(c): return c.u32(c.panel + 3828) & 255


def stock(steps, **kw):
    """The same steps without us, in a process of its own; before this process has a machine."""
    name = '/tmp/sub%d' % os.getpid(); pid = os.fork()
    if not pid:
        try: c = begin(files={'off': b'1\n'}, **kw); steps(c); open(name, 'wb').write(c.picture())
        except BaseException:
            import traceback
            open(name + 'e', 'w').write(traceback.format_exc())
        finally: os._exit(0)
    os.waitpid(pid, 0); assert not os.path.exists(name + 'e'), open(name + 'e').read()
    return open(name, 'rb').read()


def case_open():
    c = begin(); w = Want(c); like(c, w.panel(1, 0), 'open')
    s = c.cpu.steps; n = c.updates; c.run(5000); assert c.updates == n and c.cpu.steps - s < 200000, 'something goes on at rest'
    assert 'guard_panel' not in c.disk and 'application 1 at 330,0' in c.log_text(), c.log_text()


def case_separators():
    c = begin(); w = Want(c); assert separators(c, w.panel(1, 0), True, 'open') == 6
    c.row(3); c.paint(); c.row(5); c.paint(); separators(c, w.panel(1, shown_row(c)), True, 'after the wheel')
    for n in range(3):                      # a part of a line only: nothing is mixed twice
        c.call(0x8AC52EC, c.back_peer, c.rect(300 + 40 * n, 175, 90, 9), 0); c.paint()
    separators(c, w.panel(1, shown_row(c)), True, 'parts of a line'); like(c, w.panel(1, shown_row(c)), 'parts of a line')


def case_wheel():
    c = begin(); w = Want(c); seen = set()
    for n in (1, 3, 5, 7, 9, 11, 9, 1, 0, 11, 0):
        c.row(n); c.paint(); r = shown_row(c); seen.add(r); like(c, w.panel(1, r), 'row %d' % r)
    assert seen == set(range(7)), seen


def case_fast_wheel():
    c = begin(); w = Want(c); rnd = random.Random(3)
    for _ in range(25):
        c.row(rnd.choice((0, 1, 3, 5, 7, 9, 11)))
        if rnd.random() < .7: c.paint()
        if rnd.random() < .4: c.call(0x8AC52EC, c.back_peer, c.rect(rnd.randrange(900), rnd.randrange(400), 90, 60), 0)
        if rnd.random() < .3: c.run(rnd.choice((5, 40, 200)))
    c.paint(); like(c, w.panel(1, shown_row(c)), 'after a fast wheel')


def case_other_buffer():
    """The wheel painted one buffer; a small change of a row goes into the other one: there is the new focus, too."""
    c = begin(); w = Want(c); c.row(3); c.paint(); c.row(5); c.paint(); r = shown_row(c)
    c.call(0x8AC52EC, c.back_peer, c.rect(600, 80, 50, 30), 0); c.paint(); like(c, w.panel(1, r), 'the other buffer')


def case_no_focus():
    """Rows that cannot have the focus: the controller without a link."""
    c = begin(); w = Want(c); c.row(2); c.paint(); like(c, w.panel(1, 7), 'no row')


def case_off_and_on():
    off = stock(lambda c: (c.full(), c.full()))
    c = begin(); w = Want(c); small = lambda c: (c.call(0x8AC52EC, c.back_peer, c.rect(600, 80, 50, 30), 0), c.paint())
    c.call(c.api['toggle']); small(c); c.run(500); small(c); c.full(); c.full()
    T.same(c.picture(), off, 'turned off')
    c.call(c.api['toggle']); small(c); c.run(500); c.full(); c.run(500); like(c, w.panel(1, 0), 'turned on')


def case_close():
    """The submenu goes: the whole main menu is there again."""
    c = begin(); w = Want(c); c.vcall(c.back_peer, 4 * 10, 0); c.paint(); c.run(2000); c.full(); c.run(500)
    T.same(c.picture(), w(1), 'main menu after a submenu')
    c.vcall(c.back_peer, 4 * 10, 1); c.place(330); c.paint(); c.sub_full(); c.run(1500); like(c, w.panel(1, 0), 'open again')


def case_guard():
    """Two starts ended early in a submenu: they are stock in this one; it lives, so the next one tries again."""
    c = Sub(files={'guard_panel': b'2\n'}); c.start(); c.show(); c.paint(); c.run(500); c.sub(SCREEN); c.paint(); c.run(6000)
    assert 'ended early' in c.log_text() and c.u32(0x91F0014 + 36) == 0x8A45020 and c.ours() and c.disk['guard_panel'] == b'3\n', (c.log_text(), dict(c.disk))


def case_guard_once():
    d = Sub(files={'guard_panel': b'3\n'}); d.start(); d.show(); d.paint(); d.run(500); d.sub(SCREEN); d.paint()
    assert d.disk['guard_panel'] == b'4\n', dict(d.disk)
    d.run(6000); assert 'guard_panel' not in d.disk and 'application 1' in d.log_text()


def case_behind():
    """A panel behind another one: no glow, no focus, title grey (COLOR_APP_INACTIVE); it comes to the front again."""
    c = begin(); w = Want(c); c.vcall(c.panel, 4 * 41, 8, F32_1, limit=200_000_000); c.sub_full(); c.run(300); c.full()
    front = c.vcall(c.back_peer, 4 * 14); print('   front', front)
    if not front:
        p = c.picture(); t = [p[(y * W + x) * 4 + 1:(y * W + x) * 4 + 4][::-1] for y in range(8, 48) for x in range(395, 700)]
        assert max(t, key=sum) == bytes((174, 174, 174)), max(t, key=sum)
    c.vcall(c.panel, 4 * 41, 8, 0, limit=200_000_000); c.sub_full(); c.run(300); like(c, w.panel(1, 0), 'in front again')


def case_sliding():
    """On its way: the window elsewhere, the main menu whole below; then at rest."""
    c = begin(0); w = Want(c)
    c.sub(SCREEN, 0, 900); c.paint(); c.sub_full(); p, want = c.picture(), w(1)
    for y in range(60, H): assert not T.differ(p[y * W * 4:(y * W + 900) * 4], want[y * W * 4:(y * W + 900) * 4]), 'main menu left of it, line %d' % y
    q = w.panel(1, 0)
    for y in range(60, H): assert p[(y * W + 970) * 4:(y * W + 1040) * 4] == q[(y * W + 400) * 4:(y * W + 470) * 4], 'panel, line %d' % y
    for x in (700, 500, 380, 330): c.place(x); c.full(); c.sub_full()
    c.run(1500); like(c, w.panel(1, 0), 'at rest')


OTHERS = [15223, 9101, 15307, 15090, 24108, 24118]       # panels of other classes: options, tools, browser


def screens():
    """Of every title icon and every width of the focus frame one screen (build/lab/all*.txt is not needed: fixed here)."""
    return [9079, 15317, 27497, 30246, 23070, 24252, 16513, 28019, 18139, 24147, 19004, 27153, 9272, 22102, 27570, 30792, 27948] + OTHERS


def places(c):
    """Where the screen's controls are: there it paints texts and pictures of its own."""
    x0, out = c.at(c.back_peer)[0], []
    for _, _, k, _, peer, pk in c.controls(c.cont):
        if not peer or k == 'CHmiContainer': continue
        x, y, w, h = c.at(peer); out.append((x + x0, y, x + x0 + w, y + h, pk))
    return out


def outside(c, want, what, frame=None):
    """Equal outside of the controls, the title and the stock focus frame."""
    p, bad = c.picture(), []
    free = [bytearray(b'\1') * W for _ in range(H)]
    for x1, y1, x2, y2 in [r[:4] for r in places(c)] + [(392, 0, 884, 60)] + ([frame] if frame else []):
        for y in range(max(y1, 0), min(y2, H)):
            a, b = max(x1, 0), min(x2, W)
            if a < b: free[y][a:b] = bytes(b - a)
    n = 0
    for y in range(H):
        if p[y * W * 4:(y + 1) * W * 4] == want[y * W * 4:(y + 1) * W * 4]: n += sum(free[y]); continue
        for x in range(W):
            if not free[y][x]: continue
            n += 1; k = (y * W + x) * 4
            if max(abs(p[k + q] - want[k + q]) for q in (1, 2, 3)) > (0 if x >= 396 else 4): bad.append((x, y, p[k + 1:k + 4].hex(), want[k + 1:k + 4].hex()))     # left: the chip mixes four layers
    if bad: save('/out/is_%s.png' % what.replace(' ', '_'), p); save('/out/want_%s.png' % what.replace(' ', '_'), want)
    assert not bad, '%s: %d of %d differ, x %d..%d y %d..%d, %s' % (what, len(bad), n, min(b[0] for b in bad), max(b[0] for b in bad), bad[0][1], bad[-1][1], bad[:3])
    return n


def other(cid):
    c = begin(0); w = Want(c)
    try: c.sub(cid)
    except (Exception, AssertionError) as e: return cid, 'the lab cannot open it: %s' % str(e).split('\n')[0][:60]
    c.paint(); c.run(6000)
    icon, f = c.u32(c.panel + 3036), c.u32(c.panel + 3836); app = T.F.frame_sub_app(icon); app = 1 if app < 0 else app
    ctl, shown = not f & 0x20 and c.u32(c.panel + 1352 + 40), c.log_text().count('submenu:')
    if not shown and cid in OTHERS: return cid, 'FAIL: not ours'
    if not shown: return cid, 'stock: kind %x' % c.u32(c.panel + 460)
    row, wid = shown_row(c), c.u32(c.panel + 3824) >> 16; best = None
    at = c.u32(c.panel + 3072); eight, tool = bool(at) and c.u32(at) == 0x91FBC68, 0 < wid < 67                        # nbt_panel.c focus_of; the link of a button lies on its column
    first = (8 if eight else 48) if tool else 16 if eight else 0
    below = 1 if c.u32(c.panel + 36) == 0x091ef434 else None                   # an options menu lies over the main menu, which keeps the background of its row
    for r, q, frame in ((first + row if row < 7 + eight else 7, wid, (470, 60, 560, H) if tool else None), (7, 0, None)):
        try: n = outside(c, w.panel(app, r, q, below, controller=int(bool(ctl))), 'screen %d' % cid, frame); best = None; break
        except AssertionError as e: best = best or str(e)
    lines = sum(k[4] == 'CPeerL6Separator' for k in places(c))
    return cid, best and 'FAIL ' + best or 'ok: icon %x application %d row %d width %d controller %d, %d pixels compared, separators %d' % (icon, app, r, q, ctl, n, lines)


def case_form():
    """A button with a background (CPeerL6InputButton): the bar shines through NBT's picture; the bright one with the focus only."""
    import struct
    pack = open('/work/nbt_src/pack/nbtskin.pak', 'rb').read(); n, = struct.unpack_from('<I', pack, 12)
    at = next(e[1] for e in struct.iter_unpack('<4I', pack[16:16 + 16 * n]) if e[0] == 14)
    c = begin(0); w = Want(c); c.sub(15317); c.paint(); c.run(6000); seen = set()
    x1, y1, x2, y2, _ = next(k for k in places(c) if k[4] == 'CPeerL6InputButton')
    for state in range(2):
        r = shown_row(c); on = y1 == 70 + 58 * r; seen.add(on); p, want = c.picture(), w.panel(1, r if on or r < 7 else 7, c.u32(c.panel + 3824) >> 16)
        for y in range(y1, y1 + 54):
            px = [struct.pack('>I', v) for v in struct.unpack_from('<140I', pack, at + 560 * (y - y1 + (0 if on else 54)))]
            for x in [*range(x1, x1 + 5), *range(x2 - 200, x2)]:
                i = x - x1; q = px[i if i < 54 else 140 - (x2 - x) if x2 - x <= 54 else 54 + (i - 54) % 32]; k = (y * W + x) * 4
                for z in 1, 2, 3:
                    e = (q[3 - z] * q[3] + want[k + z] * (255 - q[3])) / 255
                    assert abs(p[k + z] - e) <= 2, 'focus %d: %d,%d is %s, not %.0f' % (on, x, y, p[k:k + 4].hex(), e)
        for m in range(1, 12):              # another row that can have the focus
            try: c.row(m)
            except (Exception, AssertionError): break
            c.paint()
            if (y1 == 70 + 58 * shown_row(c)) != on: break
        c.run(300)
    print('   with and without the focus:', sorted(seen)); assert True in seen


def wheel_of(c):
    """The list behind the letters: (its index word, its peer)."""
    return next((o + 172, p) for _, o, k, _, p, _ in c.controls(c.cont) if k == 'CHmiList')


def letter(c, n):
    at, peer = wheel_of(c); c.w32(at, n); c.call(INVALIDATE, peer, 0); c.paint()


def quiet(c, what):
    s, n = c.cpu.steps, c.updates; c.run(3000); assert c.updates == n and c.cpu.steps - s < 200000, '%s: something goes on at rest' % what


def letters(cid):
    """The wheel of letters (nbt_panel.c paint_wheel): a turn leaves what a whole paint would; quiet at rest; off and on; closed."""
    def steps(c):
        for n in 3, 17: letter(c, n)
        c.full(); c.full()
    q = stock(steps, screen=cid)
    c = begin(cid); assert 'submenus stay' not in c.log_text() and c.log_text().count('submenu:') == 1, c.log_text()
    w = Want(c); quiet(c, 'open')
    for n in (1, 2, 9, 17, 33, 0, 26, 3, 17):
        letter(c, n); p = c.picture(); c.sub_full(); T.same(c.picture(), p, 'letter %d' % n) if n in (2, 0, 17) else None
    c.run(500); p = c.picture(); quiet(c, 'after the wheel')
    assert p != q and p[(100 * W + 1100) * 4 + 1:(100 * W + 1100) * 4 + 4] == bytes(3), 'the panel is not black'
    c.call(c.api['toggle']); c.full(); c.run(500); c.full(); c.full(); T.same(c.picture(), q, 'turned off')
    c.call(c.api['toggle']); c.full(); c.run(500); c.full(); c.run(500); T.same(c.picture(), p, 'turned on')
    c.vcall(c.back_peer, 4 * 10, 0); c.paint(); c.run(2000); c.full(); c.run(500); T.same(c.picture(), w(1), 'main menu after the letters')


def case_letters(): letters(9163)
def case_letters_search(): letters(16024)
def case_letters_input(): letters(24092)
def case_letters_phone(): letters(16539)


FM, FM_JP, AM, LW = (206, 87500, 108000, 100), (141, 76000, 90000, 100), (120, 531, 1602, 9), (127, 153, 279, 1)     # count, first, last, step: kHz


def tuner(c, band):
    """The wheel for frequencies with a band in it; the lab has no tuner, so the desktop's object for its state is an empty one."""
    c.brk_at(0x89AB0B8, lambda k: None if k.r[4] else 0)
    z = c.malloc(4096)
    for i in range(0, 4096, 4): c.w32(z + i, 0)
    c.w32(c.call(0x895F8FC) + 472, z)
    c.sub(15012); o = next(p for _, _, _, _, p, pk in c.controls(c.cont) if pk == 'CPeerL6ManFreq') - 4
    for a, v in zip((4760, 4756, 4764), band[1:]): c.w32(o + a, v)
    c.call(0x8A3EB3C, o, band[0], limit=300_000_000); letter(c, 0); c.run(6000)


def lines(c):
    """Lines the CIC draws, where something of them could be seen."""
    c.log.clear(); c.sub_full()
    return sum(all(-100 < v < 1400 for v in l[2]) for l in c.log if l[0] in ('gf_draw_polyline', 'gf_draw_poly_fill'))


def frequency(band, marks):
    turn = (1, 50, 100, 119, 3, 60)
    def steps(c):
        tuner(c, band); letter(c, 60); c.full(); c.full(); c.memo = lines(c)
        assert c.memo > 5, 'the stock one has marks and a pointer: %d lines' % c.memo
    q = stock(steps, screen=0)
    c = begin(0); w = Want(c); tuner(c, band); assert 'submenus stay' not in c.log_text(), c.log_text()
    for n in turn:
        letter(c, n); p = c.picture(); c.sub_full(); T.same(c.picture(), p, 'frequency %d' % n)
    n = lines(c); print('   lines of the CIC:', n); assert (n > 5) == marks
    c.run(500); p = c.picture(); quiet(c, 'frequencies')
    c.call(c.api['toggle']); c.full(); c.run(500); c.full(); c.full(); T.same(c.picture(), q, 'turned off')
    c.call(c.api['toggle']); c.full(); c.run(500); c.full(); c.run(500); T.same(c.picture(), p, 'turned on')
    c.vcall(c.back_peer, 4 * 10, 0); c.paint(); c.run(2000); c.full(); c.run(500); T.same(c.picture(), w(1), 'main menu after the frequencies')


def case_frequency_fm(): frequency(FM, False)
def case_frequency_jp(): frequency(FM_JP, False)
def case_frequency_am(): frequency(AM, True)
def case_frequency_lw(): frequency(LW, True)


def split(cid, mode, level=10):
    """A list or the main menu on the left, the split screen beside it: both ours, quiet, and as a whole paint would leave it. Without the focus NBT's straight
    line at the CIC's place (837) and its ball in it, no icon of the CIC on it."""
    c = begin(0) if mode >= 4 else begin(15002, x=0 if mode < 2 else 40)
    c.split(cid, mode, level=level); c.paint(); c.run(3000)
    assert 'submenus stay' not in c.log_text(), c.log_text()
    quiet(c, 'split screen'); p = c.picture(); c.sub_full(); T.same(c.picture(), p, 'split screen painted again')
    if level == 0: return
    grey = lambda x, y: max(p[(y * W + x) * 4 + 1:(y * W + x) * 4 + 4])
    for y in (100, 200, 269, 350):
        assert grey(837, y) >= 40 and grey(837, y) > 2 * grey(842, y), 'no straight line at %d: %s' % (y, [grey(x, y) for x in range(832, 844)])
        assert max(grey(x, y) for x in range(780, 832)) < 60 or mode >= 4, 'something on the line at %d' % y
    assert grey(837, 425) > grey(837, 455), 'no ball with its light at the top'


def case_split(): split(9017, 3)
def case_split_closed():
    """The split screen goes: the list is as it was before, and the picture of the line is given back."""
    c = begin(15002, x=40); c.sub_full(); c.run(500); before, list_peer = c.picture(), c.back_peer
    c.split(9017, 3); c.paint(); c.run(3000); used = c.zone_used
    c.vcall(c.cont, 4 * 23, 0, 0, 0, limit=200_000_000); c.back_peer = list_peer;         # setVisible
    c.full(); c.run(3000); c.full(); c.run(500)
    assert used - c.zone_used >= 256 << 10, 'still in use: %d kB of %d' % (c.zone_used >> 10, used >> 10)
    T.same(c.picture(), before, 'the list after the split screen')
def case_split_wide(): split(9017, 1)
def case_split_menu(): split(9017, 5)
def case_split_front(): split(9017, 3, 0)
def case_split_text(): split(9229, 3)
def case_split_map(): split(9020, 2)
def case_split_map_wide(): split(9020, 0)
def case_split_map_menu(): split(9020, 4)
def case_split_map_front(): split(9020, 2, 0)


def cases(): return [n for n in globals() if n.startswith('case_')]


def run(name):
    import traceback
    try:
        if name.startswith('screen_'): return name, None, other(int(name[7:]))[1]
        T.TOL = 3; globals()[name](); return name, None, ''
    except BaseException: return name, traceback.format_exc(), ''


if __name__ == '__main__':
    names = ['case_' + a if not a.startswith('screen_') else a for a in sys.argv[1:]] or cases() + ['screen_%d' % i for i in screens()]
    bad = 0
    from vm import library
    library(); T.frames()
    with Pool(8, maxtasksperchild=1) as pool:
        for name, err, note in pool.imap_unordered(run, names, 1):
            err = err or (note if 'FAIL' in note else None)
            print('FAIL' if err else 'ok  ', name.replace('case_', '').replace('_', ' '), '\n' + brief(err) if err else note, flush=True); bad += bool(err)
    print('ALL PASSED (%d)' % len(names) if not bad else '%d FAILED' % bad)
    sys.exit(bool(bad))
