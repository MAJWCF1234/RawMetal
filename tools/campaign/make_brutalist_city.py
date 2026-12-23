"""Writes custom maps/Brutalist City.rmc: a brutalist megacity in the Dark Below, seen in the rain.

12 x 12 maps (288 m a side) of concrete slabs and towers up to 160 m in a deep blue haze: ribbed fins, floor
bands, perforated panel blocks, great pipes, lit slits and red beacons. A gulf 96 m wide runs down the middle,
crossed by one bridge 60 m up, where the player starts looking east. From the bridge:

  east   a tiled arch tunnel, turnstiles, the station hall under two great ceiling fans, a diner off its north
         side, and the canal hall with the round outfall mouth;
  south  a switchback stair down to the rail station hung on red girders 16 m under the bridge.

No sky: every map has the same haze (the tone distance fades into) and asks to be seen 600 m (MAP view). The
east edge is open with nothing past it (the edge check's fade).

docs/Systems/render-distance.md "Underground megastructures".   python tools/campaign/make_brutalist_city.py
"""
import math
import os
import random

N = 12                     # maps a side
GULF = range(4, 8)         # the columns of the gulf
BRIDGE_ROW = 6             # the bridge's row of maps
DECK = 60.0                # the bridge's walking height
LOW = 44.0                 # the rail station's walking height
HAZE = (0.08, 0.14, 0.29, 0.013)
# Beyond 48 m the engine shows each lamp as a small cube, white from 4000 K up and warm under it: every
# outdoor lamp stays under it, the cold ones coloured by their gel.
AIR = 3990
INSIDE = (0.10, 0.065, 0.035, 0.02)
VIEW = 320
OUT = os.path.join(os.path.dirname(__file__), '..', '..', 'custom maps', 'Brutalist City.rmc')

# Structure materials (the guide's surface table).
STEEL, FINISH, RUST, CONCRETE, GRATE, DARK, BRICK, TREAD, TIMBER, HAZARD, YELLOW = 2, 3, 4, 5, 7, 8, 10, 11, 12, 13, 14
RUBBER, COPPER, PALE, GLOW, ROCK, TILE, LAB, RIDGED, GROWTH = 18, 19, 20, 25, 26, 27, 28, 29, 34
FORM, BOARD, CAST, WEATHER, STAIN, RIBBED, RUSTED, ASPHALT, FLOORTILE, MESH = 40, 41, 42, 43, 44, 45, 47, 49, 50, 52
ORANGE, CARMINE = 60, 59
# Models (the guide's model list and src/assets/library/catalog.json: slot, width, depth, height).
CABINET, FAN_BOX = 13, 20
BENCH, CAGE_LAMP, STRIP, BULKHEAD, RAIL, TRAIN = 587, 476, 531, 555, 260, 329
PIPE_ARCH, RISER, AIR_UNIT, VENT_UNIT, VENT_GRILLE = 100, 452, 474, 475, 300
CABLES, TANK, SHADE, STOOL, TABLE, COUNTER, WIN_WALL = 467, 462, 323, 510, 509, 516, 432


def g(v):
    return ('%.3f' % v).rstrip('0').rstrip('.') or '0'


class City:
    def __init__(self):
        self.rec = [[] for _ in range(N * N)]

    def at(self, x, y):
        col, row = min(N - 1, max(0, int(x // 24))), min(N - 1, max(0, int(y // 24)))
        return row * N + col, x - col * 24, y - row * 24

    def box(self, x1, y1, x2, y2, b, t, mat=CONCRETE, solid=1, shape=None, facing=0):
        """A STRUCT in world metres, cut at map edges."""
        x1, x2, y1, y2 = max(0, x1), min(N * 24, x2), max(0, y1), min(N * 24, y2)
        if x2 - x1 < .03 or y2 - y1 < .03 or t - b < .02:
            return
        for row in range(int(y1 // 24), int((y2 - 1e-4) // 24) + 1):
            for col in range(int(x1 // 24), int((x2 - 1e-4) // 24) + 1):
                ax1, ax2 = max(x1, col * 24) - col * 24, min(x2, col * 24 + 24) - col * 24
                ay1, ay2 = max(y1, row * 24) - row * 24, min(y2, row * 24 + 24) - row * 24
                if ax2 - ax1 < .03 or ay2 - ay1 < .03:
                    continue
                m = row * N + col
                tail = '' if shape is None else '|%d|%d' % (shape, facing)
                self.rec[m].append('STRUCT|%d|%s|%s|%s|%s|%s|%s|0|%d|%d%s' % (
                    m, g(ax1), g(ay1), g(ax2), g(ay2), g(b), g(t), mat, solid, tail))

    def prim(self, kind, x, y, z, w, d, h, facing, mat, solid=1, extra=''):
        m, lx, ly = self.at(x, y)
        self.rec[m].append('PRIM|%d|%s|%s|%s|%s|%s|%s|%s|%d|%d|%d%s' % (m, kind, g(lx), g(ly), g(z), g(w), g(d), g(h), facing, mat, solid, extra))

    def pipe(self, a, b, radius, mat=2):
        """A pipe from a=(x,y,z) to b, cut at map edges."""
        cuts = {0.0, 1.0}
        for axis in (0, 1):
            lo, hi = sorted((a[axis], b[axis]))
            for k in range(int(lo // 24) + 1, int(hi // 24) + 1):
                if lo < k * 24 < hi:
                    cuts.add((k * 24 - a[axis]) / (b[axis] - a[axis]))
        cuts = sorted(cuts)
        for s, e in zip(cuts, cuts[1:]):
            p = [a[i] + (b[i] - a[i]) * s for i in range(3)]
            q = [a[i] + (b[i] - a[i]) * e for i in range(3)]
            m, _, _ = self.at((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
            ox, oy = (m % N) * 24, (m // N) * 24
            self.rec[m].append('PIPE|%d|%s|%s|%s|%s|%s|%s|%s|%d' % (m, g(p[0] - ox), g(p[1] - oy), g(q[0] - ox), g(q[1] - oy), g(p[2]), g(radius), g(q[2]), mat))

    def model(self, slot, x, y, z, w, d, h, yaw=0.0, solid=0, **named):
        m, lx, ly = self.at(x, y)
        tail = ''.join('|%s=%s' % kv for kv in named.items())
        self.rec[m].append('FIXTURE|%d|%d|%s|%s|%s|%s|%s|%s|%s|%d%s' % (m, slot, g(lx), g(ly), g(z), g(w), g(d), g(h), g(yaw), solid, tail))

    def lamp(self, x, y, z, rng, kelvin=3400, power=1.0, mount=0, yaw=0.0, gel=None, shadows=0, flicker=0):
        m, lx, ly = self.at(x, y)
        rng = min(rng, 24)
        f = ['LIGHT', str(m), g(lx), g(ly), g(z), str(mount), g(yaw), g(power), g(rng), str(kelvin), '', '', '', '', '', '', '', g(flicker) if flicker else '']
        # A lamp in the air or behind its own drawn fitting: the engine's ceiling panel is shrunk away.
        f += [str(CAGE_LAMP), '.002', '.002', '.002']
        f += [g(c) for c in gel] if gel else ['', '', '']
        f.append(str(shadows))
        self.rec[m].append('|'.join(f))

    def beacon(self, x, y, z, glow=True):
        """A red warning lamp: a hot little body and the red it throws on what is near."""
        self.model(CAGE_LAMP, x, y, z, .38, .46, .42, 0, 0, tint='1,0.06,0.03', emissive=8)
        if glow:
            self.lamp(x, y, z - .15, 5, 1800, 1.1, gel=(1, .05, .03))

    def window(self, x1, y1, x2, y2, z, h, warm):
        """A lit slit: a glowing sliver just proud of a face."""
        self.box(x1, y1, x2, y2, z, z + h, GLOW if warm else 66, 0)


def face(c, rnd, axis, at, out, a, b, low, high, rich):
    """Dresses one tower face. axis 0: the face is the plane x=at, running y a..b; axis 1: y=at, running x a..b.
    out is the way it looks (+1/-1). rich faces (seen from the bridge) get everything."""
    def box(u1, u2, near, far, z1, z2, mat, solid=0, shape=None, facing=0):
        n1, n2 = sorted((at + out * near, at + out * far))
        if axis == 0:
            c.box(n1, u1, n2, u2, z1, z2, mat, solid, shape, facing)
        else:
            c.box(u1, n1, u2, n2, z1, z2, mat, solid, shape, facing)

    def pt(u, n, z):
        return (at + out * n, u, z) if axis == 0 else (u, at + out * n, z)

    width = b - a
    # Floor bands.
    z = low + rnd.uniform(5, 11)
    while z < (high - 2 if rich else low):
        box(a - .25, b + .25, 0, rnd.choice([.25, .4, .6]), z, z + rnd.uniform(.35, .9), rnd.choice([CAST, FINISH, STAIN]))
        z += rnd.uniform(7, 13)
    # Ribbed fins up the face.
    u = a + .6
    step = rnd.uniform(2.8, 4.2)
    f1, f2 = low + rnd.uniform(0, 20), high - rnd.uniform(0, 12)
    while rich and u < b - .8:
        if f2 - f1 > 6:
            box(u, u + rnd.uniform(.22, .4), 0, .32, f1, f2, rnd.choice([FORM, PALE, FINISH]))
        u += step
    # Perforated blocks and slabs hung off the face.
    for _ in range(rnd.randint(2, 3) if rich else rnd.randint(0, 1)):
        w = min(width - .6, rnd.uniform(2, 5.5))
        if w < 1:
            continue
        u = rnd.uniform(a + .3, b - w - .3)
        h = rnd.uniform(5, 18)
        z = rnd.uniform(max(low, 8), max(low + 9, high - h - 2))
        deep = rnd.uniform(.6, 1.7)
        mat = rnd.choice([GRATE, GRATE, RIBBED, TREAD, RIDGED, CAST])
        box(u, u + w, .02, deep, z, z + h, mat)
        box(u - .15, u + w + .15, 0, deep + .15, z + h, z + h + .4, DARK)
        box(u - .15, u + w + .15, 0, deep + .15, z - .4, z, DARK)
        if rich and rnd.random() < .5:   # a slanted brace under it
            for k in (u + .2, u + w - .45):
                box(k, k + .25, 0, deep, z - 2.4, z - .4, DARK, 0, 5, (1 if out > 0 else 3) if axis == 0 else (0 if out > 0 else 2))
    # Great pipes: risers with their elbows turned back into the wall.
    for _ in range(rnd.randint(1, 3) if rich else (1 if rnd.random() < .4 else 0)):
        u = rnd.uniform(a + 1, b - 1)
        r = rnd.uniform(.3, .85) if rich else rnd.uniform(.4, .9)
        z1 = rnd.uniform(max(low, 4), max(low + 5, high - 30))
        z2 = min(high - 1, z1 + rnd.uniform(14, 50))
        off = r + rnd.uniform(.55, 1.5)
        mat = rnd.choice([2, 2, 4, 0])
        c.pipe(pt(u, off, z1), pt(u, off, z2), r, mat)
        c.pipe(pt(u, 0, z2), pt(u, off + r * .5, z2), r * 1.04, mat)
        c.pipe(pt(u, 0, z1), pt(u, off + r * .5, z1), r * 1.04, mat)
        zz = z1 + 2.5
        while rich and zz < z2 - 1:
            box(u - r - .12, u + r + .12, off - r - .12, off + r + .12, zz, zz + .28, DARK)
            zz += rnd.uniform(10, 16)
        if rich and rnd.random() < .6:
            u2 = u + r * 2 + .25
            if u2 < b - .5:
                c.pipe(pt(u2, .45, z1 - 6), pt(u2, .45, z2 + 6), .16, 2)
                c.pipe(pt(u2 + .45, .4, z1 - 4), pt(u2 + .45, .4, z2 + 3), .1, 2)
    # Lit slits, a few and small.
    for _ in range(rnd.randint(1, 3) if rich else (1 if rnd.random() < .35 else 0)):
        u = rnd.uniform(a + .5, b - 2.5)
        z = rnd.uniform(max(low, 6), high - 4)
        for k in range(rnd.randint(2, 5)):
            if u + k * .55 + .22 < b:
                box(u + k * .55, u + k * .55 + .16, .33, .37, z, z + .34, GLOW)
    # Red beacons, in pairs.
    if rnd.random() < (.75 if rich else .2):
        u = rnd.uniform(a + .6, b - 2)
        z = rnd.uniform(max(low, 30), min(high - 1, 100))
        for k in range(rnd.choice([1, 2, 2, 3])):
            p = pt(u + k * 1.1, .8, z)
            c.beacon(p[0], p[1], p[2], glow=rich and k == 0)
    # The blue of the air on the face: a cold lamp hung well off it.
    if rich and width > 4:
        z = low + rnd.uniform(14, 30)
        while z < min(high, 115):
            u = rnd.uniform(a + 1, b - 1)
            p = pt(u, 2.2, z)
            # Its housing, on an arm: the lamp sits inside it, so far off no bare pane hangs in the air.
            box(u - .55, u + .55, 1.65, 2.75, z - .55, z + .55, GRATE)
            box(u - .1, u + .1, 0, 1.65, z - .1, z + .1, DARK)
            c.lamp(p[0], p[1], p[2], 20, AIR, rnd.uniform(2.4, 3.2), gel=(.2, .44, 1))
            z += rnd.uniform(28, 44)


def towers(c, rnd, keep_out):
    for row in range(N):
        for col in range(N):
            if col in GULF:
                continue
            ox, oy = col * 24, row * 24
            near = col in (3, 8) or (col in (2, 9) and 3 <= row <= 9)
            for _ in range(rnd.randint(2, 4)):
                w, d = rnd.uniform(5, 11), rnd.uniform(5, 11)
                x, y = rnd.uniform(.5, 23.5 - w), rnd.uniform(.5, 23.5 - d)
                h = rnd.choice([rnd.uniform(30, 70), rnd.uniform(70, 120), rnd.uniform(110, 170)])
                if col == 3:
                    x = 23.2 - w - rnd.uniform(0, 2.5)
                    h = rnd.uniform(85, 170)
                if col == 8:
                    x = rnd.uniform(.4, 2.5)
                    h = rnd.uniform(85, 170)
                wx, wy = ox + x, oy + y
                if any(wx < kx2 + 2 and wx + w > kx1 - 2 and wy < ky2 + 2 and wy + d > ky1 - 2 for kx1, ky1, kx2, ky2 in keep_out):
                    continue
                c.box(wx, wy, wx + w, wy + d, 0, h, rnd.choice([CONCRETE, CAST, BOARD, STAIN]))
                crown = rnd.uniform(1, 4)
                c.box(wx + 1, wy + 1, wx + w - 1, wy + d - 1, h, h + crown, DARK)
                if rnd.random() < .3:
                    c.pipe((wx + w / 2, wy + d / 2, h + crown), (wx + w / 2, wy + d / 2, h + crown + rnd.uniform(4, 12)), .09, 2)
                    c.beacon(wx + w / 2, wy + d / 2 - .25, h + crown + 3, glow=False)
                if rnd.random() < .5:   # a cantilever
                    z = rnd.uniform(h * .4, h * .75)
                    ex = rnd.uniform(1, 3)
                    t = z + rnd.uniform(6, 14)
                    c.box(wx - ex, wy - ex, wx + w + ex, wy + d + ex, z, t, rnd.choice([GRATE, CAST, RIBBED]))
                    c.box(wx - ex - .3, wy - ex - .3, wx + w + ex + .3, wy + d + ex + .3, t, t + .6, DARK)
                    c.box(wx - ex - .3, wy - ex - .3, wx + w + ex + .3, wy + d + ex + .3, z - .6, z, DARK)
                if near:
                    # The face toward the gulf is the rich one; the ends get less, and only where a walk sees them.
                    inner = col in (3, 8)
                    if col <= 3:
                        face(c, rnd, 0, wx + w, 1, wy, wy + d, 8, h, inner and 3 <= row <= 9)
                    else:
                        face(c, rnd, 0, wx, -1, wy, wy + d, 8, h, inner and 3 <= row <= 9)
                    if inner and 4 <= row <= 8:
                        if row >= BRIDGE_ROW:
                            face(c, rnd, 1, wy, -1, wx, wx + w, 8, h, row <= BRIDGE_ROW + 1)
                        if row <= BRIDGE_ROW:
                            face(c, rnd, 1, wy + d, 1, wx, wx + w, 8, h, row >= BRIDGE_ROW - 1)
                elif col in (1, 10) or rnd.random() < .25:
                    face(c, rnd, 0, wx if col > 5 else wx + w, -1 if col > 5 else 1, wy, wy + d, 8, h, False)
            for _ in range(rnd.randint(1, 3)):   # scrap at the foot
                x, y = ox + rnd.uniform(1, 20), oy + rnd.uniform(1, 20)
                c.box(x, y, x + rnd.uniform(1.5, 4), y + rnd.uniform(1.5, 4), 0, rnd.uniform(1, 5), RUSTED)
            if rnd.random() < .3:                # a sky bridge
                z = rnd.uniform(20, 130)
                if keep_out and col >= 8 and 4 <= row <= 8:
                    z = rnd.uniform(96, 130)
                if rnd.random() < .5:
                    a = (ox, oy + 10.5, ox + 24, oy + 13.5)
                else:
                    a = (ox + 10.5, oy, ox + 13.5, oy + 24)
                c.box(*a, z, z + 2.5, RIDGED)
                c.box(a[0], a[1], a[2], a[3], z - .35, z, DARK)


def bridge(c, rnd):
    y = BRIDGE_ROW * 24 + 12
    x1, x2 = 3 * 24 + 14, 8 * 24
    c.box(x1, y - 2, x2, y + 2, DECK - .35, DECK, ASPHALT)
    c.box(x1, y - 1.7, x2, y + 1.7, DECK - 1.2, DECK - .35, DARK)
    gap = (6 * 24 + 2, 6 * 24 + 4)           # where the stair goes down, in the south parapet
    for side in (-1, 1):
        spans = [(x1, x2)] if side < 0 else [(x1, gap[0]), (gap[1], x2)]
        for a, b in spans:
            c.box(a, y + side * 2.2 - .2, b, y + side * 2.2 + .2, DECK - .5, DECK + .42, CAST)
            c.box(a, y + side * 2.2 - .05, b, y + side * 2.2 + .05, DECK + 1.02, DECK + 1.1, DARK)
            c.pipe((a, y + side * 2.55, DECK - .9), (b, y + side * 2.55, DECK - .9), .28, 4)
        x = x1 + 1
        while x < x2:
            if not (side > 0 and gap[0] - .3 < x < gap[1] + .3):
                c.box(x - .08, y + side * 2.2 - .08, x + .08, y + side * 2.2 + .08, DECK + .42, DECK + 1.02, DARK)
            x += 2
    x = x1 + 5
    k = 0
    while x < x2 - 3:
        side = -1 if k % 2 else 1
        if not (side > 0 and gap[0] - 1 < x < gap[1] + 1):
            c.pipe((x, y + side * 2.2, DECK + .4), (x, y + side * 2.2, DECK + 3.1), .07, 2)
            c.pipe((x, y + side * 2.2, DECK + 3.1), (x, y + side * 1.6, DECK + 3.1), .05, 2)
            c.model(CAGE_LAMP, x, y + side * 1.55, DECK + 2.85, .24, .3, .28, 0, 0, tint='1,0.62,0.3', emissive=6)
            c.lamp(x, y + side * 1.55, DECK + 2.8, 9, 2200, 1.25, shadows=1 if k % 2 == 0 else 0)
        c.beacon(x + 4, y - 2.6, DECK - .5, glow=k % 3 == 0)
        c.beacon(x + 4, y + 2.6, DECK - .5, glow=k % 3 == 1)
        x += 11
        k += 1
    for px in (4 * 24 + 12, 5 * 24 + 18, 7 * 24 + 6):
        c.box(px - 1.2, y - 1.2, px + 1.2, y + 1.2, 0, DECK - 1.2, CAST)
        c.box(px - 1.8, y - 1.9, px + 1.8, y + 1.9, DECK - 3, DECK - 1.2, DARK)
        for s in (-1, 1):
            c.pipe((px + s * 1.5, y + 1.55, 4), (px + s * 1.5, y + 1.55, DECK - 3), .32, 2)
        c.beacon(px - 1.35, y, DECK - 8)
        c.beacon(px - 1.35, y, 30)
    # Cables sagging across the gulf.
    for _ in range(10):
        yy = rnd.uniform(80, 220)
        if abs(yy - y) < 5:
            continue
        z = rnd.uniform(66, 120)
        a, b = 4 * 24, 8 * 24
        pts = [(a + (b - a) * i / 8, yy, z - math.sin(math.pi * i / 8) * rnd.uniform(4, 9)) for i in range(9)]
        for p, q in zip(pts, pts[1:]):
            c.pipe(p, q, .05, 2)
    # What burns far below: the pit's dim red on the pier feet.
    for px in (4 * 24 + 12, 7 * 24 + 6):
        c.lamp(px, y - 5, 14, 24, 1500, 2.0, gel=(1, .22, .08))


def stair_down(c):
    """Four flights, switching back, from the bridge to the station 16 m under it."""
    y = BRIDGE_ROW * 24 + 14.4
    x = 6 * 24 + 2
    top = DECK
    c.box(x, y - .4, x + 2, y + 4, top - .3, top, TREAD)                     # the head landing, level with the bridge
    for k in range(4):
        row = k % 2                                                          # 0: the near lane, 1: the far one
        ly = y + row * 2
        z = top - k * 4
        c_x1, c_x2 = x + 2, x + 10
        m, lx1, ly1 = c.at(c_x1, ly + .05)
        up = 0 if row == 0 else 1                                            # lane 0 falls toward +x, lane 1 toward -x
        c.rec[m].append('STAIR|%d|%s|%s|%s|%s|%s|%s|22|0|%d|1|0.16|1' % (
            m, g(lx1), g(ly1), g(lx1 + 8), g(ly1 + 1.9), g(z - 4), g(z), up))
        end = x + 10 if row == 0 else x
        c.box(end, y, end + 2, y + 4 if k < 3 else y + 4, z - 4.3, z - 4, TREAD)
        c.lamp(end + 1, ly + 1, z - 1.4, 8, 2300, .9)
        c.beacon(end + 1, y + 4.2, z - 2.6, glow=False)
        for px in (x + .1, x + 11.9):
            c.pipe((px, y + 4.1, z - 4.3), (px, y + 4.1, z), .08, 2)
    for z in (DECK, DECK - 8):
        c.box(x - .12, y, x, y + 4, z, z + 1.05, DARK)
        c.box(x + 12, y, x + 12.12, y + 4, z - 4, z - 2.95, DARK)


def station(c, rnd):
    """The rail station hung on red girders across the gulf."""
    y0 = (BRIDGE_ROW + 1) * 24                     # 168
    x1, x2 = 4 * 24 - 8, 8 * 24 + 8
    c.box(6 * 24 + 1, BRIDGE_ROW * 24 + 18.4, 6 * 24 + 5, y0 + 1, LOW - .35, LOW, TREAD)    # from the stair's foot
    c.box(x1, y0 + 1, x2, y0 + 15, LOW - .5, LOW, CAST)
    c.box(x1, y0 + 15, x2, y0 + 23, LOW - .5, LOW, ASPHALT)
    for ty in (y0 + 2.6, y0 + 6.2):                # two tracks
        x = x1 + 4
        while x < x2 - 3:
            c.model(RAIL, x, ty, LOW + .01, 1.8, 8.28, .13, math.pi / 2, 0)
            x += 8.28
    for tx, ty in ((x1 + 22, y0 + 2.6), (x1 + 47, y0 + 2.6), (x2 - 30, y0 + 6.2)):
        c.model(TRAIN, tx, ty, LOW + .15, 2.9, 20, 3.4, math.pi / 2, 1)
    # Platform and its canopy.
    c.box(x1 + 6, y0 + 8.4, x2 - 6, y0 + 13.4, LOW, LOW + .18, CAST)
    c.box(x1 + 8, y0 + 8.2, x2 - 8, y0 + 13.6, LOW + 4.1, LOW + 4.35, RIDGED, 0)
    c.box(x1 + 8, y0 + 8.1, x2 - 8, y0 + 8.25, LOW + 3.8, LOW + 4.15, 36, 0)
    x = x1 + 10
    k = 0
    while x < x2 - 9:
        c.box(x - .1, y0 + 12.8, x + .1, y0 + 13, LOW + .18, LOW + 4.1, DARK)
        c.model(STRIP, x + 2, y0 + 9.4, LOW + 3.96, .2, 1.4, .12, math.pi / 2, 0, tint='1,0.8,0.5', emissive=5)
        if k % 2 == 0:
            c.lamp(x + 2, y0 + 10, LOW + 3.7, 9, 2600, 1.3, gel=None if k % 4 == 0 else (.5, 1, .85))
        if k % 3 == 1:
            c.model(BENCH, x + 2, y0 + 12, LOW + .18, .4, 2, .76, math.pi / 2, 1)
        x += 4.6
        k += 1
    # Deck edges: red lamps in a row, and a rail.
    for ey in (y0 + .75, y0 + 23.2):
        x = x1 + 2
        k = 0
        while x < x2:
            if not (ey < y0 + 2 and 6 * 24 < x < 6 * 24 + 6):
                c.beacon(x, ey, LOW - .3, glow=k % 4 == 0)
            x += 4.2
            k += 1
        for a, b in ([(x1, 6 * 24 + 1), (6 * 24 + 5, x2)] if ey < y0 + 2 else [(x1, x2)]):
            ry = y0 + 1.05 if ey < y0 + 2 else y0 + 22.9
            c.box(a, ry, b, ry + .1, LOW + 1, LOW + 1.09, RUSTED)
            xx = a
            while xx < b:
                c.box(xx, ry, xx + .08, ry + .1, LOW, LOW + 1, RUSTED)
                xx += 2.4
    # The block of rooms behind the platform, its windows warm.
    bx = x1 + 30
    for w, h in ((22, 11), (16, 14), (24, 9)):
        c.box(bx, y0 + 17, bx + w, y0 + 22.6, LOW, LOW + h, BRICK)
        c.box(bx - .2, y0 + 16.8, bx + w + .2, y0 + 22.8, LOW + h, LOW + h + .5, DARK)
        z = LOW + 1.2
        while z < LOW + h - 1.6:
            xx = bx + .8
            while xx < bx + w - 1.2:
                if rnd.random() < .5:
                    c.window(xx, y0 + 16.93, xx + .8, y0 + 16.99, z, 1.2, True)
                else:
                    c.box(xx, y0 + 16.93, xx + .8, y0 + 16.99, z, z + 1.2, DARK, 0)
                c.box(xx - .1, y0 + 16.8, xx + .9, y0 + 17, z - .15, z, CAST, 0)
                xx += 1.9
            z += 2.6
        c.lamp(bx + w / 2, y0 + 15.4, LOW + 3.4, 11, 2400, 1.3)
        bx += w + 3.5
    # Girders under: two red trusses and the pylons that hold them.
    for gy in (y0 + 3, y0 + 20):
        c.box(x1, gy - .35, x2, gy + .35, LOW - 1.2, LOW - .5, RUSTED, 0)
        c.box(x1, gy - .35, x2, gy + .35, LOW - 6, LOW - 5.4, RUSTED, 0)
        x = x1
        k = 0
        while x < x2 - 4:
            c.pipe((x, gy, LOW - 5.6 if k % 2 else LOW - .9), (x + 4.5, gy, LOW - .9 if k % 2 else LOW - 5.6), .2, 4)
            c.pipe((x, gy, LOW - 5.6), (x, gy, LOW - .9), .16, 4)
            x += 4.5
            k += 1
        for lx in range(x1 + 12, x2, 24):
            c.lamp(lx, gy - 3, LOW - 3, 13, 1800, 1.2, gel=(1, .12, .06))
    for px in (x1 + 18, x1 + 58, x1 + 90):
        c.box(px - 1.4, y0 + 10, px + 1.4, y0 + 13, 0, LOW - 6, RUSTED)
        for gy in (y0 + 3, y0 + 20):
            c.pipe((px, y0 + 11.5, LOW - 18), (px, gy, LOW - 6), .45, 4)
        c.beacon(px - 1.6, y0 + 11.5, LOW - 14)
    # A lattice crane arm off the station's east end.
    for z in (LOW + 9, LOW + 12):
        c.pipe((x1 + 4, y0 + 20, z), (x1 + 70, y0 + 20, z + 4), .18, 4)
    x = x1 + 4
    k = 0
    while x < x1 + 68:
        z = LOW + 9 + (x - x1 - 4) / 66 * 4
        c.pipe((x, y0 + 20, z + (0 if k % 2 else 3)), (x + 3.3, y0 + 20, z + .2 + (3 if k % 2 else 0)), .1, 4)
        x += 3.3
        k += 1


def interiors(c, rnd):
    y = BRIDGE_ROW * 24 + 12      # 156
    f = DECK
    # The mass the rooms are cut into: under them, over them and beside the tunnel.
    c.box(192, 132, 282, 180, 0, f - 5.2, CAST)
    c.box(193, 135, 215, 151.2, f - 5.2, f + 16, BOARD)
    c.box(193, 160.8, 215, 177, f - 5.2, f + 16, BOARD)
    c.box(192, 151.2, 216, 160.8, f - 5.2, f - .4, CAST)
    c.box(192.4, 151.2, 216, 160.8, f + 6.2, f + 16, CAST)
    for a, b, h in ((196, 214, 74), (222, 244, 52), (250, 276, 66)):
        c.box(a, 138, b, 174, f + 17, f + 17 + h, rnd.choice([CAST, STAIN]))
        face(c, rnd, 0, a, -1, 138, 174, f + 18, f + 17 + h, True)
    face(c, rnd, 0, 192, -1, 134, 150, 8, f + 16, True)
    face(c, rnd, 0, 192, -1, 162, 178, 8, f + 16, True)
    face(c, rnd, 0, 192, -1, 150, 162, 8, f - 7, True)

    # --- The tiled arch tunnel. ---
    c.box(192, 151.2, 216, 160.8, f - .4, f, FLOORTILE)
    low_z = 0.0
    for k in range(9):                                    # the arch, in tiled courses stepping in on a curve
        z = 5.15 * (k + 1) / 9
        half = 4.4 * math.sqrt(max(0, 1 - (low_z / 5.9) ** 2))
        for s in (-1, 1):
            c.box(192.4, y + s * half - (0 if s > 0 else .6), 215.6, y + s * half + (.6 if s > 0 else 0), f + low_z, f + z, TILE)
        low_z = z
    for x in (192.6, 198.5, 204.5, 210.5, 215.2):          # the iron hoops
        pts = [(x, y - 4.32 * math.cos(math.pi * k / 16), f + 5.75 * math.sin(math.pi * k / 16)) for k in range(17)]
        for p, q in zip(pts, pts[1:]):
            if min(p[2], q[2]) < f + 5.0:
                c.pipe(p, q, .13, 2)
    c.box(192.4, y - 2.2, 215.6, y + 2.2, f + 5.1, f + 6.2, DARK)
    for dy, r in ((-.55, .2), (-.05, .24), (.5, .2)):
        c.pipe((192.4, y + dy, f + 4.82), (215.6, y + dy, f + 4.82), r, 2)
    c.pipe((192.4, y + 1.25, f + 5), (215.6, y + 1.25, f + 5), .06, 2)
    for s in (-1, 1):
        c.pipe((193, y + s * 4.15, f + .45), (214, y + s * 4.15, f + .45), .17, 2)
    for x in (195.5, 201.5, 207.5, 213.5):
        for s in (-1, 1):
            c.model(STRIP, x, y + s * 3.55, f + 2.75, .12, 1.0, .1, math.pi / 2, 0, tint='1,0.82,0.55', emissive=6)
            c.lamp(x, y + s * 3.0, f + 2.75, 6.5, 2300, 1.05)
    c.model(VENT_GRILLE, 198.5, y - 3.2, f + 3.7, 1.2, .08, .6, 0, 0)
    c.model(VENT_GRILLE, 204.5, y + 3.2, f + 3.7, 1.2, .08, .6, math.pi, 0)
    # The portal on the bridge end.
    for s in (-1, 1):
        c.box(191.4, y + s * 4.4 - (.9 if s < 0 else 0), 192.4, y + s * 4.4 + (.9 if s > 0 else 0), f - 1, f + 6.2, DARK)
    c.box(191.2, y - 5.4, 192.4, y + 5.4, f + 6.2, f + 7.4, DARK)
    c.beacon(191, y - 4.8, f + 5.4)
    c.beacon(191, y + 4.8, f + 5.4)
    c.lamp(190.4, y, f + 5.6, 11, 2700, 1.2)

    # --- The station hall. ---
    hx1, hx2, hy1, hy2 = 216, 240, 147, 165
    c.box(hx1, hy1, hx2, hy2, f - .4, f, FLOORTILE)
    c.box(hx1, hy1, hx2, hy2, f + 7, f + 8, STAIN)
    c.box(hx1 - .4, hy1 - .4, hx1, y - 4.4, f, f + 7, CAST)
    c.box(hx1 - .4, y + 4.4, hx1, hy2 + .4, f, f + 7, CAST)
    c.box(hx1 - .4, y - 4.4, hx1, y + 4.4, f + 5.1, f + 7, CAST)
    c.box(hx1 - .4, hy2, hx2 + .4, hy2 + .6, f, f + 7, CAST)                     # south
    c.box(hx1 - .4, hy1 - .6, 224, hy1, f, f + 7, CAST)                          # north, with the diner's front
    c.box(232, hy1 - .6, hx2 + .4, hy1, f, f + 7, CAST)
    c.box(224, hy1 - .6, 232, hy1, f + 3.9, f + 7, DARK)
    c.box(hx2, hy1, hx2 + .5, y - 3.4, f, f + 7, CAST)                           # east, the way to the canal
    c.box(hx2, y + 3.4, hx2 + .5, hy2, f, f + 7, CAST)
    c.box(hx2, y - 3.4, hx2 + .5, y + 3.4, f + 4.9, f + 7, CAST)
    for k, (half, a, b) in enumerate(((3.1, 3.7, 4.3), (2.6, 4.3, 4.9))):
        for s in (-1, 1):
            c.box(hx2, y + (half if s > 0 else -3.4), hx2 + .5, y + (3.4 if s > 0 else -half), f + a, f + b, CAST)
    for x in (217.2, 223, 233, 238.8):                                           # ribs on the long walls
        for wy in (hy1 + .15, hy2 - .15):
            c.box(x - .16, wy - .15, x + .16, wy + .15, f, f + 7, DARK, 0)
    for z in (2.9, 5.2):
        c.pipe((hx1, hy2 - .3, f + z), (hx2, hy2 - .3, f + z), .09, 2)
    c.pipe((hx1, hy2 - .55, f + 6.4), (hx2, hy2 - .55, f + 6.4), .32, 2)
    c.pipe((hx1, hy2 - 1.35, f + 6.55), (hx2, hy2 - 1.35, f + 6.55), .22, 4)
    c.pipe((hx1, hy1 + .5, f + 6.45), (hx2, hy1 + .5, f + 6.45), .28, 2)
    # Two great ceiling fans.
    for cx, cy, R in ((228, y, 4.1), (237.2, y - 5.4, 2.5)):
        z = f + 5.35
        n = 20
        ring = lambda r, zz, i: (cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n), zz)
        for i in range(n):
            c.pipe(ring(R, z, i), ring(R, z, i + 1), .2, 2)
            c.pipe(ring(R + .12, z + .55, i), ring(R + .12, z + .55, i + 1), .26, 0)
            c.pipe(ring(R * .62, z - .06, i), ring(R * .62, z - .06, i + 1), .025, 2)
            c.pipe(ring(R * .32, z - .08, i), ring(R * .32, z - .08, i + 1), .025, 2)
        for i in range(0, n, 2):
            c.pipe((cx, cy, z - .1), ring(R, z, i), .025, 2)
        for i in range(6):
            a = 2 * math.pi * i / 6 + .2
            for k in range(3):                                                   # a broad blade, three laths
                b = a + k * .09
                c.pipe((cx + .5 * math.cos(b), cy + .5 * math.sin(b), z + .42 + k * .07),
                       (cx + (R - .35) * math.cos(b + .1), cy + (R - .35) * math.sin(b + .1), z + .3 + k * .13), .09, 2)
        c.pipe((cx, cy, z - .25), (cx, cy, z + 1.65), .42, 2)
        c.pipe((cx, cy, f + .0), (cx, cy, z), .11, 2)
        for i in range(0, n, 5):
            c.pipe(ring(R, z + .5, i), ring(R + .9, f + 7, i), .07, 0)
        c.lamp(cx + 1.6, cy + 1.2, f + 6.7, 10, 2500, 1.3)
        c.lamp(cx - 1.8, cy - 1.4, f + 4.6, 8, 2300, .8)
    # Ceiling light bars.
    for lx, ly in ((220.5, y + 4.6), (220.5, y - 4.6), (235, y + 5)):
        for k in range(3):
            c.model(STRIP, lx, ly + k * .3, f + 6.86, .16, 1.6, .12, math.pi / 2, 0, tint='1,0.9,0.7', emissive=8)
        c.lamp(lx, ly + .3, f + 6.4, 11, 2800, 1.9, shadows=1)
    # Vending machines and ticket machines along the south wall.
    for x, tint in ((218.4, '0.18,0.6,0.55'), (220.2, '0.85,0.45,0.12'), (222.4, '0.25,0.22,0.2'), (224.2, '0.25,0.22,0.2')):
        c.model(CABINET, x, hy2 - .75, f, 1.35, .85, 2.15, math.pi, 1, tint=tint)
        c.box(x - .46, hy2 - 1.21, x + .46, hy2 - 1.19, f + 1.25, f + 1.75 if tint.startswith('0.25') else f + 1.9, 35 if tint.startswith('0.25') else GLOW, 0)
        c.lamp(x, hy2 - 1.9, f + 1.7, 3.4, 4200, .55)
    # Benches back to back round the fan's post.
    for dx in (-2.2, -.75, .75, 2.2):
        for dy, yaw in ((-.55, math.pi), (.55, 0)):
            c.model(310, 228 + dx, y + 3.2 + dy, f, .75, .6, 1.15, yaw, 1, tint='0.35,0.33,0.32')
    c.model(TANK, 238.2, hy2 - 2.1, f, 2.2, 2.4, 2.0, 0, 1)
    # Turnstiles in front of the canal arch, and mesh to each side of them.
    for k in range(4):
        ty = y - 2.7 + k * 1.8
        c.box(236.4, ty - .22, 237.6, ty + .22, f, f + 1.15, DARK)
        c.box(236.34, ty - .06, 236.4, ty + .06, f + .86, f + .96, GLOW, 0)
        c.pipe((237, ty, f + 1.15), (237, ty, f + 2.25), .06, 2)
        if k < 3:
            c.pipe((237, ty, f + 2.25), (237, ty + 1.8, f + 2.25), .06, 2)
    for a, b in ((hy1, y - 3.4), (y + 3.4, hy2)):
        c.box(236.95, a, 237.05, b, f, f + 2.4, MESH)
    c.lamp(238.4, y, f + 3.3, 7, 1900, 1.2)

    # --- The diner, off the hall's north side. ---
    dx1, dx2, dy1, dy2 = 221, 235, 136, 146.4
    for i in range(14):
        for j in range(9):
            a, b = dx1 + i, dy1 + j * 1.3
            c.box(a, b, a + 1, min(b + 1.3, dy2 + .6), f - .4, f, RUBBER if (i + j) % 2 else 37)
    c.box(dx1, dy1, dx2, dy2, f + 4.6, f + 5.2, DARK)
    c.box(dx1 - .5, dy1 - .5, dx1, dy2, f, f + 5.2, LAB)
    c.box(dx2, dy1 - .5, dx2 + .5, dy2, f, f + 5.2, LAB)
    c.box(dx1, dy1 - .5, dx2, dy1, f, f + 5.2, LAB)
    c.box(dx1, 146.4, 224, 146.5, f, f + 5.2, LAB)
    c.box(232, 146.4, dx2, 146.5, f, f + 5.2, LAB)
    for s, px in ((1, dx1 + .35), (-1, dx2 - .35)):                              # the orange pipes
        c.pipe((px, 145.6, f), (px, 145.6, f + 4.25), .17, 4)
        c.pipe((px, 142.4, f), (px, 142.4, f + 4.25), .17, 4)
        c.box(px - .13, 142.3, px + .13, 145.7, f + 4.1, f + 4.35, YELLOW, 0)
        c.box(px - .12, 142.3, px + .12, 142.54, f, f + 4.2, YELLOW, 0)
        c.box(px - .12, 145.46, px + .12, 145.7, f, f + 4.2, YELLOW, 0)
        for z in (2.0, 3.2):
            for wy in (137.8, 140.4):
                for k in range(4):
                    c.box(px - s * .35, wy + k * .34, px - s * .33, wy + k * .34 + .17, f + z, f + z + .7, HAZARD, 0)
        c.model(CAGE_LAMP, px + s * .2, 139.6, f + 2.7, .24, .3, .28, 0, 0, tint='1,0.6,0.3', emissive=7)
        c.lamp(px + s * .6, 139.6, f + 2.7, 6, 1900, .95)
        for by in (139.6, 142.9):                                                # booths
            bx = px + s * 1.3
            c.model(TABLE, bx, by, f, 1.5, .95, .8, 0, 1)
            for d in (-.95, .95):
                c.box(bx - .85, by + d - .17, bx + .85, by + d + .17, f, f + 1.25, DARK)
                c.box(bx - .86, by + d - .18, bx - .7, by + d + .18, f + 1.16, f + 1.27, YELLOW, 0)
                c.box(bx + .7, by + d - .18, bx + .86, by + d + .18, f + 1.16, f + 1.27, YELLOW, 0)
    c.box(225, 137.7, 231.6, 138.5, f, f + 1.1, RUSTED)                          # the counter
    c.box(224.9, 137.6, 231.7, 138.6, f + 1.1, f + 1.18, PALE)
    for k in range(5):
        c.model(STOOL, 225.8 + k * 1.3, 139.3, f, .45, .45, .65, 0, 1)
    c.box(226, 136.02, 230, 136.08, f + 1.5, f + 3.1, DARK, 0)
    c.model(STRIP, 229.5, 142.5, f + 4.42, .2, 2.2, .14, math.pi / 2, 0, tint='1,0.86,0.6', emissive=8)
    c.lamp(229.5, 142.5, f + 4.0, 9, 2300, 1.15, shadows=1, flicker=.15)

    # --- The canal hall: a gallery over black water, and the round outfall mouth. ---
    kx1, kx2, ky1, ky2 = 240.5, 278, 144, 170
    bed, top = f - 5.2, f + 11
    c.box(kx1, ky1 - 1, kx2, ky1, bed, top, STAIN)
    c.box(kx1, ky2, kx2, ky2 + 1, bed, top, STAIN)
    c.box(kx2, ky1 - 1, kx2 + 1, ky2 + 1, bed, top, STAIN)
    c.box(kx1, ky1 - 1, kx2, ky2 + 1, top, top + 1, STAIN)
    c.box(kx1 - .5, ky1 - 1, kx1, 147, bed, top, CAST)
    c.box(kx1 - .5, 165, kx1, ky2 + 1, bed, top, CAST)
    c.box(kx1 - .5, 147, kx1, 165, f + 8, top, CAST)
    c.box(kx1 - .5, 147, kx1, 165, bed, f - .4, CAST)
    c.box(kx1, y - 4, 244, y + 4, f - .4, f, CAST)                               # the balcony by the arch
    c.box(243.9, y - 4, 244, y + 4, f + 1, f + 1.08, DARK)
    yy = y - 4
    while yy < y + 4.05:
        c.box(243.9, yy, 244, yy + .07, f, f + 1, DARK)
        yy += .8
    c.box(kx1, 164.5, kx2, ky2, f - .4, f, CAST)                                 # the gallery along the south wall
    c.box(kx1, y + 3.9, 243.9, 164.5, f - .4, f, CAST)
    c.box(244, 164.4, kx2, 164.5, f + 1, f + 1.08, DARK)
    x = 244.5
    while x < kx2:
        c.box(x, 164.4, x + .07, 164.5, f, f + 1, DARK)
        x += 1.4
    x = 247
    while x < 273:                                                               # lit windows over the gallery
        c.box(x, ky2 - .07, x + 2.4, ky2 - .02, f + 1.2, f + 3.5, 35, 0)
        for k in range(1, 4):
            c.box(x + k * .6 - .035, ky2 - .11, x + k * .6 + .035, ky2 - .07, f + 1.2, f + 3.5, DARK, 0)
        c.box(x, ky2 - .11, x + 2.4, ky2 - .07, f + 2.32, f + 2.4, DARK, 0)
        c.box(x - .25, ky2 - .35, x, ky2, f, f + 4.2, DARK, 0)
        c.lamp(x + 1.2, ky2 - 1.4, f + 2.6, 5.5, 9000, .75, gel=(.45, .65, 1))
        c.box(x + .8, ky2 - 2.4, x + 1.6, ky2 - 2.2, f + 4.2, f + 4.34, GLOW, 0)
        c.lamp(x + 1.2, ky2 - 2.4, f + 4.1, 7, 3000, .8)
        x += 4.2
    c.box(kx1, ky2 - 3, kx2, ky2, f + 4.4, f + 5.1, CAST, 0)
    for z, r in ((6.6, .5), (7.9, .3)):
        c.pipe((kx1, ky2 - .8, f + z), (kx2, ky2 - .8, f + z), r, 2)
    m, lx, ly = c.at(kx1 + .2, ky1 + .2)
    for a, b in ((kx1, 264), (264, kx2)):
        m, lx, ly = c.at(a, ky1)
        c.rec[m].append('WATER|%d|%s|%s|%s|%s|%s|%s|0.95' % (m, g(lx), g(ly), g(lx + b - a), g(ly + 20.4), g(bed + .1), g(bed + 2.4)))
    c.box(kx1, ky1, kx2, ky2, bed - .6, bed + .1, CAST)
    # The round mouth in the far wall.
    cx, cz, R, n = kx2 - .4, f + 2.8, 6.2, 28
    for r, thick, off, mat in ((R, .62, 0, 0), (R + .95, .34, .25, 2), (R - .75, .22, .3, 2)):
        for i in range(n):
            a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            c.pipe((cx - .2 + off, y + r * math.cos(a), cz + r * math.sin(a)), (cx - .2 + off, y + r * math.cos(b), cz + r * math.sin(b)), thick, mat)
    k = -R + .5
    while k < R - .4:
        half = math.sqrt(max(0, (R - .7) ** 2 - k * k))
        c.box(kx2 - .12, y + k, kx2 - .05, y + k + .52, cz - half, cz + half, RUBBER, 0)
        k += .5
    for _ in range(34):                                                          # growth spilling out of it
        py = y + rnd.uniform(-4.4, 4.4)
        s = rnd.uniform(.3, 1.1)
        c.box(kx2 - .9 - rnd.uniform(0, .8), py, kx2 - .2, py + s, cz - R + .5, cz - R + .6 + rnd.uniform(.2, 1.3) * s, GROWTH, 0)
    for i in range(9):
        c.pipe((kx2 - .5, y - 4 + i, cz - R + 2.1), (kx2 - .5, y - 4 + i, cz - R + 3.1), .03, 2)
    c.pipe((kx2 - .5, y - 4, cz - R + 3.1), (kx2 - .5, y + 4, cz - R + 3.1), .05, 2)
    c.lamp(kx2 - 3.0, y, cz - 2.2, 11, 4800, 1.8, gel=(.55, 1, .65))
    c.lamp(kx2 - 2.4, y, cz + 3.5, 9, 2600, 1.0)
    c.lamp(kx2 - 4.5, y - 5, f + 8.5, 15, 2700, .85)
    for lx, ly in ((247, ky1 + .3), (258, ky1 + .3), (269, ky1 + .3)):
        c.box(lx - .6, ly - .25, lx + .6, ly + .12, f + 3.0, f + 3.22, GLOW, 0)
        c.lamp(lx, ly + 1, f + 2.9, 9, 2200, 1.1)
        c.box(lx - 3.4, ky1, lx - 2.8, ky1 + .6, bed, top, DARK)
    for s in (-1, 1):                                                            # the lamps either side of the arch
        c.model(BULKHEAD, 239.8, y + s * 4.6, f + 2.7, .5, .2, .3, -math.pi / 2, 0, tint='1,0.75,0.4', emissive=7)
        c.lamp(239.2, y + s * 4.6, f + 2.7, 5, 2200, 1.0)
    for i in range(0, 16):                                                       # ceiling ribs, vaulting the hall
        x = kx1 + 2 + i * 2.35
        pts = [(x, y + 1 - 13 * math.cos(math.pi * k / 10), f + 6.4 + 4.4 * math.sin(math.pi * k / 10)) for k in range(11)]
        if i % 3 == 0 and i % 6 == 0:
            for p, q in zip(pts, pts[1:]):
                c.pipe(p, q, .28, 0)


def main():
    rnd = random.Random(1987)
    c = City()
    keep_out = [(192, 132, 282, 180), (88, 142, 98, 182), (194, 164, 202, 192)]
    towers(c, rnd, keep_out)
    bridge(c, rnd)
    stair_down(c)
    station(c, rnd)
    interiors(c, rnd)

    lines = ['--- CUSTOM_CAMPAIGN_DATA_START ---', '# Generated by tools/campaign/make_brutalist_city.py: edit the script, not this file.', 'FORMAT|2']
    start = BRIDGE_ROW * N + (GULF.start - 1)
    lines.append('CAMPAIGN|BRUTALIST CITY|%d' % start)
    for row in range(N):
        for col in range(N):
            m = row * N + col
            spawn = (20, 12, DECK) if m == start else (12, 12, 0)
            lines.append('MAP|%d|District %d-%d|%d|%d|%s|%s|%s|0|200|0.95|industrial_night|%d|%d|%d|1|0|-1|0|11|0|-0.05|1|%s|%s|%s|%s|0.8|%d|dark_vision=0' % (
                m, row, col, col * 24, row * 24, g(spawn[0]), g(spawn[1]), g(spawn[2]), row > 0, row < N - 1, col > 0,
                g(HAZE[0]), g(HAZE[1]), g(HAZE[2]), g(HAZE[3]), VIEW))
            lines.append('LAYER|%d|0|Undercity|0|0' % m)
            for r in range(24):
                lines.append('ROW|%d|0|%d|%s' % (m, r, '.' * 24))

            def zone(x1, y1, x2, y2, name, b, t, haze=None):
                ox, oy = col * 24, row * 24
                a1, a2, b1, b2 = max(x1 - ox, 0), min(x2 - ox, 24), max(y1 - oy, 0), min(y2 - oy, 24)
                if a2 - a1 > .1 and b2 - b1 > .1:
                    air = '' if haze is None else '||%s|%s|%s|%s' % tuple(g(v) for v in haze)
                    lines.append('ZONE|%d|%s|%s|%s|%s|%s|%s|%s%s' % (m, g(a1), g(b1), g(a2), g(b2), name, g(b), g(t), air))
            zone(86, 150, 192, 162, 'THE LONG BRIDGE', DECK - 1, DECK + 8, HAZE)
            zone(192.4, 151, 216, 161, 'TILED PASSAGE', DECK - 1, DECK + 6, INSIDE)
            zone(216, 147, 240, 165, 'FAN CONCOURSE', DECK - 1, DECK + 7, INSIDE)
            zone(221, 136, 235, 147, 'NIGHT DINER', DECK - 1, DECK + 5, (.11, .045, .015, .035))
            zone(240, 144, 278, 170, 'OUTFALL HALL', DECK - 6, DECK + 11, (.075, .06, .045, .016))
            zone(88, 168, 200, 192, 'HUNG STATION', LOW - 1, LOW + 12, HAZE)
            lines.extend(c.rec[m])
    lines.append('--- CUSTOM_CAMPAIGN_DATA_END ---')
    with open(OUT, 'w', newline='\n') as fh:
        fh.write('\n'.join(lines) + '\n')
    print('wrote', os.path.normpath(OUT), len(lines), 'lines')
    count = {}
    for l in lines:
        count[l.split('|')[0]] = count.get(l.split('|')[0], 0) + 1
    print({k: v for k, v in count.items() if k not in ('ROW', 'MAP', 'LAYER')})


if __name__ == '__main__':
    main()
