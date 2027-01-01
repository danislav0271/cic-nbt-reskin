#!/usr/bin/env python3
"""The picture pack as it goes into the car (skin.pak, read by loader() in plugin/nbt/nbt_core.c): a third of the size, and next to no work to unpack.
"NBZ2", size of the pack, size of its first part, so many bytes of that packed (plugin/nbt/nbt_unpack.h); these; the rest of the pack (the pictures of
the menus, which are packed one by one) as it is."""
import struct

PICTURES = 15
FAR, MOST = 65535, 255


def pack_words(data):
    """Words that were there before, two or more in a row, are a distance and a number."""
    w = struct.unpack('<%dI' % (len(data) // 4), data)
    out, last, n, i, new = [], {}, len(w), 0, 0                 # new: from here on not written yet
    def write(to, again, far):
        nonlocal new
        while to - new > MOST: out.append(MOST); out.extend(w[new:new + MOST]); new += MOST
        k = min(again, MOST)
        out.append(to - new | k << 8 | (far if k else 0) << 16); out.extend(w[new:to])
        again -= k
        while again: k = min(again, MOST); out.append(k << 8 | far << 16); again -= k
    while i < n - 1:
        at = last.get(w[i:i + 2], -1); last[w[i:i + 2]] = i
        if at < 0 or i - at > FAR: i += 1; continue
        k = 2
        while i + k < n and w[at + k] == w[i + k]: k += 1
        write(i, k, i - at)
        for q in range(i + 1, min(i + k, n - 1), 1 if k < 64 else 16): last[w[q:q + 2]] = q
        i += k; new = i
    if new < n: write(n, 0, 0)
    return struct.pack('<%dI' % len(out), *out)


def squeeze(pack):
    n, = struct.unpack_from('<I', pack, 12)
    first = next(at for i, at in (struct.unpack_from('<2I', pack, 16 + 16 * k) for k in range(n)) if i == PICTURES)
    packed = pack_words(pack[:first])
    return b'NBZ2' + struct.pack('<3I', len(pack), first, len(packed)) + packed + pack[first:]


if __name__ == '__main__':          # nbt_zip.py nbtskin.pak skin.pak: the pack as it lies in NBTSKIN on the stick
    import sys
    if len(sys.argv) != 3: raise SystemExit('nbt_zip.py nbt_src/pack/nbtskin.pak NBTSKIN/skin.pak')
    open(sys.argv[2], 'wb').write(squeeze(open(sys.argv[1], 'rb').read()))
