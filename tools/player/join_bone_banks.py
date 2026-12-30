"""Put some clips of one bone bank (RMS1) on the end of another, baked from the same body.

  python tools/player/join_bone_banks.py OUT.bin BASE.bin MORE.bin:FIRST:END

The base's clips come through untouched, which is the point: Kit's two aims were cut from takes nobody wrote down,
so she can not be baked afresh with everybody else. Both banks need their .anchors beside them.
"""
import struct, sys


def read(path):
    d = open(path, 'rb').read()
    corners, samples, clips, unique, bones = struct.unpack_from('<5I', d, 4)
    if d[:4] != b'RMS1':
        raise SystemExit(f'{path}: not a bone bank')
    at = 24
    skin = d[at:at + corners * 2 + unique * 8]; at += len(skin)
    count = list(struct.unpack_from(f'<{clips}I', d, at)); at += clips * 4
    loop = d[at:at + clips]; at += clips
    rig = d[at:at + bones * 24]; at += bones * 24
    first = d[at:at + clips * bones * 12]; at += clips * bones * 12
    n, = struct.unpack_from('<I', d, at); at += 4
    changes = [d[at + i] | d[at + n + i] << 8 for i in range(n)]; at += 2 * n
    if n != sum((4 * c + 3 * (c - 1)) * bones for c in count):
        raise SystemExit(f'{path}: {n} changes is not what {clips} clips hold')
    if at != len(d):
        raise SystemExit(f'{path}: carries a trailer this script does not know')
    return dict(shape=(corners, unique, bones, skin, rig), bones=bones, count=count, loop=loop, first=first, changes=changes, anchors=open(path + '.anchors', 'rb').read())


out, base, more = sys.argv[1], read(sys.argv[2]), sys.argv[3].rsplit(':', 2)
a, b = int(more[1]), int(more[2]); more = read(more[0])
if base['shape'] != more['shape']:
    raise SystemExit('baked from different bodies')
bones = base['bones']; size = lambda c: (7 * c - 3) * bones
skip = sum(map(size, more['count'][:a])); take = sum(map(size, more['count'][a:b]))
count = base['count'] + more['count'][a:b]; changes = base['changes'] + more['changes'][skip:skip + take]
corners, unique, _, skin, rig = base['shape']
with open(out, 'wb') as f:
    f.write(b'RMS1' + struct.pack('<5I', corners, sum(count), len(count), unique, bones) + skin + struct.pack(f'<{len(count)}I', *count))
    f.write(base['loop'] + more['loop'][a:b] + rig + base['first'] + more['first'][a * bones * 12:b * bones * 12] + struct.pack('<I', len(changes)))
    f.write(bytes(v & 255 for v in changes) + bytes(v >> 8 for v in changes))
with open(out + '.anchors', 'wb') as f:
    f.write(base['anchors'] + more['anchors'][sum(more['count'][:a]) * 24:sum(more['count'][:b]) * 24])
print(f'{out}: {len(count)} clips, {sum(count)} samples')
