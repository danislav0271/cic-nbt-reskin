"""SH-4 machine for the PC lab: ELF loader and library calls in Python, instructions in C (sh4vm.c).
Runs inside the cic-sh4 container. Car binaries are read from the local dump only."""
import ctypes as C
import struct
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
M = 0xFFFFFFFF


def s32(v): return (v & M) - ((v & 0x80000000) << 1)
def f2i(x): return struct.unpack('<I', struct.pack('<f', x))[0]
def i2f(x): return struct.unpack('<f', struct.pack('<I', x & M))[0]


class Cpu(C.Structure):
    _fields_ = [(n, C.c_uint32 * k) if k else (n, C.c_uint32) for n, k in
                (('r', 16), ('fr', 32), ('pc', 0), ('pr', 0), ('gbr', 0), ('mach', 0), ('macl', 0), ('fpul', 0), ('fpscr', 0),
                 ('t', 0), ('q', 0), ('m', 0))] + [('steps', C.c_uint64), ('fault_addr', C.c_uint32), ('fault_kind', C.c_uint32),
                                                   ('brk_skip', C.c_uint32)]


def library():
    so, src = Path('/tmp/sh4vm.so'), HERE / 'sh4vm.c'
    if not so.exists() or so.stat().st_mtime < src.stat().st_mtime:
        subprocess.run(['gcc', '-O2', '-fwrapv', '-fno-strict-aliasing', '-shared', '-fPIC', '-o', str(so), str(src), '-lm'], check=True)
    lib = C.CDLL(str(so))
    lib.sh4_run.argtypes = [C.POINTER(Cpu), C.c_uint64]
    lib.sh4_get.argtypes = [C.c_uint32, C.c_char_p, C.c_uint32]
    lib.sh4_put.argtypes = [C.c_uint32, C.c_char_p, C.c_uint32]
    lib.sh4_fill.argtypes = [C.c_uint32, C.c_int, C.c_uint32]
    lib.sh4_differ.argtypes = [C.c_char_p, C.c_char_p, C.c_uint32, C.c_int, C.POINTER(C.c_int)]
    lib.sh4_map.argtypes = [C.c_uint32, C.c_uint32]
    lib.sh4_break.argtypes = [C.c_uint32, C.c_int]
    return lib


class Fault(Exception):
    pass


class Module:
    pass


class Machine:
    HOOKS, STOP = 0x7F000000, 0x7EFFFFF0

    def __init__(self):
        self.lib, self.cpu = library(), Cpu()
        self.r = self.cpu.r
        self.lib.sh4_map(0x10000000, 0x02000000)       # libraries
        self.lib.sh4_map(0x20000000, 0x00400000)       # stack
        self.lib.sh4_map(0x30000000, 0x10000000)       # heap (zeroed)
        self.next_lib, self.brk = 0x10000000, 0x30000000
        self.r[15] = 0x203FF000
        self.cpu.fpscr = 0x00040001
        self.prof = None                               # {}: call() counts places in it
        self.hooks, self.names, self.modules, self.breaks, self.blocks = [], {}, [], {}, {}

    # ---- memory
    def get(self, a, n):
        b = C.create_string_buffer(n)
        if self.lib.sh4_get(a & M, b, n): raise Fault('read at %#x (%d)' % (a, n))
        return b.raw
    def put(self, a, d):
        if self.lib.sh4_put(a & M, bytes(d), len(d)): raise Fault('write at %#x (%d)' % (a, len(d)))
    def u32(self, a): return struct.unpack('<I', self.get(a, 4))[0]
    def s32(self, a): return struct.unpack('<i', self.get(a, 4))[0]
    def u16(self, a): return struct.unpack('<H', self.get(a, 2))[0]
    def u8(self, a): return self.get(a, 1)[0]
    def w32(self, a, v): self.put(a, struct.pack('<I', v & M))
    def w16(self, a, v): self.put(a, struct.pack('<H', v & 0xFFFF))
    def words(self, a, n): return list(struct.unpack('<%dI' % n, self.get(a, 4 * n)))
    def cstr(self, a):
        out = b''
        while True:
            k = 256 - (a & 255)
            b = self.get(a, k)
            i = b.find(b'\0')
            if i >= 0: return (out + b[:i]).decode('latin1')
            out += b; a += k
    def malloc(self, n):
        a = self.brk
        self.brk += (n + 0x1F) & ~0xF
        if self.brk > 0x40000000: raise Fault('heap full')
        self.blocks[a] = n
        return a
    def string(self, t):
        d = t.encode() + b'\0'
        a = self.malloc(len(d)); self.put(a, d)
        return a
    def arg(self, i): return self.r[4 + i] if i < 4 else self.u32(self.r[15] + 4 * (i - 4))
    def sarg(self, i): return s32(self.arg(i))

    # ---- names answered by Python
    def hook(self, name, fn):
        a = self.HOOKS + 4 * len(self.hooks)
        self.hooks.append((name, fn)); self.names[name] = a
        return a
    def brk_at(self, addr, fn):
        """fn(machine) before the instruction at addr; a returned number means: return it to the caller instead."""
        self.breaks[addr] = fn; self.lib.sh4_break(addr, 1)
    def brk_off(self, addr): self.breaks.pop(addr, 0); self.lib.sh4_break(addr, 0)

    # ---- ELF
    def load(self, path):
        d = open(path, 'rb').read()
        etype, mach = struct.unpack_from('<HH', d, 16)
        if d[:4] != b'\x7fELF' or mach != 42: raise Fault('not SH4: %s' % path)
        phoff, = struct.unpack_from('<I', d, 28)
        phsz, phn = struct.unpack_from('<HH', d, 42)
        ph = [struct.unpack_from('<8I', d, phoff + i * phsz) for i in range(phn)]
        loads = [p for p in ph if p[0] == 1]
        lo, hi = min(p[2] for p in loads) & ~0xFFF, max(p[2] + p[5] for p in loads)
        if etype == 2:
            base = 0; self.lib.sh4_map(lo, (hi - lo + 0xFFFF) & ~0xFFF)
        else:
            base = self.next_lib - lo; self.next_lib += (hi - lo + 0x1FFFF) & ~0xFFFF
        for t, off, va, pa, fs, ms, fl, al in loads: self.put(base + va, d[off:off + fs])
        m = Module()
        m.path, m.name, m.base, m.lo, m.hi, m.dyn = str(path), Path(path).name, base, base + lo, base + hi, {}
        for t, off, va, pa, fs, ms, fl, al in ph:
            if t == 2:
                for i in range(0, fs, 8):
                    tag, val = struct.unpack_from('<iI', d, off + i)
                    if tag == 0: break
                    m.dyn.setdefault(tag, val)
        st, sy = base + m.dyn[5], base + m.dyn[6]
        n = self.u32(base + m.dyn[4] + 4)
        tab, strs = self.get(sy, 16 * n), self.get(st, m.dyn[10])
        m.syms, m.defs = [], {}
        for i in range(n):
            nm, val, sz, info, oth, shn = struct.unpack_from('<IIIBBH', tab, 16 * i)
            name = strs[nm:strs.index(b'\0', nm)].decode('latin1') if nm else ''
            m.syms.append((name, val, sz, info, shn))
            if shn and name and info >> 4 in (1, 2): m.defs.setdefault(name, (base + val if shn != 0xFFF1 else val, sz))
        self.modules.append(m)
        return m
    def lookup(self, name):
        if name in self.names: return self.names[name]
        for m in self.modules:
            v = m.defs.get(name)
            if v and v[0]: return v[0]
        return 0
    def unresolved(self, name):
        def fn(mc): raise Fault('call of %s (not provided)' % name)
        return self.hook(name, fn)
    def link(self, m):
        for start, size in ((m.dyn.get(7), m.dyn.get(8, 0)), (m.dyn.get(23), m.dyn.get(2, 0))):
            if not start: continue
            rel = self.get(m.base + start, size)
            for o in range(0, size, 12):
                off, info, add = struct.unpack_from('<IIi', rel, o)
                typ, name, at = info & 255, m.syms[info >> 8][0], m.base + off
                if typ == 165: v = m.base + (add or self.u32(at))
                elif typ in (1, 163, 164):
                    v = self.lookup(name)
                    if not v: v = 0 if m.syms[info >> 8][3] >> 4 == 2 or not name else self.unresolved(name)
                    v += add
                elif typ == 162:
                    src = next((x.defs[name] for x in self.modules if x is not m and name in x.defs), None)
                    if src: self.put(at, self.get(src[0], src[1]))
                    continue
                elif typ == 0: continue
                else: raise Fault('relocation type %d in %s' % (typ, m.name))
                self.w32(at, v)
    def init(self, m, limit=400_000_000):
        if m.dyn.get(12): self.call(m.base + m.dyn[12], limit=limit)
    def where(self, a):
        if a >= self.HOOKS: return self.hooks[(a - self.HOOKS) >> 2][0] if (a - self.HOOKS) >> 2 < len(self.hooks) else hex(a)
        for m in self.modules:
            if m.lo <= a < m.hi:
                v, n = max(((v, n) for n, (v, s) in m.defs.items() if v <= a), default=(0, '?'))
                return '%s!%#x(%s+%#x)' % (m.name, a - m.base, n[:60], a - v)
        return hex(a)
    def stack(self, n=24):
        out, a = [], self.r[15]
        while a < 0x203FF000 and len(out) < n:
            v = self.u32(a)
            if any(m.lo <= v < m.hi for m in self.modules) and not v & 1:
                w = self.where(v - 4)
                if (self.u16(v - 4) & 0xF0FF) in (0x400B, 0x0003) or self.u16(v - 4) >> 12 == 0xB: out.append(w)
            a += 4
        return out

    # ---- running
    def call(self, addr, *args, limit=50_000_000):
        """C call (r4..r7, stack); returns r0. Callee-saved registers are checked."""
        c, r = self.cpu, self.r
        saved = list(r), c.pr, c.pc
        rest = args[4:]
        r[15] = (r[15] - 4 * len(rest) - 64) & ~7
        for i, a in enumerate(rest): self.w32(r[15] + 4 * i, a)
        for i, a in enumerate(args[:4]): r[4 + i] = a & M
        inside = list(r[8:16])
        c.pr, c.pc = self.STOP, addr
        end = c.steps + limit
        try:
            while True:
                why = self.lib.sh4_run(C.byref(c), max(0, end - c.steps) if self.prof is None else min(997, max(0, end - c.steps)))
                if self.prof is not None and why not in (0, 1, 2, 3) and c.steps < end:      # profiler: where are we every 997 steps
                    self.prof[c.pc] = self.prof.get(c.pc, 0) + 1
                    continue
                if why == 0: break
                if why == 1:
                    if (c.pc - self.HOOKS) >> 2 >= len(self.hooks): raise Fault('jump to %#x' % c.pc)
                    name, fn = self.hooks[(c.pc - self.HOOKS) >> 2]
                    back = c.pr
                    v = fn(self)
                    c.pc = c.pr = back
                    if v is not None: r[0] = int(v) & M
                elif why == 2:
                    pc = c.pc
                    v = self.breaks[pc](self)
                    if v is None: c.brk_skip = pc; c.pc = pc
                    else: r[0] = int(v) & M; c.pc = c.pr
                elif why == 3:
                    raise Fault(('', 'bad address', 'misaligned', 'unknown instruction')[c.fault_kind] + ' %#x' % c.fault_addr)
                else: raise Fault('endless loop')
        except Fault as e:
            if not getattr(e, 'told', 0):
                e.told = 1
                e.args = ('%s\n  pc %s\n  pr %s\n  r %s\n  %s' % (e.args[0], self.where(c.pc), self.where(c.pr),
                          ' '.join('%x' % x for x in r), '\n  '.join(self.stack())),)
            raise
        if list(r[8:16]) != inside: raise Fault('callee-saved registers changed by %s' % self.where(addr))
        v = r[0]
        for i in range(1, 16): r[i] = saved[0][i]
        c.pr, c.pc = saved[1:]
        return v
