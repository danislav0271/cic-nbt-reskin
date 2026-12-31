"""A real CIC screen in the PC lab: HmiMain's own CHmiContainer::load (0x88f9d84) builds it from the car's ResDB.model.
Not real: the filter that says which controls exist (all do), the tables of the lists (rows are given), the texts' source.

  python3 screen.py ID [out.png]        # e.g. 15002
"""
import struct
import sys

from cic import car_path
from gfx import Lab
from menu import INVALIDATE, UPDATE, Menu
from vm import Fault, s32

MODEL = '/work/dumps/stick_v14/res/ResDB.model'


def records():
    sys.path.insert(0, '/work/tools')
    import cic_model
    return cic_model.records()


class Screen(Menu):
    def __init__(self, extra=()):
        Lab.__init__(self, extra)
        self.start_graphics()
        self.screen = self.malloc(512)
        self.screen_parts()

    def screen_parts(self):
        """What a loaded screen asks for (also for sub.py, where the main menu is there as well)."""
        self.w32(0x92E8670, self.cs('/usr/Hmi/data/ro'))   # CHmiFontManager::m_Path
        t, o = self.malloc(320), self.malloc(64); self.w32(o, t)
        for i in range(80): self.w32(t + 4 * i, self.hook('filter%d' % i, lambda c: 1))
        self.brk_at(0x890CF08, lambda c: o)
        self.brk_at(0x8AC9994, self.text_of)             # CHmiText id -> string: the car's text database, language `lang`
        self.lang = 2
        # The desktop (CHmiDesktop::getInstance 0x895f8fc) is not built here. The panel asks it two things for the arrows of its
        # controller: is there a panel to go to (0x8962f00: walks the open panels; 0x8962f84: asks the history at +428)?
        desk = self.malloc(1024); self.arrows = [1, 1]
        self.brk_at(0x895F8FC, lambda c: desk)
        self.brk_at(0x8962F00, lambda c: c.arrows[0]); self.brk_at(0x8962F84, lambda c: c.arrows[1])

    def prepare(self): super().prepare(); self.screen_hooks()

    def screen_hooks(self):
        tls = self.tls = {}; H = self.hook
        H('pthread_self', lambda c: 1); H('SignalProcmask_r', lambda c: 0)      # setjmp in FreeType
        def put(c): tls[c.r[4]] = c.r[5]; return 0
        def key(c): tls['n'] = tls.get('n', 0) + 1; c.w32(c.r[4], tls['n']); return 0
        def fopen(c):
            p = car_path(c.cstr(c.r[4])); c.opened.append((c.cstr(c.r[4]), str(p) if p else None))
            if not p: return 0
            f = c.malloc(16); fonts[f] = open(p, 'rb'); return f
        def fread(c):
            d = fonts[c.r[7]].read(c.r[5] * c.r[6]); c.put(c.r[4], d) if d else None; return len(d) // max(c.r[5], 1)
        fonts = {}
        H('fopen', fopen); H('fread', fread); H('fclose', lambda c: (fonts.pop(c.r[4]).close(), 0)[1])
        H('fseek', lambda c: (fonts[c.r[4]].seek(s32(c.r[5]), c.r[6]), 0)[1]); H('ftell', lambda c: fonts[c.r[4]].tell())
        # libfribidi is not in the dump: a text written from left to right stays as it is, which is all it would do here
        def same(c): c.put(c.r[7], c.get(c.r[4], 2 * c.r[5])); return 1
        for n in ('fribidi_log2vis', 'fribidi_log2vis_precutting', 'fribidi_log2vis_postcutting'): H(n, same)
        H('fribidi_remove_bidi_marks', lambda c: c.r[5])
        H('pthread_setspecific', put); H('pthread_getspecific', lambda c: tls.get(c.r[4], 0)); H('pthread_key_create', key)

    def cs(self, text):                                 # THmiString<char>
        a = self.malloc(16 + len(text)); self.put(a, struct.pack('<3I', 1000, len(text), len(text)) + text.encode() + b'\0'); return a + 12

    def text_of(self, c):
        import cic_text
        i = c.u32(c.r[4]) & 0xFFFFFF
        e = cic_text.table(self.lang).get(i)
        c.w32(c.r[5], c.ustr(cic_text.decode(*e) if e else '?%d' % i)); return 0

    def lay_out(self, cont):
        """The places of the rows by the CIC's own CPrcL6VLayoutManager: constructor 0x8993504 (stops at a list of listeners that
        is not there; the fields are set by then), container and scroll bar 0x89937dc, its children 0x89938c8, layout 0x8994338."""
        gauge = next((o for _, o, k, _, _, _ in self.controls(cont) if k == 'CHmiGauge'), 0)
        m = self.manager = self.malloc(512)
        try: self.call(0x8993504, m)
        except Fault: pass
        assert self.call(0x89937DC, m, cont, gauge, limit=100_000_000) == 1
        self.call(0x89938C8, m, limit=200_000_000); self.call(0x8994338, m, limit=200_000_000)
        return m

    def load_screen(self, cid):
        """The top container with this id; every control below it with its peer."""
        k = b'\x0dCHmiContainer' + struct.pack('>I', cid)
        rec = next(b for b in records().values() if k in b)
        d = self.malloc(len(rec)); self.put(d, rec)
        s = self.malloc(32); self.w32(s, self.lookup('_ZTV16CHmiMemoryStream') + 8)
        self.w32(s + 4, d); self.w32(s + 8, rec.index(k) + 14); self.w32(s + 12, len(rec))
        cont = self.vcall(self.lookup('_ZN13CHmiContainer7FACTORYE'), 8)
        self.w32(cont + 192, self.screen)                # the screen of a top container (0x88f9378)
        assert self.vcall(cont, 4 * 4, s, limit=200_000_000) == 1
        self.read = self.u32(s + 8), rec
        return cont

    def controls(self, o, depth=0):
        """(depth, control, class, id, peer, its class) of a control and all below it."""
        p = self.vcall(o, 4 * 48)
        yield depth, o, self.cls(o), self.u32(o + 76), p, self.cls(p) if p else None
        if self.cls(o) == 'CHmiContainer':
            for i in range(self.vcall(o, 4 * 62)):       # its children (slots 60 and 62)
                k = self.vcall(o, 4 * 60, i)
                if k: yield from self.controls(k, depth + 1)

    def window(self, p):
        """The window record of a peer: 0x8ae9520(windows, &id, &record)."""
        a = self.malloc(8); self.w32(a, self.u32(p + 16)); self.call(0x8AE9520, self.call(0x8AE5524) + 28, a, a + 4)
        return self.u32(a + 4)


    def open_screen(self, cid, focus=0, tables=None):
        """Load, release (slot 18: loaded controls do not paint), lay out and give the focus-th row the focus (container slot 65)."""
        cont = self.load_screen(cid)
        for _, o, k, i, p, _ in self.controls(cont):
            if k == 'CHmiList' and tables and i in tables: self.w32(o + 176, self.table(tables[i])); self.w32(o + 172, 0)
            if p: self.vcall(p, 4 * 10, 1); self.vcall(p, 4 * 18, 0)
        self.vcall(cont, 4 * 23, 1, 0, 0, limit=200_000_000)       # setVisible 0x88f4f98: without it nothing below is focused
        self.lay_out(cont)
        self.rows = [o for _, o, k, _, p, pk in self.controls(cont) if k in ('CHmiList', 'CHmiButton') and pk != 'CPeerL6Separator']
        if self.rows: self.vcall(cont, 4 * 65, self.rows[focus], limit=100_000_000)
        self.vcall(cont, 4 * 36, 1, 0, limit=100_000_000)            # the desktop's part: this container has the focus
        self.back_peer = self.vcall(cont, 4 * 48)
        # CHmiDesktop::animationStep tells the panel how far it is open: event 8, 0 = open and in front (0x8a46302)
        if self.cls(self.back_peer).endswith('Background') and self.cls(self.back_peer) != 'CPeerL6ApplicationBackground': self.vcall(self.back_peer, 4 * 23, 8, 0, limit=200_000_000)   # by the window's table: its slot is 23 in every class
        return cont

    def paint(self): self.call(INVALIDATE, self.back_peer); self.log.clear(); self.call(UPDATE, 1, 0, limit=600_000_000)


if __name__ == '__main__':
    c = Screen(); cont = c.open_screen(int(sys.argv[1]) if len(sys.argv) > 1 else 15002, int(sys.argv[3]) if len(sys.argv) > 3 else 0)
    for d, o, k, i, p, pk in c.controls(cont): print('  ' * d, k, i, pk, [s32(x) for x in c.words(c.window(p) + 24, 4)] if p else '')
    for n in range(2): c.paint()
    print({a[0] for a in c.asserts}, [o for o in c.opened if not o[1]])
    c.shot(sys.argv[2] if len(sys.argv) > 2 else '/out/screen.png')
