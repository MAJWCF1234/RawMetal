"""Cut real doorways in building models that came with the wall drawn straight across them.

  python tools/library/open_buildings.py [library-dir]
  then: python tools/library/make_walk_shapes.py

The gas station shop has jambs modelled for a door but its wall faces run across the gap; the cottage has a door
painted on a face of its own. Each gets the faces inside the doorway clipped away (texture coordinates carried to the
new corners). Run once after (re)importing the model; running it again changes nothing.
"""
import os, shutil, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LIB = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'src', 'assets', 'library')
# model: (door leaf materials to drop, doorway left, right, head (mesh metres), the wall planes' z from, to)
DOORS = {'gas_store': ((), 1.14, 2.14, 2.6, 7.2, 7.65),
         'cottage': (('cottage_door',), 3.0, 4.2, 2.8, 5.0, 5.6)}
MARK = '# doorway cut by open_buildings.py'


def clip(poly, axis, value, keep_below):
    """Sutherland-Hodgman against one side. A corner is a list of floats: x y z u v."""
    out = []
    for i, a in enumerate(poly):
        b = poly[(i + 1) % len(poly)]
        ina = a[axis] <= value if keep_below else a[axis] >= value
        inb = b[axis] <= value if keep_below else b[axis] >= value
        if ina:
            out.append(a)
        if ina != inb:
            t = (value - a[axis]) / (b[axis] - a[axis])
            out.append([a[k] + (b[k] - a[k]) * t for k in range(len(a))])
    return out


def main():
    for name, (leaf, x1, x2, head, z1, z2) in DOORS.items():
        path = os.path.join(LIB, name + '.obj')
        lines = open(path).read().splitlines()
        if MARK in lines:
            print(name, 'already open')
            continue
        backup = os.path.join(ROOT, '.build', 'backup-doorways')
        os.makedirs(backup, exist_ok=True)
        shutil.copy2(path, backup)
        v = [[float(a) for a in l.split()[1:4]] for l in lines if l.startswith('v ')]
        vt = [[float(a) for a in l.split()[1:3]] for l in lines if l.startswith('vt ')]
        nv, nt = len(v), len(vt)
        out, material, cut = [MARK], None, 0
        for line in lines:
            if line.startswith('usemtl'):
                material = line.split()[1]
            if not line.startswith('f '):
                out.append(line)
                continue
            refs = [tok.split('/') for tok in line.split()[1:]]
            corners = []
            for r in refs:
                p = v[int(r[0]) - 1]
                uv = vt[int(r[1]) - 1] if len(r) > 1 and r[1] else [0.0, 0.0]
                corners.append([p[0], p[1], p[2], uv[0], uv[1]])
            xs, ys, zs = [c[0] for c in corners], [c[1] for c in corners], [c[2] for c in corners]
            flat = max(zs) - min(zs) < .02 and z1 <= zs[0] <= z2
            if not flat or max(xs) <= x1 + 1e-3 or min(xs) >= x2 - 1e-3 or min(ys) >= head - 1e-3:
                out.append(line)
                continue
            cut += 1
            if material in leaf:
                continue                                     # the leaf itself goes
            normal = refs[0][2] if len(refs[0]) > 2 else ''
            for tri in range(1, len(corners) - 1):
                t = [corners[0], corners[tri], corners[tri + 1]]
                between = clip(clip(t, 0, x1, False), 0, x2, True)
                for piece in (clip(t, 0, x1, True), clip(t, 0, x2, False), clip(between, 1, head, False)):
                    if len(piece) < 3:
                        continue
                    ids = []
                    for c in piece:
                        nv += 1
                        nt += 1
                        out.append('v %.6f %.6f %.6f' % tuple(c[:3]))
                        out.append('vt %.6f %.6f' % tuple(c[3:5]))
                        ids.append('%d/%d%s' % (nv, nt, '/' + normal if normal else ''))
                    out.append('f ' + ' '.join(ids))
        open(path, 'w', newline='\n').write('\n'.join(out) + '\n')
        print(name, 'opened:', cut, 'faces cut')


main()
