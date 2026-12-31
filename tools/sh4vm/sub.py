"""core.so with a real submenu (screen.py) above the main menu (skin.py), where the car has it: the panel's window at x 330.
Not real: the desktop, which would load, move and focus the containers; we do what it calls."""
from screen import Screen
from skin import ROWS, Skin
from vm import s32

X = 330                                                  # GFXPOS_TBL_FOCUSED


class Sub(Skin):
    for n in ('screen_parts', 'screen_hooks', 'cs', 'text_of', 'lay_out', 'load_screen', 'controls', 'window', 'open_screen'):
        locals()[n] = getattr(Screen, n)
    del n

    def prepare(self): super().prepare(); self.screen_hooks()

    def __init__(self, texts=ROWS, **kw):
        super().__init__(texts, **kw)
        self.screen_parts()

    def open(self, *a): return super().open(*a)

    def place(self, x):
        """Not the CIC's own way to move a panel (CHmiDesktop::animationStep 0x896690c), but what comes out: x of its window record."""
        self.w32(self.window(self.back_peer) + 24, x)

    def sub(self, cid, focus=0, x=X):
        """A submenu comes in front."""
        self.cont = self.open_screen(cid, focus)
        self.place(x)
        self.panel = self.back_peer - 36
        return self.panel

    def split(self, cid, mode, kind=3, level=10):
        """A split screen, and what CSplitscreen::updateSplitscreen (0x89ab5ec) tells it. mode: 0 1 on a wide list, 2 3 beside a list, 4 5 beside the main menu, each
        map and text; kind: the colour; to the window, as 0x88f6d20 does; level: 0 = it has the focus, 10 = it has not. Without these events it looks as with the focus."""
        self.sub(cid, 0, 700)
        for event, value in ((150, mode), (13, kind), (8, level)): self.vcall(self.back_peer, 4 * 23, event, value, limit=200_000_000)
        self.w32(self.back_peer + 56, int(level == 0))    # the desktop's word for the focus
        self.w32(self.back_peer + 104, int(level == 0))   # the word CIC_WINDOW_FRONT (0x8ac504e) gives; in the car its container sets it with event 8
        return self.panel

    def at(self, p): return [s32(v) for v in self.words(self.window(p) + 24, 4)]
    def row(self, n): self.vcall(self.cont, 4 * 65, self.rows[n], limit=100_000_000)
    def sub_full(self): self.call(0x8AC5358, self.back_peer, 0); self.paint()
