"""NBT.so from the start of the CIC to the skinned menu, in the car's HmiMain (PC lab): HmiMain's own plugin manager finds
the folder, reads manifest and XML, loads NBT.so and creates its bmw::PluginApp; BMW's message queue gives it time; it loads
core.so; On and Off on the page behind its row in Settings change the look. Edges that are not real: disk, threads, the MOST connector.
The way in was found and proven by the owner's cic-m-info (tests/sh4/hmi_scan_real_test.py, hmi_xml_real_test.py)."""
import os
import re
import sys

from skin import HOME, ROOT, ROWS, Skin
import test_skin
from test_skin import Want, differ
from vm import M

MGR_NEW, MGR_DIR, MGR_LOAD, COUNT, AT = 0x8E57660, 0x8E57868, 0x8E57890, 0x8E583AC, 0x8E583BC
LOADFILE, HMILOG = 0x8D4D5B8, 0x8E5BC64
DOC_NEW, DOC_ROOT, BAG_NEW, COLL_NEW = 0x8D4D550, 0x82A5814, 0x8F12678, 0x8F10F28
LIST, LCOUNT, LAT = 0x82AC228, 0x82AC23A, 0x82AC24C
SRC = ROOT / 'plugin/nbt'
fails = 0
test_skin.TOL = 3                                       # the chip mixes, as in test_skin.py


def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok
    return ok


class Boot(Skin):
    """The lab with a flash folder; core.so and NBT.so are loaded only when HmiMain asks for them."""
    def __init__(self, folder='NBT', files=None, core=b'there'):
        super().__init__(files=dict({'core.so': core} if core else {}, **(files or {})))
        self.nbt = self.load('/skin/NBT.so'); self.link(self.nbt)
        self.flash = {folder + '/' + n: (SRC / n).read_bytes() if n != 'NBT.so' else b'' for n in ('NBT.xml', 'NBT.manifest', 'NBT.so')}
        self.loaded, self.hmilog, self.given, self.trace, self.slept, self.labels = [], [], [], {}, 0, []
        self.files_on()
        below = lambda p: (lambda m: m and m.group(1))(re.match(r'(?:/usr/Hmi/data)?/ro/+Plugins/?(.*)$', p))
        dirs = {}
        def opendir(c):
            p = below(c.cstr(c.r[4]))
            if p is None: return 0
            pre = p + '/' if p else ''
            names = sorted({f[len(pre):].split('/')[0] for f in self.flash if f.startswith(pre)})
            if not names: return 0
            h = c.malloc(16); dirs[h] = ['.', '..'] + names; return h
        def readdir(c):
            if not dirs[c.r[4]]: return 0
            n = dirs[c.r[4]].pop(0).encode(); e = c.malloc(24 + len(n)); c.put(e + 20, n + b'\0'); return e
        def stat(c):
            path = c.cstr(c.r[4]); p = below(path)
            if p is None: return 0 if self.name(path) in self.disk else M
            if p in self.flash: c.w32(c.r[5] + 44, 0x8000); return 0
            if p and any(f.startswith(p + '/') for f in self.flash): c.w32(c.r[5] + 44, 0x4000); return 0
            return M
        def dlopen(c):
            if not c.r[4]: return 1
            path = c.cstr(c.r[4]); self.loaded.append(path)
            if path == HOME + '/core.so': return 3 if 'core.so' in self.disk else 0
            return 2 if below(path) in self.flash else 0
        def dlsym(c):
            n, h = c.cstr(c.r[5]), c.r[4]
            return c.lookup(n) if h == 1 else {2: self.nbt, 3: self.core}[h].defs.get(n, (0,))[0]
        for n, fn in ('dlopen', dlopen), ('dlsym', dlsym), ('stat', stat): self.replace(n, fn)
        for n, fn in ('opendir', opendir), ('readdir', readdir), ('lstat', stat): self.answer(n, fn)
        old = self.hooks[(self.names['open'] - self.HOOKS) >> 2][1]; olds = {}
        def fopen(c):
            if c.cstr(c.r[4]) != '/tmp/nbt_hmi.txt': return old(c)
            self.trace['fd'] = b''; return 199
        w = self.hooks[(self.names['write'] - self.HOOKS) >> 2][1]
        def fwrite(c):
            if c.r[4] != 199: return w(c)
            self.trace['fd'] += c.get(c.r[5], c.r[6]); return c.r[6]
        self.replace('open', fopen); self.replace('write', fwrite)
        def asleep(c): n = c.r[4]; self.slept += n; self.on_sleep and self.on_sleep(); self.time(1000 * n, 50); return 0    # the others run
        self.on_sleep = None; self.answer('sleep', asleep)
        self.brk_at(HMILOG, lambda c: (self.hmilog.append(c.cstr(c.u32(c.r[4])).strip()), 0)[1])
        def loadfile(c):                                 # the file's text goes to HmiMain's own XML parser
            d = self.flash[below(c.cstr(c.r[5]))]; b = c.malloc(len(d) + 1); c.put(b, d + b'\0'); doc = c.r[4]
            return 1 if c.vcall(doc, 12, b, 0, 0, 0, limit=100_000_000) else 0
        self.brk_at(LOADFILE, loadfile)

    def answer(self, name, fn):
        """A library function that was linked already: at its first instruction."""
        if name in self.names: self.replace(name, fn)
        else: self.brk_at(self.lookup(name), fn)

    def fake(self, name, answers, log=None):
        vt, o = self.malloc(400), self.malloc(64)
        for k in range(0, 280, 4):
            def fn(c, k=k):
                if log is not None: log.append((k, list(c.r[4:8])))
                a = answers.get(k, 0); return a(c) if callable(a) else a
            self.w32(vt + k, self.hook('%s+%d' % (name, k), fn))
        self.w32(o, vt); return o

    def boot(self, connected=1):
        self.connected = connected                       # PluginApp::start stops the plugin when the HMI does not take it
        self.connector = self.fake('connector', {8: lambda c: self.connected}, self.given)
        helper = self.fake('helper', {8: 1, 32: self.connector})
        mgr = self.malloc(64)
        self.apps = []; self.create = self.lookup('_ZN3bmw9PluginAppC1ERNS_11IDispatcherENS_11BasicStringIcEERKNS_6BundleES7_')
        self.brk_at(self.create, lambda c: (c.apps.append(c.r[4]), None)[1])
        self.call(MGR_NEW, mgr, helper, 1, 1); self.call(MGR_DIR, mgr, self.string('/ro/Plugins')); self.call(MGR_LOAD, mgr, limit=500_000_000)
        n = self.call(COUNT, mgr + 4)
        vt = self.lookup('_ZTVN3bmw9PluginAppE') + 8
        self.brk_off(self.create); self.apps = [a for a in self.apps if self.u32(a) == vt]
        return n

    def begin(self):
        """PluginApp::start again; the first one is part of the plugin manager's autoStart."""
        self.connected = 1; self.call(self.lookup('_ZN3bmw9PluginApp5startEv'), self.apps[0], limit=100_000_000)

    def threads_run(self):
        """Ours; the framework's four are in time()."""
        t, self.threads = [t for t in self.threads if any(m.base <= t[0] < m.base + 0x20000 for m in (self.nbt, self.core))], []
        for f, a in t: self.call(f, a, limit=4_000_000_000)

    def time(self, ms, step=10):
        """BMW's queue: what a thread of the framework does with a due message; and the timer of the HMI thread."""
        self.threads_run()
        for _ in range(ms // step):
            self.ms += step
            if self.threads: self.threads_run()
            if (self.timer_due() or self.ms + 1) <= self.ms: self.timer_run()
            if not self.call(self.lookup('_ZNK3bmw11MessageList5emptyEv'), self.apps[0] + 4 + 28) & 0xFF:
                self.call(self.lookup('_ZN3bmw16PluginAppHandler8dispatchEv'), self.apps[0] + 4, limit=400_000_000)

    def map(self): m = self.malloc(64); self.call(self.lookup('_ZN3bmw3MapIjNS_7VariantEEC1Ei'), m, 10); return m

    def press(self, on):
        return self.call(self.lookup('_ZN3bmw9PluginApp20invokeCommandWithMapEjRKNS_3MapIjNS_7VariantEEE'), self.apps[0], 16 if on else 17, self.map(),
                         limit=400_000_000) & 0xFF

    def page_opens(self):
        self.call(self.lookup('_ZN3bmw9PluginApp18handleEventWithMapEjjRKNS_3MapIjNS_7VariantEEE'), self.apps[0], 40, 1, self.map(), limit=400_000_000)


def watch_labels(c):
    """Texts given to the connector are freed later: note them when they come."""
    seen = []
    S = c.lookup('_ZN3bmw9PluginApp11updateModelEjRKNS_11BasicStringItEE')
    def fn(m):
        p, t = m.u32(m.r[6]), ''
        while m.u16(p): t += chr(m.u16(p)); p += 2
        seen.append((m.r[5], t))
    c.brk_at(S, fn)
    c.brk_at(c.lookup('_ZN3bmw9PluginApp11updateModelEjb'), lambda m: seen.append((m.r[5], m.r[6] & 0xFF)))
    return seen


def page(seen):
    """What the page shows after all updates so far: (On, Off, label)."""
    v = dict(seen); return v.get(38), v.get(39), v.get(37)


GOOD = 'Look of the main menu'


def heap(v): return 0x30000000 <= v < 0x34000000
def listed(c, o, off):
    """A list of the parsed description: actions 120, models 124, events 128, pages 116; components of a page 112."""
    k = c.u32(o + off)
    if not heap(k): return []
    for a in range(0, 36, 4):
        p, n = c.u32(k + a), c.u32(k + a + 4)
        if heap(p) and 0 < n < 99: return [c.u32(p + 4 * i) for i in range(n)]
    return []


def utf16(c, p):
    t = ''
    while c.u16(p): t += chr(c.u16(p)); p += 2
    return t


def descriptions(c, data):
    doc, buf = c.malloc(80), c.malloc(len(data) + 1); c.put(buf, data + b'\0'); c.call(DOC_NEW, doc)
    if not c.vcall(doc, 12, buf, 0, 0, 0, limit=100_000_000): return []
    bag, coll = c.malloc(64), c.malloc(1024)
    c.call(BAG_NEW, bag, c.call(DOC_ROOT, doc)); c.call(COLL_NEW, coll)
    if not c.vcall(coll, 8, bag, limit=100_000_000): return []
    items = c.call(LIST, coll)
    out = [c.u32(c.call(LAT, items, i)) for i in range(c.call(LCOUNT, items))]
    for d in out: c.w32(d + 244, coll)                   # what the integrator sets (0x82a5490)
    return out


def child(fn):
    """Every scene in its own process: the interpreter has one memory."""
    sys.stdout.flush(); pid = os.fork()
    if not pid:
        try: fn(); sys.stdout.flush(); os._exit(min(fails, 100))
        except BaseException:
            import traceback; traceback.print_exc(); sys.stdout.flush(); sys.stderr.flush(); os._exit(101)
    return pid


def scene_all():
    c = Boot(); seen = watch_labels(c); n0 = len(c.asserts)
    check(c.boot() == 1 and 'Found plugin: NBTSkin' in c.hmilog, 'HmiMain finds the folder NBT and the plugin NBTSkin')
    check(c.loaded[:1] == ['/usr/Hmi/data/ro/Plugins/NBT/NBT.so'] and len(c.apps) == 1, 'it loads NBT.so and gets a bmw::PluginApp')
    check(not [l for l in c.hmilog if 'rror' in l] and len(c.asserts) == n0, 'no error in its log, no assert: %s' % c.hmilog)
    check(HOME + '/core.so' not in c.loaded and not c.ours(), 'nothing of the skin is loaded at boot')
    guard = []
    c.on_sleep = lambda: guard.append(c.disk.get('guard_load'))
    c.time(1000)
    check(guard[-1] == b'1' and 'guard_load' not in c.disk and c.slept == 14, 'the guard file is there while core.so starts, gone 10 s later')
    check(c.loaded[-1] == HOME + '/core.so' and page(seen) == (1, 0, GOOD), 'core.so is loaded; the page says %r' % (page(seen),))
    check(c.ours() and c.trace['fd'] == b'created\ncore.so runs\n', 'the menu is ours: %r' % c.trace['fd'])
    c.show(); c.paint(); w = Want(c); e = differ(c.picture(), w(0)); check(e is None, 'the first picture %s' % (e or '',))
    c.focus(4); c.paint(); c.time(500); check(differ(c.picture(), w(4)) is None, "the change runs on HmiMain's own timer")
    del seen[:]; c.page_opens(); check(page(seen) == (1, 0, GOOD), 'the page opens: it gets its state again')
    check(c.press(1) == 1 and page(seen) == (1, 0, GOOD) and 'off' not in c.disk, 'On while it is on: nothing changes')
    check(c.press(0) == 1 and page(seen) == (0, 1, GOOD) and 'off' in c.disk, 'Off turns it off')
    check(c.press(0) == 1 and page(seen) == (0, 1, GOOD) and 'off' in c.disk, 'Off again: it stays off')
    c.show(0); c.paint(); c.show(); c.paint(); check(differ(c.picture(), w(4)) is not None, 'the stock menu is on the screen')
    check(c.press(1) == 1 and page(seen) == (1, 0, GOOD) and 'off' not in c.disk, 'On turns it on')
    c.show(0); c.paint(); c.show(); c.paint(); check(differ(c.picture(), w(4)) is None, 'the NBT menu is back')
    c.time(9000); s = len(c.given); b = c.updates; c.time(3000)
    empty = c.call(c.lookup('_ZNK3bmw11MessageList5emptyEv'), c.apps[0] + 4 + 28) & 0xFF
    check(empty and c.updates == b, 'then nothing runs any more')
    check('guard_paint' not in c.disk and b'row 0' in c.disk['nbt.log'], 'the log is on the disk')


def scene_xml():
    c = Boot(); n0 = len(c.asserts); d = descriptions(c, (SRC / 'NBT.xml').read_bytes())
    check(len(d) == 1 and c.cstr(c.u32(d[0] + 192)) == 'Settings', "BMW's parser takes NBT.xml, for the menu Settings")
    row = c.u32(d[0] + 236) if d else 0; words = c.words(row, 50) if row else []
    check(row and c.cls(row) == 'CAbstractButton' and words[34] == 22, 'a row with action 22')
    target = [c.u32(a + 56) for a in listed(c, d[0], 120) if c.cls(a) == 'CHmiAction' and c.u32(a + 24) == 22]
    pages = listed(c, d[0], 116); parts = [(c.cls(o), c.u32(o + 92), utf16(c, c.u32(o + 32))) for o in listed(c, pages[0], 112)]
    check(target == [40] and len(pages) == 1 and c.u32(pages[0] + 92) == 40, 'which opens the page 40')
    check(parts == [('CAbstractLabel', 41, GOOD), ('CAbstractRadioButton', 42, 'On'), ('CAbstractRadioButton', 43, 'Off')], 'with %s' % parts)
    rules = next((ROOT / 'dumps/stick_v14').rglob('HmiGen_GenerationRules.xml')).read_text(encoding='utf-8')
    rule = re.search(r'type="pluginApp"[^>]*applicationType="Settings".*?entryListID="(\d+)"', rules, re.S)
    check(rule and rule.group(1) == '21006', "the car's rules put it into list 21006")
    good = (SRC / 'NBT.xml').read_bytes()
    check(not descriptions(c, re.sub(b'<hmiStates>.*</hmiStates>', b'', good, flags=re.S)), 'without a page BMW\'s parser refuses it')
    bad = descriptions(c, re.sub(b'<entryButton[^>]*/>', b'', good)); check(len(c.asserts) == n0, 'no assert')
    check(len(bad) == 1 and not c.u32(bad[0] + 236), 'without entryButton there is none (the test can fail)')


def scene_page():
    """BMW's own code makes the two choices of the page, moves the dot when the model changes, and tells the plugin of a press.
    Not real: the native button (CHmiButton) and the connection, which note what they are asked for."""
    MAKE, NATIVE, CAST, FIND, SIGNAL, BASE = 0x8F4A8A4, 0x8F1DE70, 0x81F3958, (0x82AC7D8, 0x82AC8DC), 0x8F4B200, 0x8EFE5D4
    c = Boot(); d = descriptions(c, (SRC / 'NBT.xml').read_bytes())[0]; n0 = len(c.asserts)
    models = {c.u32(m + 12): m for m in listed(c, d, 124)}; actions = {c.u32(a + 24): a for a in listed(c, d, 120)}
    radio = {c.u32(o + 92): o for o in listed(c, listed(c, d, 116)[0], 112)}
    log = []; native = {}
    for k in (42, 43):
        texts = c.fake('text%d' % k, {12: lambda m, k=k: log.append((k, 'text', utf16(m, m.u32(m.r[5])))) or 0})
        native[k] = c.fake('button%d' % k, {240: texts, 252: lambda m, k=k: log.append((k, 'dot', m.r[5] & 0xFF)) or 0, 260: c.malloc(256)})
    adapter = c.fake('plugin', {24: 1, 36: lambda m: log.append(('plugin', m.r[5])) or 1}); now = []
    c.brk_at(NATIVE, lambda m: native[now[0]]); c.brk_at(SIGNAL, lambda m: 1); c.brk_at(BASE, lambda m: 0)
    c.brk_at(CAST, lambda m: m.r[4] if m.r[4] in native.values() else None)
    for f in FIND: c.brk_at(f, lambda m: actions.get(m.r[5]) or models.get(m.r[5]) or 0)
    for a in actions.values(): c.w32(a + 32, adapter)
    for k in (42, 43):
        c.w32(radio[k] + 60, d); c.w32(radio[k] + 44, d); now[:] = [k]; c.call(MAKE, radio[k], 1, 0, limit=10_000_000)
    check(log == [(42, 'dot', 1), (42, 'text', 'On'), (43, 'dot', 0), (43, 'text', 'Off')], 'the choices are made: %s' % log)
    del log[:]; c.call(0x8F4B1C8, radio[42], 0); c.call(0x8F4B1C8, radio[43], 1)      # CAbstractCheckbox::onBoolModelChanged, bound by MAKE (0x8f4a99c)
    check(log == [(42, 'dot', 0), (43, 'dot', 1)], 'the models change: the dot moves from On to Off: %s' % log)
    del log[:]; c.call(0x8F4ADC8, radio[43], native[43], limit=10_000_000)            # CAbstractCheckbox::onButtonAction
    check(log == [('plugin', 17)] and len(c.asserts) == n0, 'a press on Off: action 17 goes to the plugin: %s' % log)


def scene_crashes():
    c = Boot(files={'guard_load': b'3'}); seen = watch_labels(c); c.boot(); c.time(3000)
    check(HOME + '/core.so' not in c.loaded and not c.ours(), 'after three bad starts core.so is not loaded')
    del seen[:]; c.page_opens(); check(page(seen)[:2] == (0, 1) and 'On starts it' in page(seen)[2], 'the page says so: %r' % (page(seen),))
    check(c.disk.get('guard_load') == b'4', 'it lives without: the next start tries again: %r' % c.disk.get('guard_load'))
    c.press(1); c.time(3000); check(c.ours() and 'guard_load' not in c.disk, 'On starts it at once')


def scene_no_disk():
    c = Boot(core=None); seen = watch_labels(c); early = []; c.boot()
    def later():
        if c.slept == 21: c.page_opens(); early.append(page(seen)); c.press(1)
        if c.slept == 45: c.disk['core.so'] = b'late'
    c.on_sleep = later; c.time(1200)
    check(early == [(0, 1, 'Starting...')] and page(seen) == (1, 0, GOOD), 'opened too early, then a disk after 45 s: %r' % (early + [page(seen)],))
    check(c.ours(), 'the menu is ours then, too')


def scene_started_late():
    """HmiMain starts the plugin long after core.so is on the disk: what was posted before was dropped."""
    c = Boot(); c.boot(connected=0)
    c.on_sleep = lambda: c.slept == 40 and (check(HOME + '/core.so' not in c.loaded, 'not started yet: nothing runs'), c.begin())
    c.time(1200); check(c.ours() and 'guard_load' not in c.disk and c.loaded.count(HOME + '/core.so') == 1, 'started after 40 s: the menu is ours')


def scene_never():
    c = Boot(core=None); c.boot(); c.time(3000)
    check(HOME + '/core.so' not in c.loaded and c.slept < 150 and c.threads == [], 'no core.so: it stops waiting')


def scene_second():
    c = Boot(folder='NBTSkin'); check(c.boot() == 0, 'a longer folder name is not found (the test can fail)')


if __name__ == '__main__':
    from test_skin import frames
    from vm import library
    library(); frames()
    pids = [child(f) for f in (scene_all, scene_xml, scene_page, scene_crashes, scene_no_disk, scene_started_late, scene_never, scene_second)]
    bad = sum(os.waitstatus_to_exitcode(os.waitpid(p, 0)[1]) for p in pids)
    print('ALL PASSED' if not bad else 'FAILED (%d)' % bad); sys.exit(bool(bad))
