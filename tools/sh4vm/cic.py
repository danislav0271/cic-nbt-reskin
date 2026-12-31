"""The car's HmiMain in the PC lab: real code and libraries, all start-up constructors; the C library's edges are Python.
Not a CIC: no kernel, threads, MOST bus or timing. Everything is read from the local dump, nothing is written there."""
import os
import re
import types
from pathlib import Path

from vm import Machine, s32, M

ROOT = Path(__file__).resolve().parents[2]
DUMP = ROOT / 'dumps/stick_v14'
ASSERT = 0x8D76490                                    # HmiMain's assert(text, file, line, level)
FAKE = r'pthread_(?!self)|_Mtx|v?f?printf$|f?puts$|fflush$|sem_|atexit$|s?rand$|Sync|_(Un)?[Ll]ocksys|abort|sig|getenv|write|read$|f?open$'


def car_file(name):
    return next(p for p in (DUMP / d / name for d in ('ifs2_raw/lib/dll', 'libs/lib', 'libs/usr/lib', 'ifs2_raw/usr/lib',
                                                      'libs/lib/dll')) if p.exists())


RES = ('dumps/stick_v14/res', 'dumps/nbtdump_res/res', 'dumps/run8', 'dumps/stick_v11/res')


def car_path(name):
    """The dumped copy of a file of the car, or None."""
    base = name.rsplit('/', 1)[-1]
    for d in RES:
        if base and (ROOT / d / base).is_file(): return ROOT / d / base
    p = DUMP / 'ifs2_raw' / name.lstrip('/')
    return p if p.is_file() else None


class Cic(Machine):
    def __init__(self, extra=()):
        super().__init__()
        H, r = self.hook, self.r
        self.ms = 1000
        size, free_ = {}, {}                              # what is given back is taken again: else a long run fills the lab, and what is used after that is not seen
        def take(c, n, zero=False):
            n = max(16, (n + 15) & ~15); a = free_[n].pop() if free_.get(n) else 0
            if a and zero: c.put(a, bytes(n))
            a = a or c.malloc(n); size[a] = n; return a
        def give(c):
            n = size.pop(c.r[4], 0)
            if n and not os.environ.get('KEEP'): free_.setdefault(n, []).append(c.r[4]); c.lib.sh4_fill(c.r[4], 0xA5, min(n, 4096))
        for n in ('malloc', '_Znwj', '_Znaj'): H(n, lambda c: take(c, c.r[4]))
        H('calloc', lambda c: take(c, c.r[4] * c.r[5], True))
        for n in ('free', '_ZdlPv', '_ZdaPv'): H(n, give)
        def copy(c, n=None):
            n = c.r[6] if n is None else n
            if n: c.put(c.r[4], c.get(c.r[5], n))
            return c.r[4]
        H('memcpy', copy); H('memmove', copy)
        H('__movstr_i4_even', lambda c: copy(c, 8 * (c.r[6] + 1)))
        H('__movstr_i4_odd', lambda c: copy(c, 8 * c.r[6] + 12))
        def fill(c): c.lib.sh4_fill(c.r[4], c.r[5] & 255, c.r[6]); return c.r[4]
        H('memset', fill)
        def udiv(c): c.cpu.fpul = c.r[4] // c.r[5]
        def sdiv(c): c.cpu.fpul = int(s32(c.r[4]) / s32(c.r[5])) & M
        H('__udivsi3_i4', udiv); H('__sdivsi3_i4', sdiv)
        def atomic(sign, old):
            def fn(c):
                v = c.u32(c.r[4]); c.w32(c.r[4], v + sign * c.r[5])
                return v if old else None
            return fn
        for n, s in ('add', 1), ('sub', -1):
            H('atomic_' + n, atomic(s, 0)); H('atomic_%s_value' % n, atomic(s, 1))
        def now(c): c.w32(c.r[5], c.ms // 1000); c.w32(c.r[5] + 4, c.ms % 1000 * 1000000); return 0
        H('clock_gettime', now)
        self.files, self.opened = {}, []
        def fopen(c):
            name = c.cstr(c.r[4]); p = car_path(name); c.opened.append((name, str(p) if p else None))
            if not p or c.r[5] & 3: return M              # read only: a write never leaves the lab
            fd = 40 + len(c.files); c.files[fd] = open(p, 'rb'); return fd
        def fread(c):
            f = c.files.get(c.r[4])
            if not f: return M
            d = f.read(c.r[6]); c.put(c.r[5], d) if d else None; return len(d)
        def seek(c):
            f = c.files.get(c.r[4])
            return f.seek(s32(c.r[5]), c.r[6]) if f else M
        def seek64(c):                                    # (fd, low, high, whence)
            f = c.files.get(c.r[4])
            if not f: c.r[1] = M; return M
            c.r[1] = 0; return f.seek(s32(c.r[5]), c.r[7])
        def fclose(c): f = c.files.pop(c.r[4], None); f and f.close(); return 0 if f else M
        def fstat(c):                                     # 72 bytes; HmiMain reads the size at +8 (0x8d75c34)
            f = c.files.get(c.r[4])
            if not f: return M
            c.put(c.r[5], bytes(72)); c.w32(c.r[5] + 8, os.fstat(f.fileno()).st_size); return 0
        H('fstat', fstat); H('open', fopen); H('read', fread); H('lseek', seek); H('lseek64', seek64); H('close', fclose)
        H('_ZN15OTF_CppScopeUseC1EPK17tagOTF_ScopeEntry', lambda c: c.w32(c.r[4], c.r[5]))   # trace scopes stay off
        self.unresolved = types.MethodType(lambda self, name: self.hook(name, lambda c: 0), self)
        self.prepare()
        self.hmi = self.load(DUMP / 'ifs2_raw/usr/Hmi/bin/HmiMain')
        self.libs = [self.load(car_file(n)) for n in ('libAppFramework.A.so', 'libCoreFramework.A.so', 'libecpp-ne.so.4', 'libc.so.2',
                                                      'libm.so.2') + tuple(extra)]
        app, core, ecpp, libc = self.libs[:4]
        for n in list(libc.defs):
            if re.match(FAKE, n) and n not in self.names: self.unresolved(n)
        for m in self.libs[::-1] + [self.hmi]:
            for name, val, sz, info, shn in m.syms:
                if not shn and name and info & 15 == 1 and not self.lookup(name): self.names[name] = self.malloc(max(sz, 64))
            self.link(m)
        self.asserts = []
        def on_assert(c): c.asserts.append((c.cstr(c.r[4]), c.cstr(c.r[5]).split('/')[-1], c.r[6])); return 0
        self.brk_at(ASSERT, on_assert)
        for m in (core, app): self.init(m)
        self.init(self.hmi)
        self.r[12] = 0x9260D94                            # HmiMain's GOT: its thunks take it from the caller

    def prepare(self):
        """Library calls of a lab that must exist before linking (graphics)."""

    def vcall(self, obj, off, *args, **kw):           # virtual call by vtable offset
        return self.call(self.u32(self.u32(obj) + off), obj, *args, **kw)

    def cls(self, o):                                 # class name from the RTTI
        try: return self.cstr(self.u32(self.u32(self.u32(o) - 4) + 4)).lstrip('0123456789')
        except Exception: return '?'
