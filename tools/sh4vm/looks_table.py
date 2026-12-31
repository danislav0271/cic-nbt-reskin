"""All look ids of HmiMain (1107) with their peer class, from the registry its constructors build."""
import struct
from cic import *
c = Cic()
fac = {a: n[3:].split('7FACTORYE')[0].lstrip('0123456789') for n, (a, s) in c.hmi.defs.items() if n.endswith('7FACTORYE') and 'Peer' in n}
d = c.get(0x30000000, c.brk - 0x30000000)
w = struct.unpack('<%dI' % (len(d) // 4), d)
best = {w[i]: fac[w[i + 1]] for i in range(len(w) - 1) if w[i + 1] in fac and 0 < w[i] < 0x10000}
for k in sorted(best): print(k, best[k])
