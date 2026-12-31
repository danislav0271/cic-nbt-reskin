#!/usr/bin/env python3
"""plugin/nbt/nbt_cic.h against the car's HmiMain (local dump): every fingerprint, table and table word core.so relies on."""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
elf = (ROOT / 'dumps/stick_v14/ifs2_raw/usr/Hmi/bin/HmiMain').read_bytes()
text = (ROOT / 'plugin/nbt/nbt_cic.h').read_text(encoding='utf-8')
phoff, = struct.unpack_from('<I', elf, 28)
size, count = struct.unpack_from('<HH', elf, 42)
load = [p for p in (struct.unpack_from('<8I', elf, phoff + i * size) for i in range(count)) if p[0] == 1]


def get(at, n):
    for _, off, va, _, fs, *_ in load:
        if va <= at and at + n <= va + fs: return elf[off + at - va:off + at - va + n]
    raise SystemExit('%#x is not in the file' % at)


def fnv(data):
    h = 0x811C9DC5
    for b in data: h = (h ^ b) * 0x01000193 & 0xFFFFFFFF
    return h


number = {k: int(v, 16) for k, v in re.findall(r'#define (CIC_\w+)\s+(0x[0-9a-f]+)u?\b', text)}
bad = 0
rows = re.findall(r'\{ (CIC_\w+), (\d+)u, (0x[0-9a-f]+)u \}', text)
for name, n, want in rows:
    if fnv(get(number[name], int(n))) != int(want, 16): bad += 1; print('FAIL', name, hex(fnv(get(number[name], int(n)))))
called = set(re.findall(r'nbt_hmi\((CIC_\w+)|\)(CIC_\w+)\)\(', ''.join((ROOT / 'plugin/nbt' / n).read_text(encoding='utf-8') for n in ('nbt_core.c', 'nbt_chip.c', 'nbt_menu.c', 'nbt_panel.c', 'nbt_pics.c'))))
for name in sorted({a or b for a, b in called} - {r[0] for r in rows}): bad += 1; print('FAIL no fingerprint for', name)
# every row of HOOKS in nbt_core.c: its table word holds the function it names; the word is an expression of numbers
core = (ROOT / 'plugin/nbt/nbt_core.c').read_text(encoding='utf-8')
hooks = re.findall(r'^    \{(CIC_SLOT_\w+), (CIC_\w+), \(u32', core, re.M)
def value(name):
    e = re.search(r'#define %s\s+(\(.*?\)|0x\w+)' % name, text).group(1)
    e = re.sub(r'CIC_\w+', lambda m: str(value(m[0])), re.sub(r'\b(0x[0-9a-f]+|\d+)u\b', r'\1', e))
    assert re.fullmatch(r'[0-9a-fx+* ()]+', e), e
    return eval(e)
words = [(n, value(s)) for s, n in hooks] + [('CIC_IMPORT_COLOUR_LAZY', number['CIC_IMPORT_COLOUR'])]
if len(hooks) < 20: bad += 1; print('FAIL only', len(hooks), 'hooks found')
if len({at for _, at in words}) != len(words): bad += 1; print('FAIL a table word twice')
for name, at in words:
    if struct.unpack('<I', get(at, 4))[0] != number[name]: bad += 1; print('FAIL table word of', name, hex(at))
print('FAILED (%d)' % bad if bad else 'ALL PASSED (%d functions, %d table words)' % (len(rows), len(words)))
sys.exit(bool(bad))
