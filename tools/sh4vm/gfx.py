"""Software screen for the PC lab: the gf_* and lmgr* calls HmiMain makes, on memory the interpreter can see.
Pixels are kept as the car's Carmine keeps them: a 32-bit pixel AARRGGBB is stored turned, as RRGGBBAA (car log of
cic-m-info, 2026-12-22). Blits here are plain copies or fills: enough to see where the stock HMI draws, not its look."""
import collections
import copy
import os
import struct
import zlib

from cic import Cic, M
from vm import Fault

VRAM, VRAM_SIZE = 0x50000000, 0x06000000
ZONE = int(os.environ.get('ZONE', 20480)) << 10                                          # all the video memory of HmiMain: carmine-l6-7785-1280x480.conf in IFS1, memzones: 3,34,20,..., "2: 20 MB BMW HMI"
FAR = int(os.environ.get('FAR', 22323)) << 10                                            # free in zone 1, "layermanager", at every refusal the car's driver has logged; 0 = none
W, H, HMI = 1280, 480, 256
# The chip works on its own, behind the CPU: what it is told is done here as late as the car may do it, when somebody really waits for it (gf_draw_finish between
# begin and end), or when the picture is taken over by the screen. Whoever writes or frees a picture that is still to be read is seen by it. LAZY=0: at once.
LAZY = os.environ.get('LAZY', '1') == '1'


def png(path, w, h, rgb):
    raw = b''.join(b'\0' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(raw, 3)) + chunk(b'IEND', b''))


class Surface:
    def __init__(self, sid, w, h, fmt, stride, addr, flags):
        self.sid, self.w, self.h, self.fmt, self.stride, self.addr, self.flags = sid, w, h, fmt, stride, addr, flags


class Chip:
    """How long the car's chip and CPU take, from its own logs (0.9.2 of 2026-12-24, cic-m-info 0.4.12), docs/CIC_HMI.md.
    A plain copy 10 ns for a pixel (measured). With alpha, or scaled: a textured square; a blit draws all of the picture and clips it, 1 pixel per clock of 266 MHz,
    and what is seen of it is read, mixed and written. One instruction 9 ns with all that waits for memory. What is shown waits for the end of a line of 1/60 s."""
    PLAIN, SEEN, CLIPPED, CPU, FRAME = 10e-6, 17e-6, 3.76e-6, 9e-6, 1000 / 59.94      # ms
    def __init__(self): self.on, self.free, self.busy, self.pixels, self.early = False, 0.0, 0.0, 0, []      # early: pictures shown before they were done, by so many ms
    def draw(self, c, plain, seen, clipped):
        if not self.on: return
        t = plain * self.PLAIN + seen * self.SEEN + clipped * self.CLIPPED
        self.free = max(self.free, c.clock_ms) + t; self.busy += t; self.pixels += plain + seen
    def finish(self, c):
        if self.on: c.clock_ms = max(c.clock_ms, self.free)
    def shown(self, c):
        """HmiMain sends its last commands and shows the buffer (0x8aecb6e, 0x8aecb9e): it does not wait. What is not drawn when the line comes is seen as it is."""
        if not self.on: return
        at = (int(c.clock_ms / self.FRAME) + 1) * self.FRAME
        if self.free > at: self.early.append(round(self.free - at, 1))
        c.clock_ms = at


class Lab(Cic):
    ZONE = ZONE
    shown = None                                         # called with every picture that is really seen
    # the time: what is set, and what the CPU needs since then (chip.on)
    @property
    def clock_ms(self): return self._ms + ((self.cpu.steps - self._at) * Chip.CPU if self.chip.on else 0)
    @clock_ms.setter
    def clock_ms(self, v): self._ms, self._at = v, self.cpu.steps
    @property
    def ms(self): return int(self.clock_ms)
    @ms.setter
    def ms(self, v): self.clock_ms = float(v)
    _ms, _at, chip = 1000.0, 0, Chip()
    def prepare(self):
        self.chip = Chip()
        self.lib.sh4_map(VRAM, VRAM_SIZE + 0x02000000)         # and more behind it, for tests that look into wrong memory
        self.vram, self.surf, self.ctx, self.log, self.updates, self.soft = VRAM, {}, {}, [], 0, 0
        self.zone, self.used, self.zone_used, self.zone_most, self.refused = 0, {}, 0, 0, 0
        self.far, self.far_used, self.dev = 0, {}, 0
        self.queue_, self.lazy, self.weight = [], LAZY, 255
        self.outside = collections.Counter()             # copies whose source lies beside its picture
        self.beyond = collections.Counter()              # the same for pictures smaller than the screen, and what is put beside them: fits()
        self.vfb = [Surface(100 + i, W, H, 0x1420, W * 4, self.valloc(W * H * 4), 0x01028079) for i in range(2)]
        self.back = 0
        H_ = self.hook
        def dev_attach(c):
            self.dev = c.malloc(0x400); c.w32(self.dev + 0x354, 2); c.w32(c.r[4], self.dev)      # libgf: the zone gf_surface_create takes, HmiMain has set 2
            if c.r[6]: c.w32(c.r[6], 2)
            return 0
        H_('gf_dev_attach', dev_attach)
        def disp_attach(c):
            c.w32(c.r[4], 0x600D0002)
            if c.r[7]: c.w32(c.r[7], 2); c.w32(c.r[7] + 4, 0); c.w16(c.r[7] + 8, W); c.w16(c.r[7] + 10, H)
            return 0
        H_('gf_display_attach', disp_attach)
        def select_zone(c): c.w32(c.r[4] + 0x354, c.arg(1)); return 0
        H_('gf_dev_select_zone', select_zone)
        for n in ('lmgrComponentConnect', 'lmgrHMIConnect', 'lmgrHMIDisconnect', 'lmgrRegisterDisplayable',
                  'lmgrUnregisterDisplayable', 'lmgrShowDisplayables', 'lmgrSetOpacity', 'lmgrSetSourceViewport',
                  'lmgrSetDestinationViewport', 'lmgrLockDisplay', 'lmgrUnlockDisplay', 'gf_context_set_antialias',
                  'gf_context_disable_antialias', 
                  'gf_context_set_penwidth', 'gf_context_set_bgcolor'): H_(n, lambda c: 0)
        def get_vfb(c): c.w32(c.r[5], self.vfb[self.back].sid); return 0
        H_('lmgrGetVfb', get_vfb)
        def update(c):
            self.deadlock('lmgrUpdateVfb')
            self.chip.shown(self); self.work(); self.updates += 1; self.back ^= 1
            if self.shown: self.shown()
            return 0
        H_('lmgrUpdateVfb', update)
        def handle(c, s): a = c.malloc(16); self.surf[a] = s; return a
        def by_sid(c): self.deadlock('gf_surface_attach_by_sid'); c.w32(c.r[4], handle(c, next(s for s in self.vfb if s.sid == c.r[6]))); return 0
        H_('gf_surface_attach_by_sid', by_sid)
        def create(c):
            self.deadlock('gf_surface_create')
            w, h, fmt = c.arg(2), c.arg(3), c.arg(4)
            st = (w * (1 if fmt == 8 else 2 if fmt == 0x1310 else 4) + 63) & ~63        # carmine_alloc_surface 0x144e0
            deny, self.deny = getattr(self, 'deny', 0), 0                    # a test: no memory for the next one
            near = c.arg(1) != self.dev or c.u32(self.dev + 0x354) == 2
            at = 0 if deny else self.zalloc(st * h) if near else self.falloc(st * h)
            if not at: self.refused += near; c.w32(c.r[4], 0); return 1          # libgf 0x12890: error 1
            self.made = getattr(self, 'made', 0) + 1
            c.w32(c.r[4], handle(c, Surface(1000 + self.made, w, h, fmt, st, at, 0x28))); return 0
        H_('gf_surface_create', create)
        def attach(c):
            c.w32(c.r[4], handle(c, Surface(0, c.arg(2), c.arg(3), c.arg(5), c.arg(4), c.arg(7), 0))); return 0
        H_('gf_surface_attach', attach); 
        def reattach(c):                                 # the surface of the next glyph: same handle, other picture
            t = self.surf[c.r[4]]; t.w, t.h, t.stride, t.addr = c.arg(1), c.arg(2), c.arg(3), c.arg(5); return 0
        H_('gf_surface_reattach', reattach)
        def free(c):
            self.deadlock('gf_surface_free')
            s = self.surf.pop(c.r[4], None)
            if s and (s.addr in self.used or s.addr in self.far_used) and any(s.addr in used for used, _ in self.queue_): self.bad('frees a picture the chip still needs')
            if not s: self.bad('frees a picture twice: %#x' % c.r[4])
            if s and s.addr in self.used: self.zone_used -= self.used.pop(s.addr)
            if s: self.far_used.pop(s.addr, None)
            return 0
        H_('gf_surface_free', free)
        def info(c):
            s = self.surf[c.r[4]]
            c.put(c.r[5], struct.pack('<IiiIIIQiII6I', s.sid, s.w, s.h, s.fmt, s.stride, s.addr, s.addr & 0x0FFFFFFF, 0, 0, s.flags, *[0] * 6))
            return c.r[5]
        H_('gf_surface_get_info', info)
        def ctx_new(c): a = c.malloc(16); self.ctx[a] = dict(surf=0, fg=0, clip=None, alpha=None, planes=None); c.w32(c.r[4], a); return 0
        H_('gf_context_create', ctx_new); H_('gf_context_free', lambda c: 0)
        def ctx_set(key, get):
            def fn(c): self.ctx[c.r[4]][key] = get(c); return 0
            return fn
        H_('gf_context_set_surface', ctx_set('surf', lambda c: c.r[5]))
        H_('gf_context_set_fgcolor', ctx_set('fg', lambda c: c.r[5]))
        def clipping(c):
            """libgf 0x6d00: the numbers are compared without a sign; an area that is none is error 7, and the one of before stays."""
            x1, y1, x2, y2 = (c.arg(i) for i in range(1, 5))
            if x1 > x2 or y1 > y2: self.bad('gf_context_set_clipping refuses %s, the last area stays' % (tuple(c.sarg(i) for i in range(1, 5)),)); return 7
            self.ctx[c.r[4]]['clip'] = tuple(c.sarg(i) for i in range(1, 5)); return 0
        H_('gf_context_set_clipping', clipping)
        H_('gf_context_set_alpha', ctx_set('alpha', lambda c: c.words(c.r[5], 8) if c.r[5] else None))
        H_('gf_context_disable_alpha', ctx_set('alpha', lambda c: None)); H_('gf_context_set_filter', ctx_set('filter', lambda c: c.r[5] > 1))
        H_('gf_context_set_planemask', ctx_set('planes', lambda c: c.r[5])); H_('gf_context_disable_planemask', ctx_set('planes', lambda c: None))
        # libgf.so.1 of the car: begin (0x8ba0) takes a mutex that all processes share, error 8 when we have it already; end (0x8ce0) without
        # begin does nothing; whoever keeps it stops the layer manager and the map. What is not allowed goes to self.wrong.
        self.begun, self.finished, self.wrong = 0, 0, {}
        def begin(c):
            if self.begun: self.bad('begin twice'); return 8
            self.begun = 1; return 0
        def end(c): self.begun = 0; return 0
        H_('gf_draw_begin', begin); H_('gf_draw_end', end)
        def finish(c):
            if not self.begun: self.bad('finish without begin')
            else: self.work()
            self.finished += 1; self.chip.finish(self); return 0
        H_('gf_draw_flush', lambda c: 0); H_('gf_draw_finish', finish)
        def rect(c):
            if not self.begun: self.bad('draws without begin')
            x1, y1, x2, y2 = (c.sarg(i) for i in range(1, 5))
            self.log.append(('rect', x1, y1, x2, y2, hex(self.ctx[c.r[4]]['fg'])))
            self.fill(dict(self.ctx[c.r[4]], origin=(x1, y1)), x1, y1, x2, y2); return 0
        H_('gf_draw_rect', rect)
        def blit(c):
            if not self.begun: self.bad('draws without begin')
            s = self.surf.get(c.r[5]); x1, y1, x2, y2, dx, dy = (c.sarg(i) for i in range(3, 9))
            if not s: self.bad('copies from a picture that was freed, or never made: %#x' % c.r[5])          # libgf reads it: in the car this can be the end
            if c.r[6] and c.r[6] not in self.surf: self.bad('copies into a picture that was freed: %#x' % c.r[6]); return 0
            self.log.append(('blit', s and (s.w, s.h, hex(s.fmt)), x1, y1, x2, y2, dx, dy, self.ctx[c.r[4]]['alpha'] is not None))
            ctx = self.ctx[c.r[4]]
            # A target of its own: the HMI fills its cached pictures so while the clipping of the last paint is still set.
            if c.r[6]: ctx = dict(ctx, surf=c.r[6], clip=None)
            if s and ctx['alpha'] and s.stride & (s.stride - 1):      # the driver leaves it to libffb (carmine_ctx_blit 0xc75c)
                self.soft += (x2 - x1 + 1) * (y2 - y1 + 1); self.log.append(('soft', s.w, s.h, x1, y1, x2, y2, dx, dy))
            if s: self.copy_blit(ctx, s, x1, y1, x2, y2, dx, dy)
            return 0
        H_('gf_draw_blit2', blit)
        def scaled(c):
            if not self.begun: self.bad('draws without begin')
            s = self.surf.get(c.r[5]); a = [c.sarg(i) for i in range(3, 11)]; ctx = self.ctx[c.r[4]]
            self.log.append(('scaled', s and (s.w, s.h), *a))
            assert s, 'gf_draw_blitscaled without a picture'
            if getattr(self, 'no_scaling', 0): self.log.pop(); return 1
            # libgf 0x9804..0x9858: rectangle and blit2 are cut by the CPU, this one gets the common area of clipping and target as the chip's own clipping, and nobody looks
            # whether there is one. Beside it the chip clips nothing: what is higher than the screen goes on through the memory behind it (car, 2026-12-25: 5120 bytes a row).
            k = ctx['clip'] or (0, 0, W - 1, H - 1)
            if max(k[0], a[4]) > min(k[2], a[6]) or max(k[1], a[5]) > min(k[3], a[7]): self.bad('scales to %s, beside its clipping %s' % (tuple(a[4:]), k) if len(self.wrong) < 40 else 'scales beside its clipping')
            if s.stride & (s.stride - 1) or s.h & (s.h - 1):    # carmine_ctx_scaled_blit 0xc984 leaves it to libffb; the height: 0xbea4..0xbece
                self.soft += (a[6] - a[4] + 1) * (a[7] - a[5] + 1); self.log.append(('soft', s.w, s.h, *a))
            # One to one the chip divides by the sides of its rectangle. Seen in the car (0.11.1, 128 frames): one of 308 lines takes a line twice, between the 108th and the 146th;
            # 58, 108, 158, 208, 258 and 358 do not. Which others do is not known: only powers of two are exact, and HmiMain's own copies have no others.
            w, h = a[2] - a[0], a[3] - a[1]; core = getattr(self, 'core', None)
            if (w, h) == (a[6] - a[4] + 1, a[7] - a[5] + 1) and (w & (w - 1) or h & (h - 1)) and core and core.lo <= self.cpu.pr < core.hi:
                self.bad('one to one with sides that are no powers of two')
                if h == 308:
                    cut = 127; self.copy_scaled(ctx, s, a[0], a[1], a[2], a[1] + cut, a[4], a[5], a[6], a[5] + cut - 1)
                    self.copy_scaled(ctx, s, a[0], a[1] + cut - 1, a[2], a[3] - 1, a[4], a[5] + cut, a[6], a[7]); return 0
            self.copy_scaled(ctx, s, *a); return 0
        H_('gf_draw_blitscaled', scaled)
        for n in ('gf_draw_poly_fill', 'gf_draw_polyline'):
            H_(n, lambda c, n=n: (self.log.append((n, c.r[6], [v - (v >> 31 << 32) for v in c.words(c.r[5], 2 * min(c.r[6], 64))])), 0)[1])      # points; not painted

    def deadlock(self, what):
        """These wait for io-display or the layer manager, and those for the mutex of gf_draw_begin: in the car everything stands still (0.9.1), so here it ends."""
        if self.begun: raise Fault('%s while we have the chip: %s' % (what, ' < '.join(self.stack(6))))

    def bad(self, what):
        key = what, ' < '.join(x.split('!')[1].split('(')[0] + '(' + x.split('(')[1] for x in self.stack(5))
        self.wrong[key] = self.wrong.get(key, 0) + 1

    def zalloc(self, n):
        """First fit in HmiMain's own zone, whole pages; 0 = full."""
        n = (n + 4095) & ~4095
        if not self.zone: self.zone = self.valloc(self.ZONE)
        at = self.zone
        for a in sorted(self.used):
            if a - at >= n: break
            at = a + self.used[a]
        if at + n > self.zone + self.ZONE: return 0
        self.used[at] = n; self.zone_used += n; self.zone_most = max(self.zone_most, self.zone_used)
        return at

    def falloc(self, n):
        """The same in the layer manager's zone: 21.8 MB are free there in the car."""
        n = (n + 4095) & ~4095
        if not self.far: self.far = self.valloc(FAR)
        at = self.far
        for a in sorted(self.far_used):
            if a - at >= n: break
            at = a + self.far_used[a]
        if at + n > self.far + FAR: return 0
        self.far_used[at] = n; return at

    def valloc(self, n): a = self.vram; self.vram += (n + 0xFFFF) & ~0xFFFF; assert self.vram <= VRAM + VRAM_SIZE; return a

    def work(self):
        """The chip has done all it was told."""
        todo, self.queue_ = self.queue_, []
        for _, f in todo: f()
    def to_chip(self, used, f):
        if self.lazy: self.queue_.append((tuple(s.addr for s in used if s), f))
        else: f()

    def clip(self, ctx, x1, y1, x2, y2):
        s = copy.copy(self.surf[ctx['surf']])
        cx1, cy1, cx2, cy2 = ctx['clip'] or (0, 0, s.w - 1, s.h - 1)
        # An area that ends before it begins, or lies beside the picture: the chip does not take that for nothing, it goes on through the memory (car, 2026-12-25:
        # two digits of the clock as white strips in every picture behind the screen, one row of 5120 bytes after the other).
        if cx2 < cx1 or cy2 < cy1: self.bad('draws in an area that is no area: %s' % ((cx1, cy1, cx2, cy2),))
        if x2 < x1 or y2 < y1: self.bad('draws something without a size: %s' % ((x1, y1, x2, y2),))
        if s.w >= W and (cx1 < 0 or cy1 < 0 or cx2 >= s.w or cy2 >= s.h) and (cx1 != cx2 or cy1 != cy2): self.bad('draws in an area beside the screen: %s' % ((cx1, cy1, cx2, cy2),))
        return s, max(x1, cx1, 0), max(y1, cy1, 0), min(x2, cx2, s.w - 1), min(y2, cy2, s.h - 1)

    def fill(self, ctx, x1, y1, x2, y2):
        s, x1, y1, x2, y2 = self.clip(ctx, x1, y1, x2, y2)
        if x2 < x1 or s.fmt != 0x1420: return
        p = ctx['fg']; p = ((p << 8) | (p >> 24)) & M
        row = struct.pack('<I', p) * (x2 - x1 + 1)
        mask = copy.copy(ctx['alpha'] and self.surf.get(ctx['alpha'][3]))
        def go():
            for y in range(y1, y2 + 1):
                at = s.addr + y * s.stride + 4 * x1
                if mask: self.masked(ctx, mask, at, row, x1, y, x2 - x1 + 1)
                else: self.put(at, row)
        self.to_chip((s, mask), go)

    def masked(self, ctx, mask, at, row, x, y, n):
        """A colour through an 8-bit picture (icons and texts: mode 0x80102, gf_alpha_t.map); words 1 and 2: where in the
        map the rectangle's corner is (seen on the glyphs, which share one map)."""
        X, Y = ctx['origin']
        m = self.get(mask.addr + (y - Y + ctx['alpha'][2]) * mask.stride + x - X + ctx['alpha'][1], n)
        k = ctx['alpha'][4] & 255 if ctx['alpha'][0] & 0x40000 else 255      # 0xc0102: the opacity of the window, too
        if k < 255: m = bytes(a * k // 255 for a in m)
        if not any(m): return
        d = bytearray(self.get(at, 4 * n))
        for i, a in enumerate(m):
            if a:
                for k in 1, 2, 3: d[4 * i + k] = (row[k] * a + d[4 * i + k] * (255 - a)) // 255
        self.put(at, bytes(d))

    def blend_of(self, ctx, mode):
        """devg-carmine.so 0xd0a0: 0x100 = the source times its alpha, 0x600 = as it is; the plane mask says which bytes are written."""
        if mode & 0xff00 != 0x600: return 1
        return 4 if ctx['planes'] == 0xffffff else 2

    def fits(self, s, x1, y1, x2, y2):
        """A picture of ours that is too small for what is put into it, or taken out of it (review of 0.11.10): the driver may cut it or refuse it."""
        if s.w < W and s.fmt != 8 and (x1 < 0 or y1 < 0 or x2 >= s.w or y2 >= s.h): self.beyond[s.w, s.h, x1, y1, x2, y2] += 1

    def copy_blit(self, ctx, src, x1, y1, x2, y2, dx, dy):
        s, cx1, cy1, cx2, cy2 = self.clip(ctx, dx, dy, dx + x2 - x1, dy + y2 - y1); self.fits(s, dx, dy, dx + x2 - x1, dy + y2 - y1)
        area = max(0, cx2 - cx1 + 1) * max(0, cy2 - cy1 + 1)
        if area and (x1 + cx1 - dx < 0 or y1 + cy1 - dy < 0 or x1 + cx2 - dx >= src.w or y1 + cy2 - dy >= src.h): self.outside[src.w, src.h, x1, y1, x2, y2] += 1       # libgf cuts it (0x92d2); here it would read beside the picture
        if ctx['alpha']: self.chip.draw(self, 0, area, (1 << (src.w - 1).bit_length()) * (1 << (src.h - 1).bit_length()) - area)
        else: self.chip.draw(self, area, 0, 0)
        if cx2 < cx1 or src.fmt != s.fmt or s.fmt not in (8, 0x1420): return
        n = cx2 - cx1 + 1; src = copy.copy(src)
        if s.fmt == 8:
            # a letter on its way to the others: HmiMain draws the next one into the same memory (gf_surface_reattach) at once, so the driver has taken it
            taken = [self.get(src.addr + (y1 + y - dy) * src.stride + x1 + cx1 - dx, n) for y in range(cy1, cy2 + 1)] if not src.sid else None
            def bytes_():
                for y in range(cy1, cy2 + 1): self.put(s.addr + y * s.stride + cx1, taken[y - cy1] if taken else self.get(src.addr + (y1 + y - dy) * src.stride + x1 + cx1 - dx, n))
            return self.to_chip((s, src), bytes_)
        mode = ctx['alpha'] and ctx['alpha'][0]
        if mode and mode not in (0x10102, 0x10602, 0x50102, 0x50602): self.log.append(('alpha mode', hex(mode)))
        how, weight = mode and self.blend_of(ctx, mode), mode and (ctx['alpha'][4] & 255 if mode >> 16 == 5 else 255)
        if mode: self.weight = weight
        def go():
            for y in range(cy1, cy2 + 1):
                at, of = s.addr + y * s.stride + 4 * cx1, src.addr + (y1 + y - dy) * src.stride + 4 * (x1 + cx1 - dx)
                if mode: self.lib.sh4_blend(at, of, n, how, weight)
                else: self.put(at, self.get(of, 4 * n))
        self.to_chip((s, src), go)

    def copy_scaled(self, ctx, src, x1, y1, x2, y2, X1, Y1, X2, Y2):
        """Nearest pixel; what the chip does between two pixels is not known. The driver takes the last column and row of the source as the end of it, not as
        a part (0xc920, run in build/lab/drvq.py): 100..163 to 64 pixels is 63 of them."""
        s, cx1, cy1, cx2, cy2 = self.clip(ctx, X1, Y1, X2, Y2); self.fits(src, x1, y1, x2 - 1, y2 - 1)         # its last column is the end, not a part
        if cx2 < cx1 or cy2 < cy1: return
        area = (cx2 - cx1 + 1) * (cy2 - cy1 + 1); self.chip.draw(self, 0, area, (X2 - X1 + 1) * (Y2 - Y1 + 1) - area)
        w, h, W_, H_ = x2 - x1, y2 - y1, X2 - X1 + 1, Y2 - Y1 + 1
        cols = [(2 * (x - X1) + 1) * w // (2 * W_) for x in range(cx1, cx2 + 1)]; n_ = max(w, 1)
        mode = ctx['alpha'] and ctx['alpha'][0]; n = cx2 - cx1 + 1; tmp = self.scratch = getattr(self, 'scratch', 0) or self.malloc(4 * W)
        how, weight = mode and self.blend_of(ctx, mode), mode and (ctx['alpha'][4] & 255 if mode >> 16 == 5 else 255); src = copy.copy(src); planes = ctx['planes']
        if mode: self.weight = weight
        left = self.weight if os.environ.get('STALE') else 255        # the alpha alone, without mixing: the car's chip seems to take the weight of the last mixing for it (video of 0.11.14)
        between = ctx.get('filter')                      # gf_context_set_filter: as OpenGL has it (a pixel's middle, the four around it); the chip's own rounding is not known
        def mixed(y):
            v = 256 * y1 + (2 * (y - Y1) + 1) * h * 128 // H_ - 128; r = v >> 8; at = [src.addr + min(max(k, 0), src.h - 1) * src.stride for k in (r, r + 1)]
            self.lib.sh4_between(tmp, at[0], at[1], n, 65536 * x1 + (2 * (cx1 - X1) + 1) * w * 32768 // W_ - 32768, w * 65536 // W_, src.w, v & 255); return self.get(tmp, 4 * n)
        def go():
            for y in range(cy1, cy2 + 1):
                if between and not mode and planes != 0xff000000: self.put(s.addr + y * s.stride + 4 * cx1, mixed(y)); continue
                row = struct.unpack('<%dI' % n_, self.get(src.addr + (y1 + (2 * (y - Y1) + 1) * h // (2 * H_)) * src.stride + 4 * x1, 4 * n_))
                data = mixed(y) if between else struct.pack('<%dI' % n, *(row[k] for k in cols)); at = s.addr + y * s.stride + 4 * cx1
                if mode: self.put(tmp, data); self.lib.sh4_blend(at, tmp, n, how, weight)
                elif planes == 0xff000000: was = bytearray(self.get(at, 4 * n)); was[0::4] = data[0::4] if left == 255 else bytes(v * left // 255 for v in data[0::4]); self.put(at, bytes(was))        # the alpha alone (word 0x19010000: the plane mask holds without mixing, too)
                else: self.put(at, data)
        self.to_chip((s, src), go)

    def shot(self, path, which=None):
        """PNG of the buffer on the screen (or of buffer number which)."""
        s = self.vfb[self.back ^ 1 if which is None else which]
        d = b''.join(self.get(s.addr + y * s.stride, s.w * 4) for y in range(s.h))
        rgb = bytearray(s.w * s.h * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = d[3::4], d[2::4], d[1::4]
        png(path, s.w, s.h, bytes(rgb))

    def start_graphics(self):
        paths = self.malloc(64); self.w32(paths, 0x8FE10D8)   # CPathsSubsystem with its default folders
        empty = self.u32(self.lookup('_ZN19CHmiStringConstants11ASCII_EMPTYE'))
        for i in range(24, 44, 4): self.w32(paths + i, empty)
        self.vcall(paths, 8)
        self.asked = set()
        def subsystem(c):
            name = c.cstr(c.u32(c.r[4])); c.asked.add(name)
            return paths if 'ath' in name else None
        self.brk_at(0x8D74CA0, subsystem)
        self.call(0x8ACF2C4)                              # CGfxColorMap: ResDB.colors
        cfg = self.malloc(64)
        self.w32(cfg + 16, 10); self.w16(cfg + 20, W); self.w16(cfg + 22, H); self.put(cfg + 26, b'\xff')
        if self.call(0x8AE3644, cfg, 0, 0, 0) != 1: raise RuntimeError('CHmiMedia init: %s' % self.asserts)
        self.idraw = self.u32(self.names.get('_ZN9CHmiMedia8m_pIDrawE') or self.lookup('_ZN9CHmiMedia8m_pIDrawE'))
        self.mgr = self.call(0x8AE5524)
        return self.idraw
