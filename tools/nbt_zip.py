#!/usr/bin/env python3
"""The picture pack as it goes into the car (skin.pak, read by loader() in plugin/nbt/nbt_core.c): a third of the size, so it is there in a third of the time.
"NBZ1", size of the pack, size of its first part, so many bytes of that as raw deflate; these; the rest of the pack (the pictures of the menus, which
are packed one by one) as it is."""
import struct
import zlib

PICTURES = 15


def squeeze(pack):
    n, = struct.unpack_from('<I', pack, 12)
    first = next(at for i, at in (struct.unpack_from('<2I', pack, 16 + 16 * k) for k in range(n)) if i == PICTURES)
    z = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    packed = z.compress(pack[:first]) + z.flush()
    packed += b'\0' * (-len(packed) % 4)
    return b'NBZ1' + struct.pack('<3I', len(pack), first, len(packed)) + packed + pack[first:]


if __name__ == '__main__':          # nbt_zip.py nbtskin.pak skin.pak: the pack as it lies in NBTSKIN on the stick
    import sys
    if len(sys.argv) != 3: raise SystemExit('nbt_zip.py nbt_src/pack/nbtskin.pak NBTSKIN/skin.pak')
    open(sys.argv[2], 'wb').write(squeeze(open(sys.argv[1], 'rb').read()))
