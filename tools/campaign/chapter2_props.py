"""Chapter 2, straightened out: pillars that hold up nothing, veins made of sticks, props parked in doorways,
switch boxes bolted to chain link. Edits the .rmc files in place and is safe to run twice.

    python tools/campaign/chapter2_props.py [--dry]
"""
import glob, math, re, sys

ROOT = 'src/assets/campaigns/maps'
ROOMS = list(range(68, 110)) + list(range(180, 204))
BEGIN, END = '# PROPS begin (tools/campaign/chapter2_props.py)', '# PROPS end'


def num(v):
    s = '%.4f' % v
    return s.rstrip('0').rstrip('.') if '.' in s else s


class Room:
    def __init__(self, n):
        self.n = n
        self.path = glob.glob('%s/%03d *.rmc' % (ROOT, n))[0]
        raw = open(self.path, encoding='utf8', newline='').read()
        self.eol = '\r\n' if '\r\n' in raw else '\n'
        self.before = raw
        self.lines = raw.replace('\r\n', '\n').split('\n')
        self.added, inside, keep = [], False, []
        for l in self.lines:
            if l.startswith('# PROPS begin'): inside = True; continue
            if inside:
                if l == END: inside = False
                else: self.added.append(l)
                continue
            keep.append(l)
        self.lines = keep
        self.notes = []
        rec = [l.split('|') for l in self.lines]
        m = next(a for a in rec if a[0] == 'MAP')
        self.floor, self.ceil = float(m[7]), float(m[9])
        self.layers = [(float(a[4]), float(a[5])) for a in rec if a[0] == 'LAYER']
        self.rows = [{int(a[3]): a[4] for a in rec if a[0] == 'ROW' and a[2] == k} for k in ('0', '1')]
        self.boxes = [[float(v) for v in a[2:8]] + [a[9]] for a in rec if a[0] == 'STRUCT']

    def cell(self, k, x, y):
        r = self.rows[k].get(int(y), '')
        return r[int(x)] if 0 <= x < len(r) else '#'

    def solid(self, x, y, z):
        if not (0 <= x < 24 and 0 <= y < 24) or self.cell(0, x, y) == '#': return True
        return any(b[0] - 1e-3 <= x <= b[2] + 1e-3 and b[1] - 1e-3 <= y <= b[3] + 1e-3 and b[4] - 1e-3 <= z <= b[5] + 1e-3 and b[6] != '17'
                   for b in self.boxes)

    def under(self, x, y):
        """The underside of whatever is over a spot on the bottom floor."""
        if len(self.layers) > 1 and self.cell(1, x, y) == '=': return self.layers[1][0] - self.layers[1][1]
        return self.ceil

    def drop(self, test, why):
        kept = [l for l in self.lines if not test(l.split('|'))]
        gone = len(self.lines) - len(kept)
        self.lines = kept
        if gone: self.notes.append('%s: %d' % (why, gone))
        return gone

    def shift(self, tag, x, y, dx=0, dy=0, dz=0, model=None, to=None, yaw=None, at=None):
        """Moves the one record of a kind that stands at x,y. A record already moved is not found, which is the point."""
        at = at or {'FIXTURE': 3, 'CLUTTER': 3, 'LIGHT': 2, 'PIPE': 2, 'STRUCT': 2}[tag]
        for i, l in enumerate(self.lines):
            a = l.split('|')
            if a[0] != tag or (model and a[2 if tag == 'FIXTURE' else 6] != str(model)): continue
            if abs(float(a[at]) - x) > .006 or abs(float(a[at + 1]) - y) > .006: continue
            nx, ny = (to or (x + dx, y + dy))
            ddx, ddy = nx - x, ny - y
            if tag in ('STRUCT', 'PIPE'):
                for k in (2, 4): a[k] = num(float(a[k]) + ddx)
                for k in (3, 5): a[k] = num(float(a[k]) + ddy)
                if dz:
                    for k in ((6, 7) if tag == 'STRUCT' else (6, 8)): a[k] = num(float(a[k]) + dz)
            else:
                a[at], a[at + 1] = num(nx), num(ny)
                if dz: a[at + 2] = num(float(a[at + 2]) + dz)
                if yaw is not None: a[9 if tag == 'FIXTURE' else 6] = num(yaw)
            self.lines[i] = '|'.join(a)
            self.notes.append('moved %s %s,%s' % (tag.lower(), num(x), num(y)))
            return True
        return False

    def save(self, dry):
        lines = list(self.lines)
        if self.added:
            at = next((i for i, l in enumerate(lines) if l.startswith('--- CUSTOM_CAMPAIGN_DATA_END')), len(lines))   # past this nobody reads. Guess how I know
            lines[at:at] = [BEGIN] + self.added + [END]
        text = self.eol.join(lines)
        if text != self.before and not dry: open(self.path, 'w', encoding='utf8', newline='').write(text)
        if self.notes: print(self.n, '; '.join(self.notes))


def pillars(r):
    """The pass that put them up believed every room was 4.2 m tall. Five of them are nearer seven, and one is eleven."""
    if len(r.layers) < 2: return
    grown = 0
    for i, l in enumerate(r.lines):
        a = l.split('|')
        if a[0] == 'STRUCT' and a[9] == '8':
            x1, y1, x2, y2, z1, z2 = map(float, a[2:8])
            if x2 - x1 > .6 or y2 - y1 > .6 or abs(z1 - r.floor) > .01 or abs(z2 - r.floor - 4.2) > .01: continue
            top = r.under((x1 + x2) / 2, (y1 + y2) / 2)
            if top > z2 + .05: a[7] = num(top); grown += 1; r.lines[i] = '|'.join(a)
        if a[0] == 'PIPE' and a[2] == a[4] and a[3] == a[5]:                    # the conduit from a box to the ceiling
            hi = 8 if float(a[8]) > float(a[6]) else 6
            if abs(float(a[hi]) - r.floor - 3.8) > .01: continue
            top = r.under(float(a[2]), float(a[3]))
            if top > float(a[hi]) + .05: a[hi] = num(top); grown += 1; r.lines[i] = '|'.join(a)
    if grown: r.notes.append('pillars and conduits carried up to the ceiling: %d' % grown)


WALL_THINGS = {'8', '300', '547', '283', '285', '337', '211', '200', '225', '195', '13', '273', '274', '275', '276'}


def hung(r):
    """Dressing that is bolted to chain link, to a window or to nothing at all."""
    block, drop = '', []
    for l in r.lines:
        if l.startswith('# '): block = '' if ' end' in l else (l.split()[1] if ' begin' in l else block)
        a = l.split('|')
        if a[0] != 'FIXTURE' or a[2] not in WALL_THINGS or block != 'DRESSING': continue
        x, y, b, w, d, h, yaw = map(float, a[3:10])
        bx, by, c, s = x - math.sin(yaw) * (d / 2 + .1), y - math.cos(yaw) * (d / 2 + .1), math.cos(yaw), math.sin(yaw)
        hits = sum(r.solid(bx + c * w * u, by - s * w * u, r.floor + b + h * v) for u in (-.4, 0, .4) for v in (.15, .5, .85))
        if hits <= 6: drop.append((l, x, y))
    # The upper rooms stand their fixtures on floors this does not know the height of, so there only the ones nobody can defend.
    if r.n < 182: return
    if r.n == 195: drop += [(l, 10.756, 6.27) for l in r.lines if l.startswith('FIXTURE|0|8|10.756|6.27|')]
    gone = {l for l, _, _ in drop}
    def pipe(a):
        return a[0] == 'PIPE' and a[2] == a[4] and a[3] == a[5] and any(math.hypot(float(a[2]) - x, float(a[3]) - y) < .36 for _, x, y in drop) \
            and float(a[7]) < .05
    r.drop(lambda a: '|'.join(a) in gone, 'boxes on chain link and glass')
    if gone: r.drop(pipe, 'their conduits')


def cores(r):
    """The glowing middles of the chopped columns, and the crosses flat on the floor that went with the sticks."""
    r.drop(lambda a: a[0] == 'STRUCT' and a[9] == '34' and (a[-1] == '2' or min(float(a[k + 2]) - float(a[k]) if k < 4 else float(a[7]) - float(a[6]) for k in (2, 3, 4)) < .06),
           'loose cores, slivers and floor crosses')
    # The columns were two or three drums set down not quite on top of each other. One rock each will do.
    piles = []
    for a in (l.split('|') for l in r.lines):
        if a[0] == 'STRUCT' and a[9] == '26' and a[-1] == '2' and float(a[4]) - float(a[2]) < .6 and r.n in (97, 98):
            x, y, lo, hi = (float(a[2]) + float(a[4])) / 2, (float(a[3]) + float(a[5])) / 2, float(a[6]), float(a[7])
            p = next((p for p in piles if math.hypot(p[0] - x, p[1] - y) < .5), None)
            if p: p[2], p[3] = min(p[2], lo), max(p[3], hi)
            else: piles.append([x, y, lo, hi])
    if piles:
        r.drop(lambda a: a[0] == 'STRUCT' and a[9] == '26' and a[-1] == '2' and float(a[4]) - float(a[2]) < .6, 'drums')
        r.added += ['FIXTURE|0|379|%s|%s|%s|%s|%s|%s|%s|1' % tuple(num(v) for v in (x, y, lo - r.floor - .08, .4 + (hi - lo) * .2, .4 + (hi - lo) * .18, hi - lo + .1, x * 2 % 6)) for x, y, lo, hi in piles]


def veins(r):
    """Resonance veins were little boxes stood on end, a centimetre off the wall. They are cracks now, with the crack brush."""
    parts = []
    def take(a):
        if a[0] == 'PRIM' and a[2] == 'strut' and a[10] == '34':
            x, y, z, w, d, h, q = [float(v) for v in a[3:10]]
            if d > .6 or h > .9: return False
            parts.append((x, y, z + h / 2, h)); return True
        if a[0] == 'STRUCT' and a[9] in ('34', '8'):
            x1, y1, x2, y2, z1, z2 = map(float, a[2:8]); t = sorted((x2 - x1, y2 - y1, z2 - z1))
            vein = a[9] == '34' and t[1] < .25 and t[2] < 1.3 and (t[0] < .03 or z2 - z1 > .1)
            core = a[9] == '8' and t[0] < .0055 and t[1] < .13 and z2 - z1 > .5
            if vein or core: parts.append(((x1 + x2) / 2, (y1 + y2) / 2, (z1 + z2) / 2, z2 - z1)); return True
        return False
    if not r.drop(take, 'vein sticks taken off'): return
    groups = []
    for p in parts:
        near = [g for g in groups if any(math.dist(p[:3], q[:3]) < .85 for q in g)]
        merged = [p] + [q for g in near for q in g]
        groups = [g for g in groups if g not in near] + [merged]
    strokes = []
    for g in groups:
        flat = all(p[3] < .03 for p in g)
        mean = [sum(p[k] for p in g) / len(g) for k in range(3)]
        nx = ny = 0.
        if not flat:                                                         # which way does its wall face?
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                if r.solid(mean[0] - dx * .12, mean[1] - dy * .12, mean[2]) and not r.solid(mean[0] + dx * .2, mean[1] + dy * .2, mean[2]): nx, ny = dx, dy
        axis = 2 if not flat else (0 if max(p[0] for p in g) - min(p[0] for p in g) >= max(p[1] for p in g) - min(p[1] for p in g) else 1)
        g.sort(key=lambda p: p[axis])
        lo, hi = g[0][axis] - g[0][3] / 2 * (axis == 2), g[-1][axis] + g[-1][3] / 2 * (axis == 2)
        steps = max(1, min(5, int((hi - lo) / .7)))
        path = []
        for k in range(steps + 1):
            t = lo + (hi - lo) * k / steps
            near = min(g, key=lambda p: abs(p[axis] - t))
            q = [near[0] + nx * .15, near[1] + ny * .15, near[2]]
            q[axis] = t
            if flat: q[2] = near[2] + .05
            path.append(q)
        for a, b in zip(path, path[1:]):
            strokes.append('WEAR|0|4|%s|%s|%s|%s|%s|%s|%s|%s' % (num(a[0]), num(a[1]), num(b[0]), num(b[1]), num(.9 if flat else .55), num(.8 if flat else .95), num(a[2]), num(b[2])))
    r.added += strokes[:300]
    r.notes.append('cracks painted: %d' % len(strokes))


def by_hand(r):
    n = r.n
    if n == 68: r.drop(lambda a: a[:5] == ['FIXTURE', '0', '332', '1.335', '5.5'], 'locker across the door')
    if n == 71:
        if r.shift('CLUTTER', 12.95, 15.9, to=(13.5, 15.73), yaw=1.5708): r.shift('CLUTTER', 12.95, 14.5, dy=-.3)
    if n == 72:
        r.shift('FIXTURE', 4.755, 5.85, dy=.75, model=228); r.shift('CLUTTER', 4.72, 5.55, dy=.75)
    if n == 76:
        for x, y in ((19.7, 12.65), (19.72, 12.67), (19.72, 13.2), (20.25, 12.67), (20.25, 13.2), (19.73, 12.68)): r.shift('STRUCT', x, y, dx=-1.6)
    if n == 78: r.drop(lambda a: a[:5] == ['FIXTURE', '0', '332', '10.12', '22.1'], 'locker across the door')
    if n == 82 and any(l.startswith('STRUCT|0|22.5|6.7|22.9|8.3|-10.3|') for l in r.lines):      # a shelf at forehead height, in a door's way
        for x, y in ((22.5, 6.7), (22.82, 6.75), (22.82, 8.21)): r.shift('STRUCT', x, y, dz=.65)
        for y in (7, 7.5, 8): r.shift('FIXTURE', 22.7, y, dz=.65, model=30)
        r.shift('LIGHT', 22.3, 7.5, dz=.65)
    if n == 84:                                                             # a rail lamp the door hit every time it opened
        r.shift('STRUCT', 15.82, 9.96, dy=1.56); r.shift('STRUCT', 15.85, 9.99, dy=1.56)
        r.shift('FIXTURE', 15.9, 10.04, dy=1.56, model=246); r.shift('LIGHT', 15.9, 10.04, dy=1.56)
    if n == 85:
        r.shift('FIXTURE', 6.4, 15.6, dx=1.25, model=19); r.shift('CLUTTER', 6.2, 15.6, dx=1.25); r.shift('CLUTTER', 6.85, 15.5, dx=1.25)
    if n == 89 and r.shift('FIXTURE', 3.7, 17.35, dy=1.2, model=19):
        for x, y in ((3.2, 18.05), (4.5, 18.3), (3.3, 17.2), (3.6, 17.5), (4.15, 17.55), (3.95, 17.2)): r.shift('CLUTTER', x, y, dy=1.2)
    if n == 90:
        r.shift('FIXTURE', 7.6, 14.3, dy=-1.2, model=369); r.shift('FIXTURE', 8.7, 14.9, to=(8.9, 13.7), model=208)
        r.shift('FIXTURE', 20.8, 14.35, dy=-1.25, model=369)
    if n == 92: r.added = []                                                # had a skirting round the pool; the renderer does it now
    if n == 96:
        # Four lengths of chopped-up column were hanging off the balcony. Two real spires come up through it instead.
        if r.drop(lambda a: a[0] == 'STRUCT' and a[9] == '26' and a[-1] == '2' and 7.4 < float(a[3]) < 7.6 and float(a[2]) > 18, 'chopped columns'):
            r.added += ['FIXTURE|0|379|18.77|7.62|-0.05|1.15|1.05|3.15|0.6|1', 'FIXTURE|0|379|20.2|7.63|-0.05|0.95|1|3.15|2.3|1',
                        'FIXTURE|0|379|21.2|7.55|-0.05|0.6|0.62|1.5|1.1|0', 'FIXTURE|0|379|19.5|7.7|-0.05|0.5|0.5|1.1|4|0']
    if n == 100:
        r.shift('CLUTTER', 16, 10.1, to=(17.4, 10)); r.shift('LIGHT', 16, 10.1, to=(17.4, 10))
    if n == 201: r.shift('FIXTURE', 13.87, 1.782, dy=2.1, model=8); r.shift('PIPE', 13.91, 1.77, dy=2.1)


if __name__ == '__main__':
    dry = '--dry' in sys.argv
    for n in ROOMS:
        r = Room(n)
        if n >= 180: pillars(r); hung(r)
        if n in (96, 97, 98, 102): veins(r); cores(r)
        by_hand(r)
        r.save(dry)
