#!/usr/bin/env python3
"""USB packages of the NBT skin into dist/ (gitignored):
  nbt_usb_install.zip     copie_scr.sh (scrambled) + README.TXT + NBTSKIN/ (all files): install or update, and copy the logs
  nbt_usb_uninstall.zip   the same script with NBTSKIN/{version,nbttool,uninstall}: remove the skin
  nbt_usb_remove_cfw.zip  the same script with NBTSKIN/{version,nbttool,remove_cfw}: remove the CFW of the first tests
Every one copies the logs to NBTLOGS/ first; the install stick put in again does only that.
Build first (plugin/nbt/build.sh -> build/skin/sh4, tools/nbt_skinpack.py). tools/test_nbt_usb.sh runs the finished packages."""
import hashlib
import json
import struct
import sys
import zipfile
from pathlib import Path

import cic_script
import nbt_zip

ROOT = Path(__file__).resolve().parent.parent
OUT, DIST, SRC = ROOT / 'build/skin/sh4', ROOT / 'dist', ROOT / 'plugin/nbt'
PACK = ROOT / 'nbt_src/pack/nbtskin.pak'
LIBS = {'libc.so.2', 'libgf.so.1', 'libm.so.2'}
EXPORT = {'NBT.so': 'pluginAppInfo', 'core.so': 'nbt_core_query', 'nbttool': None}


def dynamic(d):
    """NEEDED, RPATH/RUNPATH and exported names of an ELF."""
    phoff, = struct.unpack_from('<I', d, 28)
    size, count = struct.unpack_from('<HH', d, 42)
    ph = [struct.unpack_from('<8I', d, phoff + i * size) for i in range(count)]
    at = lambda v: next(p[1] + v - p[2] for p in ph if p[0] == 1 and p[2] <= v < p[2] + p[4])
    tags = []
    for p in ph:
        if p[0] == 2: tags += [struct.unpack_from('<iI', d, p[1] + i) for i in range(0, p[4], 8)]
    dyn = dict(reversed(tags)); names = at(dyn[5])
    text = lambda v: d[names + v:d.index(b'\0', names + v)].decode()
    syms = [struct.unpack_from('<IIIBBH', d, at(dyn[6]) + 16 * i) for i in range(struct.unpack_from('<II', d, at(dyn[4]))[1])]
    return [text(v) for t, v in tags if t == 1], [text(v) for t, v in tags if t in (15, 29)], {text(s[0]) for s in syms if s[5] and s[1]}


def main():
    version = (SRC / 'VERSION').read_text().strip()
    files, newest = {}, max(p.stat().st_mtime for p in [*SRC.glob('nbt_*.[ch]'), SRC / 'VERSION', ROOT / 'installer/nbttool.c'])
    for n, export in EXPORT.items():
        d = files[n] = (OUT / n).read_bytes()
        needed, paths, names = dynamic(d)
        if set(needed) - LIBS or paths: raise SystemExit('%s: libraries %s, paths %s' % (n, needed, paths))
        if export and export not in names: raise SystemExit('%s does not export %s' % (n, export))
        if (OUT / n).stat().st_mtime < newest: raise SystemExit('%s is older than its source: build first' % n)
    if version.encode() not in files['core.so']: raise SystemExit('core.so is not version ' + version)
    for p in sorted((SRC / 'hmi').glob('*.h')):                   # the other builds of HmiMain
        n = 'core_%s.so' % p.stem; d = files[n] = (OUT / n).read_bytes(); needed, paths, names = dynamic(d)
        if set(needed) - LIBS or paths or 'nbt_core_query' not in names or version.encode() not in d: raise SystemExit(n + ': not usable')
        if (OUT / n).stat().st_mtime < max(newest, p.stat().st_mtime): raise SystemExit('%s is older than its source: build first' % n)
    for n in ('NBT.xml', 'NBT.manifest'):
        files[n] = (SRC / n).read_bytes()
        if b'\r' in files[n]: raise SystemExit(n + ': CR line ends')
    files['crash.sh'] = (ROOT / 'installer/crash.sh').read_bytes()
    if b'\r' in files['crash.sh']: raise SystemExit('crash.sh: CR line ends')
    files['skin.pak'], files['version'] = nbt_zip.squeeze(PACK.read_bytes()), (version + '\n').encode()
    plain = (ROOT / 'installer/copie_scr.plain.sh').read_bytes()
    script = cic_script.transform(plain)
    if b'\r' in plain or not plain.startswith(b'#!/bin/ksh\n') or cic_script.transform(script) != plain or len(script) >= 9000:
        raise SystemExit('copie_scr.sh: not usable (%d bytes)' % len(script))
    readme = (ROOT / 'installer/README.TXT').read_bytes().replace(b'\r', b'').replace(b'@VERSION@', version.encode()).replace(b'\n', b'\r\n')
    DIST.mkdir(exist_ok=True)
    (DIST / 'nbt_usb_logs.zip').unlink(missing_ok=True)         # until 2026-12-22
    small = {n: files[n] for n in ('version', 'nbttool')}
    for name, content in (('install', files), ('uninstall', {**small, 'uninstall': b''}),
                          ('remove_cfw', {**small, 'remove_cfw': b''})):
        path = DIST / ('nbt_usb_%s.zip' % name)
        with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
            for n, d in [('copie_scr.sh', script), ('README.TXT', readme)] + [('NBTSKIN/' + n, d) for n, d in sorted(content.items())]:
                z.writestr(zipfile.ZipInfo(n, (2026, 1, 1, 0, 0, 0)), d, zipfile.ZIP_DEFLATED)
        print('%-24s %9d bytes  %s' % (path.name, path.stat().st_size, ' '.join(sorted(content))))
    receipt = {'version': version, 'files': {n: hashlib.sha256(d).hexdigest() for n, d in sorted(files.items())},
               'copie_scr.sh': hashlib.sha256(script).hexdigest(), 'validation': 'PC lab only, not in the car'}
    (DIST / 'nbt_receipt.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    sys.exit(main())
