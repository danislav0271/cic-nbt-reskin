#!/usr/bin/env python3
"""Catalogue the NBT HMI images: id -> picture, size, and where the screens use it.

Inputs (unpacked with tools/swfl_extract.py), RO = .../opt/hmi/data/ro:
  RO/common/db/images.db       image database
  RO/common/view/PropertyNames.h  property index -> name
  RO/**/*.pb*                  screen and widget definitions (protobuf)

images.db (big endian): magic DECAFBAD, 256-entry bucket table at 0x20, then
12-byte entries id(4) offset(4) hash(4) up to an entry with id 0. At <offset>:
flags(4) size(4) data. flags 0 = PNG; flags 1 = compressed (format unknown yet,
written as .bin).

The screen files are protobuf without a schema. An image is referenced as a varint
whose value is an image id (0x17xxxxxx). For each one the tool records the file,
the names of the enclosing elements (string fields) and the property: the varint
field 1 of the same message, looked up in PropertyNames.h.

  python tools/nbt_catalog.py RO OUTDIR
writes OUTDIR/img/<id>.png, OUTDIR/catalog.json and OUTDIR/index.html.
"""
import html
import json
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path


def read_db(path):
    d = path.read_bytes()
    if d[:4] != b"\xde\xca\xfb\xad":
        raise SystemExit(f"{path}: not an image database")
    out, p = {}, 0x420
    while p + 12 <= len(d):
        iid, off, _ = struct.unpack_from(">III", d, p)
        p += 12
        if iid == 0:
            break
        flags, size = struct.unpack_from(">II", d, off)
        out[iid] = (flags, d[off + 8:off + 8 + size])
    return out


def property_names(path):
    names = {}
    for m in re.finditer(r"^\s*(\w+)\s*=\s*(\d+),", path.read_text(errors="replace"), re.M):
        names[int(m.group(2))] = m.group(1)
    return names


def varint(b, p):
    r = s = 0
    while True:
        x = b[p]
        p += 1
        r |= (x & 0x7F) << s
        s += 7
        if x < 0x80:
            return r, p


def fields(b):
    p, out = 0, []
    while p < len(b):
        key, p = varint(b, p)
        f, wt = key >> 3, key & 7
        if f == 0 or wt in (3, 4, 6, 7):
            raise ValueError
        if wt == 0:
            val, p = varint(b, p)
        elif wt == 1:
            val, p = b[p:p + 8], p + 8
        elif wt == 5:
            val, p = b[p:p + 4], p + 4
        else:
            ln, p = varint(b, p)
            val, p = b[p:p + ln], p + ln
        if p > len(b):
            raise ValueError
        out.append((f, wt, val))
    return out


def printable(b):
    return 0 < len(b) < 80 and all(32 <= c < 127 for c in b)


def walk(b, ids, ctx, hits, depth=0):
    try:
        fs = fields(b)
    except (ValueError, IndexError):
        return
    names = [v.decode() for f, wt, v in fs if wt == 2 and printable(v)]
    here = ctx + names[:1]
    prop = next((v for f, wt, v in fs if f == 1 and wt == 0), None)
    for f, wt, v in fs:
        if wt == 0 and v in ids:
            hits.append((v, here, prop))
        elif wt == 2 and not printable(v) and depth < 40:
            walk(v, ids, here, hits, depth + 1)


def png_size(data):
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        return struct.unpack_from(">II", data, 16)
    return None


def main(argv):
    if len(argv) != 3:
        return __doc__
    ro, out = Path(argv[1]), Path(argv[2])
    db = read_db(ro / "common/db/images.db")
    props = property_names(ro / "common/view/PropertyNames.h")
    (out / "img").mkdir(parents=True, exist_ok=True)
    cat = {}
    for iid, (flags, data) in db.items():
        ext = "png" if flags == 0 else "bin"
        (out / "img" / f"{iid:08x}.{ext}").write_bytes(data)
        wh = png_size(data)
        cat[iid] = {"id": f"{iid:08x}", "file": f"img/{iid:08x}.{ext}", "compressed": flags != 0,
                    "w": wh[0] if wh else None, "h": wh[1] if wh else None, "used": []}
    for f in sorted(ro.rglob("*.pb*")):
        hits = []
        walk(f.read_bytes(), db.keys(), [], hits)
        rel = f.relative_to(ro).as_posix()
        for iid, ctx, prop in hits:
            cat[iid]["used"].append({"in": rel, "path": "/".join(ctx), "prop": props.get(prop, prop)})
    items = sorted(cat.values(), key=lambda c: (-len(c["used"]), c["id"]))
    (out / "catalog.json").write_text(json.dumps(items, indent=1), encoding="utf-8")

    by_file = defaultdict(list)
    for c in items:
        for u in c["used"]:
            by_file[u["in"]].append((c, u))
    unused = [c for c in items if not c["used"]]

    def tile(c, label):
        img = (f"<img src='{c['file']}' loading=lazy>" if not c["compressed"] else "<div class=z>compressed</div>")
        return (f"<figure>{img}<figcaption>{c['id']} {c['w']}x{c['h']}<br>"
                f"{html.escape(label)}</figcaption></figure>")

    parts = []
    for fn in sorted(by_file):
        tiles = "".join(tile(c, f"{u['prop']} | {u['path']}") for c, u in by_file[fn])
        parts.append(f"<h2>{html.escape(fn)} ({len(by_file[fn])})</h2><div class=g>{tiles}</div>")
    parts.append(f"<h2>not referenced by a screen file ({len(unused)})</h2><div class=g>"
                 + "".join(tile(c, "") for c in unused) + "</div>")
    (out / "index.html").write_text(f"""<!DOCTYPE html><html><head><meta charset=utf-8>
<title>NBT image catalogue</title><style>
body{{font:13px system-ui;background:#1e1e1e;color:#ddd;margin:20px}}
.g{{display:flex;flex-wrap:wrap;gap:8px}} figure{{margin:0;width:200px;background:#2a2a2a;padding:6px}}
figure img{{max-width:188px;max-height:120px;display:block;margin:auto;background:#555 url()}}
figcaption{{font-size:11px;word-break:break-all;color:#aaa}} .z{{height:60px;color:#888}}
h2{{font-size:15px;border-bottom:1px solid #444}}</style></head><body>
<h1>NBT images: {len(items)}, referenced {len(items) - len(unused)}</h1>{''.join(parts)}</body></html>""",
                                   encoding="utf-8")
    print(f"{len(items)} images, {sum(c['compressed'] for c in items)} compressed, "
          f"{len(items) - len(unused)} referenced from {len(by_file)} screen files -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
