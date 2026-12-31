#!/usr/bin/env python3
"""LZO1X decompressor (pure Python, follows the reference lzo1x_d.ch state machine).

Also unpacks QNX "deflate"-style packed executables that start with b"\\0\\xe9LZO":
a 0x20-byte header, then blocks of (u32 BE uncompressed size, u32 BE compressed size, data).

  python tools/lzo1x.py qnxunpack IN OUT
"""
import struct
import sys


def lzo1x(src, ip=0, end=None):
    """Decompress one LZO1X stream starting at src[ip]; returns (bytes, end offset)."""
    out = bytearray()
    end = len(src) if end is None else end

    def lit(n):
        nonlocal ip
        out.extend(src[ip:ip + n])
        ip += n

    def copy(dist, n):
        p = len(out) - dist
        if p < 0:
            raise ValueError("lookbehind overrun")
        for i in range(n):
            out.append(out[p + i])

    state = "loop"
    t = 0
    if src[ip] > 17:
        t = src[ip] - 17
        ip += 1
        if t < 4:
            state = "match_next"
        else:
            lit(t)
            state = "first_literal_run"
    while True:
        if state == "loop":
            t = src[ip]; ip += 1
            if t >= 16:
                state = "match"
                continue
            if t == 0:
                while src[ip] == 0:
                    t += 255; ip += 1
                t += 15 + src[ip]; ip += 1
            lit(t + 3)
            state = "first_literal_run"
        if state == "first_literal_run":
            t = src[ip]; ip += 1
            if t >= 16:
                state = "match"
            else:
                dist = 1 + 0x800 + (t >> 2) + (src[ip] << 2); ip += 1
                copy(dist, 3)
                state = "match_done"
        if state == "match":
            if t >= 64:
                dist = 1 + ((t >> 2) & 7) + (src[ip] << 3); ip += 1
                copy(dist, (t >> 5) - 1 + 2)
            elif t >= 32:
                t &= 31
                if t == 0:
                    while src[ip] == 0:
                        t += 255; ip += 1
                    t += 31 + src[ip]; ip += 1
                dist = 1 + (src[ip] >> 2) + (src[ip + 1] << 6); ip += 2
                copy(dist, t + 2)
            elif t >= 16:
                dist = (t & 8) << 11
                t &= 7
                if t == 0:
                    while src[ip] == 0:
                        t += 255; ip += 1
                    t += 7 + src[ip]; ip += 1
                dist += (src[ip] >> 2) + (src[ip + 1] << 6); ip += 2
                if dist == 0:
                    return bytes(out), ip
                copy(dist + 0x4000, t + 2)
            else:
                dist = 1 + (t >> 2) + (src[ip] << 2); ip += 1
                copy(dist, 2)
            state = "match_done"
        if state == "match_done":
            t = src[ip - 2] & 3
            if t == 0:
                state = "loop"
                continue
            state = "match_next"
        if state == "match_next":
            lit(t)
            t = src[ip]; ip += 1
            state = "match"
        if ip > end:
            raise ValueError("input overrun")


def qnx_unpack(d):
    if d[1:5] != b"\xe9LZO":
        raise ValueError("not a QNX LZO-packed file")
    p = 0x20
    out = bytearray()
    while p + 8 <= len(d):
        ulen, clen = struct.unpack_from(">II", d, p)
        p += 8
        if ulen == 0:
            break
        blk, _ = lzo1x(d, p, p + clen)
        if len(blk) != ulen:
            raise ValueError(f"block at {p:#x}: got {len(blk)} want {ulen}")
        out += blk
        p += clen
    return bytes(out), p


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "qnxunpack":
        data, end = qnx_unpack(open(sys.argv[2], "rb").read())
        open(sys.argv[3], "wb").write(data)
        print(f"unpacked {len(data)} bytes, input used up to {end:#x}")
    else:
        print(__doc__)
