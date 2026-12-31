"""Which peer class draws which look id: reads the factory registry that HmiMain's own constructors build."""
import struct, sys
from cic import *
c = Cic()
fac = {}
for name, (a, s) in c.hmi.defs.items():
    if name.endswith('FACTORYE') and 'CPeer' in name: fac[a] = name
want = [int(x, 0) for x in sys.argv[1:]] or [0xbe1, 0x138e, 0x138b]
regions = [(0x9160000, 0x9360000), (0x30000000, c.brk)]
for lo, hi in regions:
    d = bytearray()
    for a in range(lo, hi, 4096):
        try: d += c.get(a, 4096)
        except Exception: d += bytes(4096)
    w = struct.unpack('<%dI' % (len(d) // 4), bytes(d))
    for i, v in enumerate(w):
        if v in want:
            near = [(j, fac[w[i + j]]) for j in range(-6, 7) if 0 <= i + j < len(w) and w[i + j] in fac]
            print(hex(v), 'at', hex(lo + 4 * i), near, [hex(x) for x in w[i - 2:i + 6]])
print(len(fac), [(hex(a), n) for a, n in fac.items() if 'MainMenu' in n or 'Background' in n])
