"""Writes custom maps/Fathom House.rmc: an abandoned listening station in cast concrete, twenty metres down.

3 x 3 maps (72 m a side) of open seabed with one building on stilts in the middle, all of it dry rooms inside a WATER
(ZONE dry=yes). It is there to show what a map can do under water, in the order a player meets it:

  hall     dry, ten metres high, laminated windows on the open sea, doors nearly six metres tall (DOOR height=)
  garden   west: one pane is ordinary glass. Break it and the sea comes in (BREAKABLE brokenState -> ZONE flood=)
  pool     south, down a glass corridor: a hole in the floor the air holds the water down in
  lock     east: two hatches that wait for the water (ZONE full=, DOOR follow)
  bell     out over the seabed: get in through its floor. The breaker for the well is in it
  well     north: let the sea in and it lifts you to the gallery, where the next room's air stops it
  tower    up a square stair and out through the surface

Land -24 m under the sea with a rock standing 34 m off the bottom (TERRAIN, TERRAIN_FLAT). Every height in here is over the
seabed, as the records want them, except ZONE, WATER, WEAR, PIPE and AMBIENT, which are absolute: those go through up().

docs/Systems/water.md "Dry rooms".   python tools/campaign/make_fathom_house.py
"""
import json
import math
import os
import random

import make_brutalist_city as bc

bc.N = N = 3
g = bc.g
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'custom maps', 'Fathom House.rmc')
CAT = json.load(open(os.path.join(HERE, '..', '..', 'src', 'assets', 'library', 'catalog.json')))

BED = -23.5        # the seabed under the house: a TERRAIN_FLAT at -24 is walked half a metre over that
SEA = 24.0         # the surface, over the seabed
F = 4.0            # the floor of the house: on stilts
FORM, BOARD, CAST, WEATHER, STAIN = 40, 41, 42, 43, 44
DARK, STEEL, RUST, GRATE, GLASS, TILE, RUBBER = 8, 2, 4, 7, 17, 27, 18
SHAFT = 53
BOARDED, WETCON, BRASS, TERRAZZO, GREEN = 230, 231, 200, 201, 204
MATERIALS = [
    '230|Board concrete|41|176|172|164|0.45|1.14|1.15|0|0|0|1.4|1.2|0.3|0.1|0|60|60|60|0|1|0|0',
    '231|Wet concrete|42|92|92|96|0.5|0.95|1.2|0.1|0|0|1.2|1.2|0.2|0.2|0.25|60|60|60|0|1|0|0',
    '200|Tarnished brass|2|188|146|70|0.9|1.05|1.2|0.7|1|0|1|1',
    '201|Black terrazzo|33|38|40|48|0.8|0.8|1.3|0.8|0.15|0|0.6|1.5',
    '204|Verdigris|19|64|150|128|0.8|1|1.4|0.35|0.6|0|1.3|1',
]


def up(z):
    return z + BED


class House(bc.City):
    def pipe(self, a, b, radius, mat=2):
        super().pipe((a[0], a[1], up(a[2])), (b[0], b[1], up(b[2])), radius, mat)

    def rmc(self, x, y, head, *tail):
        """A record whose third and fourth fields are a place."""
        m, lx, ly = self.at(x, y)
        self.rec[m].append('|'.join([head, str(m)] + [t if isinstance(t, str) else g(t) for t in tail]).replace('@X', g(lx)).replace('@Y', g(ly)))
        return m

    def cut(self, x1, y1, x2, y2):
        """The box, map by map: (map, x1, y1, x2, y2) in each map's own metres."""
        for m in range(N * N):
            ox, oy = m % N * 24, m // N * 24
            a, b, c, d = max(x1 - ox, 0), min(x2 - ox, 24), max(y1 - oy, 0), min(y2 - oy, 24)
            if b - a > .05 and d - c > .05:
                yield m, a, c, b, d

    def dry(self, x1, y1, x2, y2, b, t, name='', **named):
        for m, a, c, e, d in self.cut(x1, y1, x2, y2):
            self.rec[m].append('ZONE|%d|%s|%s|%s|%s|%s|%s|%s%s|dry=yes' % (
                m, g(a), g(c), g(e), g(d), name or 'FATHOM HOUSE', g(up(b)), g(up(t)), ''.join('|%s=%s' % kv for kv in named.items())))

    def wear(self, kind, x1, y1, x2, y2, w, amount, z1, z2=None):
        m, lx, ly = self.at((x1 + x2) / 2, (y1 + y2) / 2)
        ox, oy = m % N * 24, m // N * 24
        self.rec[m].append('WEAR|%d|%d|%s|%s|%s|%s|%s|%s|%s|%s' % (
            m, kind, g(x1 - ox), g(y1 - oy), g(x2 - ox), g(y2 - oy), g(max(w, .25)), g(amount), g(up(z1)), g(up(z1 if z2 is None else z2))))

    def thing(self, name, x, y, z, yaw=0.0, solid=1, scale=1.0, **named):
        """A model at its own proportions."""
        c = CAT[name]
        self.model(c['slot'], x, y, z, c['width'] * scale, c['depth'] * scale, c['height'] * scale, yaw, solid, **named)

    def loose(self, name, x, y, z, yaw=0.0):
        c = CAT[name]
        self.rmc(x, y, 'CLUTTER', '7', '@X', '@Y', z, yaw, str(c['slot']), c['width'], c['depth'], c['height'], '0', '0', '')

    def wall(self, axis, at, thick, a, b, low, high, mat, holes=()):
        """A wall running a..b. axis 0: along x, its north face at y=at; axis 1: along y, its west face at x=at. holes: (from, to, sill, head)."""
        def piece(u1, u2, z1, z2):
            if u2 - u1 > .02 and z2 - z1 > .02:
                self.box(*((u1, at, u2, at + thick) if axis == 0 else (at, u1, at + thick, u2)), z1, z2, mat)
        u = a
        for h1, h2, sill, head in sorted(holes):
            piece(u, h1, low, high)
            piece(h1, h2, low, sill)
            piece(h1, h2, head, high)
            u = h2
        piece(u, b, low, high)

    def glass(self, axis, mid, a, b, sill, head, bay=1.6, rows=2, breaks=None):
        """Laminated panes in a brass frame, standing at mid. breaks: the bay (from 0) that is only window glass, and the state its going sets."""
        cuts = [a] + [k * 24.0 for k in range(1, N) if a < k * 24 < b] + [b]
        n = 0
        for s, e in zip(cuts, cuts[1:]):
            bays = max(1, round((e - s) / bay))
            for i in range(bays + 1):   # mullions
                u = s + (e - s) * i / bays
                u1, u2 = max(u - .05, s), min(u + .05, e)
                self.box(*((u1, mid - .09, u2, mid + .09) if axis == 0 else (mid - .09, u1, mid + .09, u2)), sill, head, BRASS)
            for r in range(rows + 1):
                z = sill + (head - sill) * r / rows
                z1, z2 = max(z - .05, sill), min(z + .05, head)
                self.box(*((s, mid - .07, e, mid + .07) if axis == 0 else (mid - .07, s, mid + .07, e)), z1, z2, BRASS)
            for i in range(bays):
                u1, u2 = s + (e - s) * i / bays + .05, s + (e - s) * (i + 1) / bays - .05
                for r in range(rows):
                    z1, z2 = sill + (head - sill) * r / rows + .05, sill + (head - sill) * (r + 1) / rows - .05
                    weak = breaks and breaks[0] == n and r == 0
                    x1, y1, x2, y2 = (u1, mid - .015, u2, mid + .015) if axis == 0 else (mid - .015, u1, mid + .015, u2)
                    m, lx, ly = self.at((x1 + x2) / 2, (y1 + y2) / 2)
                    ox, oy = m % N * 24, m // N * 24
                    self.rec[m].append('BREAKABLE|%d|%s|%s|%s|%s|%s|%s|17|%d|%d|%s|%s' % (
                        m, g(x1 - ox), g(y1 - oy), g(x2 - ox), g(y2 - oy), g(z1), g(z2), 20 if weak else 5000, 0 if weak else 1,
                        breaks[1] if weak else '', '|glaze=clear|cracked=3' if weak else '|glaze=tinted'))
                n += 1

    def door(self, axis, at, a, b, z, state, value, height, label, says, leaf=0):
        """A sliding slab that stands open exactly while its state holds value."""
        mid = (a + b) / 2
        m, lx, ly = self.at(*((mid, at) if axis == 0 else (at, mid)))
        o, p = (m % N * 24, m // N * 24) if axis == 0 else (m // N * 24, m % N * 24)
        self.rec[m].append('DOOR|%d|%s|%s|%s|%s|0|0|0|0|0|%s|%d||||||%d|%s|%s|%d||||1|height=%s' % (
            m, g(a - o), g(b - o), g(at - p), g(z), state, value, leaf, label, says, axis, g(height)))

    def bulkhead(self, x, y, z, yaw, rng=8, kelvin=3000, power=1.1, gel=None, flicker=0, shadows=0):
        """A wall lamp. The LIGHT draws its own housing."""
        self.lamp(x, y, z + .1, rng, kelvin, power, 1, yaw, gel, shadows, flicker)

    def pendant(self, x, y, top, drop, rng=11, kelvin=3000, power=1.3, shadows=1, flicker=0):
        """A lamp on a rod from the ceiling."""
        c = CAT['lamp_pendant']
        self.box(x - .015, y - .015, x + .015, y + .015, top - drop, top, DARK, 0)
        self.model(c['slot'], x, y, top - drop - .75, .5, .5, .85, 0, 0, emissive=2)
        self.lamp(x, y, top - drop - .8, rng, kelvin, power, 0, 0, None, shadows, flicker)

    def paper(self, x, y, z, yaw, title, one, two, kind=2, desk=-999):
        self.rmc(x, y, 'TERMINAL', '@X', '@Y', z, '0', title, one, two, '', '0', '', yaw, str(kind), '0', desk if desk > -900 else '0')

    def switch(self, x, y, z, yaw, title, one, two, state):
        self.rmc(x, y, 'TERMINAL', '@X', '@Y', z, '1', title, one, two, state, '1', '', yaw)

    def signal(self, kind, x, y, z, yaw, **named):
        """A signal box on a wall. `hears` is in=, which python wants for itself."""
        self.rmc(x, y, 'SIGNAL', kind, '@X', '@Y', z, yaw, *('%s=%s' % ('in' if k == 'hears' else k, v) for k, v in named.items()))

    def cable(self, a, b, lit, slack=1.03, r=.011):
        """From one end to the other, alight while its state is. Both ends in one map."""
        m, ax, ay = self.at(a[0], a[1])
        bx, by = b[0] - m % N * 24, b[1] - m // N * 24
        self.rec[m].append('LEAD|%d|%s|%s|%s|%s|%s|%s|%s|%s|7|0|lit=%s' % (m, g(ax), g(ay), g(a[2]), g(bx), g(by), g(b[2]), g(math.dist(a, b) * slack), g(r), lit))

    def dims(self, x, y, state):
        """The lamp just put there is as bright as this."""
        m = self.at(x, y)[0]
        assert self.rec[m][-1].startswith('LIGHT|'), self.rec[m][-1]
        self.rec[m][-1] += '|dims=' + state

    def event(self, m, name, needs, acts, repeat=0, where='map', box=(0, 0, 24, 24)):
        r = self.rec[m]
        r.append('SCRIPT_EVENT|%d|%s|%s|%s|%s|%s|-60|60||1|0' % ((m, name) + tuple(g(v) for v in box)))
        for n, op, v in needs:
            r.append('SCRIPT_REQUIRE|%d|%s|%s|%s|%d' % (m, name, n, op, v))
        r.append('SCRIPT_TRIGGER|%d|%s|%s|all|%d' % (m, name, where, repeat))
        for a in acts:
            r.append('SCRIPT_ACTION|%d|%s|%s' % (m, name, '|'.join(str(v) for v in a)))


def shell(c, rnd):
    """What stands in the water: the stilts, the fins, the roofs."""
    # Stilts under every floor.
    for x1, y1, x2, y2 in ((25.4, 25.4, 46.6, 46.6), (27.4, 55.4, 44.6, 68.6), (8.4, 27.4, 24, 44.6), (29.4, 9.4, 42.6, 22.6)):
        nx, ny = max(1, round((x2 - x1 - 1.4) / 6)), max(1, round((y2 - y1 - 1.4) / 6))
        for i in range(nx + 1):
            for j in range(ny + 1):
                x, y = x1 + .7 + (x2 - x1 - 1.4) * i / nx, y1 + .7 + (y2 - y1 - 1.4) * j / ny
                if 31 < x < 41 and 57 < y < 67:
                    continue   # nothing under the pool
                c.box(x - .6, y - .6, x + .6, y + .6, 0, 3.4, WEATHER)
                c.box(x - .95, y - .95, x + .95, y + .95, 2.7, 3.4, CAST)
                c.box(x - 1, y - 1, x + 1, y + 1, 0, .35, STAIN)
    # Fins up the outside, between the windows.
    def fins(axis, at, out, a, b, low, high, step=3.2):
        n = max(1, round((b - a) / step))
        for i in range(n + 1):
            u = a + (b - a) * i / n
            n1, n2 = sorted((at, at + out * .9))
            c.box(*((u - .22, n1, u + .22, n2) if axis == 0 else (n1, u - .22, n2, u + .22)), low, high, FORM)
    fins(0, 25.4, -1, 25.7, 32.2, 1.6, 15.6)
    fins(0, 25.4, -1, 39.8, 46.3, 1.6, 15.6)
    fins(1, 46.6, 1, 39, 46.2, 1.6, 15.6, 3.6)
    fins(1, 46.6, 1, 25.8, 33, 1.6, 15.6, 3.6)
    fins(1, 29.4, -1, 9.8, 22.2, 1.6, 21.4)
    fins(1, 42.6, 1, 9.8, 22.2, 1.6, 21.4)
    fins(1, 27.4, -1, 55.8, 68.2, 1.6, 10.4)
    fins(1, 44.6, 1, 55.8, 68.2, 1.6, 10.4)
    # Heavy caps, each a little too big for what it covers.
    for x1, y1, x2, y2, z, t in ((24.6, 24.6, 47.4, 47.4, 14.8, 1.4), (28.6, 8.6, 43.4, 23.4, 20.6, 1), (26.6, 54.6, 45.4, 69.4, 9.6, 1), (7.6, 26.6, 24.4, 45.4, 10.6, .9)):
        c.box(x1, y1, x2, y2, z, z + t, STAIN)
    c.box(29, 30, 43, 42, 16.2, 18.6, CAST)      # the plant block on the hall's roof
    c.box(28.2, 33, 43.8, 35, 16.8, 17.6, DARK)
    for x in (31, 34, 37, 40):
        c.pipe((x, 42.6, 16.6), (x, 42.6, 20.5), .5, 4)
        c.pipe((x, 41.6, 20.5), (x, 43.1, 20.5), .52, 4)
    # The mains, out over the bed to wherever they went.
    for y, r in ((49, .55), (50.6, .38)):
        c.pipe((0, y, .9), (24.9, y, .9), r, 4)
        for x in range(3, 25, 6):
            c.box(x - .5, y - .75, x + .5, y + .75, 0, .5, WEATHER)
    c.pipe((61.5, 66, .8), (61.5, 41, .8), .45, 4)


def hall(c):
    c.box(25.4, 25.4, 46.6, 46.6, 3.4, F, TERRAZZO)
    c.box(25.4, 25.4, 46.6, 46.6, 14, 14.8, BOARDED)
    c.wall(0, 25.4, .6, 25.4, 46.6, F, 14, BOARDED, [(34, 38, F, F + 4.4)])
    c.wall(0, 46, .6, 25.4, 46.6, F, 14, BOARDED, [(27.4, 31.8, 5, 12.4), (34, 38, F, F + 5.8), (40.2, 44.6, 5, 12.4)])
    c.wall(1, 25.4, .6, 26, 46, F, 14, BOARDED, [(35, 37.4, F, F + 3.2)])
    c.wall(1, 46, .6, 26, 46, F, 14, BOARDED, [(30.6, 33.2, 5, 12.4), (35.2, 37, F, F + 2.6), (39.4, 44.6, 5, 12.4)])
    c.glass(0, 46.3, 27.4, 31.8, 5, 12.4, 1.5, 3)
    c.glass(0, 46.3, 40.2, 44.6, 5, 12.4, 1.5, 3)
    c.glass(1, 46.3, 39.4, 44.6, 5, 12.4, 1.7, 3)
    c.glass(1, 46.3, 30.6, 33.2, 5, 12.4, 1.3, 3)
    c.dry(25.4, 25.4, 46.6, 46.6, F, 14, 'THE HALL')
    # Columns, and beams across them.
    for x in (30.4, 41.6):
        for y in (33, 39.5):
            c.box(x - .45, y - .45, x + .45, y + .45, F, 14, FORM)
            c.box(x - .7, y - .7, x + .7, y + .7, F, F + .3, CAST)
            c.box(x - .85, y - .85, x + .85, y + .85, 12.4, 13.1, CAST)
    for y in (33, 39.5):
        c.box(26, y - .35, 46, y + .35, 13.1, 14, CAST)
    for x in (30.4, 36, 41.6):
        c.box(x - .3, 26, x + .3, 46, 13.45, 14, CAST)
    # The balcony over the north end and the flight up to it.
    c.box(26, 26, 46, 30, 8.6, 9, CAST)
    c.box(28.4, 29.8, 46, 30, 9, 9.95, BOARDED)
    c.box(28.4, 29.76, 46, 30.04, 9.95, 10.03, BRASS)
    m, lx, ly = c.at(27.2, 33)
    c.rec[m].append('STAIR|%d|2.05|6|4.4|13|%s|9|25|1|0' % (m, g(F)))
    c.box(28.4, 30, 28.55, 36.6, F, 5.2, CAST)
    for i in range(6):   # the side of it, in steps
        c.box(28.4, 30 + i * 1.1, 28.58, 31.1 + i * 1.1, 5.2 if i > 4 else F, 9.95 - i * .8, CAST)
    # A raised floor along the west side: two steps, a sunk seat, dust.
    c.box(40, 40.4, 46, 46, F, F + .45, TERRAZZO)
    c.box(39.6, 40, 46, 40.4, F, F + .22, CAST)
    c.box(39.6, 40.4, 40, 46, F, F + .22, CAST)
    c.thing('fur_sofa', 43, 45.1, 4.45, math.pi, 1)
    c.thing('fur_armchair', 40.95, 43.4, 4.45, math.pi / 2, 1)
    c.thing('dress_radio', 45.4, 41.4, 5.22, -math.pi / 2, 0)
    c.box(45, 41, 45.9, 41.8, 4.45, 5.22, BOARDED)
    # The desk under the balcony, and what is left on it.
    c.thing('lab_exec_desk', 31.2, 28.2, F, 0, 1)
    c.paper(31, 28.2, .89 + F, 0, 'NIGHT DESK', 'The pumps can be heard from here now. They could not be in March.', 'I have asked for a transfer. So has everybody.', 2, .89 + F)
    c.thing('office_bookcase', 40, 26.35, F, 0, 1)
    c.thing('office_bookcase', 42.1, 26.35, F, 0, 1)
    c.thing('office_display_cabinet', 44.6, 26.4, F, 0, 1)
    c.thing('office_bookcase', 32, 26.35, 9, 0, 1)
    c.thing('lab_wall_clock', 36, 30.06, 9.3, 0, 0, 2)
    # Light: what is left of it.
    c.pendant(36, 36.2, 14, 4.2, 14, 2900, 1.7)
    c.pendant(33.2, 42.8, 14, 5.4, 11, 2900, 1.2, 0, .5)
    c.bulkhead(33, 26.06, 7.4, 0, 7, 3000, 1)
    c.bulkhead(39, 26.06, 7.4, 0, 7, 3000, 1)
    c.bulkhead(44, 26.06, 11.6, 0, 8, 2700, .9)
    c.bulkhead(28, 26.06, 11.6, 0, 8, 2700, .9, None, .6)
    c.bulkhead(45.94, 34.4, 7.2, -math.pi / 2, 6, 3000, 1)
    # The floor remembers.
    c.wear(1, 36, 45.4, 36, 31, 2.2, .8, F)
    c.wear(1, 36, 36.2, 45, 36.1, 1.6, .6, F)
    c.wear(0, 29.5, 28, 45, 28, 3.4, .95, 9)
    c.wear(3, 26.6, 27, 29.4, 29.4, 1.6, .9, 9)
    c.wear(0, 43, 43.4, 43, 45, 4, .9, 4.45)
    c.wear(3, 45.4, 45.6, 45.4, 42, .9, .8, 4.45)
    for x, z in ((28.2, 12.6), (31.4, 12.6), (40.8, 12.6), (44, 12.6)):   # what came down the wall over each window
        c.wear(3, x, 45.9, x, 45.9, .28, .9, z, z + 1.2)
        c.wear(7, x + .5, 45.9, x + .5, 45.9, .7, .7, z - .1, z + 1.3)
    c.wear(6, 25.98, 38.6, 25.98, 45.4, .22, .9, 12.7)
    c.wear(4, 26.1, 28, 26.1, 33.6, .5, .8, 6, 10.6)
    c.rmc(36, 26.05, 'SIGN', '@X', '@Y', 10.4, 5.2, .9, '0', 'FATHOM HOUSE', '', '13148256', '3')
    c.rmc(33.2, 30.6, 'PICKUP', '5', '@X', '@Y', F + .02)
    c.rmc(31.7, 28.1, 'PICKUP', '2', '@X', '@Y', F + .9)
    c.rmc(44.4, 28, 'PICKUP', '2', '@X', '@Y', 9.02)
    c.rmc(42.8, 28.4, 'PICKUP', '0', '@X', '@Y', 9.02)
    for x, y, yaw in ((43.6, 28.6, 3), (29.6, 42.8, 1)):
        c.rmc(x, y, 'CREATURE', '7', '@X', '@Y', 9 if y < 30 else F, '1', '60', 'fathom_power', 'body=distilled')
    c.loose('store_wooden_crate', 28.4, 44.6, F, .4)
    c.loose('lab_specimen_crate', 27.4, 38.6, F, .1)


def garden(c):
    """West. It was for morale."""
    c.box(8, 27.4, 26, 44.6, 3.4, F, TILE)
    c.box(8.4, 27.4, 24, 44.6, 10, 10.6, BOARDED)
    c.wall(0, 27.4, .6, 8.4, 24, F, 10, BOARDED, [(11, 21, 5, 9.2)])
    c.wall(0, 44, .6, 8.4, 24, F, 10, BOARDED, [(11, 21, 5, 9.2)])
    c.wall(1, 8.4, .6, 28, 44, F, 10, BOARDED, [(31, 41, 5, 9.2)])
    c.wall(1, 23.4, .6, 28, 44, F, 10, BOARDED, [(35, 37.4, F, F + 3.2)])
    c.glass(0, 27.7, 11, 21, 5, 9.2, 1.7, 2)
    c.glass(0, 44.3, 11, 21, 5, 9.2, 1.7, 2)
    c.glass(1, 8.7, 31, 41, 5, 9.2, 1.7, 2, (3, 'fathom_garden'))
    # The way across.
    c.wall(0, 34.4, .6, 24, 25.4, F, 7.8, CAST)
    c.wall(0, 37.4, .6, 24, 25.4, F, 7.8, CAST)
    c.box(24, 34.4, 25.4, 38, 7.2, 7.8, CAST)
    c.dry(8.4, 27.4, 24, 44.6, F, 10, 'THE GARDEN', flood='fathom_garden', floodtime=16)
    c.dry(24, 34.4, 25.4, 38, F, 7.2, 'THE GARDEN', flood='fathom_garden', floodtime=16)
    c.door(1, 25.7, 35, 37.4, F, 'fathom_garden', 0, 3.2, 'GARDEN', 'THE SEA IS IN THERE')
    # Beds of soil in concrete, and a floor raised over the far half of them.
    for x1, y1, x2, y2, h in ((9.2, 28.2, 22, 30, .7), (9.2, 42, 22, 43.8, .7), (13.4, 33.4, 18.6, 38.4, .55)):
        c.box(x1, y1, x2, y2, F, F + h, CAST)
        c.box(x1 + .18, y1 + .18, x2 - .18, y2 - .18, F + h, F + h + .06, 34)
    c.box(9, 31, 11.6, 41, F, F + .6, BOARDED)
    c.box(11.6, 34, 12, 38, F, F + .3, CAST)
    c.wear(3, 10.3, 31.6, 10.3, 40.4, 2.3, .9, F + .6)
    c.wear(0, 10.6, 35, 10.6, 37.6, 1.4, .8, F + .6)
    c.wear(3, 20.4, 31, 21.6, 41, 2.2, .7, F)
    c.wear(3, 9.1, 29, 9.1, 30.6, .8, .9, 5, 8)
    c.wear(3, 23.3, 39, 23.3, 43.4, .6, .9, 4.6, 6.4)
    c.wear(7, 23.3, 38.6, 23.3, 43.6, 1.6, .7, 5.4)
    for x, y, n, s in ((10.4, 29, 'fern_big', .8), (13.4, 29.2, 'fern_a', 1.2), (16.2, 29, 'fern_big', .7), (19.6, 29.1, 'fern_a', 1.5),
                       (11, 42.9, 'fern_a', 1.4), (14.8, 42.9, 'fern_big', .9), (18.4, 43, 'fern_a', 1.2), (21, 42.8, 'fern_big', .6),
                       (14.6, 34.8, 'fern_a', 1.3), (17.4, 37.2, 'fern_a', 1.2)):
        c.thing(n, x, y, F + .6, x * 1.7, 0, s)
    c.thing('grow_angler_plant', 16, 35.9, F + .55, 0, 1, 1.5)
    c.thing('grow_fungal_tower', 21.2, 29.4, F + .7, 0, 1, 1.1)
    for x, y, yaw in ((12.5, 28.1, 0), (17, 28.1, 0), (21.6, 28.1, 0), (14, 43.9, math.pi), (19.4, 43.9, math.pi)):
        c.thing('growth_ivy_curtain', x, y, 7.2, yaw, 0, 1.25)
    c.thing('out_bench', 9.7, 36.2, F + .6, 0, 1)
    c.thing('fur_armchair', 20.4, 36.1, F, -math.pi / 2, 1)
    c.paper(10.3, 33.2, F + .62, 0, 'DO NOT LEAN ON THE GLASS', 'One pane was replaced in a hurry with the wrong sort.', 'We know which. We have told everybody which. Lean on another.', 2, F + .6)
    c.pendant(16, 35.9, 10, 1.4, 10, 4200, 1.7)
    # The gardener's dial. It comes up slowly, for the plants. They did not appreciate it.
    c.dims(16, 35.9, 'fathom_grow')
    c.signal('dial', 23.34, 38.7, F + 1.2, -math.pi / 2, out='fathom_grow_dial', start=60)
    c.signal('fade', 23.31, 38.7, F + 4.7, -math.pi / 2, hears='fathom_grow_dial', out='fathom_grow', seconds=4)
    c.cable((23.36, 38.52, F + 1.5), (23.36, 38.5, F + 4.8), 'fathom_grow_dial', 1.01)
    c.cable((23.36, 38.6, F + 5.1), (16.05, 36, 9.9), 'fathom_grow')
    c.bulkhead(23.34, 33.2, 7, -math.pi / 2, 7, 3000, 1)
    c.bulkhead(23.34, 41, 7, -math.pi / 2, 7, 3000, .9, None, .4)
    c.bulkhead(24.7, 35.03, 6.4, 0, 4, 3000, .8)
    c.rmc(12, 40.2, 'CREATURE', '0', '@X', '@Y', F, '1', '0')
    c.rmc(21, 32.4, 'CREATURE', '0', '@X', '@Y', F, '.9', '0')
    c.rmc(9.7, 39.8, 'PICKUP', '2', '@X', '@Y', F + .62)
    c.rmc(21.4, 41, 'PICKUP', '0', '@X', '@Y', F + .02)


def pool(c):
    """South, down the glass."""
    c.box(32.6, 46.6, 39.4, 55.4, 3.4, F, TERRAZZO)
    c.box(32, 46.6, 40, 55.4, 8, 8.7, BOARDED)
    for x in (32.4, 39):
        c.wall(1, x, .6, 46.6, 55.4, F, 8, BOARDED, [(48.3, 54.6, 4.5, 7.6)])
        c.glass(1, x + .3, 48.3, 54.6, 4.5, 7.6, 1.2, 1)
    for y in (48, 51, 54):
        c.box(31.8, y - .3, 40.2, y + .3, 8.7, 9.1, CAST)
        c.box(32.6, y - .5, 33.4, y + .5, 0, 3.4, WEATHER)
        c.box(38.6, y - .5, 39.4, y + .5, 0, 3.4, WEATHER)
    c.dry(32.4, 46.6, 39.6, 55.4, F, 8, 'THE GLASS WAY')
    c.wear(1, 36, 46.8, 36, 55.2, 1.8, .8, F)
    c.wear(3, 33.4, 47, 33.4, 55, .7, .9, F)
    for y in (49.4, 52.6):
        c.lamp(36, y, 7.8, 7, 2900, .9, 0, 0, None, 0, .3 if y > 50 else 0)
        c.box(35.4, y - .12, 36.6, y + .12, 7.9, 8, 25, 0)
    # The room: the hole is six by six.
    c.box(27.4, 55.4, 33, 68.6, 3.4, F, TILE)
    c.box(39, 55.4, 44.6, 68.6, 3.4, F, TILE)
    c.box(33, 55.4, 39, 59, 3.4, F, TILE)
    c.box(33, 65, 39, 68.6, 3.4, F, TILE)
    for x1, y1, x2, y2 in ((32.7, 58.7, 39.3, 59), (32.7, 65, 39.3, 65.3), (32.7, 59, 33, 65), (39, 59, 39.3, 63), (39, 64.4, 39.3, 65)):
        c.box(x1, y1, x2, y2, F, F + .24, BRASS if y2 - y1 > 9 else CAST)
    c.box(27.4, 55.4, 44.6, 68.6, 9, 9.6, BOARDED)
    c.wall(0, 55.4, .6, 27.4, 44.6, F, 9, BOARDED, [(34, 38, F, F + 3.6)])
    c.wall(0, 68, .6, 27.4, 44.6, F, 9, BOARDED, [(30, 42, 5.2, 8.2)])
    c.wall(1, 27.4, .6, 56, 68, F, 9, BOARDED)
    c.wall(1, 44, .6, 56, 68, F, 9, BOARDED)
    c.glass(0, 68.3, 30, 42, 5.2, 8.2, 2, 1)
    c.dry(27.4, 55.4, 44.6, 68.6, F, 9, 'THE POOL')
    # A gantry over it with a hoist nobody has greased.
    for x in (32.2, 39.8):
        c.box(x - .15, 61.8, x + .15, 62.2, F, 8.4, STEEL)
    c.box(32, 61.75, 40, 62.25, 8.4, 8.7, STEEL)
    c.box(35.7, 61.8, 36.3, 62.2, 8, 8.4, RUST)
    c.box(35.98, 61.98, 36.02, 62.02, 5.9, 8, DARK, 0)
    for y in (57, 58.4, 65.6, 67):
        c.thing('out_water_barrel', 43.4, y, F, y, 1)
    c.thing('out_bench', 28.6, 60, F, 0, 1)
    c.thing('out_bench', 28.6, 63.4, F, 0, 1)
    c.thing('pwr_circulation_pump', 42.6, 62, F, -math.pi / 2, 1, 2)
    c.pipe((43.9, 62, 4.6), (42.9, 62, 4.6), .16, 2)
    c.lamp(36, 62, 2.6, 12, 6500, 2, 2, 0, (.25, .8, .75), 0)        # under the hole: the water is lit from below
    c.model(CAT['lamp_bulkhead']['slot'], 36, 67.2, 1.2, .5, .17, .26, math.pi, 0, emissive=3)
    c.bulkhead(28.06, 58, 7.2, math.pi / 2, 9, 3000, 1.2, None, 0, 1)
    c.bulkhead(43.94, 60.4, 7.2, -math.pi / 2, 9, 3000, 1.1)
    c.bulkhead(28.06, 66, 7.2, math.pi / 2, 7, 3000, .8, None, .6)
    # Divers down: a switch, a clock, and a red lamp that says so to anybody leaning over.
    c.signal('switch', 28.1, 57, F + 1.2, math.pi / 2, out='fathom_divers', prompt='DIVERS%20DOWN')
    c.signal('clock', 28.08, 57, F + 3.2, math.pi / 2, hears='fathom_divers', out='fathom_beacon', seconds=.8)
    c.cable((28.04, 57.2, F + 1.5), (28.04, 57.2, F + 3.3), 'fathom_divers', 1.01)
    c.cable((28.04, 57.1, F + 3.6), (32.1, 61.9, 8.66), 'fathom_beacon')
    c.lamp(34, 62.35, 8, 9, 2400, 2.2, 0, 0, (1, .16, .08), 0)
    c.dims(34, 62.35, 'fathom_beacon')
    c.thing('lamp_bulkhead', 34, 62.33, 8.42, 0, 0)
    c.wear(7, 32, 58, 40, 58, 1.6, .9, F)
    c.wear(7, 32, 66, 40, 66, 1.6, .9, F)
    c.wear(3, 28.6, 67, 43, 67.4, 1.2, .9, F)
    c.wear(3, 44, 57, 44, 67, .5, .9, 4.4)
    c.paper(28.6, 61.7, F + .02, 0, 'DIVING ROTA', 'Out by the pool, back by the lock, never alone.', 'The last six lines are all one name.', 1)
    c.rmc(30.4, 66.8, 'CREATURE', '4', '@X', '@Y', F, '1', '50')
    c.rmc(42.6, 59.6, 'PICKUP', '9', '@X', '@Y', F + .02)
    c.rmc(29, 66.6, 'PICKUP', '2', '@X', '@Y', F + .02)


def lock(c):
    """East: two hatches. Each waits for the water, not for you."""
    c.box(46, 33.4, 51.2, 38.8, 3.4, F, GRATE)
    c.box(46.6, 33.4, 51.2, 38.8, 7.2, 8, CAST)
    c.wall(0, 33.4, .6, 46.6, 51.2, F, 7.2, WETCON)
    c.wall(0, 38.2, .6, 46.6, 51.2, F, 7.2, WETCON)
    c.wall(1, 50.4, .8, 34, 38.2, F, 7.2, WETCON, [(35.2, 37, F, F + 2.6)])
    c.dry(46.6, 33.4, 50.8, 38.8, F, 7.2, 'THE LOCK', flood='fathom_lock', full='fathom_lock_full', floodtime=7)
    c.door(1, 46.3, 35.2, 37, F, 'fathom_lock_full', 0, 2.6, 'INNER HATCH', 'WATER BEHIND IT', 0)
    c.door(1, 50.8, 35.2, 37, F, 'fathom_lock_full', 100, 2.6, 'OUTER HATCH', 'NOT YET', 0)
    c.switch(45.9, 37.8, F + 1.2, -math.pi / 2, 'LOCK', 'INNER HATCH / OUTER HATCH', 'E: CYCLE', 'fathom_lock')
    c.switch(48.6, 34.06, F + 1.2, 0, 'LOCK', 'INNER HATCH / OUTER HATCH', 'E: CYCLE', 'fathom_lock')
    c.switch(51.3, 37.9, F + 1.2, math.pi / 2, 'LOCK', 'INNER HATCH / OUTER HATCH', 'E: CYCLE', 'fathom_lock')
    c.bulkhead(49.4, 34.05, 6.4, 0, 5, 2200, 1.3, (1, .35, .1))
    c.bulkhead(47.6, 38.15, 6.4, math.pi, 5, 4200, 1)
    c.wear(6, 47, 38.1, 50, 38.1, .35, .9, 5.1)
    c.wear(3, 46.8, 34.1, 50.2, 34.1, .25, .9, 4.3)
    # The step outside, and lamps on posts to the bell.
    c.box(51.2, 33.4, 54.6, 38.8, 3.4, F, WEATHER)
    c.box(51.6, 34, 52.6, 35, 0, 3.4, WEATHER)
    c.box(51.6, 37.2, 52.6, 38.2, 0, 3.4, WEATHER)
    c.box(54.4, 33.4, 54.6, 34.9, F, F + 1, CAST)
    c.box(54.4, 37.3, 54.6, 38.8, F, F + 1, CAST)
    c.bulkhead(51.27, 34.4, 6.6, math.pi / 2, 9, 3000, 1.6)
    for x, y in ((56.4, 33.4), (56.4, 38.8)):
        c.box(x - .07, y - .07, x + .07, y + .07, 0, 3.4, RUST)
        c.model(bc.CAGE_LAMP, x, y, 3.4, .4, .4, .5, 0, 0, emissive=4)
        c.lamp(x, y, 3.7, 9, 3200, 1.6, 2)


def bell(c):
    """It hangs on four legs and has no door. The floor is the door."""
    c.box(58, 33, 64, 34.8, 3.4, F, WETCON)
    c.box(58, 37.2, 64, 39, 3.4, F, WETCON)
    c.box(58, 34.8, 59.8, 37.2, 3.4, F, WETCON)
    c.box(62.2, 34.8, 64, 37.2, 3.4, F, WETCON)
    c.box(58, 33, 64, 39, 7.4, 8, STAIN)
    c.box(58.8, 33.8, 63.2, 38.2, 8, 8.9, CAST)
    c.box(60, 35, 62, 37, 8.9, 10.4, CAST)
    c.wall(0, 33, .5, 58, 64, F, 7.4, WETCON, [(59.6, 62.4, 5, 6.8)])
    c.wall(0, 38.5, .5, 58, 64, F, 7.4, WETCON, [(59.6, 62.4, 5, 6.8)])
    c.wall(1, 58, .5, 33.5, 38.5, F, 7.4, WETCON, [(34.6, 37.4, 5, 6.8)])
    c.wall(1, 63.5, .5, 33.5, 38.5, F, 7.4, WETCON)
    c.glass(0, 33.25, 59.6, 62.4, 5, 6.8, 1.4, 1)
    c.glass(0, 38.75, 59.6, 62.4, 5, 6.8, 1.4, 1)
    c.glass(1, 58.25, 34.6, 37.4, 5, 6.8, 1.4, 1)
    for x in (58.6, 63.4):
        for y in (33.6, 38.4):
            c.box(x - .35, y - .35, x + .35, y + .35, 0, 3.4, RUST)
    c.dry(58, 33, 64, 39, F, 7.4, 'THE BELL')
    c.lamp(61, 36, 7.2, 8, 2700, 1.4, 0, 0, None, 1)
    c.box(60.6, 35.6, 61.4, 36.4, 7.3, 7.4, 25, 0)
    c.lamp(61, 36, 2.4, 8, 6500, 1.4, 2, 0, (.25, .8, .75))
    c.switch(63.4, 36, F + 1.2, -math.pi / 2, 'BREAKER', 'THE WELL', 'E: THROW', 'fathom_breaker')
    c.paper(59, 38, F + .02, .4, 'LAST WATCH', 'The well fills from the bottom and it does not stop until there is air over it.', 'Nobody asked who worked that out, or how.', 2)
    c.rmc(59.1, 33.9, 'PICKUP', '6', '@X', '@Y', F + .02)
    c.rmc(62.9, 34, 'PICKUP', '1', '@X', '@Y', F + .02)
    c.wear(3, 58.7, 34, 58.7, 38, .8, .9, F)
    c.wear(6, 59.8, 38.4, 62.2, 38.4, .25, .9, 4.7)


def well(c):
    """North. Nine metres of nothing with a gallery round the top."""
    # The passage from the hall.
    c.box(33, 22.6, 39, 25.4, 3.4, F, TERRAZZO)
    c.box(32.4, 22.6, 39.6, 25.4, 9, 9.8, CAST)
    c.wall(1, 32.4, .6, 22.6, 25.4, F, 9, BOARDED)
    c.wall(1, 39, .6, 22.6, 25.4, F, 9, BOARDED)
    c.dry(32.4, 22.3, 39.6, 25.4, F, 9, 'THE WELL')
    c.bulkhead(33.06, 23.3, 7, math.pi / 2, 6, 3000, 1)
    # It listens for whoever is coming, and puts a light on for them. Or it did.
    c.signal('sound', 38.86, 23, F + 1.6, -math.pi / 2, out='fathom_heard', radius=9, seconds=6)
    c.signal('fade', 38.92, 23.6, F + 3.3, -math.pi / 2, hears='fathom_heard', out='fathom_hall_lamp', seconds=1.5)
    c.cable((38.97, 23.1, F + 2), (38.97, 23.5, F + 3.4), 'fathom_heard', 1.02)
    c.cable((38.97, 23.75, F + 3.6), (36.1, 23.7, 8.95), 'fathom_hall_lamp')
    c.pendant(36, 23.7, 9, .5, 8, 2700, 1.6, 0)
    c.dims(36, 23.7, 'fathom_hall_lamp')
    # The room.
    c.box(29.4, 9.4, 42.6, 22.6, 3.4, F, WETCON)
    c.box(29.4, 9.4, 42.6, 22.6, 20, 20.6, BOARDED)
    c.wall(0, 22, .6, 29.4, 42.6, F, 20, BOARDED, [(34, 38, F, F + 4.4)])
    c.wall(0, 9.4, .6, 29.4, 42.6, F, 20, BOARDED, [(32.5, 33.9, 13, 15.8)])
    c.wall(1, 29.4, .6, 10, 22, F, 20, BOARDED, [(12, 20, 14, 19)])
    c.wall(1, 42, .6, 10, 22, F, 20, BOARDED, [(12, 20, 14, 19)])
    c.glass(1, 29.7, 12, 20, 14, 19, 1.6, 2)
    c.glass(1, 42.3, 12, 20, 14, 19, 1.6, 2)
    c.dry(29.4, 9.4, 42.6, 22.3, F, 13, 'THE WELL', flood='fathom_well', full='fathom_well_full', floodtime=26)
    c.dry(29.4, 9.4, 42.6, 22.6, 13, 20, 'THE GALLERY')
    c.door(0, 22.3, 34, 38, F, 'fathom_well_door', 1, 4.4, 'THE WELL', 'NO POWER')
    # The gallery floor, a ring.
    for x1, y1, x2, y2 in ((30, 10, 42, 13), (30, 19, 42, 22), (30, 13, 33, 19), (39, 13, 42, 19)):
        c.box(x1, y1, x2, y2, 12.6, 13, CAST)
    for x, y in ((33, 13), (39, 13), (33, 19), (39, 19)):
        c.box(x - .35, y - .35, x + .35, y + .35, F, 12.6, FORM)
    # A stage half way up, for something to pass on the way.
    c.box(30, 10, 33, 13, 8.2, 8.5, CAST)
    c.thing('lab_specimen_crate', 31.2, 11, 8.5, .3, 1)
    # The valve.
    c.box(35.1, 10, 36.9, 10.5, F, F + 2.2, CAST)
    c.thing('pwr_gate_valve', 34.4, 10.35, F + .9, 0, 0, 1.6)
    c.pipe((34.4, 10.35, 4), (34.4, 10.35, 12.6), .22, 4)
    c.switch(36, 10.55, F + 1.2, 0, 'WELL', 'SEA COCK', 'E: OPEN / SHUT', 'fathom_well')
    c.switch(41.9, 11, 13 + 1.2, -math.pi / 2, 'WELL', 'SEA COCK', 'E: OPEN / SHUT', 'fathom_well')
    c.bulkhead(30.06, 16, 7.2, math.pi / 2, 9, 2600, 1.2, None, 0, 1)
    c.bulkhead(41.94, 16, 9.6, -math.pi / 2, 9, 2600, 1)
    c.bulkhead(36, 21.94, 10.4, math.pi, 8, 2200, 1.1, (1, .3, .1))
    c.pendant(31.5, 20.5, 20, 2.6, 10, 3000, 1.3)
    c.pendant(40.5, 11.5, 20, 2.6, 10, 3000, 1.3)
    for z in (5, 7.4, 9.8):   # tide lines: it has been full before
        c.wear(7, 30.1, 10.4, 30.1, 21.6, .8, .8, z)
        c.wear(3, 30.1, 10.4, 30.1, 21.6, .2, .9, z + .5)
        c.wear(3, 41.9, 10.4, 41.9, 21.6, .2, .9, z + .5)
    c.wear(3, 31, 11, 41, 11, 1.6, .7, 13)
    c.wear(0, 31.4, 20.6, 41, 20.6, 2.4, .95, 13)
    c.thing('fur_armchair', 40.8, 20.8, 13, math.pi * .8, 1)
    c.rmc(39.8, 21.2, 'PICKUP', '0', '@X', '@Y', 13.02)
    c.rmc(30.9, 12.2, 'PICKUP', '2', '@X', '@Y', 8.52)
    c.rmc(40.6, 14, 'CREATURE', '4', '@X', '@Y', 13, '1', '60', 'fathom_well')


def tower(c):
    """Out. Four flights round a square, and the last one ends in weather."""
    c.box(31.9, 1.4, 40.1, 9.4, 0, 12.4, WEATHER)
    c.box(31.9, 1.4, 40.1, 9.4, 12.4, 13, CAST)
    top = 29.4
    c.wall(1, 31.9, .6, 1.4, 9.4, 13, top, BOARDED, [(4, 6.4, 19, 22)])
    c.wall(1, 39.5, .6, 1.4, 9.4, 13, top, BOARDED, [(3.4, 7.6, 20.6, 25)])
    c.wall(0, 1.4, .6, 32.5, 39.5, 13, top, BOARDED, [(34.4, 37.6, 17.6, 21.6)])
    c.wall(0, 9, .4, 32.5, 39.5, 13, 25.7, BOARDED, [(32.5, 33.9, 13, 15.8)])
    c.wall(0, 9, .4, 32.5, 39.5, 25.7, top, BOARDED, [(32.5, 33.9, 26, 28.4)])   # and out
    c.glass(1, 32.2, 4, 6.4, 19, 22, 1.2, 1)
    c.glass(1, 39.8, 3.4, 7.6, 20.6, 25, 1.4, 2)
    c.glass(0, 1.7, 34.4, 37.6, 17.6, 21.6, 1.6, 2)
    c.box(31.4, .9, 40.6, 9.9, top, top + .7, STAIN)
    c.dry(31.9, 1.4, 40.1, 9.4, 13, 26, 'THE STAIR')
    # Landings, then flights: up the west side, along the north, down the east, back along the south.
    for x, y, z in ((32.5, 2, 16.25), (38.1, 2, 19.5), (38.1, 7.6, 22.75), (32.5, 7.6, 26)):
        c.box(x, y, x + 1.4, y + 1.4, z - .3, z, CAST)
    m, _, _ = c.at(36, 5)
    o = m % N * 24
    for x1, y1, x2, y2, b, t, along, rise in ((32.5, 3.4, 33.9, 7.6, 13, 16.25, 1, 0), (33.9, 2, 38.1, 3.4, 16.25, 19.5, 0, 1),
                                              (38.1, 3.4, 39.5, 7.6, 19.5, 22.75, 1, 1), (33.9, 7.6, 38.1, 9, 22.75, 26, 0, 0)):
        c.rec[m].append('STAIR|%d|%s|%s|%s|%s|%s|%s|16|%d|%d|1|0.14' % (m, g(x1 - o), g(y1), g(x2 - o), g(y2), g(b), g(t), along, rise))
    c.box(33.9, 3.4, 38.1, 7.6, 13, top, FORM)       # the newel: it is a wall
    c.bulkhead(33.84, 5.5, 15.6, -math.pi / 2, 7, 3000, 1.2)
    c.bulkhead(36, 3.34, 19, math.pi, 7, 3000, 1.1)
    c.bulkhead(38.16, 5.5, 22.2, math.pi / 2, 7, 3000, 1.1, None, .4)
    c.bulkhead(36, 7.66, 25.4, 0, 7, 3000, 1.1)
    c.wear(3, 32.6, 2.4, 32.6, 9, .3, .9, 16.6, 13.6)
    # The deck.
    c.box(30, 9.4, 44, 16, 25.4, 26, CAST)
    c.box(30, 1.4, 31.9, 9.4, 25.4, 26, CAST)
    for x, y in ((31, 10.4), (43, 10.4), (31, 15), (43, 15), (37, 15)):
        c.box(x - .5, y - .5, x + .5, y + .5, 21.6, 25.4, WEATHER)
    for x1, y1, x2, y2 in ((30, 15.7, 36, 16), (38.4, 15.7, 44, 16), (43.7, 9.4, 44, 15.7), (30, 1.4, 30.3, 15.7)):
        c.box(x1, y1, x2, y2, 26, 26.95, BOARDED)
    c.switch(42.9, 10, 26 + 1.2, 0, 'RADIO', 'SURFACE STATION', 'E: CALL IN', 'fathom_out')
    c.box(42.3, 9.4, 43.5, 9.8, 26, 28.4, STAIN)
    c.pipe((41, 9.9, 26), (41, 9.9, 33), .07, 2)
    c.beacon(41, 9.9, 33.1)
    c.bulkhead(34.8, 9.46, 28.6, 0, 9, 3000, 1.4)


def outside(c, rnd):
    """What has moved in."""
    keep = [(24, 24, 48, 48), (26, 54, 46, 70), (7, 26, 26, 46), (28, 0, 44, 24), (31, 46, 41, 56), (46, 32, 66, 40), (59, 0, 72, 13)]
    clear = lambda x, y, r: all(x < a - r or x > d + r or y < b - r or y > e + r for a, b, d, e in keep)
    beds = [('cave_fungus_bulbs', .7, 1.3), ('cave_fungus_spire', .5, 1), ('cave_fungus_shelf', .5, 1), ('grow_fungal_tower', .8, 1.5), ('rock_mossy', 1.2, 2.6), ('rock_mossy', 1.5, 3), ('fern_big', .8, 1.7), ('fern_big', .8, 1.7), ('fern_a', 1, 2)]
    put = 0
    while put < 190:
        x, y = rnd.uniform(1, 71), rnd.uniform(1, 71)
        # Thick near the glass, where somebody is going to look at it.
        near = min(math.hypot(x - a, y - b) for a, b in ((28, 51), (44, 51), (4, 36), (50, 43), (16, 22), (16, 49), (36, 71), (50, 14), (24, 14), (55, 30)))
        if not clear(x, y, .7) or rnd.random() > max(.12, 1.1 - near / 11):
            continue
        n, lo, hi = rnd.choice(beds)
        named = dict(tint=rnd.choice(['0.5,0.85,0.75', '0.9,0.55,0.5', '0.6,0.7,0.95', '0.45,0.7,0.5'])) if 'rock' not in n else {}
        c.thing(n, x, y, -.05, rnd.uniform(0, 6.28), 0, rnd.uniform(lo, hi), **named)
        put += 1
    # Weed, standing up off the bed in front of every window, taller than a storey.
    vine = CAT['growth_ivy_single']['slot']
    for x, y, w, d, n in ((50.4, 42.4, 2.4, 3.6, 13), (28.4, 50.4, 2.2, 2.4, 9), (43.8, 50.4, 2.2, 2.4, 9), (4.4, 36, 2, 6, 14), (15, 23.4, 6, 1.6, 12), (15, 49, 6, 1.6, 12), (36, 70.8, 6, .6, 9), (26, 16, 1.6, 5, 9), (46, 16, 1.6, 5, 9), (51, 29, 2, 3, 7), (58, 48, 4, 5, 12)):
        for _ in range(n):
            h = rnd.uniform(5, 12.5)
            c.model(vine, x + rnd.uniform(-w, w), y + rnd.uniform(-d, d), -.1, rnd.uniform(.7, 1.2), rnd.uniform(.3, .5), h, rnd.uniform(0, 6.28), 0, tint=rnd.choice(['0.45,0.8,0.5', '0.6,0.75,0.35', '0.35,0.65,0.55']))
    # And stone, further out, for them to stand in front of.
    for x, y, s in ((58.6, 48.6, 2.0), (52.6, 21, 3.2), (2.6, 28.4, 2.4), (20.4, 53.6, 2.2), (24.4, 6.6, 3.2), (3, 45.6, 2.8), (45.4, 60.6, 1.8), (22.6, 65, 2.6)):
        r = CAT['cave_rock_column']
        c.model(r['slot'], x, y, -.5, r['width'] * s, r['depth'] * s, r['height'] * s * rnd.uniform(.9, 1.5), x, 1)
    # Lamps the divers left on stakes, seen from the windows.
    for x, y, gel in ((28.6, 50.6, (.3, .75, .9)), (44.4, 51, (.3, .75, .9)), (5.6, 36, (.35, .9, .65)), (50.6, 43, (.3, .7, .95)), (15.6, 24, (.35, .9, .65)), (15.6, 47.4, (.3, .75, .9)),
                      (36, 70.6, (.3, .75, .9)), (47, 14, (.3, .7, .95)), (25.6, 15, (.3, .7, .95)), (54, 28, (.3, .75, .9)), (22, 60, (.3, .75, .9)), (50, 62, (.35, .9, .65))):
        c.box(x - .05, y - .05, x + .05, y + .05, -.2, 1.5, RUST)
        c.model(bc.CAGE_LAMP, x, y, 1.5, .34, .34, .42, 0, 0, emissive=5, tint='%s,%s,%s' % gel)
        c.lamp(x, y, 2, 12, 6500, 2.4, 2, 0, gel)
    # Bits of the house the sea has had back.
    for x, y, w, h in ((52, 45, 2.2, 1.4), (22.4, 53, 1.6, 2.2), (49, 20, 1.8, 3), (18, 17, 2.6, 1.2)):
        c.box(x, y, x + w, y + 1, -.4, h, WEATHER)
        c.box(x + .3, y + .1, x + .55, y + .9, h, h + .8, RUST)
    # Snow. It is not snow.
    for x, y, w, d in ((4, 36, 3, 9), (15, 22, 7, 2.4), (15, 48, 7, 2.4), (28.5, 50.8, 3, 3), (43.5, 50.8, 3, 3), (36, 70.6, 7, 1), (51, 43, 3, 4), (55, 29.6, 5, 3), (26, 15, 2.6, 7), (46, 15, 2.6, 7), (55, 58, 7, 8)):
        c.rmc(x, y, 'EMITTER', '@X', '@Y', 1.5, w, d, 11, '0.1', '0.015', '0.2', '26', '4', '0.6')


def main():
    rnd = random.Random(1961)
    c = House()
    shell(c, rnd)
    hall(c)
    garden(c)
    pool(c)
    lock(c)
    bell(c)
    well(c)
    tower(c)
    outside(c, rnd)
    # The well's door: open once there is power and while it is dry, shut the moment the cock is.
    c.event(4, 'fathom_open', [('fathom_breaker', '=', 1), ('fathom_well', '=', 0), ('fathom_well_full', '=', 0)], [('STATE', 'fathom_well_door', 1), ('STATE', 'fathom_power', 1)], 1, 'campaign')
    c.event(4, 'fathom_shut', [('fathom_well', '=', 1)], [('STATE', 'fathom_well_door', 0), ('SHAKE', '0.5')], 1, 'campaign')
    c.event(4, 'fathom_arrive', [], [('TIP', 'The lift that brought you is gone. There is a stair to the surface, past the well.', 7)], 0, 'map')
    c.event(4, 'fathom_dead', [('fathom_breaker', '=', 0)], [('TIP', 'The well has no power. The cable runs out through the east wall.', 6)], 0, 'box', (9, 2, 15, 6))
    c.event(5, 'fathom_lit', [('fathom_breaker', '=', 1)], [('TIP', 'Something in the house started up.', 5), ('CHECKPOINT',)], 0, 'campaign')
    c.event(3, 'fathom_pane', [('fathom_garden', '=', 1)], [('SHAKE', '0.8')], 0, 'campaign')
    c.event(1, 'fathom_home', [('fathom_out', '=', 1)], [('MESSAGE', 'SURFACE STATION: SAY AGAIN? THERE HAS BEEN NOBODY DOWN THERE FOR ELEVEN YEARS.', 7), ('COMPLETE',)], 0, 'campaign')
    # Which way the cable goes is a thing you can see.
    for a, b in (((39.2, 25.9, 8.2), (45.8, 25.9, 8.2)), ((45.9, 26, 8.2), (45.9, 33.3, 8.2)), ((46.6, 33.2, 8.2), (57.9, 33.2, 8.2))):
        c.pipe(a, b, .07, 19)
    c.rmc(45.4, 41.4, 'AMBIENT', 'radio_static', '@X', '@Y', up(5.6), .35, 7)
    c.rmc(36, 36, 'AMBIENT', 'drone', '@X', '@Y', up(8), .5, 22)
    c.rmc(36, 40, 'AMBIENT', 'metal_moan', '@X', '@Y', up(12), .7, 30, '1', 26, 10)
    c.rmc(36, 62, 'AMBIENT', 'water_drip', '@X', '@Y', up(6), .6, 12)
    c.rmc(12, 34, 'AMBIENT', 'metal_creak', '@X', '@Y', up(8), .6, 16, '1', 18, 8)
    c.rmc(36, 16, 'AMBIENT', 'metal_tapping', '@X', '@Y', up(5), .4, 14)

    lines = ['--- CUSTOM_CAMPAIGN_DATA_START ---', '# Generated by tools/campaign/make_fathom_house.py: edit the script, not this file.', 'FORMAT|2', 'CAMPAIGN|FATHOM HOUSE|4']
    names = ['North Shelf', 'The Well', 'The Rock', 'The Garden', 'The Hall', 'The Lock and the Bell', 'South Shelf', 'The Pool', 'The Mains']
    spawns = {4: (12, 19.4, F), 3: (22.3, 12.3, F), 7: (12, 9, F), 1: (12, 21, F), 5: (3, 12, F)}
    for m in range(N * N):
        col, row = m % N, m // N
        x, y, z = spawns.get(m, (12, 12, 0))
        # Outdoors: the sky is up there somewhere. The haze is the air's; the water brings its own.
        lines.append('MAP|%d|%s|%d|%d|%s|%s|%s|1|60|0.16|zone_overcast|%d|%d|%d|%d|0|-1|0|0|-1.571|0|0|0.1|0.16|0.19|0.012|0.35|120' % (
            m, names[m], col * 24, row * 24, g(x), g(y), g(z), row > 0, row < N - 1, col > 0, col < N - 1))
        lines.append('LAYER|%d|0|Seabed|0|0' % m)
        lines += ['ROW|%d|0|%d|%s' % (m, r, '.' * 24) for r in range(24)]
        lines += ['MATERIAL|%d|%s' % (m, t) for t in MATERIALS]
        lines.append('WATER|%d|0|0|24|24|%s|%s|0|clarity=32|colour=#1f6f78|waves=1.4|foam=0.4' % (m, g(up(-6)), g(up(SEA))))
        lines += [r for r in c.rec[m] if r]
    lines += ['TERRAIN|1961|-24|4.5|17|0.5',
              'TERRAIN_FLAT|7|25|66|70|-24|5', 'TERRAIN_FLAT|23|0|52|26|-24|5',
              'TERRAIN_FLAT|63|0|72|8|10|9', 'TERRAIN_FLAT|0|0|1|72|-9|5', 'TERRAIN_FLAT|0|0|12|3|-3|7',
              'GROUND|0|0|72|72|6|0', '--- CUSTOM_CAMPAIGN_DATA_END ---']
    with open(OUT, 'w', newline='\n') as fh:
        fh.write('\n'.join(lines) + '\n')
    count = {}
    for l in lines:
        count[l.split('|')[0]] = count.get(l.split('|')[0], 0) + 1
    print('wrote', os.path.normpath(OUT), len(lines), 'lines', {k: v for k, v in count.items() if k not in ('ROW', 'MAP', 'LAYER')})


if __name__ == '__main__':
    main()
