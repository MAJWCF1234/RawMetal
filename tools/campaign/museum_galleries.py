"""The Collection hung and set out as a history museum does it: furniture and machines as little room sets, small
things under glass in cases, flat things on the walls. make_museum.py calls galleries(); coordinates are world metres.
"""
import math

from museum_collection import FLOORS, footprint

PI, HALF = math.pi, math.pi / 2
FACE = {'S': PI, 'N': 0.0, 'E': -HALF, 'W': HALF}
SLOT0, WIDE, DEEP = 106.0, 9.333, 7.4
PASSAGES = (1, 5)                                  # these bays stay open: the way from the aisle to the side corridors
ROWS = {'aisle-north': (62.25, 1), 'aisle-south': (81.75, -1), 'wall-north': (48.85, 1), 'wall-south': (95.15, -1)}

# which floor each group of things lives on
GROUPS = [(0, 'AT HOME', ('home', 'fur', 'bath', 'bot', 'art', 'dress'), 'limewash', 'timber'),
          (0, 'THE OFFICE AND SHOP', ('office', 'desk', 'file', 'store', 'market', 'computer', 'bookcase', 'water', 'coffee', 'vending'), 'oxblood', 'timber'),
          (0, 'THE CLINIC', ('med', 'clinic'), 'limewash', 'mint'),
          (0, 'THE LABORATORY', ('lab', 'anl', 'd4', 'test', 'skinbot'), 'nightwall', 'terrazzo'),
          (1, 'THE WORKSHOP', ('ind', 'gas', 'pallet', 'wooden', 'drum', 'storage', 'tank', 'metal', 'stock', 'packing', 'ibeam', 'cable'), 'beton', 'beton_dark'),
          (1, 'POWER AND WATER', ('pwr', 'generator', 'compressor', 'electrical', 'transformer', 'converter', 'control', 'extraction', 'flue', 'valve', 'mach', 'turbine', 'xrk'), 'nightwall', 'beton_dark'),
          (1, 'THE MINE', ('mine',), 'beton_dark', 'rust'),
          (1, 'THE CAVES', ('cave', 'res', 'rock', 'nat'), 'nightwall', 'basalt'),
          (2, 'THE STREET', ('urb', 'metro', 'ticket', 'out', 'lamp', 'psx', 'hor', 'road', 'trash', 'platform', 'barrier', 'billboard', 'bench', 'dumpster', 'tire', 'fence', 'brick', 'fuel', 'forklift', 'service', 'sign'), 'beton', 'beton_dark'),
          (2, 'THE SCRAPYARD', ('scrap',), 'rust', 'beton_dark'),
          (2, 'THE BUILDERS', ('bld', 'wall', 'column', 'slab', 'facade', 'rebar', 'concrete', 'blast', 'airlock', 'door', 'vent', 'doorway'), 'limewash', 'beton'),
          (2, 'THE GARDEN SHED', (), 'limewash', 'rust')]


def group_of(name):
    head = name.split('_')[0]
    for n, (_, _, heads, _, _) in enumerate(GROUPS):
        if head in heads:
            return n
    return len(GROUPS) - 1


def split(models, big):
    case, wall, floor = [], [], []
    for m in models:
        _, name, w, d, h, _ = m
        if name in big:
            continue
        if max(w, d) <= .75 and h <= .75:
            case.append(m)
        elif min(w, d) <= .22 and h <= 3.2:
            wall.append(m)
        else:
            floor.append(m)
    key = lambda m: (group_of(m[1]), m[1])
    return sorted(case, key=key), sorted(wall, key=key), sorted(floor, key=key)


class Set:
    """One room set: things along the back wall, then the two sides, then low things in the middle."""

    def __init__(self):
        self.items = []                              # (model, u, v, face)
        self.u, self.back = .25, 0.0
        self.side = {'L': None, 'R': None}
        self.mid = 2.7

    def take(self, m):
        slot, name, w, d, h, front = m
        if len(self.items) >= 11:
            return False
        fw, fd = footprint(w, d, front + FACE['S'])
        turned = fw > WIDE - .6                       # very long things lie along the depth of the set
        if turned:
            fw, fd = fd, fw
        if self.u + fw <= WIDE - .25 and fd <= DEEP - 1.2:
            self.items.append((m, self.u + fw / 2, .2 + fd / 2, 'E' if turned else 'F'))
            self.u += fw + .35
            self.back = max(self.back, fd)
            return True
        for key, face in (('L', 'E'), ('R', 'W')):
            sw, sd = footprint(w, d, front + FACE[face])
            at = self.side[key] if self.side[key] is not None else self.back + .7
            if sw <= 2.4 and at + sd <= DEEP - .5:
                u = .25 + sw / 2 if key == 'L' else WIDE - .25 - sw / 2
                self.items.append((m, u, at + sd / 2, face))
                self.side[key] = at + sd + .35
                return True
        if h <= 1.35 and self.mid + fw <= WIDE - 2.7 and fd <= 2.2:
            v = min(DEEP - .6 - fd / 2, self.back + 1.5 + fd / 2)
            if v - fd / 2 > self.back + .4:
                self.items.append((m, self.mid + fw / 2, v, 'F'))
                self.mid += fw + .4
                return True
        return False


def compose(models):
    """Group by group, as many sets as it takes. Returns {floor: [(group, Set)]} and what no set could hold."""
    out, left = {0: [], 1: [], 2: []}, []
    current, group = None, None
    for m in models:
        g = group_of(m[1])
        if g != group:
            group, current = g, None
        if current is None or not current.take(m):
            current = Set()
            if current.take(m):
                out[GROUPS[g][0]].append((g, current))
            else:
                left.append(m)
                current = None
    return out, left


def build_set(s, number, g, room, x0, back, step, z):
    floor, title, _, wall, ground = GROUPS[g]
    y = lambda v: back + step * v
    span = lambda a, b: (min(y(a), y(b)), max(y(a), y(b)))
    lo, hi = span(0, DEEP)
    s.box(x0, lo, x0 + WIDE, hi, z, z + .045, ground, solid=0)
    for u in (0.0, WIDE - .12):                       # the cheeks between one set and the next
        a, b = span(0, DEEP - 2.4)
        s.box(x0 + u, a, x0 + u + .12, b, z, z + 2.6, wall)
    a, b = span(-.02, .1)
    s.box(x0, a, x0 + WIDE, b, z, z + 3.2, wall)
    a, b = span(.1, .14)
    s.box(x0, a, x0 + WIDE, b, z + .9, z + .98, 'brass', solid=0)
    # a low rail along the front: look, do not climb (it does not stop you)
    a, b = span(DEEP - .06, DEEP)
    s.box(x0 + .3, a, x0 + WIDE - .3, b, z + .62, z + .68, 'brass', solid=0)
    for k in range(5):
        u = .3 + k * (WIDE - .66) / 4
        s.box(x0 + u, a, x0 + u + .06, b, z, z + .68, 'bronze', solid=0)
    for (slot, name, w, d, h, front), u, v, face in room.items:
        toward = 'S' if step > 0 else 'N'
        f = toward if face == 'F' else face
        yaw = front + FACE[f]
        s.piece(slot, x0 + u, y(v), z + .045, w, d, max(h, .01), yaw, 1 if min(w, d) > .4 and h > .7 else 0)
        fw, fd = footprint(w, d, yaw)
        s.zone(x0 + u - fw / 2 - .25, y(v) - fd / 2 - .25, x0 + u + fw / 2 + .25, y(v) + fd / 2 + .25, '%s / %s' % (title, name), level=z)
    s.sign(x0 + WIDE / 2, y(.16), z + 2.8, 3.4, .42, title, 'set %d' % number, 0 if step > 0 else PI)
    s.light(x0 + WIDE / 2, y(DEEP - 1.6), z + 4.4, 1.2, 7, 3200)


def case_stand(s, x, y, z, things):
    """A display case: a timber table, the things on it, glass round them under a brass frame."""
    s.box(x - 1.3, y - .55, x + 1.3, y + .55, z, z + .8, 'timber')
    s.box(x - 1.34, y - .59, x + 1.34, y + .59, z + .8, z + .86, 'brass')
    for dx in (-1.3, 1.26):
        for dy in (-.55, .51):
            s.box(x + dx, y + dy, x + dx + .04, y + dy + .04, z + .86, z + 1.7, 'bronze', solid=0)
    s.box(x - 1.32, y - .57, x + 1.32, y + .57, z + 1.7, z + 1.74, 'brass', solid=0)
    for a in ((x - 1.28, y - .54, x + 1.28, y - .52), (x - 1.28, y + .52, x + 1.28, y + .54),
              (x - 1.29, y - .52, x - 1.27, y + .52), (x + 1.27, y - .52, x + 1.29, y + .52)):
        s.pane(*a, z + .87, z + 1.69)
    for (slot, name, w, d, h, front), px, py in things:
        s.piece(slot, x + px, y + py, z + .86, w, d, max(h, .005), front + PI, 0)
    s.zone(x - 1.4, y - 1.5, x + 1.4, y + 1.5, 'CASE / %s' % ', '.join(t[0][1] for t in things), level=z)


def cases(s, models):
    """Cases down the middle of both side corridors, floor by floor. Returns what did not fit."""
    stands = []
    for floor in range(3):
        for y in (59.2, 84.8):
            x = 107.8
            while x < 189:
                if all(abs(x - px) > 2.0 for px in range(108, 193, 12)):
                    stands.append((floor, x, y))
                    x += 3.5
                else:
                    x += .5
    queue = [m for m in models]
    for floor, x, y in stands:
        z = FLOORS[floor]
        wanted = [m for m in queue if GROUPS[group_of(m[1])][0] == floor]
        if not wanted:
            continue
        held, px, py, row = [], -1.18, -.42, 0.0
        for m in wanted:
            w, d = max(m[2], .12), max(m[3], .12)
            fw, fd = footprint(w, d, m[5] + PI)
            if px + fw > 1.18:
                px, py, row = -1.18, py + row + .08, 0.0
            if py + fd > .46 or len(held) >= 8:
                break
            held.append((m, px + fw / 2, py + fd / 2))
            px += fw + .14
            row = max(row, fd)
        for t in held:
            queue.remove(t[0])
        case_stand(s, x, y, z, held)
    return queue


def walls(s, models):
    """Flat things hung along the corridor side of the two long spine walls. Returns what did not fit."""
    queue = list(models)
    used = {}                                             # (floor, wall): how far along it is hung
    for floor, anything in [(f, False) for f in range(3)] + [(f, True) for f in range(3)]:
        z = FLOORS[floor]
        for at, facing in ((62.13, 'N'), (81.87, 'S')):
            x = used.get((floor, facing), SLOT0 + .4)
            wanted = [m for m in queue if anything or GROUPS[group_of(m[1])][0] == floor]
            for m in wanted:
                slot, name, w, d, h, front = m
                yaw = front + FACE[facing]
                fw, fd = footprint(w, d, yaw)
                if fd > fw:                           # turn it so its thin side faces out of the wall
                    yaw += HALF
                    fw, fd = fd, fw
                fw = max(fw, .5)
                for bay in PASSAGES:
                    left, right = SLOT0 + bay * WIDE, SLOT0 + (bay + 1) * WIDE
                    if x + fw > left - .2 and x < right + .2:
                        x = right + .4
                if x + fw > 189.6:
                    break
                py = at - max(fd, .04) / 2 if facing == 'N' else at + max(fd, .04) / 2
                base = z + (1.2 if h < 1.4 else .4 if h < 2.4 else .05)
                s.piece(slot, x + fw / 2, py, base, w, d, max(h, .01), yaw, 0)
                s.zone(x - .1, at - 1.6 if facing == 'N' else at, x + fw + .1, at if facing == 'N' else at + 1.6, 'ON THE WALL / %s' % name, level=z)
                queue.remove(m)
                x += fw + .55
                used[(floor, facing)] = x
    return queue


def galleries(s, models, big):
    case, wall, floor = split(models, big)
    sets, left = compose(floor)
    # A floor that has filled up lends its last sets to one that has not. (Seven bays a row, four rows.)
    room = 4 * (9 - len(PASSAGES))
    for level in range(3):
        while len(sets[level]) > room:
            other = min(range(3), key=lambda k: len(sets[k]))
            if len(sets[other]) >= room: break
            sets[other].append(sets[level].pop())
    number = 0
    for level in range(3):
        z = FLOORS[level]
        # the two spine walls, open at the passage bays
        for y in (62.13, 81.87):
            x = SLOT0
            for bay in PASSAGES + (None,):
                end = SLOT0 + bay * WIDE if bay is not None else 190.0
                if end > x:
                    s.box(x, y - .02 if y < 72 else y - .1, end, y + .1 if y < 72 else y + .02, z, z + 3.2, 'limewash')
                x = end + WIDE
        order = ['aisle-north', 'aisle-south', 'wall-north', 'wall-south']
        places = [(row, bay) for row in order for bay in range(9) if bay not in PASSAGES]
        if len(sets[level]) > len(places):
            raise SystemExit('floor %d has %d sets and room for %d' % (level + 1, len(sets[level]), len(places)))
        for (g, room), (row, bay) in zip(sets[level], places):
            number += 1
            back, step = ROWS[row]
            build_set(s, number, g, room, SLOT0 + bay * WIDE, back, step, z)
    spare_case = cases(s, case)
    spare_wall = walls(s, wall)
    print('galleries: %d sets, %d things in cases, %d on walls; no home for %s'
          % (number, len(case) - len(spare_case), len(wall) - len(spare_wall), [m[1] for m in spare_case + spare_wall + left] or 'nothing'))
    return [m[1] for m in spare_case + spare_wall + left]
