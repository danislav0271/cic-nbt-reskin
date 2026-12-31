#!/usr/bin/env python3
"""Encode/decode the BMW CIC USB boot script (copie_scr.sh) and stage a USB folder.

The CIC runs /fs/usb0/copie_scr.sh from a FAT32 stick only if the file is scrambled
with a fixed XOR keystream (seed 0x001BE3AC). The same operation encodes and decodes;
it is obfuscation, not a signature.

  python tools/cic_script.py encode usb_scripts/dump.plain.sh out/usb/copie_scr.sh
  python tools/cic_script.py decode out/usb/copie_scr.sh check.sh
  python tools/cic_script.py stage  usb_scripts/dump.plain.sh out/usb     (+ out/usb.zip)
"""
import argparse
import sys
import zipfile
from pathlib import Path

SEED = 0x001BE3AC
M32 = 0xFFFFFFFF


def _keystream():
    seed = SEED
    skip = True  # the original implementation throws away its first value
    while True:
        value = seed
        r = ((seed >> 1) | (seed << 31)) & M32          # rotate right by 1
        r = (r + ((r >> 16) & 0xFF)) & M32
        seed = (r - (((r >> 8) & 0xFF) << 16)) & M32
        if skip:
            skip = False
            continue
        yield value & 0xFF


def transform(data: bytes) -> bytes:
    ks = _keystream()
    return bytes(b ^ next(ks) for b in data)


def read_plain(path: Path) -> bytes:
    text = path.read_text(encoding="utf-8").replace("\r\n", "\n")
    if not text.startswith("#!/bin/ksh"):
        sys.exit(f"{path}: the script must start with #!/bin/ksh")
    if not text.isascii():
        sys.exit(f"{path}: keep the script ASCII-only (the CIC shell is old)")
    return text.encode("ascii")


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    for name in ("encode", "decode"):
        s = sub.add_parser(name)
        s.add_argument("src", type=Path)
        s.add_argument("dst", type=Path)
    s = sub.add_parser("stage", help="encode to <dir>/copie_scr.sh and write <dir>.zip")
    s.add_argument("src", type=Path)
    s.add_argument("dir", type=Path)
    a = p.parse_args()

    if a.cmd == "encode":
        a.dst.parent.mkdir(parents=True, exist_ok=True)
        a.dst.write_bytes(transform(read_plain(a.src)))
    elif a.cmd == "decode":
        a.dst.write_bytes(transform(a.src.read_bytes()))
    else:
        plain = read_plain(a.src)
        enc = transform(plain)
        assert transform(enc) == plain
        a.dir.mkdir(parents=True, exist_ok=True)
        (a.dir / "copie_scr.sh").write_bytes(enc)
        zpath = a.dir.with_suffix(".zip")
        with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("copie_scr.sh", enc)
        print(f"staged {a.dir / 'copie_scr.sh'} and {zpath}")


if __name__ == "__main__":
    main()
