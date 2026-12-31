"""The museum's big halls: the Collection (every model, shape and kit, on three floors), the yard of things too
big for a room, and the glasshouse. make_museum.py calls these; coordinates are world metres.
"""
import math

import kits as kitlib

PI, HALF = math.pi, math.pi / 2
# the Collection's footprint and its floor heights
X1, Y1, X2, Y2 = 96, 48, 192, 96
FLOORS = (0.0, 7.0, 14.0, 21.0)
TOP = 28.0

THEMES = [('BUILDING PARTS', ('bld', 'wall', 'column', 'slab', 'facade', 'rebar', 'concrete', 'blast', 'airlock', 'door', 'vent')),
          ('INDUSTRY AND POWER', ('ind', 'pwr', 'mach', 'turbine', 'tank', 'drum', 'storage', 'pipe', 'pallet', 'wooden', 'container', 'gas', 'xrk')),
          ('MINES AND CAVES', ('mine', 'cave', 'res', 'rock')),
          ('MEDICINE AND LABS', ('med', 'lab', 'clinic', 'bath', 'anl')),
          ('HOMES AND OFFICES', ('home', 'fur', 'office', 'store', 'desk', 'file', 'bot', 'art', 'market')),
          ('SCRAP AND CITY', ('scrap', 'urb', 'metro', 'car', 'bus', 'ticket', 'hor', 'out', 'lamp', 'psx', 'sign')),
          ('NATURE AND GROWTH', ('grass', 'bush', 'ivy', 'growth', 'fern', 'pine', 'tall', 'leafy', 'aspen', 'oak', 'dead', 'nat', 'dress', 'log', 'stump', 'mushrooms')),
          ('THINGS TO HOLD', ('item', 'prop', 'd4', 'decal'))]


def theme_of(name):
    head = name.split('_')[0]
    for n, (_, heads) in enumerate(THEMES):
        if head in heads:
            return n
    return len(THEMES) - 1


def footprint(w, d, yaw):
    return (d, w) if abs(math.sin(yaw)) > .7 else (w, d)


class Shelves:
    """Fills rectangles shelf by shelf: left to right, then the next shelf south, then the next rectangle."""

    def __init__(self, regions, gap_x, gap_y):
        self.regions, self.gx, self.gy, self.n = list(regions), gap_x, gap_y, 0
        self.x = self.y = None
        self.depth = 0

    def place(self, w, d):
        while self.n < len(self.regions):
            x1, y1, x2, y2, z = self.regions[self.n]
            if self.x is None:
                self.x, self.y, self.depth = x1, y1, 0
            if self.x + w > x2:
                self.x, self.y, self.depth = x1, self.y + self.depth + self.gy, 0
            if w <= x2 - x1 and self.y + d <= y2:
                spot = (self.x + w / 2, self.y + d / 2, z)
                self.x += w + self.gx
                self.depth = max(self.depth, d)
                return spot
            self.n, self.x = self.n + 1, None
        return None

    def new_shelf(self):
        if self.x is not None and self.depth:
            self.x, self.y, self.depth = self.regions[self.n][0], self.y + self.depth + self.gy, 0


def without(area, hole):
    """A rectangle less a hole: up to four pieces."""
    (x1, y1, x2, y2), (a, b, c, d) = area, hole
    if a >= x2 or c <= x1 or b >= y2 or d <= y1:
        return [area]
    return [r for r in ((x1, y1, x2, b), (x1, d, x2, y2), (x1, b, a, d), (c, b, x2, d)) if r[2] - r[0] > .005 and r[3] - r[1] > .005]


LIFT = (97.8, 63.6, 100.4, 66.2)                             # the passenger lift, by the west door


def structure(s):
    """Four floors of board concrete with ribbon windows, round piers, three flights of stairs and a lift."""
    holes = {1: (98.0, 50.6, 101.4, 61.8), 2: (98.0, 82.2, 101.4, 93.4), 3: (98.0, 50.6, 101.4, 61.8)}
    s.box(X1, Y1, X2, Y2, -.3, .02, 'beton_dark')
    for level, z in enumerate(FLOORS[1:], 1):
        hx1, hy1, hx2, hy2 = holes[level]
        for a in ((X1, Y1, X2, hy1), (X1, hy2, X2, Y2), (X1, hy1, hx1, hy2), (hx2, hy1, X2, hy2)):
            for part in without(a, LIFT):
                s.box(*part, z - .5, z - .02, 'beton')
                s.box(*part, z - .02, z, 'terrazzo')
        # a rail round the open sides of the stair well
        for a in ((hx2, hy1, hx2 + .1, hy2), (hx1 - .1, hy1, hx1, hy2)):
            s.box(*a, z, z + 1.05, 'bronze', rail=1)
        end = hy1 if level == 2 else hy2                       # the closed end: the other is where you step off
        s.box(hx1, end - .05, hx2, end + .05, z, z + 1.05, 'bronze', rail=1)
    s.box(X1, Y1, X2 + .8, Y2 + .8, TOP, TOP + 1.0, 'beton')
    s.stair(98.0, 50.6, 101.4, 61.8, 0, FLOORS[1], 36, 1, 0)
    s.stair(98.0, 82.2, 101.4, 93.4, FLOORS[1], FLOORS[2], 36, 1, 1)
    s.stair(98.0, 50.6, 101.4, 61.8, FLOORS[2], FLOORS[3], 36, 1, 0)
    # six fields and it finds the floors, the doors and the buttons by itself
    m = s.at(LIFT[0], LIFT[1])
    ox, oy = m['col'] * 24, m['row'] * 24
    s.rec(m, 'LIFT', m['index'], LIFT[0] - ox, LIFT[1] - oy, LIFT[2] - ox, LIFT[3] - oy, 'look=passenger', 'sides=e',
          'wall=%d' % s.mat(m, 'beton_dark'), 'floors=WEST DOOR,FLOOR 2,FLOOR 3,THE KITS', 'name=collection_lift')
    # the walls: a sill, a band of real glass, a deep head, on every floor
    runs = [('x', Y1, X1, X2), ('x', Y2 - .6, X1, X2), ('y', X2 - .6, Y1, Y2), ('y', X1, Y1, Y2)]
    for axis, at, a, b in runs:
        def put(t1, t2, d0, d1, z0, z1, name, solid=1):
            if axis == 'x':
                s.box(t1, at + d0, t2, at + d1, z0, z1, name, solid=solid)
            else:
                s.box(at + d0, t1, at + d1, t2, z0, z1, name, solid=solid)
        west = axis == 'y' and at == X1
        for level, z in enumerate(FLOORS):
            spans = [(a, b)]
            if level == 0:
                door = (67, 77) if axis == 'y' else (116, 124) if at != Y1 else (153.5, 161.5)
                spans = [(a, door[0]), (door[1], b)]            # the ways in and out
                put(door[0], door[1], 0, .6, 4.2, 7.0, 'beton')
            for t1, t2 in spans:
                put(t1, t2, 0, .6, z, z + 2.4, 'beton')
                if not west:
                    put(t1, t2, .28, .32, z + 2.4, z + 5.0, 17)
                    put(t1, t2, 0, .6, z + 5.0, z + 7.0, 'beton')
                else:
                    put(t1, t2, 0, .6, z + 2.4, z + 7.0, 'beton')
            if not west:
                for t in range(int(a) + 4, int(b), 4):
                    put(t - .12, t + .12, .1, .5, z + 2.4, z + 5.0, 'bronze')
        if not west:
            out = -.7 if at in (Y1,) else .6
            for t in range(int(a), int(b) + 1, 8):
                put(max(a, t - .3), min(b, t + .3), out, out + .7, 0, TOP, 'beton')
    for x in range(108, 192, 12):
        for y in (60, 84):
            s.prim('octagon', x, y, 0, .9, .9, TOP, 0, 'limewash')
    for z in FLOORS:
        for x in range(102, 192, 12):
            for y in (54, 66, 78, 90):
                s.light(x, y, z + 6.2, 1.5, 11, 4100)
        # the main aisle, east to west, on every floor
        s.box(X1 + .6, 70.2, X2 - .6, 73.8, z, z + .026, 'terrazzo')
        for y in (70.2, 73.7):
            s.box(X1 + .6, y, X2 - .6, y + .1, z, z + .034, 'brass')
    s.sign(96.65, 72, 5.6, 6.0, .8, 'THE COLLECTION', 'every model, shape and kit', -HALF)
    s.sign(101.6, 62.4, 3.0, 3.2, .5, 'STAIRS TO FLOOR 2', 'more of the collection', 0)
    s.sign(101.6, 81.6, 10.0, 3.2, .5, 'STAIRS TO FLOOR 3', 'more of the collection', PI)
    s.sign(101.6, 62.4, 17.0, 3.2, .5, 'STAIRS TO FLOOR 4', 'every kit from the Builder', 0)


def regions(z):
    """The two long halves of a floor, either side of the aisle, clear of the stairs."""
    return [(104.0, 50.0, 190.0, 69.8, z), (104.0, 74.4, 190.0, 94.0, z)]


def collection(s, models, big):
    """Every model that fits a room, grouped by theme, each on its own low plinth. Returns what did not fit."""
    small = sorted((m for m in models if m[1] not in big), key=lambda m: (theme_of(m[1]), m[1]))
    shelves = Shelves(regions(FLOORS[0]) + regions(FLOORS[1]) + regions(FLOORS[2]), 1.05, 1.5)
    theme, left = -1, []
    for slot, name, w, d, h, front in small:
        yaw = front + PI                                        # fronts turned south, to the aisle
        fw, fd = footprint(w, d, yaw)
        pw, pd = max(fw, .5) + .3, max(fd, .5) + .3
        fresh = theme_of(name) != theme
        if fresh:
            shelves.new_shelf()
        spot = shelves.place(pw, pd)
        if not spot:
            left.append(name)
            continue
        x, y, z = spot
        if fresh:
            theme = theme_of(name)
            s.sign(x - pw / 2 + 2.0, y - pd / 2 - .5, z + 3.6, 3.8, .6, THEMES[theme][0], 'walk along: each piece is named', 0)
        lift = .35 if h < 1.0 else .12
        if (pw > .52 or pd > .52):
            s.box(x - pw / 2, y - pd / 2, x + pw / 2, y + pd / 2, z, z + lift, 'basalt' if h < 1.0 else 'beton', solid=0)
        base = z + lift if h < 4.5 else z + .12
        s.piece(slot, x, y, base, w, d, max(h, .01), yaw, 1 if min(w, d) > .35 and h > .6 else 0)
        s.zone(x - pw / 2 - .3, y - pd / 2 - .3, x + pw / 2 + .3, y + pd / 2 + .7, name, level=z)
    return left


def kit_floor(s, slot):
    """Floor 4: every kit the Campaign Builder offers, set down as it sets one."""
    built = kitlib.build(kitlib.load_catalog())
    for k in built:
        s.prefabs += ['# Kit: %s (%s)' % (k.title, k.note), 'PREFAB|' + k.key] + kitlib.prefab_lines(k, slot) + ['PREFAB_END']
    z = FLOORS[3]
    shelves = Shelves(regions(z), 2.0, 2.2)
    for k in sorted(built, key=lambda k: -k.d):
        spot = shelves.place(max(k.w, 2.0), max(k.d, 2.0))
        if not spot:
            raise SystemExit('no room on the kit floor for ' + k.key)
        x, y, _ = spot
        m = s.at(x, y)
        s.rec(m, 'PREFAB_PLACE', m['index'], k.key, round(x - m['col'] * 24, 3), round(y - m['row'] * 24, 3), z, 0)
        s.zone(x - k.w / 2, y - k.d / 2, x + k.w / 2, y + k.d / 2 + 1.0, 'KIT / %s' % k.title, level=z)
    s.sign(107, 70.0, z + 3.4, 4.0, .6, 'THE KIT FLOOR', '%d kits from the Builder' % len(built), 0)


def shapes_walk(s, kinds, size):
    """Every PRIM kind at a viewable size along the Collection's main aisle on floor 2."""
    z = FLOORS[1]
    finishes = ['brass', 'limewash', 'verdigris', 'enamel', 'mint', 'rust', 'obsidian', 'gilt', 'chrome', 'beton']
    step = 80.0 / max(1, len(kinds))
    for n, k in enumerate(kinds):
        x = 106 + n * step
        if k['kind'] in ('arch', 'culvert'):                    # the engine insists these stay walkable: gateways
            s.prim(k['kind'], x, 72.0, z, 0, 0, 0, 1, 'limewash')
            s.zone(x - .8, 70.4, x + .8, 73.6, 'SHAPE / %s' % k['label'], level=z)
            continue
        y = 70.9 if n % 2 else 73.1
        w, d, h = size(k)
        scale = min(1.0, 1.1 / max(w, d, .01), 1.4 / max(h, .01))
        s.prim(k['kind'], x, y, z + .3, round(w * scale, 3), round(d * scale, 3), round(h * scale, 3), 0, finishes[n % len(finishes)], solid=0)
        if k['kind'] in ('tilt', 'tower'):                      # flat and straight they are a slab and a pipe
            s.at(x, y)['records'][-1] += '|tilt=20|lean=8' if k['kind'] == 'tilt' else '|top=0.7|waist=0.62|arc=310'
        s.box(x - .65, y - .65, x + .65, y + .65, z, z + .3, 'basalt', solid=0)
        s.zone(x - .8, y - .8, x + .8, y + .8, 'SHAPE / %s' % k['label'], level=z)


def yard(s, models, big):
    """The things too big for a room, standing in the open on gravel pads."""
    items = sorted((m for m in models if m[1] in big), key=lambda m: -max(m[2], m[3]))
    shelves = Shelves([(122, 100, 190, 142, 0), (196, 4, 236, 142, 0), (124, 3, 190, 45, 0)], 2.5, 3.0)
    left = []
    for slot, name, w, d, h, front in items:
        yaw = front + PI
        fw, fd = footprint(w, d, yaw)
        if fw > 38 or (fw > fd and fw > 20):                    # long things lie north to south
            yaw += HALF
            fw, fd = fd, fw
        spot = shelves.place(max(fw, 1.2), max(fd, 1.2))
        if not spot:
            left.append(name)
            continue
        x, y, _ = spot
        s.box(x - fw / 2 - .4, y - fd / 2 - .4, x + fw / 2 + .4, y + fd / 2 + .4, -.3, .03, 'beton_dark')
        s.piece(slot, x, y, .03, w, d, max(h, .01), yaw, 1)
        s.zone(x - fw / 2 - 1, y - fd / 2 - 1, x + fw / 2 + 1, y + fd / 2 + 2, name)
    s.sign(121.5, 120, 2.6, 4.0, .7, 'THE YARD', 'everything too big to bring indoors', -HALF)
    return left


def glasshouse(s, rng, sizes):
    """A real glass house: steel frame, glass walls and a pitched glass roof over raised beds in two rows."""
    x1, y1, x2, y2 = 2.0, 50.0, 23.4, 94.0
    eaves, rise = 6.0, 3.6
    mid = (x1 + x2) / 2
    s.box(x1, y1, x2, y2, -.3, .02, 'terrazzo')
    # walls: a low concrete plinth, glass above it, a steel post every two metres, two steel rails
    for axis, at, a, b in (('x', y1, x1, x2), ('x', y2 - .3, x1, x2), ('y', x1, y1, y2)):
        def put(t1, t2, d0, d1, z0, z1, name, solid=1):
            if axis == 'x':
                s.box(t1, at + d0, t2, at + d1, z0, z1, name, solid=solid)
            else:
                s.box(at + d0, t1, at + d1, t2, z0, z1, name, solid=solid)
        put(a, b, 0, .3, 0, .8, 'beton')
        t = a
        while t < b - .3:
            u = min(b, t + 2.0)
            for z0, z1 in ((.92, 3.4), (3.52, eaves - .12)):
                if axis == 'x':
                    s.pane(t + .07, at + .12, u - .07, at + .18, z0, z1)
                else:
                    s.pane(at + .12, t + .07, at + .18, u - .07, z0, z1)
            t += 2.0
        for z in (.8, 3.4, eaves - .12):
            put(a, b, .08, .22, z, z + .12, 'verdigris')
        t = a
        while t <= b + .01:
            put(max(a, t - .07), min(b, t + .07), .06, .24, .8, eaves, 'verdigris')
            t += 2.0
    s.box(x1 + .02, 71.68, x1 + .3, 72.32, 0, eaves, 'verdigris')          # a pier over the seam between the two halves
    # the roof: one glass gable, ridge north to south, on steel rafters
    for lift in (0, .03, .06):                                 # three skins, so the roof glass catches the light
        s.prim('wedge', mid, (y1 + y2) / 2, eaves + lift, x2 - x1, y2 - y1, rise, 0, 17, solid=0)
    y = y1 + .1
    while y < y2:
        s.prim('strut', x1 + (mid - x1) / 2, y, eaves, .14, mid - x1, rise + .1, 1, 'verdigris', solid=0)
        s.prim('strut', x2 - (x2 - mid) / 2, y, eaves, .14, x2 - mid, rise + .1, 3, 'verdigris', solid=0)
        s.box(x1, y - .07, x2, y + .07, eaves - .16, eaves, 'verdigris', solid=0)
        y += 3.99
    s.box(mid - .12, y1, mid + .12, y2, eaves + rise - .05, eaves + rise + .2, 'bronze', solid=0)
    # eight raised beds, each its own kind of planting, with a walk between them
    beds = [(3.2, 52, 10.6, 60.5, 'FERNS', ['fern_a', 'fern_big'], 1, .9, 1.2),
            (14.8, 52, 22.2, 60.5, 'GRASSES', ['grass_a', 'grass_b', 'grass_c', 'tall_grass_l', 'tall_grass_m', 'grass_patch'], 0, .8, 1.15),
            (3.2, 62.5, 10.6, 70, 'SHRUBS', ['bush_a', 'bush_b', 'bush_c', 'bush_d', 'grass_bush'], 2, 1.0, 1.3),
            (14.8, 62.5, 22.2, 70, 'TREES', ['leafy_a', 'leafy_b'], 5, .7, .8),
            (3.2, 74, 10.6, 81.5, 'POND', [], 9, 1, 1),
            (14.8, 74, 22.2, 81.5, 'FUNGI', ['mushrooms', 'nat_mushroom'], 4, 1.4, 2.2),
            (3.2, 83.5, 10.6, 92, 'ROCK AND LOG', ['rock_mossy', 'rock_mid', 'rock_small', 'log', 'stump'], 6, .7, 1.0),
            (14.8, 83.5, 22.2, 92, 'CAVE GARDEN', ['res_crystal_s', 'res_crystal_m', 'cave_crystal_bed_blue', 'res_rock_low'], 7, .8, 1.0)]
    for bx1, by1, bx2, by2, title, names, kind, lo, hi in beds:
        for a in ((bx1, by1, bx2, by1 + .3), (bx1, by2 - .3, bx2, by2), (bx1, by1, bx1 + .3, by2), (bx2 - .3, by1, bx2, by2)):
            s.box(*a, 0, .55, 'basalt')
            s.box(a[0], a[1], a[2], a[3], .55, .6, 'brass', solid=0)
        inner = (bx1 + .3, by1 + .3, bx2 - .3, by2 - .3)
        if title == 'POND':
            s.water(*inner, 0, .45)
            for px, py in ((5.4, 76.4), (7.2, 78.2), (8.8, 76.0)):
                s.box(px - .4, py - .4, px + .4, py + .4, 0, .5, 'basalt')
        else:
            s.box(*inner, 0, .4, 'rust')
            gap = {'TREES': 2.6, 'ROCK AND LOG': 1.9, 'CAVE GARDEN': 1.6, 'SHRUBS': 1.25, 'FERNS': 1.15}.get(title, .75)
            n = 0
            yy = by1 + .3 + gap / 2
            while yy < by2 - .3 - gap * .3:
                xx = bx1 + .3 + gap / 2
                while xx < bx2 - .3 - gap * .3:
                    name = names[n % len(names)]
                    s.model(name, xx + rng.uniform(-.12, .12), yy + rng.uniform(-.12, .12), .4, rng.uniform(lo, hi), solid=0)
                    xx += gap
                    n += 1
                yy += gap
        cy = by2 if by2 < 72 else by1
        s.sign((bx1 + bx2) / 2, cy + (.02 if by2 < 72 else -.02), .3, 2.2, .3, title, 'a bed of its own', 0 if by2 < 72 else PI)
        s.zone(bx1, by1, bx2, by2, 'GARDEN / %s' % title)
    for y in (56, 66, 78, 88):
        s.light(mid, y, 5.4, .6, 9, 5200)
    s.sign(23.0, 66.5, 3.0, 4.0, .6, 'THE GLASSHOUSE', 'eight beds under glass', HALF)
    s.zone(x1, y1, x2, y2, 'THE GLASSHOUSE', 'THE GLASSHOUSE')
