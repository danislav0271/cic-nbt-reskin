#!/usr/bin/env python3
"""The skin for another build of HmiMain. The source is written for B1107-501-1123S; an address of it is found in the other build by laying the whole code of both side by side.

    cic_port.py compare BUILD   how near the two are: code, tables of the windows, offsets in objects, pictures
    cic_port.py make BUILD      plugin/nbt/hmi/BUILD.h, only when nothing is open; and the line for installer/nbttool.c
    cic_port.py lab BUILD       build/port/BUILD/sh4vm: the lab (tools/sh4vm) with that build's numbers and files

Files (never committed): dumps/hmi/BUILD/ with HmiMain, ResDB.*, fonts and libraries of a car with that build, and those of 1123S in dumps/stick_v14.
The two programs are laid side by side by tools/cic_align.c: with gcc, or else in the image cic-sh4."""
import bisect, collections, difflib, hashlib, os, re, shutil, struct, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import resdb

ROOT = Path(__file__).resolve().parent.parent
REF = ROOT / 'dumps/stick_v14/ifs2_raw/usr/Hmi/bin/HmiMain'
REF_RES = ROOT / 'dumps/stick_v14/res'
HEADER = ROOT / 'plugin/nbt/nbt_cic.h'
WORK = ROOT / 'build/port'
BASE, HEAD, GRAM = 0x8040000, 276, 20
ADDRESS = r'0x0?[89][0-9a-fA-F]{6}'


def fnv(data):
    h = 0x811C9DC5
    for x in data: h = (h ^ x) * 0x01000193 & 0xFFFFFFFF
    return h


def mask(w):                                    # as in cic_align.c: what a move of the code changes
    h = w >> 12
    if h in (0x9, 0xD) or w >> 8 == 0xC7: return w & 0xFF00
    return w & 0xF000 if h in (0xA, 0xB) else w


class Elf:
    def __init__(self, path):
        self.d = Path(path).read_bytes()
        at, = struct.unpack_from('<I', self.d, 28); size, n = struct.unpack_from('<HH', self.d, 42)
        self.ph = [struct.unpack_from('<8I', self.d, at + i * size) for i in range(n)]
        self.load = [p for p in self.ph if p[0] == 1]
        self.text = next(p for p in self.load if p[6] & 1); self.data = next(p for p in self.load if not p[6] & 1)
        self.end = self.text[2] + self.text[4]
        o = next(p for p in self.ph if p[0] == 2)[1]; self.dyn = {}
        while struct.unpack_from('<i', self.d, o)[0]:
            self.dyn.setdefault(*struct.unpack_from('<iI', self.d, o)); o += 8
        self.got = self.dyn[3]; self.names = {}
        so, st = self.off(self.dyn[6]), self.off(self.dyn[5])
        for i in range(self.u32(self.dyn[4] + 4)):
            a, v = struct.unpack_from('<II', self.d, so + 16 * i)
            if v: self.names.setdefault(self.d[st + a:self.d.index(b'\0', st + a)].decode('latin1'), v)

    def off(self, v):
        for _, o, va, _, size, _, _, _ in self.load:
            if va <= v < va + size: return o + v - va

    def u32(self, v):
        o = self.off(v)
        return struct.unpack_from('<I', self.d, o)[0] if o is not None and o + 4 <= len(self.d) else None

    def word(self, v): return struct.unpack_from('<H', self.d, self.text[1] + v - BASE)[0]


def pieces(build, a, b):                        # [(start, end, shift)] in 16-bit words of 1123S
    out = WORK / (build + '.run')
    newest = max(p.stat().st_mtime for p in (REF, ROOT / 'dumps/hmi' / build / 'HmiMain', ROOT / 'tools/cic_align.c'))
    if not out.exists() or out.stat().st_mtime < newest:
        WORK.mkdir(parents=True, exist_ok=True)
        for name, e in (('ref', a), (build, b)): (WORK / (name + '.bin')).write_bytes(e.d[e.text[1]:e.text[1] + e.text[4]])
        run = 'gcc -O2 -o /tmp/cic_align %s/tools/cic_align.c && /tmp/cic_align %s/ref.bin %s/%s.bin %d'
        if shutil.which('gcc'): cmd = ['sh', '-c', run % (ROOT, WORK, WORK, build, GRAM)]
        else: cmd = ['docker', 'run', '--rm', '-v', '%s:/work:ro' % ROOT, 'cic-sh4', 'sh', '-c', run % ('/work', '/work/build/port', '/work/build/port', build, GRAM)]
        out.write_bytes(subprocess.run(cmd, check=True, stdout=subprocess.PIPE).stdout)
    return [tuple(map(int, x.split())) for x in out.read_text().splitlines()]


class Map:
    """at(address in 1123S) -> (address in the other build, why). A why that is not SURE stays open."""
    def __init__(self, build):
        self.a, self.b = Elf(REF), Elf(ROOT / 'dumps/hmi' / build / 'HmiMain')
        self.runs = pieces(build, self.a, self.b); self.starts = [r[0] for r in self.runs]
        self.code_votes, self.data_votes = collections.defaultdict(collections.Counter), collections.defaultdict(collections.Counter)
        self.literals()
        self.symbols = sorted((v, k) for k, v in self.a.names.items() if k in self.b.names); self.sv = [x[0] for x in self.symbols]

    def is_text(self, v): return BASE <= v < self.a.end

    def literals(self):                         # what the same instruction loads in both is the same thing
        A, B = self.a, self.b
        for first, last, shift in self.runs:
            W = struct.unpack_from('<%dH' % (last - first), A.d, A.text[1] + 2 * first); X = struct.unpack_from('<%dH' % (last - first), B.d, B.text[1] + 2 * (first + shift)); reg = {}
            for i, w in enumerate(W):
                at = BASE + 2 * (first + i); to = at + 2 * shift
                if w >> 12 == 13:
                    pa, pb = (at & ~3) + 4 + 4 * (w & 255) - BASE + A.text[1], (to & ~3) + 4 + 4 * (X[i] & 255) - BASE + B.text[1]
                    if pa + 4 > len(A.d) or pb + 4 > len(B.d): continue
                    x, = struct.unpack_from('<I', A.d, pa); y, = struct.unpack_from('<I', B.d, pb); reg[w >> 8 & 15] = x, y
                    if BASE <= x < 0x9400000 and BASE <= y < 0x9400000: (self.code_votes if self.is_text(x) else self.data_votes)[x][y] += 1
                    else:                       # from the global offset table
                        x, y = (x + A.got) & 0xFFFFFFFF, (y + B.got) & 0xFFFFFFFF
                        if 0x9100000 <= x < 0x9400000 and 0x8F00000 <= y < 0x9400000: self.data_votes[x][y] += 1
                elif w & 0xF0FF in (0x0003, 0x0023) and w >> 8 & 15 in reg:         # bsrf, braf
                    x, y = reg[w >> 8 & 15]; x, y = (x + at + 4) & 0xFFFFFFFF, (y + to + 4) & 0xFFFFFFFF
                    if self.is_text(x) and BASE <= y < B.end: self.code_votes[x][y] += 1

    def code(self, v):
        i = (v - BASE) // 2; k = bisect.bisect_right(self.starts, i) - 1; votes = self.code_votes.get(v)
        if k >= 0 and self.runs[k][1] >= i + 4:
            to = v + 2 * self.runs[k][2]
            return (to, 'SURE') if not votes or votes.most_common(1)[0][0] == to else (votes.most_common(1)[0][0], 'its callers say this, the code beside it %x' % to)
        if votes: return votes.most_common(1)[0][0], 'SURE'
        near = [r[2] for r in self.runs[max(k, 0):k + 2]]; w = [mask(self.a.word(v + 2 * j)) for j in range(12)]; best = 0, 0, None
        for d in range(min(near) - 400, max(near) + 400):
            to = v + 2 * d
            if BASE <= to < self.b.end - 24: best = max(best, (sum(mask(self.b.word(to + 2 * j)) == w[j] for j in range(12)), -min(abs(d - x) for x in near), to))
        return best[2], 'only alike, %d of 12 words' % best[0]

    def fits(self, x, y):                       # the words there and beside it are the same things: 1 yes, 0 cannot be told, -1 no
        good = bad = 0
        for k in range(-2, 3):
            p, q = self.a.u32(x + 4 * k), self.b.u32(y + 4 * k)
            if p is None or q is None or not BASE + 0x100 < p < 0x9160000: continue
            to = self.code(p & ~1)[0]; good += to == q; bad += (to != q) * (3 if k == 0 else 1)
        return (good > bad) - (good < bad)

    def table(self, v):
        found = [(y, True, '') for y, _ in self.data_votes.get(v, collections.Counter()).most_common(3)]; i = bisect.bisect_right(self.sv, v)
        for at, name in self.symbols[max(0, i - 4):i][::-1]:
            if v - at < 0x1000: found.append((self.b.names[name] + v - at, at == v, name))
        if not found: return None, 'not found'
        fit, _, to, sure, name = max((self.fits(v, f[0]), -n) + f for n, f in enumerate(found))
        return to, 'SURE' if fit > 0 or fit == 0 and sure else 'other contents (%s)' % name if fit < 0 else 'only by its distance from ' + name

    def at(self, v):
        if v == self.a.got: return self.b.got, 'SURE'
        if v == self.a.data[2]: return self.b.data[2], 'SURE'
        return self.code(v) if self.is_text(v) and not (v >= 0x9160000 and self.data_votes.get(v)) else self.table(v)


def pool(e, at, n):                             # halfwords of a function that are literals: they move with the code
    out = set()
    for i in range(-256, n // 2):
        if e.off(at + 2 * i) is None: continue
        w = e.word(at + 2 * i)
        if w >> 12 == 13: t = (((at + 2 * i) & ~3) + 4 + 4 * (w & 255) - at) // 2; out |= {t, t + 1}
    return out


def make(build):
    m = Map(build); src = HEADER.read_text(encoding='utf-8'); core = (HEADER.parent / 'nbt_core.c').read_text(encoding='utf-8'); lines, still, new, expr = [], [], {}, {}

    def to(name, v):
        b, why = m.at(v)
        if why != 'SURE': still.append((name, hex(v), b and hex(b), why))
        return b or 0
    for name, v in re.findall(r'^#define (CIC_\w+)\s+(%s)u?\b' % ADDRESS, src, re.M):
        new[name] = m.b.u32(new[name[:-5]]) if name.endswith('_LAZY') else to(name, int(v, 16))
        if new[name] != int(v, 16): lines.append('#undef %s\n#define %s 0x%08x%s' % (name, name, new[name], '' if name == 'CIC_GOT' else 'u'))
    for name, body in re.findall(r'^#define (CIC_\w+)\s+(\([^\n]*?%s[^\n]*?\))\s*(?:/\*.*)?$' % ADDRESS, src, re.M):       # a table's start and a place in it
        expr[name] = re.sub('(%s)u?' % ADDRESS, lambda q: '0x%08xu' % to(name, int(q[1], 16)), body); lines.append('#undef %s\n#define %s %s' % (name, name, expr[name]))
    rows = []
    for name, n in re.findall(r'\{ (CIC_\w+), (\d+)u, 0x[0-9a-f]+u \}', src):               # the fingerprints of the functions: the same instructions?
        n = int(n); a = int(re.search(r'^#define %s\s+(0x[0-9a-f]+)' % name, src, re.M)[1], 16); b = new[name]
        if not b: continue
        x, y = m.a.off(a), m.b.off(b); there = m.b.d[y:y + n]; skip = pool(m.a, a, n) | pool(m.b, b, n)
        X, Y = (struct.unpack('<%dH' % (n // 2), d) for d in (m.a.d[x:x + n], there)); other = sum(mask(p) != mask(q) for j, (p, q) in enumerate(zip(X, Y)) if j not in skip)
        if other: still.append((name, hex(a), hex(b), '%d of %d words differ' % (other, n // 2)))
        rows.append('    { %s, %du, 0x%xu }, \\' % (name, n, fnv(there)))

    def value(name):
        if name in new: return new[name]
        x = expr.get(name) or re.search(r'^#define %s\s+(\(.*?\)|0x\w+|\d+)' % name, src, re.M)[1]
        return eval(re.sub(r'CIC_\w+', lambda q: str(value(q[0])), re.sub(r'\b(0x[0-9a-f]+|\d+)u\b', r'\1', x)))
    for slot, fn in re.findall(r'^    \{(CIC_SLOT_\w+), (CIC_\w+), \(u32', core, re.M):       # the words we replace hold the functions we expect
        if m.b.u32(value(slot)) != new[fn]: still.append((slot, '', hex(value(slot)), 'does not hold ' + fn))
    for name, *rest in still: print('  open: %-26s %s' % (name, ' '.join(str(x) for x in rest)))
    if still: raise SystemExit('%s: %d open, nothing written' % (build, len(still)))
    path = HEADER.parent / 'hmi' / (build + '.h'); path.parent.mkdir(exist_ok=True)
    path.write_text('/* HmiMain %s: made by tools/cic_port.py from the local dump. Do not edit. */\n%s\n#undef CIC_FUNCTIONS\n#define CIC_FUNCTIONS { \\\n%s\n}\n' % (build, '\n'.join(lines), '\n'.join(rows)), encoding='utf-8', newline='\n')
    print('%s\n  %d numbers, none open. In known() of installer/nbttool.c: {0x%08xu, "%s"}' % (path.relative_to(ROOT).as_posix(), len(lines) + len(rows), fnv(m.b.d[:HEAD]), build))


def compare(build):
    m = Map(build); src = HEADER.read_text(encoding='utf-8'); n = m.a.text[4] // 2
    print('code: %.1f %% the same' % (100 * sum(r[1] - r[0] for r in m.runs) / n))
    names = re.findall(r'"(_ZTV\w+)"', src); print('tables of the windows we use: %d' % len(names))
    for name in names:
        if name not in m.b.names: print('  %s is missing' % name); continue
        a, b = m.a.names[name], m.b.names[name]; X, Y = [], []
        for i in range(80):
            p, q = m.a.u32(a + 4 * i), m.b.u32(b + 4 * i)
            if p is None or q is None: break
            code = p > BASE + 0x100 and p < 0x9160000; X.append(m.code(p)[0] if code else p if p > 0xFFFF0000 or p < 0x10000 else 0); Y.append(q if code or q > 0xFFFF0000 or q < 0x10000 or BASE < q < 0x9000000 else 0)
        for op, i, j, k, l in difflib.SequenceMatcher(None, X, Y, autojunk=False).get_opcodes():
            if op in ('insert', 'delete') and i < len(X) - 1: print('  %s: %s at word %d (%d -> %d words)' % (name, op, i, j - i, l - k))
    moved = collections.defaultdict(collections.Counter)
    for first, last, shift in m.runs:           # numbers of 16 bits in the code of the windows
        for i in range(max(first, (0x89E0000 - BASE) // 2), min(last, (0x8AB0000 - BASE) // 2)):
            at = BASE + 2 * i; w = m.a.word(at)
            if w >> 12 == 9: p = m.a.word(at + 4 + 2 * (w & 255)); moved[p][m.b.word(at + 2 * shift + 4 + 2 * (m.b.word(at + 2 * shift) & 255)) - p] += 1
    ours = {int(x) for x in re.findall(r'^#define CIC_\w+\s+(\d{3,4})u?\b', src, re.M)}
    total = collections.Counter(); [total.update(c) for c in moved.values()]
    print('offsets in objects: %d compared, %d others' % (sum(total.values()), sum(total.values()) - total[0]))
    for p in sorted(ours & set(moved)):
        if set(moved[p]) != {0}: print('  %5d: %s' % (p, ', '.join('%+d %d times' % x for x in moved[p].most_common(3))))
    A, B = ({i: hashlib.md5(d[o:o + s]).digest() for t, i, o, s in resdb.index(d) if t == 2} for d in ((REF_RES / 'ResDB.bitmap').read_bytes(), (ROOT / 'dumps/hmi' / build / 'ResDB.bitmap').read_bytes()))
    there = set(B.values()); print('pictures: %d, same number and picture %d, another number %d, changed %d, missing %d' % (len(A), sum(B.get(i) == h for i, h in A.items()),
        sum(B.get(i) != h and h in there for i, h in A.items()), sum(i in B and B[i] != h and h not in there for i, h in A.items()), sum(i not in B and h not in there for i, h in A.items())))


def lab(build):
    m = Map(build); out = WORK / build / 'sh4vm'; shutil.rmtree(out, ignore_errors=True); out.mkdir(parents=True); still = {}; n = set()

    def to(q):
        b, why = m.at(int(q[0], 16)); n.add(q[0])
        if why != 'SURE': still[q[0]] = b and hex(b), why
        return hex(b) if b else q[0]
    for p in sorted((ROOT / 'tools/sh4vm').iterdir()):
        if not p.is_file(): continue
        s = p.read_bytes().decode()
        if p.suffix == '.py':
            s = re.sub(ADDRESS + r'\b', to, s).replace("DUMP / 'ifs2_raw/usr/Hmi/bin/HmiMain'", "ROOT / 'dumps/hmi/%s/HmiMain'" % build)
            s = s.replace('RES = (', "RES = ('dumps/hmi/%s', " % build).replace('/work/dumps/stick_v14/res/ResDB.model', '/work/dumps/hmi/%s/ResDB.model' % build)
        (out / p.name).write_bytes(s.encode())
    print('%s: %d addresses, not sure of %d (numbers that are no addresses may be among them)' % (out.relative_to(ROOT).as_posix(), len(n), len(still)))
    for x, why in still.items(): print('  ', x, *why)


if __name__ == '__main__':
    what = {'compare': compare, 'make': make, 'lab': lab}
    if len(sys.argv) != 3 or sys.argv[1] not in what: raise SystemExit(__doc__)
    if not (ROOT / 'dumps/hmi' / sys.argv[2] / 'HmiMain').is_file(): raise SystemExit('dumps/hmi/%s/HmiMain is not there' % sys.argv[2])
    what[sys.argv[1]](sys.argv[2])
