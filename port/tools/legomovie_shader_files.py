#!/usr/bin/env python3
"""legomovie-renut: every shader container in The LEGO Movie's archives (GAME.HDR / .DAT, GAME0, GAME1), into a dump folder.

  python3 tools/legomovie_shader_files.py --game <game folder> --out out/renut_shader_dump [--jobs 12]

The index (TT Games, version -5): u32 BE size, i32 version, i32 files, then 16 bytes a file: offset >> 8, stored size, size
(u32 LE), 3 bytes of packing (0 none, 3 DFLT) and the offset's low byte. A DFLT file is a run of blocks: "DFLT", stored
size, size (u32 LE), a deflate stream whose dynamic Huffman blocks have type 0 instead of 2. The names (vs_ / ps_ and the
container's xxh3) are the ones Renut looks shaders up by (tools/renut_shader_dump.py).
"""
import argparse
import concurrent.futures
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from renut_shader_dump import find_shader_headers, xxhash  # noqa: E402


def entries(hdr):
    n = struct.unpack_from('<i', hdr, 8)[0]
    for i in range(n):
        off, stored, size, p = struct.unpack_from('<IIII', hdr, 12 + 16 * i)
        yield i, (off << 8) + (p >> 24), stored, size, p & 0xFFFFFF


def inflate(data, size):
    out, at = [], 0
    while at + 12 <= len(data) and data[at:at + 4] == b'DFLT':
        stored, raw = struct.unpack_from('<II', data, at + 4)
        block = bytearray(data[at + 12:at + 12 + stored])
        at += 12 + stored
        if stored == raw:
            out.append(bytes(block))
            continue
        # One final dynamic block a stream: its type bits are 00 here, 10 in deflate.
        if (block[0] >> 1) & 3 == 0:
            block[0] |= 4
        out.append(zlib.decompressobj(-15).decompress(bytes(block)))
    data = b''.join(out)
    if len(data) != size:
        raise ValueError(f'{len(data)} bytes, not {size}')
    return data


def scan(job):
    dat, part = job
    found, bad = {}, []
    with open(dat, 'rb') as f:
        for i, off, stored, size, packing in part:
            f.seek(off)
            data = f.read(stored)
            if packing:
                try:
                    data = inflate(data, size)
                except (ValueError, zlib.error) as e:
                    bad.append((i, packing, str(e)[:60]))
                    continue
            for h in find_shader_headers(data, aligned=False):
                virt, phys = struct.unpack_from('>II', data, h + 4)
                # The files keep the two parts apart: the physical one (literals and microcode) has its size in front.
                split = 4 if data[h + virt:h + virt + 4] == struct.pack('>I', phys) else 0
                blob = data[h:h + virt] + data[h + virt + split:h + virt + split + phys]
                if len(blob) == virt + phys:
                    kind = 'vs' if struct.unpack_from('>I', data, h)[0] & 1 else 'ps'
                    found[f'{kind}_{xxhash.xxh3_64_hexdigest(blob)}.bin'] = blob
    return found, bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 4) - 2))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    jobs = []
    for name in ('GAME', 'GAME0', 'GAME1'):
        hdr = os.path.join(a.game, name + '.HDR')
        if os.path.isfile(hdr):
            e = sorted(entries(open(hdr, 'rb').read()), key=lambda x: x[1])
            jobs += [(os.path.join(a.game, name + '.DAT'), e[k:k + 400]) for k in range(0, len(e), 400)]
    found, bad = {}, []
    with concurrent.futures.ProcessPoolExecutor(a.jobs) as ex:
        for f, b in ex.map(scan, jobs):
            found.update(f)
            bad += b
    have = {f.lower() for f in os.listdir(a.out)}
    new = [n for n in found if n not in have]
    for n in new:
        with open(os.path.join(a.out, n), 'wb') as f:
            f.write(found[n])
    print(f"{len(found)} containers ({sum(n[0] == 'v' for n in found)} vertex, {sum(n[0] == 'p' for n in found)} pixel), "
          f'{len(new)} new in {a.out}; {len(bad)} files not unpacked {bad[:5]}')


if __name__ == '__main__':
    main()
