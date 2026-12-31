"""Our core.so inside the car's HmiMain in the PC lab: the stock main menu of menu.py plus what core.so needs from QNX."""
import ctypes as C
import os
import struct
import subprocess
from pathlib import Path

import sys
sys.path.insert(1, str(Path(__file__).resolve().parents[1]))
import nbt_zip
from gfx import VRAM, H, W, png
from menu import Menu
from vm import M, Machine

ROOT = Path(__file__).resolve().parents[2]
HOME = '/mnt/hbdebug/nbt'
ROWS = ['CD/Multimedia', 'Radio', 'Telefon', 'Navigation', 'Office', 'BMW Dienste', 'Fahrzeuginfo', 'Einstellungen']
TITLE_ID, TITLE = 7648, 'Hauptmenü'


def packed():
    """skin.pak as it is in the car; made once per pack."""
    p = ROOT / 'nbt_src/pack/nbtskin.pak'; at = Path('/tmp/skin_%d.pak' % p.stat().st_mtime_ns)
    if not at.exists(): at.with_suffix('.%d' % os.getpid()).write_bytes(nbt_zip.squeeze(p.read_bytes())); at.with_suffix('.%d' % os.getpid()).rename(at)
    return at.read_bytes()


def frames():
    """Whole frames by the same renderer, compiled for the PC."""
    so = '/tmp/frame.so'
    subprocess.run(['gcc', '-O2', '-shared', '-fPIC', '-o', so, *(str(ROOT / 'plugin/nbt' / n) for n in ('host_frame.c', 'nbt_draw.c'))], check=True)
    return C.CDLL(so)


class Skin(Menu):
    MEMORY = True                                        # False: no video memory for core.so
    def __init__(self, texts=ROWS, files=None, core='/skin/core.so'):
        self.memory = self.MEMORY
        self.disk = dict(files or {})                    # what core.so finds and writes below HOME
        self.pack, self.raw = packed(), (ROOT / 'nbt_src/pack/nbtskin.pak').read_bytes()
        self.queue, self.threads, self.wrong_view, self.written, self.views = [], [], 0, [], {}
        super().__init__(texts)
        def title(c):                                    # the lab has no text database: the one text we ask for
            if c.u32(c.r[4] + 4) != 2 or c.u32(c.r[4] + 12) & 0xFFFF != TITLE_ID: return None
            c.w32(c.r[5], c.ustr(TITLE)); return 1
        self.brk_at(0x88FBCDC, title)
        desk = self.malloc(1024); self.put(desk, bytes(1024)); self.brk_at(0x895F8FC, lambda c: desk)       # CHmiDesktop without a menu; screen.py and test_move.py have more of it
        self.start_timer()
        m = self.load(core); self.link(m); self.core = m
        a = self.call(m.defs['nbt_core_query'][0])
        old = self.hooks[(self.names['gf_surface_create'] - self.HOOKS) >> 2][1]
        theirs = []                                      # HmiMain's own calls come through core.so, too (hook_create in its import slot)
        def create(c):
            slot = c.u32(0x0926115C)
            if m.lo <= slot < m.hi and slot not in theirs: theirs.append(slot)
            mine = m.lo <= c.cpu.pr < m.hi and not (theirs and theirs[0] <= c.cpu.pr < theirs[0] + 256)
            return 5 if not c.memory and mine else old(c)
        self.replace('gf_surface_create', create)
        self.api = dict(zip(('open', 'tick', 'toggle', 'is_on', 'close'), self.words(a + 8, 5)))
        self.loop()

    def start_timer(self):
        """HmiMain's own CHmiTimer of the painting thread. Not real: the process unit around it, its queue and the clock."""
        self.timer, self.events = self.malloc(1024), []
        self.call(0x8D5E74C, self.timer, self.malloc(64))
        unit, table = self.malloc(64), self.malloc(64)
        self.w32(self.timer + 340, unit); self.w32(unit, table)
        self.w32(table + 32, self.hook('unit_wake', lambda c: 0))
        self.brk_at(0x81FBF3C, lambda c: c.timer)        # 0 = the unit of this thread; its timer
        self.brk_at(0x8D5C80C, lambda c: (c.events.append(c.r[5]), 1)[1])                      # post(unit, event)

    def timer_due(self):
        at = [r[3] + r[8] for r in (self.words(self.u32(self.timer + 312) + 44 * i, 11) for i in range(self.u32(self.timer + 316))) if not r[9]]
        return min(at) if at else None

    def timer_run(self):
        """What the timer's thread does when one is due, then what the HMI thread does with the event."""
        self.call(0x8D5E498, self.timer, self.call(0x8D762E8))
        while self.events: e = self.events.pop(0); self.w32(e + 16, self.u32(e + 16) + 1); self.call(0x8D5E86C, self.timer, e, limit=900_000_000); self.call(0x8D5A154, e)      # the queue counts its users (0x8d5c80c, 0x8d5c7dc): then it goes back to the pool of its class
        self.loop()

    def prepare(self):
        super().prepare()
        H_ = self.hook
        H_('dlopen', lambda c: 1)
        H_('dlsym', lambda c: c.lookup(c.cstr(c.r[5])))
        H_('pthread_create', lambda c: (c.threads.append((c.r[6], c.r[7])), 0)[1])
        H_('mmap', lambda c: c.malloc(c.r[5] + 64) + 63 & ~63)
        H_('munmap', lambda c: (c.views.get(c.r[4]) and c.views[c.r[4]].pop(), 0)[1])
        def offset(c):                                   # (address, fd, size, off64 *, size *)
            c.w32(c.r[7], c.r[4] & 0x0FFFFFFF); c.w32(c.r[7] + 4, 0); c.w32(c.arg(4), c.r[6]); return 0
        H_('mem_offset64', offset)
        def look(c):                                     # another view of the video memory; each is given back by itself
            at = VRAM + c.arg(5) + self.wrong_view; c.views.setdefault(at, []).append(c.r[5]); return at
        H_('mmap64', look)
        errno = []
        H_('__get_errno_ptr', lambda c: (errno or errno.append(c.malloc(16)) or errno)[0])
        H_('fsync', lambda c: 0); H_('sync', lambda c: 0)
        def rename(c):
            old, new = (self.name(c.cstr(c.r[i])) for i in (4, 5))
            if old not in c.disk: return M
            c.disk[new] = c.disk.pop(old); return 0
        H_('rename', rename)
        H_('unlink', lambda c: 0 if c.disk.pop(self.name(c.cstr(c.r[4])), None) is not None else M)
        H_('stat', lambda c: 0 if self.name(c.cstr(c.r[4])) in c.disk else M)

    @staticmethod
    def name(path): return path[len(HOME) + 1:] if path.startswith(HOME + '/') else None

    def files_on(self):
        """open/read/write/close/fstat of files below HOME; all others as in the lab before."""
        old = {n: self.hooks[(self.names[n] - self.HOOKS) >> 2][1] for n in ('open', 'read', 'close', 'fstat')}
        fds = {}
        def fopen(c):
            n = self.name(c.cstr(c.r[4]))
            if n is None: return old['open'](c)
            write = c.r[5] & 3
            data = self.pack if n == 'skin.pak' and not write else self.disk.get(n)
            if write: data = self.disk[n] = b''
            if data is None: return M
            fd = 200 + len(fds); fds[fd] = [n, data, 0]
            return fd
        def fread(c):
            f = fds.get(c.r[4])
            if not f: return old['read'](c)
            d = f[1][f[2]:f[2] + c.r[6]]; c.put(c.r[5], d) if d else None; f[2] += len(d)
            return len(d)
        def fstat(c):
            f = fds.get(c.r[4])
            if not f: return old['fstat'](c)
            c.put(c.r[5], bytes(72)); c.w32(c.r[5] + 8, len(f[1])); return 0
        def fwrite(c):
            f = fds.get(c.r[4])
            if not f: return M
            self.disk[f[0]] += c.get(c.r[5], c.r[6]); self.written.append(f[0]); return c.r[6]
        for n, fn in ('open', fopen), ('read', fread), ('fstat', fstat), ('write', fwrite): self.replace(n, fn)
        self.replace('close', lambda c: 0 if c.r[4] in fds else old['close'](c))

    def replace(self, name, fn): self.hooks[(self.names[name] - self.HOOKS) >> 2] = (name, fn)

    def open(self):
        self.files_on()
        post = self.hook('post', lambda c: (self.queue.append(self.ms + c.r[4]), self.queue.sort(), None)[2])      # by time: MessageList::enqueueMessage 0xe72c
        return self.call(self.api['open'], self.string(HOME), post)

    def start(self):
        """Up to the moment the menu is ours (or not)."""
        rc = self.open()
        for f, a in self.threads: self.call(f, a, limit=4_000_000_000)
        self.threads = []
        self.run(1200)
        return rc

    def run(self, ms, each=None):
        """Time passes; what is due runs: core_tick (0) and the timer of the HMI thread (1). each(which, time) after every one."""
        end = self.ms + ms
        while True:
            due = [(t, 0) for t in self.queue[:1]] + [(t, 1) for t in [self.timer_due()] if t is not None]
            if self.wants(): due.append((self.painted_at + 101, 2))
            if not due or min(due)[0] > end: break
            t, which = min(due); self.ms = max(self.ms, t)
            if which == 2: self.loop()
            elif which: self.timer_run()
            else: self.queue.pop(0); self.call(self.api['tick'], limit=900_000_000)
            if each: each(which, self.ms)
        self.ms = end

    # ---- the main loop of the HMI thread (0x8204464, the same in 0x8204640): while the messages that wait are worked on, the window
    # manager is locked, and a wish to be painted is only counted. Then, if there was one, no animation of CPeer runs and the last time is
    # more than 100 ms ago, ALL of the screen is painted.
    MANAGER, LOCKED, COUNT = 0x92E85DC, 92, 96
    LAST = 0x9274DD4                                     # HmiMain's own word for it: core.so writes it, too, while a movement runs
    @property
    def painted_at(self): v = self.u32(self.LAST); return v - (v >> 31 << 32)
    @painted_at.setter
    def painted_at(self, ms): self.w32(self.LAST, ms & M)
    def wants(self): return self.u32(self.MANAGER + self.COUNT) > 0 and not self.call(0x8AC7780)
    def loop(self):
        """After a message."""
        if self.wants() and self.ms - self.painted_at > 100:
            self.painted_at = self.ms
            self.call(0x8AE6978, self.MANAGER, 0)
            r = self.malloc(16); self.put(r, struct.pack('<4i', 0, 0, W, H))
            self.call(0x8AE69F4, self.MANAGER, 0, r, 0); self.call(0x8AE69E0, self.MANAGER)
            self.call(0x8AE6978, self.MANAGER, 1); self.passes += 1
            self.call(0x8AE39F0, 0, 0, limit=2_000_000_000)
        self.call(0x8AE6978, self.MANAGER, 1)
    passes = 0
    fresh = True                                        # turned on or off: its pictures come or go in steps, on a timer
    def call(self, at, *a, **k):
        if at == getattr(self, 'api', {}).get('toggle'): self.fresh = True
        return super().call(at, *a, **k)
    def paint(self):
        """The main loop after a message, the last time long ago (run() keeps to the 100 ms)."""
        self.painted_at = min(self.painted_at, self.ms - 101); self.loop()
        if self.fresh and hasattr(self, 'api'): self.fresh = False; self.run(1500)
    def paint_areas(self):
        """Only what was asked for with the window manager open: what a step of our own, or of an animation, does."""
        self.call(0x8AE39F0, 3, 0, limit=2_000_000_000); self.call(0x8AE39F0, 2, 0)
    def open_manager(self): self.call(0x8AE6978, self.MANAGER, 0)
    def full(self): self.call(0x8AC5358, self.bg, 0); self.paint()
    def picture(self): return self.get(self.vfb[self.back ^ 1].addr, W * H * 4)
    def ours(self): return self.u32(0x91F0BE4 + 36) != 0x8A4E3C4
    def log_text(self): return self.disk.get('nbt.log', b'').decode()


def save(path, words):
    rgb = bytearray(W * H * 3)
    rgb[0::3], rgb[1::3], rgb[2::3] = words[3::4], words[2::4], words[1::4]
    png(path, W, H, bytes(rgb))
