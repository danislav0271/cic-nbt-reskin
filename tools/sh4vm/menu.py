"""The stock main menu in the PC lab: the real background and list peers in real windows, with a real table model.
The rectangles are those of ResDB.model record 2001 (containers 9001 and 9002)."""
import struct
from gfx import Lab, M, png  # noqa: F401

CELL_NEW, STR_NEW = 0x88FB67C, 0x81F98F8
UPDATE, INVALIDATE = 0x8AE39F0, 0x8AC5358


class Menu(Lab):
    def __init__(self, texts, extra=()):
        super().__init__(extra)
        self.start_graphics()
        make = lambda name: self.vcall(self.lookup(name), 8)
        self.container = make('_ZN13CHmiContainer7FACTORYE')
        self.list = make('_ZN8CHmiList7FACTORYE')
        self.bg = make('_ZN28CPeerL6ApplicationBackground7FACTORYE')            # CPeerWindow base: object + 36
        self.menu = make('_ZN19CPeerL6MainMenuList7FACTORYE')                   # CPeerWindow base: object + 4
        self.model = self.table(texts)
        self.w32(self.list + 176, self.model); self.w32(self.list + 172, 0)     # its table, its selected row
        # the screen the windows belong to: +24 its list of windows, +48 its layer, +20 not 0 = no invalidates
        self.screen = self.malloc(512)
        self.vcall(self.bg, 4 * 6, self.screen, self.rect(0, 0, 1280, 480), 0, 0)
        self.w32(self.list + 180, self.menu - 4)                                 # as 0x88efe00 links them
        self.vcall(self.menu - 4, 4 * 14, self.list)                             # setOwner
        self.vcall(self.menu, 4 * 6, self.screen, self.rect(330, 0, 950, 480), 0, 0)
        self.vcall(self.menu, 4 * 8, self.bg - 36)                               # child window of the background

    def rect(self, x, y, w, h): a = self.malloc(16); self.put(a, struct.pack('<4i', x, y, w, h)); return a

    def ustr(self, text):                               # THmiString<unsigned short>: pointer to a counted UTF-16 text
        d = text.encode('utf-16-le'); n = len(d) // 2
        a = self.malloc(12 + len(d) + 2)
        self.put(a, struct.pack('<3I', 1000, n, n) + d + b'\0\0')
        return a + 12

    def cell(self, value):                              # a text, or a text id
        a = self.malloc(24); self.call(CELL_NEW, a)
        if isinstance(value, int): self.w32(a + 4, 2); self.w32(a + 12, value)
        else:
            s = self.malloc(4); self.w32(s, self.ustr(value)); self.w32(a + 4, 1); self.w32(a + 12, s)
        return a

    def table(self, texts):
        """A CDefaultTableModel; its cells are answered here (slot 6), its counts are its own (slots 2 and 4)."""
        vt = self.lookup('_ZTV18CDefaultTableModel') + 8
        own = vt - 8                                     # its own table: core.so accepts only tables of HmiMain
        m = self.malloc(256); self.w32(m, own + 8); self.w32(m + 4, len(texts)); self.w32(m + 8, 1)
        self.texts = list(texts)
        def value(c):
            row, out = c.r[5], c.r[7]
            if row >= len(self.texts): return 0
            t = self.texts[row]
            c.w32(out + 4, 2 if isinstance(t, int) else 1)
            if isinstance(t, int): c.w32(out + 12, t)
            else: s = c.malloc(4); c.w32(s, c.ustr(t)); c.w32(out + 12, s)
            return 1
        self.w32(own + 8 + 24, self.hook('model.getValue', value))
        self.w32(own + 8 + 48, self.hook('model.rowFlag', lambda c: 1))
        return m

    def add_bar(self, clock='21'):
        """The stock status bar (CPeerL6StatusbarNormal) above the menu. Not real: its owner and the state it shows; one text is set."""
        for f in (0x8A59A7C, 0x8A59F2C, 0x8A5A0F8, 0x8A5A304, 0x8A5A164): self.brk_at(f, lambda c: 0)      # from the state to its parts
        table, zero, owner = self.malloc(1024), self.malloc(4096), self.malloc(64); part = self.malloc(64)
        self.w32(owner, table); self.w32(part, table)
        for i in range(0, 1024, 4): self.w32(table + i, self.hook('owner%d' % i, lambda c, i=i: part if i == 224 else zero))
        self.bar = self.vcall(self.lookup('_ZN22CPeerL6StatusbarNormal7FACTORYE'), 8)           # its window part: object + 4
        obj = self.bar - 4
        self.w32(obj + 0x15C, owner)
        for i in range(624, 656, 4): self.w32(obj + i, zero)                                    # fields of the state
        self.vcall(self.bar, 4 * 6, self.screen, self.rect(750, 6, 452, 44), 0, 0)
        self.vcall(self.bar, 4 * 10, 1)
        text = self.malloc(4); self.w32(text, self.ustr(clock)); self.clock = (obj + 2440, text)
        return obj

    def show(self, on=1):
        for p in (self.bg, self.menu): self.vcall(p, 4 * 10, on)

    def update(self): self.call(UPDATE, 1, 0, limit=400_000_000); self.ms += 33

    def focus(self, row):
        """What the wheel does: CHmiList::select. (The peer's own setFocus is the first row on the screen.)"""
        self.vcall(self.list, 4 * 69, row, 0)
        assert self.vcall(self.list, 4 * 70) == row
