"""The Starter Map: the Museum of What a Map Can Be, an art and science museum.

The lined-up exhibits it replaces are make_starter_map.py's "Starter Map (old)" until they have all moved in.

  python tools/campaign/make_museum.py        writes "custom maps/Starter Map.rmc"

First slice, to be judged before the rest of the exhibits move in:
  THE PARK          from the spawn: lawns, a reflecting pool, sculpture, trees
  THE BUILDING      brutalist: board-marked concrete, towers, cantilevered galleries, a canopy on pilotis
  THE GREAT ATRIUM  48 x 48 m under a lattice roof open to the sun: a gallery level, two grand stairs,
                    an orrery over water, a pendulum, natural history cases
  ART AND MATERIALS the north wing: a ribbed hall of niches, one work in each
  THE GLASSHOUSE    the west wing: a botanical garden under glass
  THE SCIENCE HALL  the east wing: physics to knock over, particles on switches, coloured light, sound, doors
  THE NIGHT WING    past the art hall: every creature behind glass, a guarded course to sneak through, a stage
  THE COLLECTION    three floors past the Science Hall: every model, every shape, every kit (museum_collection.py)
  THE WORKSHOP WING east of the rail halt: the old working exhibits, carried over (museum_annex.py)
  THE WATERWORKS    east side of the park, at the end of the cross walk: what is new since v1.9.18 (waterworks.py)
  THE CITY          round the museum: traffic, a car park, gas station, houses, works, rail halt, mine, scrapyard

Coordinates here are WORLD metres. Boxes are cut at the 24 m map edges for you.
"""
import json, math, os, random, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_starter_map as starter          # the house materials and the model catalogue
import museum_collection as halls
import museum_galleries as galleries
import museum_city as city
import museum_annex as annex
import museum_repair
import museum_hills as hills
import waterworks
import museum_garden as garden

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PI, HALF = math.pi, math.pi / 2
rng = random.Random(1907)

MODELS = {n: (slot, w, d, h) for slot, n, w, d, h, _ in starter.models()}
FRONTS = {n: yaw for _, n, w, d, h, yaw in starter.models()}

# ---- materials: the house set, plus the concretes this building is made of --------------------------------
HOUSE = {k: v for k, v in starter.HOUSE.items() if not k.startswith('demo_')}
HOUSE.update({
    # world aligned, so the board marks run on from one pour to the next
    'beton':      (230, 'Board concrete', 41, (176, 172, 164), .45, 1.14, 1.15, 0, 0, 0, 1.4, 1.2, (.3, .1, 0, 60, 60, 60, 0, 1, 0, 0)),
    'beton_dark': (231, 'Wet concrete',   42, (92, 92, 96),    .5,  .95,  1.2,  .1, 0, 0, 1.2, 1.2, (.2, .2, .25, 60, 60, 60, 0, 1, 0, 0)),
    'terrazzo':   (232, 'Terrazzo',       15, (206, 198, 184), .75, 1.15, 1.5,  .55, 0, 0, .3, .5, (0, 0, 0, 120, 70, 60, .6, 1, 0, 0)),
    'oxblood':    (233, 'Gallery red',    15, (120, 34, 30),   .92, 1.0,  .8,   .05, 0, 0, .6, 1),
    'nightwall':  (234, 'Gallery night',  15, (34, 36, 46),    .9,  .9,   .9,   .05, 0, 0, .5, 1),
    'timber':     (235, 'Bench timber',   32, (160, 112, 64),  .6,  1.1,  1.1,  .25, 0, 0, 1, 1),
})


class Museum:
    def __init__(self):
        self.maps = {}                      # (col, row) -> map
        self.world = []
        self.prefabs = []
        self.matches = []
        self.built = None                   # a box the park's planting keeps out of (its dice are rolled all the same)

    # ---- maps ----------------------------------------------------------------------------------------------
    def add(self, col, row, name, outdoor=True, ceiling=4.0, ambient=.3):
        self.maps[(col, row)] = {'col': col, 'row': row, 'name': name, 'outdoor': outdoor, 'ceiling': ceiling,
                                 'ambient': ambient, 'walls': set(), 'records': [], 'index': len(self.maps), 'used': set()}

    def at(self, x, y):
        return self.maps.get((int(x // 24), int(y // 24)))

    def mat(self, m, name):
        slot = HOUSE[name][0]
        m['used'].add(name)
        return slot

    def rec(self, m, *fields):
        m['records'].append('|'.join(starter.f(v) for v in fields))

    # ---- things, placed by world coordinates ----------------------------------------------------------------
    def box(self, x1, y1, x2, y2, z0, z1, name, rail=0, solid=1):
        """A box anywhere; cut at map edges so each map holds its own piece."""
        for (col, row), m in self.maps.items():
            ox, oy = col * 24, row * 24
            a, b, c, d = max(x1, ox), max(y1, oy), min(x2, ox + 24), min(y2, oy + 24)
            if c - a < .005 or d - b < .005:
                continue
            material = self.mat(m, name) if isinstance(name, str) else name
            self.rec(m, 'STRUCT', m['index'], round(a - ox, 3), round(b - oy, 3), round(c - ox, 3), round(d - oy, 3),
                     round(z0, 3), round(z1, 3), rail, material, solid)

    def prim(self, kind, x, y, z, w, d, h, facing, name, solid=1):
        m = self.at(x, y)
        material = self.mat(m, name) if isinstance(name, str) else name
        self.rec(m, 'PRIM', m['index'], kind, x - m['col'] * 24, y - m['row'] * 24, z, w, d, h, facing, material, solid)

    def model(self, name, x, y, z=0, scale=1.0, yaw=None, solid=1):
        slot, w, d, h = MODELS[name]
        yaw = rng.uniform(-PI, PI) if yaw is None else yaw
        if self.built and self.built[0] < x < self.built[2] and self.built[1] < y < self.built[3]:
            return
        m = self.at(x, y)
        self.rec(m, 'FIXTURE', m['index'], slot, x - m['col'] * 24, y - m['row'] * 24, z, w * scale, d * scale,
                 max(h, .01) * scale, yaw, solid)

    def light(self, x, y, z, power=1.2, reach=9, kelvin=3800, gel=None):
        m = self.at(x, y)
        fields = ['LIGHT', m['index'], x - m['col'] * 24, y - m['row'] * 24, z, 0, 0, power, reach, kelvin]
        if gel:
            fields += [0, '', '', '', '', '', '', '', '', '', '', '', *gel]
        self.rec(m, *fields)

    def zone(self, x1, y1, x2, y2, name, title='', level=None):
        m = self.at((x1 + x2) / 2, (y1 + y2) / 2)
        ox, oy = m['col'] * 24, m['row'] * 24
        bottom, top = ('', '') if level is None else (level - .5, level + 4.0)
        self.rec(m, 'ZONE', m['index'], round(max(0, x1 - ox), 3), round(max(0, y1 - oy), 3), round(min(24, x2 - ox), 3),
                 round(min(24, y2 - oy), 3), name[:40], bottom, top, title[:40])

    def piece(self, slot, x, y, z, w, d, h, yaw, solid):
        m = self.at(x, y)
        self.rec(m, 'FIXTURE', m['index'], slot, round(x - m['col'] * 24, 3), round(y - m['row'] * 24, 3), round(z, 3), max(w, .01), max(d, .01), h,
                 round(yaw, 4), solid)

    def sign(self, x, y, z, w, h, title, sub, yaw, accent=0xc8a060):
        m = self.at(x, y)
        self.rec(m, 'SIGN', m['index'], x - m['col'] * 24, y - m['row'] * 24, z, w, h, yaw, title[:28], sub[:34], accent)

    def water(self, x1, y1, x2, y2, bed, top):
        for (col, row), m in self.maps.items():
            ox, oy = col * 24, row * 24
            a, b, c, d = max(x1, ox), max(y1, oy), min(x2, ox + 24), min(y2, oy + 24)
            if c - a > .05 and d - b > .05:
                self.rec(m, 'WATER', m['index'], a - ox, b - oy, c - ox, d - oy, bed, top, 0)

    def wear(self, kind, points, width, amount=1.0):
        """What the floor remembers, along a walked line: 'dust', 'polish' or 'oil'. Each map gets its own length of it."""
        number = ('dust', 'polish', 'oil').index(kind)
        points = points if len(points) > 1 else points * 2
        for (x1, y1), (x2, y2) in zip(points, points[1:]):
            for (col, row), m in self.maps.items():
                ox, oy, t0, t1 = col * 24, row * 24, 0.0, 1.0
                for a, d, low in ((x1, x2 - x1, ox), (y1, y2 - y1, oy)):
                    if abs(d) < 1e-9:
                        t0 = t0 if low <= a <= low + 24 else 2.0
                        continue
                    near, far = sorted(((low - a) / d, (low + 24 - a) / d))
                    t0, t1 = max(t0, near), min(t1, far)
                if t1 < t0 or (t1 - t0 < 1e-6 and (x1, y1) != (x2, y2)):
                    continue
                at = lambda t: (round(x1 + (x2 - x1) * t - ox, 3), round(y1 + (y2 - y1) * t - oy, 3))
                self.rec(m, 'WEAR', m['index'], number, *at(t0), *at(t1), width, amount)

    def stair(self, x1, y1, x2, y2, bottom, top, steps, along_y, ascending, rails=1):
        m = self.at((x1 + x2) / 2, (y1 + y2) / 2)
        ox, oy = m['col'] * 24, m['row'] * 24
        self.rec(m, 'STAIR', m['index'], x1 - ox, y1 - oy, x2 - ox, y2 - oy, bottom, top, steps, along_y, ascending, 0, .16, rails,
                 'tread=%d' % self.mat(m, 'terrazzo'), 'riser=%d' % self.mat(m, 'beton'), 'stringer=%d' % self.mat(m, 'bronze'))

    def curtain(self, x1, y1, x2, y2, z, drop):
        m = self.at(x1, y1)
        ox, oy = m['col'] * 24, m['row'] * 24
        self.rec(m, 'CLOTH', m['index'], 'curtain', x1 - ox, y1 - oy, z, x2 - ox, y2 - oy, z, 'drop=%g' % drop)

    def loose(self, name, x, y, z, scale=1.0, yaw=0.0):
        """A prop you can pick up, shoot and knock over. Returns its number on its map (joints name it by that)."""
        slot, w, d, h = MODELS[name]
        m = self.at(x, y)
        number = sum(1 for r in m['records'] if r.startswith('CLUTTER|'))
        self.rec(m, 'CLUTTER', m['index'], 7, x - m['col'] * 24, y - m['row'] * 24, z, yaw, slot, w * scale, d * scale, h * scale, 0, 0, '')
        return number

    def hang(self, m, name, x, y, z, scale, from_):
        n = self.loose(name, x, y, z, scale)
        ox, oy = m['col'] * 24, m['row'] * 24
        top = MODELS[name][3] * scale
        self.rec(m, 'JOINT', m['index'], 'rope', n, -1, x - ox, y - oy, z + top, from_[0] - ox, from_[1] - oy, from_[2], 'radius=0.012')

    def terminal(self, x, y, z, title, line1, line2, state, yaw, toggle=1):
        m = self.at(x, y)
        self.rec(m, 'TERMINAL', m['index'], x - m['col'] * 24, y - m['row'] * 24, z, 1, title, line1, line2, state, toggle if state else 0, '', yaw)

    def emitter(self, x, y, z, dx, dy, rise, rate, radius, growth, count, kind, strength, state):
        m = self.at(x, y)
        self.rec(m, 'EMITTER', m['index'], x - m['col'] * 24, y - m['row'] * 24, z, dx, dy, rise, rate, radius, growth, count, kind, strength,
                 state, 1, 1, '', '', '')

    def ambient(self, name, x, y, z, volume, reach):
        m = self.at(x, y)
        self.rec(m, 'AMBIENT', m['index'], name, x - m['col'] * 24, y - m['row'] * 24, z, volume, reach, 0, '', '', '', '')

    def local(self, x, y):
        m = self.at(x, y)
        return m, round(x - m['col'] * 24, 3), round(y - m['row'] * 24, 3)

    def creature(self, kind, x, y, wake, health=60):
        m, lx, ly = self.local(x, y)
        self.rec(m, 'CREATURE', m['index'], kind, lx, ly, 0, '', health, wake)

    def actor(self, m, timer, visual, keys, scale=1.6):
        """keys: (ms, x, y, z, yaw, clip, phase) in world metres. Returns the actor's number on its map."""
        number = sum(1 for r in m['records'] if r.startswith('ACTOR|'))
        self.rec(m, 'ACTOR', m['index'], timer, visual, scale, 0, 0, number)
        for ms, x, y, z, yaw, clip, phase in keys:
            self.rec(m, 'ACTOR_KEY', m['index'], number, ms, round(x - m['col'] * 24, 3), round(y - m['row'] * 24, 3), z, yaw, clip, phase)
        return number

    def clock(self, m, name, box=(0, 0, 24, 24), ms=60000, loop=1):
        """A timer that starts when the player stands in the box (map metres)."""
        self.rec(m, 'TIMED_SEQUENCE', m['index'], name, name + '_done', *box, -100, 100, ms, ms, 0, 0, 0, 0, 1, loop)

    def event(self, m, name, box, *actions):
        self.rec(m, 'SCRIPT_EVENT', m['index'], name, *box, -1, 5, '', 1, 0)
        for a in actions:
            self.rec(m, 'SCRIPT_ACTION', m['index'], name, *a)

    def gated_light(self, x, y, z, state, power, reach, kelvin, gel=(1, 1, 1)):
        m, lx, ly = self.local(x, y)
        gate = (state, 1, 0) if state else ('', '', '')
        self.rec(m, 'LIGHT', m['index'], lx, ly, z, 0, 0, power, reach, kelvin, 0, *gate, '', '', '', '', '', '', '', '', *gel)

    def pane(self, x1, y1, x2, y2, z0, z1):
        """A real pane of glass: it shows as glass, and a round breaks that pane alone."""
        m = self.at((x1 + x2) / 2, (y1 + y2) / 2)
        ox, oy = m['col'] * 24, m['row'] * 24
        # the engine keeps panes 30 cm in from a map's edge
        a, b, c, d = max(.3, x1 - ox), max(.3, y1 - oy), min(23.7, x2 - ox), min(23.7, y2 - oy)
        if c - a > .02 and d - b > .02:
            self.rec(m, 'BREAKABLE', m['index'], round(a, 3), round(b, 3), round(c, 3), round(d, 3), z0, z1, 17, 20, 0, '', 'museum_never')

    # ---- writing ---------------------------------------------------------------------------------------------
    def text(self, start, spawn):
        out = ['--- CUSTOM_CAMPAIGN_DATA_START ---', 'FORMAT|2', 'CAMPAIGN|STARTER MAP|%d' % start]
        # flat ground everywhere outdoors, so lawns and paths are painted, not sculpted
        out.append('TERRAIN|7|0|0|60|0|fine=1')
        out += self.world
        out += self.matches
        out += self.prefabs
        keys = sorted(self.maps, key=lambda k: self.maps[k]['index'])
        for key in keys:
            m = self.maps[key]
            col, row = key
            opened = [int((col + dx, row + dy) in self.maps) for dx, dy in ((0, -1), (0, 1), (-1, 0), (1, 0))]
            if m.get('raw'):
                # a carried-over room: its own records, moved to its place in the museum
                f = list(m['raw']['map'])
                f[1], f[3], f[4] = str(m['index']), str(col * 24), str(row * 24)
                f[12:16] = [str(v) for v in opened]
                out.append('|'.join(f))
                for line in m['raw']['lines']:
                    line = list(line)
                    line[1] = str(m['index'])
                    if line[0] == 'ROW' and line[2] == '0':
                        line[4] = m['raw']['rows'][int(line[3])]
                    out.append('|'.join(line))
                continue
            sx, sy, yaw = (spawn[0] - col * 24, spawn[1] - row * 24, -HALF) if m['index'] == start else (12, 12, 0)
            sky = 'psx_clear_day' if m['outdoor'] else 'industrial_night'
            out.append('|'.join(starter.f(v) for v in ['MAP', m['index'], 'Starter Map / ' + m['name'], col * 24, row * 24, sx, sy, 0,
                        int(m['outdoor']), m['ceiling'], m['ambient'], sky, *opened, 0, -1, 0, 0, yaw, 0, 0, '', '', '', '', '', 170]) + waterworks.map_fields(m['name']))
            out.append('LAYER|%d|0|Ground floor|0|0' % m['index'])
            for y in range(24):
                out.append('ROW|%d|0|%d|%s' % (m['index'], y, ''.join('#' if (x, y) in m['walls'] else 'B' if (x, y) in m.get('drums', ()) else '.' for x in range(24))))
            # materials first: a record may only wear what its map declares
            for name in sorted(m['used'], key=lambda n: HOUSE[n][0]):
                entry = HOUSE[name]
                slot, label, base, dye, tint, bright, contrast, shine, metal, glow, bumps, size = entry[:12]
                tail = entry[12] if len(entry) > 12 else ()
                out.append('|'.join(starter.f(v) for v in ['MATERIAL', m['index'], slot, label, base, *dye, tint, bright, contrast,
                                                           shine, metal, glow, bumps, size, *tail]))
            out += m['records']
        out.append('--- CUSTOM_CAMPAIGN_DATA_END ---')
        return 'META_LEVEL_NAME: Starter Map\n' + '\n'.join(out) + '\n'


# =============================================================================================================
# World layout (24 m cells):   col 0 = x 0..24, col 3 = x 72..96
#   row 0  north lawn          row 1  ART AND MATERIALS wing (cols 1-2)
#   rows 2-3  THE ATRIUM (cols 1-2), THE GLASSHOUSE (col 0)
#   rows 4-5  THE PARK
AX1, AY1, AX2, AY2 = 24, 48, 72, 96          # the atrium
CX, CY = 48, 72                              # its middle
GALLERY = 5.2                                # the gallery floor
ROOF = 17.0                                  # the lattice


def build():
    s = Museum()
    for row in range(8):
        for col in range(10):
            night = row == 1 and col in (3, 4)
            held = row in (2, 3) and 4 <= col <= 7
            indoor = night or (row == 1 and col in (1, 2)) or (row in (2, 3) and col == 3)
            name = ('Collection' if held else 'Yard' if col >= 8 or (col >= 5 and row != 1 and not held) else 'Night Wing' if night else 'Art and Materials' if indoor and col < 3 else 'Science Hall' if indoor else 'Atrium' if row in (2, 3) and col in (1, 2) else
                    'Glasshouse' if row in (2, 3) and col == 0 else 'Park' if row >= 4 else 'Grounds')
            s.add(col, row, name, outdoor=not indoor, ceiling=6.5 if night else (11.0 if col == 3 else 9.0) if indoor else 29.0 if held else 4.0,
                  ambient=.2 if night else (.36 if col == 3 else .22) if indoor else .42 if held else .34)
    atrium(s)
    wing(s)
    science(s)
    nightwing(s)
    floors(s)
    halls.glasshouse(s, rng, MODELS)
    catalogue = starter.models()
    big = {n for _, n, w, d, h, _ in catalogue if max(w, d) > 5 or h > 5.5}
    halls.structure(s)
    left = galleries.galleries(s, catalogue, big)
    halls.kit_floor(s, {n: slot for slot, n, *_ in catalogue})
    kinds = starter.prim_kinds()
    halls.shapes_walk(s, kinds, starter.prim_size)
    city.build(s, catalogue, big, rng)
    print('collection: %d shapes, indoor models without a home: %s' % (len(kinds), left or 'none'))
    placed = annex.annex(s)
    annex.facade(s, placed)
    s.models_by_name = MODELS
    hills.build(s, rng)
    garden.build(s)
    # woods past every closed edge, so the world ends in trees rising out of sight
    s.world.append('HORIZON|70|7|8|121,122,118,121,122,120')
    shell(s)
    s.built = (69.5, 98, 98.5, 146.5)
    park(s)
    s.built = None
    works(s)
    return s


def atrium(s):
    # ---- floor: terrazzo, ringed in basalt and brass, an axis from the door to the wing -----------------------
    s.box(AX1, AY1, AX2, AY2, -.4, .02, 'terrazzo')
    for half, width, name in ((20, .5, 'basalt'), (13, .18, 'brass'), (10.5, .7, 'basalt'), (7.6, .18, 'brass')):
        for a in ((CX - half, CY - half, CX + half, CY - half + width), (CX - half, CY + half - width, CX + half, CY + half),
                  (CX - half, CY - half, CX - half + width, CY + half), (CX + half - width, CY - half, CX + half, CY + half)):
            s.box(*a, -.4, .03, name)
    s.box(CX - 2.2, CY + 7.6, CX + 2.2, AY2, -.4, .032, 'limewash')
    s.box(CX - 2.2, AY1, CX + 2.2, CY - 7.6, -.4, .032, 'limewash')

    # ---- walls: deep board concrete, tall slots of glass between fins, an arch each to the wings ---------------
    def wall(side):
        """side N/S/E/W. t runs along it, d inward from it."""
        def put(t1, t2, d1, d2, z0, z1, name):
            if side == 'N': s.box(AX1 + t1, AY1 + d1, AX1 + t2, AY1 + d2, z0, z1, name)
            elif side == 'S': s.box(AX1 + t1, AY2 - d2, AX1 + t2, AY2 - d1, z0, z1, name)
            elif side == 'W': s.box(AX1 + d1, AY1 + t1, AX1 + d2, AY1 + t2, z0, z1, name)
            else: s.box(AX2 - d2, AY1 + t1, AX2 - d1, AY1 + t2, z0, z1, name)
        door = {'N': (19, 29), 'S': (18, 30), 'W': (19, 29), 'E': (19, 29)}[side]
        pieces = [(0, 48)] if not door else [(0, door[0]), (door[1], 48)]
        for t1, t2 in pieces:
            put(t1, t2, 0, .6, 0, ROOF + 1.6, 'beton')
        if door:
            put(door[0], door[1], 0, .6, 8.2, ROOF + 1.6, 'beton')           # over the opening
            put(door[0] - .8, door[0], 0, 1.4, 0, 8.2, 'beton_dark')         # a deep reveal
            put(door[1], door[1] + .8, 0, 1.4, 0, 8.2, 'beton_dark')
            put(door[0] - .8, door[1] + .8, 0, 1.4, 7.4, 8.2, 'beton_dark')
            put(door[0], door[1], 1.4, 1.5, 7.4, 7.55, 'brass')
        for n in range(1, 12):                                                # fins, and glass high between them
            t = n * 4
            if door and door[0] - 1.5 < t < door[1] + 1.5:
                continue
            put(t - .22, t + .22, .6, 1.5, GALLERY, ROOF + .2, 'beton')
        for n in range(12):
            t = n * 4 + 2
            if door and door[0] - 1.5 < t < door[1] + 1.5:
                continue
            put(t - 1.1, t + 1.1, .6, .66, 10.2, 14.8, 'glazing')
            put(t - 1.15, t + 1.15, .6, .8, 10.05, 10.2, 'brass')

    for side in 'NSEW':
        wall(side)

    # ---- the gallery: a seven metre deck round all four sides on round columns, brass-topped balustrade ---------
    deck = 7.0
    for a in ((AX1 + .6, AY1 + .6, AX2 - .6, AY1 + deck), (AX1 + .6, AY2 - deck, AX2 - .6, AY2 - .6),
              (AX1 + .6, AY1 + deck, AX1 + deck, AY2 - deck), (AX2 - deck, AY1 + deck, AX2 - .6, AY2 - deck)):
        s.box(*a, GALLERY - .45, GALLERY - .02, 'beton')
        s.box(*a, GALLERY - .02, GALLERY, 'timber')
    inner1, inner2 = AX1 + deck, AX2 - deck
    jnner1, jnner2 = AY1 + deck, AY2 - deck
    stairs_gap = ((AX1 + 10.0, AX1 + 12.8), (AX2 - 12.8, AX2 - 10.0))     # where the two stairs arrive (south edge)
    for a, b in ((inner1, inner2),):
        for y in (jnner1,):                                                  # north balustrade
            s.box(a, y - .05, b, y + .05, GALLERY, GALLERY + 1.05, 'bronze', rail=1)
        x = a
        for lo, hi in stairs_gap:                                            # south balustrade, open at the stairs
            s.box(x, jnner2 - .05, lo, jnner2 + .05, GALLERY, GALLERY + 1.05, 'bronze', rail=1)
            x = hi
        s.box(x, jnner2 - .05, b, jnner2 + .05, GALLERY, GALLERY + 1.05, 'bronze', rail=1)
    for x in (inner1, inner2):
        s.box(x - .05, jnner1, x + .05, jnner2, GALLERY, GALLERY + 1.05, 'bronze', rail=1)
    for t in range(0, 35, 5):                                                # columns under the deck's edge
        for x, y in ((inner1 + t, jnner1), (inner1 + t, jnner2), (inner1, jnner1 + t), (inner2, jnner1 + t)):
            if any(lo - .4 < x < hi + .4 for lo, hi in stairs_gap) and y == jnner2:
                continue
            if abs(x - CX) < 3 and y in (jnner1, jnner2):
                continue                                                     # keep the axis open
            s.prim('octagon', x, y, 0, .7, .7, GALLERY - .45, 0, 'limewash')
            s.box(x - .55, y - .55, x + .55, y + .55, GALLERY - .75, GALLERY - .45, 'bronze')
    # two grand stairs, climbing toward the south gallery
    for lo, hi in stairs_gap:
        s.stair(lo, jnner2 - 8.4, hi, jnner2, 0, GALLERY, 26, 1, 1)
        s.box(lo - .25, jnner2 - 8.4, lo, jnner2 - 8.0, 0, 1.3, 'basalt')
        s.box(hi, jnner2 - 8.4, hi + .25, jnner2 - 8.0, 0, 1.3, 'basalt')

    # ---- the roof: a deep lattice open to the sky; its shadows move across the floor with the sun -----------------
    for n in range(0, 13):
        t = n * 4
        s.box(AX1 + t - .14, AY1, AX1 + t + .14, AY2, ROOF, ROOF + .9, 'beton', solid=0)
        s.box(AX1, AY1 + t - .14, AX2, AY1 + t + .14, ROOF, ROOF + .9, 'beton', solid=0)
    for n in range(0, 12):
        t = n * 4 + 2
        s.box(AX1 + t - .03, AY1, AX1 + t + .03, AY2, ROOF + .88, ROOF + .96, 'bronze', solid=0)
        s.box(AX1, AY1 + t - .03, AX2, AY1 + t + .03, ROOF + .88, ROOF + .96, 'bronze', solid=0)

    # ---- the orrery: a gilt sun on a column in a round pool, its worlds on rods at their distances ----------------
    for r, h, name in ((6.4, .5, 'basalt'), (6.0, .52, 'brass')):
        for k in range(32):
            a = 2 * PI * k / 32
            x, y = CX + r * math.cos(a), CY + r * math.sin(a)
            w = .72 if name == 'basalt' else .16
            s.box(x - w, y - w, x + w, y + w, 0, h, name)
    s.water(CX - 5.4, CY - 5.4, CX + 5.4, CY + 5.4, 0, .42)
    s.prim('octagon', CX, CY, 0, 2.2, 2.2, .9, 0, 'basalt')
    s.prim('octagon', CX, CY, .9, .5, .5, 5.6, 0, 'bronze')
    s.prim('dome', CX, CY, 6.5, 2.6, 2.6, 2.2, 0, 'gilt')
    s.box(CX - 1.35, CY - 1.35, CX + 1.35, CY + 1.35, 6.35, 6.5, 'brass', solid=0)
    for radius, angle, z, size, name in ((2.3, .4, 5.4, .5, 'ember'), (3.2, 2.1, 6.2, .75, 'verdigris'), (4.1, 3.8, 5.0, .9, 'mint'),
                                         (5.0, 5.2, 7.2, .6, 'enamel'), (5.9, 1.2, 4.4, 1.3, 'chrome'), (6.8, 4.5, 8.2, 1.0, 'obsidian')):
        x, y = CX + radius * math.cos(angle), CY + radius * math.sin(angle)
        for k in range(18):                                                   # the orbit, in short brass strokes
            a = angle - .1 * k
            ox, oy = CX + radius * math.cos(a), CY + radius * math.sin(a)
            s.box(ox - .05, oy - .05, ox + .05, oy + .05, z - .06, z - .02, 'brass', solid=0)
        s.box(min(CX, x), CY - .03, max(CX, x), CY + .03, z - .1, z - .05, 'bronze', solid=0)
        s.box(x - .03, min(CY, y), x + .03, max(CY, y), z - .1, z - .05, 'bronze', solid=0)
        s.prim('dome', x, y, z, size, size, size * .8, 0, name, solid=0)
        s.prim('dome', x, y, z - .02, size * .9, size * .9, .05, 0, name, solid=0)

    # ---- natural history round the floor: gems, crystals, a stone tree, an ore cart ------------------------------
    def case(x, y, title, sub, items, glass=True):
        s.box(x - 1.15, y - .75, x + 1.15, y + .75, 0, .8, 'basalt')
        s.box(x - 1.2, y - .8, x + 1.2, y + .8, .8, .86, 'brass')
        for name, dx, dy, scale in items:
            s.model(name, x + dx, y + dy, .86, scale, solid=0)
        if glass:
            for a in ((x - 1.1, y - .7, x + 1.1, y - .68), (x - 1.1, y + .68, x + 1.1, y + .7),
                      (x - 1.1, y - .7, x - 1.08, y + .7), (x + 1.08, y - .7, x + 1.1, y + .7)):
                s.box(*a, .86, 1.9, 17)
        s.zone(x - 2.2, y - 1.8, x + 2.2, y + 1.8, '%s / %s' % (title, sub))
        s.sign(x, y + .82, .45, 1.9, .34, title, sub, 0)

    case(CX - 12, CY - 9, 'MINERALS', 'gem piles', [('cave_gem_pile_blue', -.45, 0, .8), ('cave_gem_pile_red', .45, 0, .8)])
    case(CX + 12, CY - 9, 'RESONANCE', 'crystals', [('res_crystal_s', -.5, 0, 1), ('res_crystal_m', .45, 0, .6)])
    case(CX - 12, CY + 3, 'SPECIMENS', 'cabinet and fish', [('lab_specimen_cabinet', -.4, 0, .45), ('cave_fish_skeleton', .5, 0, 1.6)])
    case(CX + 12, CY + 3, 'SPOIL', 'what the mine left', [('rock_small', 0, 0, .55)])
    s.model('cave_calcified_tree', CX - 15.5, CY - 13.5, 0, .55)
    s.model('cave_calcified_tree', CX + 15.5, CY - 13.5, 0, .55)
    s.model('mine_ore_cart', CX + 14.5, CY + 12, 0, 1.2, yaw=.7)
    s.model('turbine_casing', CX - 14.5, CY + 12, 0, .9, yaw=0)
    for x, y in ((CX - 9, CY), (CX + 9, CY), (CX, CY + 9.2), (CX, CY - 9.2)):
        along_x = x == CX
        if along_x:
            s.box(x - 1.2, y - .25, x + 1.2, y + .25, .34, .46, 'timber')
            for dx in (-1.0, 1.0):
                s.box(x + dx - .1, y - .2, x + dx + .1, y + .2, 0, .34, 'basalt')
        else:
            s.box(x - .25, y - 1.2, x + .25, y + 1.2, .34, .46, 'timber')
            for dy in (-1.0, 1.0):
                s.box(x - .2, y + dy - .1, x + .2, y + dy + .1, 0, .34, 'basalt')
    # A pendulum on a seventeen metre line over a brass dial. It starts drawn aside, so it is swinging when you walk
    # in. Shoot the weight to give it another push, or the line to bring it down.
    px, py = CX - 12, CY - 3
    for r_ in (1.0, 2.2, 3.4):
        for k in range(28):
            a = 2 * PI * k / 28
            s.box(px + r_ * math.cos(a) - .07, py + r_ * math.sin(a) - .07, px + r_ * math.cos(a) + .07, py + r_ * math.sin(a) + .07, 0, .04, 'brass', solid=0)
    pm = s.at(px, py)
    s.hang(pm, 'mine_barrel', px + 3.0, py, 1.5, .6, (px, py, ROOF))
    s.zone(px - 3.6, py - 3.6, px + 3.6, py + 3.6, 'PENDULUM / a rope joint, swinging')
    # trees in concrete planters round the pool, and the front desk
    for x, y in ((CX - 8.4, CY - 8.4), (CX + 8.4, CY - 8.4), (CX - 8.4, CY + 8.4), (CX + 8.4, CY + 8.4)):
        s.box(x - 1.1, y - 1.1, x + 1.1, y + 1.1, 0, .75, 'beton_dark')
        s.box(x - .95, y - .95, x + .95, y + .95, .75, .76, 'rust')
        s.model('leafy_a' if x < CX else 'leafy_b', x, y, .7, 1.05, solid=0)
        for dx, dy in ((-.6, .5), (.6, -.5), (.4, .6)):
            s.model('fern_a', x + dx, y + dy, .7, .55, solid=0)
    s.box(CX - 9, CY + 15.2, CX - 4.6, CY + 16.4, 0, 1.05, 'timber')
    s.box(CX - 9.1, CY + 15.1, CX - 4.5, CY + 16.5, 1.05, 1.12, 'brass')
    s.terminal(CX - 4.0, CY + 15.8, 0, 'THE MUSEUM / DIRECTORY', 'NORTH: ART AND MATERIALS. WEST: THE GLASSHOUSE.',
               'EAST: THE SCIENCE HALL. UPSTAIRS: THE GALLERY.', '', PI)
    curator(s, CX - 5.2, CY + 17.1)
    # banners from the lattice, either side of the axis
    for x in (CX - 9.5, CX + 6.5):
        s.curtain(x, CY - 12, x + 3, CY - 12, 14.5, 6.0)
        s.curtain(x, CY + 12, x + 3, CY + 12, 14.5, 6.0)
    # gallery level: the made materials as sculpture, in glass-free bays between the fins
    names = ['brass', 'obsidian', 'verdigris', 'enamel', 'mint', 'rust', 'chrome', 'gilt']
    shapes = [('octagon', .7, 1.5), ('pyramid', 1.1, 1.1), ('cone', .9, 1.7), ('chamfer', .9, .9)]
    spots = [(AX1 + 3.4, AY1 + 10 + 4 * k) for k in range(7)] + [(AX2 - 3.4, AY1 + 10 + 4 * k) for k in range(7)]
    for n, (x, y) in enumerate(spots):
        s.box(x - .65, y - .65, x + .65, y + .65, GALLERY, GALLERY + .7, 'limewash')
        kind, w, h = shapes[n % 4]
        s.prim(kind, x, y, GALLERY + .7, w, w, h, 0, names[n % 8])
    # light: warm pools under the gallery, a lift on the sun
    for t in (8, 20, 28, 40):
        for x, y in ((AX1 + 3.5, AY1 + t), (AX2 - 3.5, AY1 + t), (AX1 + t, AY1 + 3.5), (AX1 + t, AY2 - 3.5)):
            s.light(x, y, GALLERY - .55, 1.0, 7.5, 3100)
    for x, y in ((CX - 4, CY - 4), (CX + 4, CY + 4)):
        s.light(x, y, 9.5, 1.4, 13, 4600)
    s.zone(AX1 + 2, AY1 + 2, AX2 - 2, AY2 - 2, 'THE GREAT ATRIUM', 'THE GREAT ATRIUM')
    s.sign(CX, AY1 + 1.52, 7.8, 7.0, .7, 'ART AND MATERIALS', 'north wing', 0)
    s.sign(AX1 + 1.52, CY, 7.8, 6.0, .7, 'THE GLASSHOUSE', 'west wing', HALF)


def wing(s):
    """Art and materials: a long ribbed hall, niche after niche, each work lit alone."""
    x1, y1, x2, y2 = 24, 24, 72, 48
    for key in ((1, 1), (2, 1)):
        m = s.maps[key]
        for x in range(24):
            for y in range(24):
                wx = key[0] * 24 + x
                edge = y in (0, 23) or (key == (1, 1) and x == 0) or (key == (2, 1) and x == 23)
                if edge and not (y == 23 and 43 <= wx <= 52) and not (key == (2, 1) and x == 23 and 11 <= y <= 13):
                    m['walls'].add((x, y))
    s.box(x1 + 1, y1 + 1, x2 - 1, y2 - 1, 0, .02, 'basalt')
    s.box(CX - 2.2, y1 + 1, CX + 2.2, y2 - .5, 0, .028, 'terrazzo')
    for y in (y1 + 9.4, y2 - 9.4):
        s.box(x1 + 1, y, x2 - 1, y + .12, 0, .034, 'brass')
    # ribs: concrete arches across the hall every eight metres
    for x in range(x1 + 8, x2, 8):
        for yy in (y1 + 1.3, y2 - 1.3):
            if x == CX and yy > y2 - 2:
                # This rib's foot used to stand in the middle of the front door. A beam over the opening takes it now.
                s.box(CX - 5.6, yy - .35, CX + 5.6, yy + .35, 5.2, 6.1, 'beton')
                continue
            s.box(x - .35, yy - .35, x + .35, yy + .35, 0, 6.2, 'beton')
        # a flat arch is too shallow for the engine's own, so it is stepped by hand: a curve in twenty pours
        for k in range(20):
            u0, u1 = k / 20.0, (k + 1) / 20.0
            z = 5.6 + 2.4 * math.sin(PI * (u0 + u1) / 2)
            s.box(x - .3, y1 + 1.2 + u0 * (y2 - y1 - 2.4), x + .3, y1 + 1.2 + u1 * (y2 - y1 - 2.4), z, z + .75, 'beton', solid=0)
    works = ['brass', 'obsidian', 'verdigris', 'enamel', 'mint', 'rust', 'chrome', 'gilt', 'coldglow', 'ember', 'limewash', 'terrazzo']
    shapes = [('dome', 1.6, 1.3), ('cone', 1.1, 2.4), ('octagon', 1.0, 2.2), ('pyramid', 1.6, 1.8), ('chamfer', 1.4, 1.4), ('pillar', .9, 2.6)]
    n = 0
    for x in range(x1 + 4, x2, 8):
        for wall_y, depth, facing in ((y1 + 1, 1, 0), (y2 - 1, -1, 2)):
            if facing == 2 and CX - 7 < x < CX + 7:
                continue                                                   # the doorway
            back = wall_y + depth * .12
            s.box(x - 2.6, min(wall_y, back), x + 2.6, max(wall_y, back), 0, 5.0, 'oxblood' if n % 2 else 'nightwall')
            for dx in (-2.9, 2.9):
                s.box(x + dx - .3, min(wall_y, wall_y + depth * 1.5), x + dx + .3, max(wall_y, wall_y + depth * 1.5), 0, 5.4, 'beton')
            s.box(x - 3.2, min(wall_y, wall_y + depth * 1.5), x + 3.2, max(wall_y, wall_y + depth * 1.5), 5.0, 5.6, 'beton')
            cy = wall_y + depth * 2.1
            s.box(x - 1.1, cy - 1.0, x + 1.1, cy + 1.0, 0, .55, 'limewash')
            kind, w, h = shapes[n % len(shapes)]
            s.prim(kind, x, cy, .55, w, w, h, 0, works[n % len(works)])
            s.light(x, cy + depth * 1.4, 4.7, 1.5, 6.5, 3300)
            s.zone(x - 2.8, cy - 2.4, x + 2.8, cy + 2.4, 'MATERIAL / %s' % HOUSE[works[n % len(works)]][1])
            s.sign(x, cy + depth * 1.04, .34, 2.0, .3, HOUSE[works[n % len(works)]][1].upper(), 'made in the Material maker', 0 if depth > 0 else PI)
            n += 1
    # the middle of the hall: two long works on the floor
    for x in (CX - 14, CX + 14):
        s.box(x - 3.4, 34.6, x + 3.4, 37.4, 0, .4, 'beton_dark')
        for k, name in enumerate(('brass', 'enamel', 'verdigris', 'chrome', 'gilt')):
            s.prim('pillar', x - 2.6 + k * 1.3, 36, .4, .5, .5, 1.0 + .6 * math.sin(k * 1.4) + .4, 0, name)
        s.light(x, 36, 6.0, 1.4, 8, 4000)
    for x in (30, 40, 48, 56, 66):
        s.light(x, 36, 8.2, 1.2, 12, 3500)


def science(s):
    """The east wing: a tall concrete hall where the exhibits do things. An aisle runs from the atrium to three
    doors; to the north, particles and light; to the south, things to knock over and things to listen to."""
    for key in ((3, 2), (3, 3)):
        m = s.maps[key]
        for x in range(24):
            for y in range(24):
                wy = key[1] * 24 + y
                edge = x in (0, 23) or (key == (3, 2) and y == 0) or (key == (3, 3) and y == 23)
                if edge and not (x in (0, 23) and 67 <= wy <= 76):
                    m['walls'].add((x, y))
    s.box(73, 49, 95, 95, 0, .02, 'beton_dark')
    for a_ in ((73, 49, 73.05, 67), (73, 77, 73.05, 95), (94.95, 49, 95, 67), (94.95, 77, 95, 95), (73, 94.95, 95, 95), (73, 49, 84.4, 49.05)):
        s.box(*a_, 0, 11.0, 'beton')
    s.box(73, 69.4, 95, 74.6, 0, .028, 'terrazzo')
    for y in (69.4, 74.48):
        s.box(73, y, 95, y + .12, 0, .034, 'brass')
    # piers down the aisle carrying a pair of deep girders, and beams across overhead
    for x in (76, 84, 92):
        for y in (68.4, 75.6):
            s.box(x - .45, y - .45, x + .45, y + .45, 0, 8.0, 'beton')
            s.box(x - .6, y - .6, x + .6, y + .6, 7.6, 8.0, 'beton_dark')
    for y in (68.4, 75.6):
        s.box(73, y - .3, 95, y + .3, 8.0, 9.0, 'beton')
    for x in range(75, 95, 4):
        s.box(x - .15, 49, x + .15, 95, 9.4, 10.0, 'beton', solid=0)
    # low walls between the bays
    for y1_, y2_ in ((49, 68), (76, 95)):
        s.box(83.8, y1_, 84.2, y2_, 0, 3.2, 'beton')
        s.box(83.75, y1_, 84.25, y2_, 3.2, 3.32, 'brass')

    # ---- particles: five plinths along the north wall, each with its own switch -------------------------------
    effects = [('STEAM', 'steam leaking', 'mus_steam', (0.9, -.2, .25, .5556, .04, .5, 32, 2, .7)),
               ('SMOKE', 'smoke rolling', 'mus_smoke', (.15, .08, 2.5, .1667, .25, 1.3, 22, 1, .7)),
               ('SPARKS', 'a shower of sparks', 'mus_sparks', (0, .7, .4, .3333, .01, 0, 24, 3, 1)),
               ('DUST', 'dust drifting', 'mus_dust', (.1, .9, .9, .0833, .013, .004, 40, 4, .8))]
    for n, (title, say, state, spec) in enumerate(effects):
        x = 74.6 + n * 2.5
        s.box(x - .7, 51.0, x + .7, 52.4, 0, .9, 'basalt')
        s.box(x - .75, 50.95, x + .75, 52.45, .9, .96, 'bronze')
        s.emitter(x, 51.7, 1.2, *spec, state)
        s.terminal(x, 55.2, 0, title, say.upper() + '.', 'E: ON / OFF', state, PI)
        s.light(x, 53.4, 3.4, .9, 4.5, 3600)
    s.zone(73, 49, 83.8, 60, 'PARTICLES / press E at a post', 'PARTICLES')
    s.sign(78.4, 49.06, 5.8, 5.0, .8, 'PARTICLES', 'four switches, four kinds of air', 0)

    # ---- light: a dark stage, colour against colour, glowing materials ---------------------------------------
    s.box(84.4, 49, 95, 62, 0, .03, 'nightwall')
    s.box(84.4, 49, 95, 49.3, 0, 6.5, 'nightwall')
    gels = ((1, .12, .08), (.1, .9, .25), (.15, .3, 1), (1, .65, .1))
    for n, gel in enumerate(gels):
        x = 85.8 + n * 2.5
        s.prim('dome' if n % 2 else 'pillar', x, 51.6, 0, 1.3 if n % 2 else .7, 1.3 if n % 2 else .7, 1.0 if n % 2 else 2.4, 0, 'chrome')
        s.light(x, 53.6, 4.0, 1.7, 7, 3400, gel)
    for n, name in enumerate(('coldglow', 'ember', 'coldglow', 'ember')):
        s.box(85.4 + n * 2.5, 49.3, 86.2 + n * 2.5, 49.42, .6, 5.2, name, solid=0)
    s.zone(84.4, 49, 95, 62, 'LIGHT / coloured lamps and glow', 'LIGHT')
    s.sign(89.6, 62.0, .34, 3.0, .4, 'LIGHT', 'colour, shadow and glow', 0)

    # ---- physics: a pyramid of crates, barrels, a hanging load, glass that breaks ----------------------------
    pm = s.at(78, 84)
    size = MODELS['wooden_crate']
    step = size[1] * .8 + .02
    for level in range(4):
        for k in range(4 - level):
            s.loose('wooden_crate', 75.2 + k * step + level * step / 2, 88.0, level * size[3] * .8, .8)
    for k in range(6):
        s.loose('mine_barrel', 80.2 + (k % 3) * .8, 90.6 + (k // 3) * .8, 0, 1.0)
    s.hang(pm, 'wooden_crate', 78.0, 81.0, 2.0, .9, (80.4, 81.0, 8.6))
    s.box(80.0, 80.6, 80.8, 81.4, 8.6, 9.4, 'bronze', solid=0)
    for k in range(3):
        x = 74.0 + k * 2.2
        s.box(x - .06, 78.9, x + .06, 79.1, 0, 2.3, 'bronze')
        s.rec(pm, 'BREAKABLE', pm['index'], x + .06 - 72, 78.97 - 72, x + 2.14 - 72, 79.03 - 72, 0, 2.2, 17, 20, 0, '', 'museum_never')
    s.box(80.54, 78.9, 80.66, 79.1, 0, 2.3, 'bronze')
    s.light(78, 85, 6.5, 1.4, 10, 4200)
    s.zone(73, 78, 83.8, 95, 'PHYSICS / push it, shoot it', 'PHYSICS')
    s.sign(78.4, 76.1, .34, 3.2, .4, 'PHYSICS', 'push it. shoot it. throw it.', PI)

    # ---- sound: four plinths that hum, drip, buzz and breathe ---------------------------------------------------
    for n, (name, title, shape, mat) in enumerate((('drone', 'DRONE', 'dome', 'obsidian'), ('vent_airflow', 'AIR', 'cone', 'mint'),
                                                   ('mechanical', 'MACHINE', 'chamfer', 'rust'), ('water_drip', 'WATER', 'octagon', 'verdigris'))):
        x, y = 87.0 + (n % 2) * 5.0, 81.0 + (n // 2) * 8.0
        s.box(x - 1.0, y - 1.0, x + 1.0, y + 1.0, 0, .5, 'limewash')
        s.prim(shape, x, y, .5, 1.3, 1.3, 1.4, 0, mat)
        s.ambient(name, x, y, 1.4, .8, 5.5)
        s.sign(x, y - 1.01, .26, 1.8, .3, title, 'walk close and listen', PI)
        s.light(x, y - 1.8, 3.6, 1.0, 5, 3300)
    m = s.at(90, 85)
    s.rec(m, 'REVERB', m['index'], .5, 3.0)
    s.zone(84.4, 76, 95, 95, 'SOUND / four sources in one hall', 'SOUND')

    # ---- doors: sliding, hinged and a grille, in the wall between the light stage and the aisle ------------
    for a_, b_ in ((84.4, 85.4), (87.4, 88.4), (90.4, 91.4), (93.4, 95.0)):
        s.box(a_, 63.8, b_, 64.4, 0, 3.6, 'beton')
    s.box(84.4, 63.8, 95.0, 64.4, 2.6, 3.6, 'beton_dark')
    m = s.at(90, 64)
    for left, swinging, leaf, label in ((85.4, 0, 0, 'SLIDING DOOR'), (88.4, 1, 2, 'HINGED DOOR'), (91.4, 0, 1, 'GRILLE GATE')):
        s.rec(m, 'DOOR', m['index'], left - 72, left + 2 - 72, 64.1 - 48, 0, 0, 0, swinging, 0, 0, '', '', '', 1 if swinging else '', '', '', '',
              leaf, label, '')
    for x in (86.4, 89.4, 92.4):
        s.light(x, 66.2, 3.8, .9, 4.5, 3500)
    s.zone(84.4, 62, 95, 68, 'DOORS / three kinds', 'DOORS')
    s.sign(95.0 - .1, 72, 5.6, 6.0, .8, 'THE COLLECTION', 'straight on, four floors', -HALF)
    for x in (78, 90):
        for y in (58, 72, 86):
            s.light(x, y, 8.8, 1.9, 16, 4300)
    for x in (80, 88):
        s.light(x, 72, 6.8, 1.2, 9, 3600)
    s.sign(73.06, 66.0, 3.4, 4.0, .7, 'SCIENCE HALL', 'everything here does something', HALF)


def curator(s, x, y):
    """Someone to talk to behind the front desk: DIALOGUE, DIALOGUE_REPLY and ACTOR_TALK."""
    m, _, _ = s.local(x, y)
    s.clock(m, 'mus_desk_clock')
    n = s.actor(m, 'mus_desk_clock', 10, [(0, x, y, 0, -HALF, 0, 0), (60000, x, y, 0, -HALF, 0, 1)])
    s.rec(m, 'ACTOR_TALK', m['index'], n, 'cur_hello')
    lines = {
        'cur_hello': ('Welcome. Everything in here is part of the map, and all of it can be built by hand.', [
            ('What should I see first?', 'cur_first'), ('What is that thing in the middle?', 'cur_orrery'), ('Just looking.', '')]),
        'cur_first': ('The Science Hall, east, if you like to touch things. The Glasshouse, west, if you do not.', [
            ('And the dark door past the art?', 'cur_night'), ('Thank you.', '')]),
        'cur_orrery': ('An orrery. Concrete shapes, made materials and a lot of patience. Walk round it: nothing in it is a model.', [
            ('What should I see first?', 'cur_first'), ('Thank you.', '')]),
        'cur_night': ('The Night Wing. The animals are behind glass and the guard sleeps until you wake him. Mostly.', [('Mostly?', 'cur_mostly'), ('Good to know.', '')]),
        'cur_mostly': ('We have had no complaints. We have had fewer visitors.', [('I will be careful.', '')]),
    }
    for node, (line, replies) in lines.items():
        s.rec(m, 'DIALOGUE', m['index'], node, 'CURATOR', line, '')
    for node, (line, replies) in lines.items():
        for text, nxt in replies:
            s.rec(m, 'DIALOGUE_REPLY', m['index'], node, text, nxt, '', 1, '', '', '')


def floors(s):
    """A public building is worn where the public goes: door to pool, round it, and off down each wing. The carts leak."""
    s.wear('polish', [(CX, AY2 - .5), (CX, CY + 10.4)], 3.4, .9)
    for side in (-1, 1):
        s.wear('polish', [(CX, CY + 10.4), (CX + side * 10.6, CY + 10.4), (CX + side * 10.6, CY), (CX + side * 10.6, CY - 10.4), (CX, CY - 10.4)], 2.2, .7)
        s.wear('polish', [(CX + side * 10.6, CY), (CX + side * 23.5, CY)], 2.6, .8)
    s.wear('polish', [(CX, CY - 10.4), (CX, 36), (72, 36), (118.5, 36.5)], 2.8, .85)
    s.wear('polish', [(CX, 36), (25.5, 36)], 2.2, .6)
    s.wear('polish', [(72, 72), (95.5, 72)], 3.0, .9)
    s.wear('polish', [(CX - 6.8, CY + 17.6)], 2.4, .8)                     # whoever minds the desk stands here
    s.wear('oil', [(CX + 14.5, CY + 12)], 1.5, .8)                         # under the ore cart
    s.wear('oil', [(CX - 14.5, CY + 12)], 1.7, .7)                         # and the turbine
    for x, y in ((AX1 + 2, AY1 + 2), (AX2 - 2, AY1 + 2), (AX1 + 2, AY2 - 2), (AX2 - 2, AY2 - 2)):
        s.wear('dust', [(x, y)], 4.0, .8)


def nightwing(s):
    """Past the art hall. West half: eight creatures behind glass. East half: a corridor with the guarded course
    north of it and a small theatre south of it."""
    for key in ((3, 1), (4, 1)):
        m = s.maps[key]
        for x in range(24):
            for y in range(24):
                edge = y in (0, 23) or (key == (3, 1) and x in (0, 23)) or (key == (4, 1) and x in (0, 23))
                door = 11 <= y <= 13 and (x == 0 or (key == (3, 1) and x == 23))
                if edge and not door:
                    m['walls'].add((x, y))
    s.box(73, 25, 119, 47, 0, .02, 'basalt')
    s.box(71, 35, 119, 38, 0, .028, 'beton_dark')
    for y in (35, 37.9):
        s.box(73, y, 119, y + .1, 0, .034, 'brass')
    for a in ((73, 25, 119, 25.05), (73, 46.95, 119, 47), (118.95, 25, 119, 47)):
        s.box(*a, 0, 6.5, 'nightwall')
    s.sign(71.35, 36.5, 3.7, 3.0, .55, 'THE NIGHT WING', 'quiet, please', -HALF)
    s.zone(73, 25, 96, 47, 'THE NIGHT WING', 'THE NIGHT WING')

    # ---- eight pens ---------------------------------------------------------------------------------------------
    names = ['HUNTSMAN', 'WASP', 'BRUTE', 'WARDEN', 'MUTANT', 'SNATCHER', 'CHIMERA', 'TRANSFORMED']
    for kind, name in enumerate(names):
        north = kind < 4
        x1 = 73.2 + (kind % 4) * 5.6
        x2 = x1 + 5.4
        cx = (x1 + x2) / 2
        back, front = (25.05, 32.4) if north else (46.95, 40.6)
        lo, hi = min(back, front), max(back, front)
        for x in (x1 - .2, x2):
            s.box(x, lo, x + .2, hi, 0, 6.5, 'beton_dark')
        # pane, sill, head and the concrete over it, so nothing gets out
        s.box(x1, front - .03, x2, front + .03, .25, 3.4, 17)
        s.box(x1, front - .12, x2, front + .12, 0, .25, 'bronze')
        s.box(x1, front - .12, x2, front + .12, 3.4, 3.55, 'bronze')
        s.box(x1, front - .2, x2, front + .2, 3.55, 6.5, 'beton')
        for x in (x1, cx, x2):
            s.box(x - .04, front - .06, x + .04, front + .06, .25, 3.4, 'bronze')
        wake = 'mus_wake' if kind == 0 else 'mus_never'
        s.creature(kind, cx, (back + front) / 2, wake)
        s.box(cx - 1.6, lo + 1.2, cx + 1.6, hi - 1.2, .02, .05, 'rust')
        s.model('rock_mid', x1 + 1.0, back + (1.1 if north else -1.1), 0, .8)
        s.gated_light(cx, front + (-1.4 if north else 1.4), 3.2, '', 1.7, 6.5, 3400)
        s.gated_light(cx, back + (2.0 if north else -2.0), 2.9, '', .9, 4.5, 5200)
        step = front + (.13 if north else -.13)
        s.sign(cx, step, .13, 1.9, .22, name, 'asleep. do not tap the glass', 0 if north else PI)
        s.zone(x1, front, x2, front + 3.0 if north else front - 3.0, 'CREATURE / %s' % name) if north else \
            s.zone(x1, front - 3.0, x2, front, 'CREATURE / %s' % name)
    s.terminal(75.9, 34.2, 0, 'WAKE THE HUNTSMAN', 'IT WAKES AND TRIES THE GLASS.', 'THE GLASS HOLDS. SO FAR.', 'mus_wake', PI, 0)
    for x in (78, 90):
        s.light(x, 36.5, 5.8, .8, 8, 2900)

    # ---- the corridor between the course and the theatre -------------------------------------------------------
    for y in (34.6, 38.4):
        for a, b in ((96, 99), (101.4, 108), (110.4, 119)):
            s.box(a, y - .2, b, y + .2, 0, 6.5, 'beton')
        for a, b in ((99, 101.4), (108, 110.4)):
            s.box(a, y - .2, b, y + .2, 3.0, 6.5, 'beton')
    for x in (100, 109, 117):
        s.light(x, 36.5, 5.4, .8, 7, 3000)

    # ---- the course: one guard, low walls, pillars, three lockers to hide in -------------------------------------
    m, _, _ = s.local(108, 30)
    for x, y1_, y2_ in ((102.5, 28.2, 31.6), (106.8, 25.05, 28.6), (106.8, 31.8, 34.4), (111.2, 28.0, 32.0), (115.2, 25.05, 30.0)):
        s.box(x - .25, y1_, x + .25, y2_, 0, 1.25, 'beton')
        s.box(x - .28, y1_, x + .28, y2_, 1.25, 1.32, 'bronze')
    for x, y in ((104.6, 26.6), (109.0, 30.0), (113.4, 33.0), (117.0, 27.6)):
        s.box(x - .45, y - .45, x + .45, y + .45, 0, 6.5, 'beton_dark')
    slot = MODELS['psx_locker'][0]
    for x in (103.4, 109.4, 114.0):
        _, lx, ly = s.local(x, 25.55)
        s.rec(m, 'FIXTURE', m['index'], slot, lx, ly, 0, .87, .85, 2.42, FRONTS['psx_locker'] + PI, 1)
    s.clock(m, 'mus_guard_clock')
    z = 0
    n = s.actor(m, 'mus_guard_clock', 4, [(0, 112.8, 29.6, z, PI, 0, 0), (60000, 112.8, 29.6, z, PI, 0, 1)])
    i = m['index']
    s.rec(m, 'ACTOR_AI', i, n, 3, 'mus_stealth', 1.3, 2, 6)
    s.rec(m, 'ACTOR_FACTION', i, n, 4, 'mus_squad')
    s.rec(m, 'ACTOR_GUARD', i, n, 9, .55, 900, 5000, 'mus_alarm')
    s.rec(m, 'ACTOR_WEAPON', i, n, 2, 900, 1600, 9, 4)
    s.rec(m, 'ACTOR_ROLE', i, n, 1)
    for x, y, look in ((112.8, 29.6, PI), (109.0, 33.4, PI), (104.6, 30.0, -HALF), (109.0, 26.4, 0)):
        _, lx, ly = s.local(x, y)
        s.rec(m, 'ACTOR_PATROL', i, n, lx, ly, 0, 2600, look)
    s.rec(m, 'ACTOR_HEALTH', i, n, 90, 'mus_guard_hurt', 'mus_guard_down')
    for x in (102, 110, 117.5):
        s.light(x, 30, 5.6, 1.35, 9, 4600)
    for x in (104, 114):
        s.gated_light(x, 30, 5.2, 'mus_alarm', 2.0, 10, 3400, (1, .08, .05))
    s.box(117.4, 32.4, 118.8, 33.8, 0, .6, 'basalt')
    s.model('res_crystal_s', 118.1, 33.1, .6, .9, solid=0)
    _, ex, ey = s.local(116.6, 31.8)
    s.event(m, 'mus_got_it', (ex, ey, ex + 2.3, ey + 2.4), ('TIP', 'That is the crystal. The guard is still between you and the door.', 6))
    s.terminal(97.6, 33.4, 0, 'START THE COURSE', 'THE GUARD WAKES. REACH THE CRYSTAL UNSEEN.', 'LOCKERS HIDE YOU. HE HITS SOFTLY.', 'mus_stealth', PI, 0)
    s.zone(96, 25, 119, 34.4, 'STEALTH / reach the crystal unseen', 'THE COURSE')
    s.sign(100.2, 38.62, 3.35, 3.2, .45, 'THE THEATRE', 'step in and take a seat', 0)
    s.sign(100.2, 34.38, 3.35, 3.2, .45, 'THE COURSE', 'sneak, hide, or run', PI)

    # ---- the theatre: step in and a short scene plays --------------------------------------------------------------
    m, _, _ = s.local(108, 43)
    s.box(100, 43.4, 117, 46.95, 0, .5, 'timber')
    s.box(100, 43.3, 117, 43.4, 0, .56, 'brass')
    for x in (99.4, 117.2):
        s.box(x, 43.4, x + .4, 46.95, 0, 6.5, 'oxblood')
    s.box(99.4, 43.3, 117.6, 43.7, 4.6, 6.5, 'oxblood')
    s.curtain(100.0, 43.6, 102.8, 43.6, 4.6, 4.0)
    s.curtain(114.2, 43.6, 117.0, 43.6, 4.6, 4.0)
    for y in (40.0, 41.6):
        for x in (103.5, 108.5, 113.5):
            s.box(x - 1.4, y - .22, x + 1.4, y + .22, .34, .46, 'timber')
            for dx in (-1.2, 1.2):
                s.box(x + dx - .1, y - .18, x + dx + .1, y + .18, 0, .34, 'basalt')
    _, ax, ay = s.local(97.5, 38.9)
    _, bx, by = s.local(118.5, 42.8)
    s.clock(m, 'mus_show', (ax, ay, bx, by), 26000, 0)
    walk = [(0, 101.0, 45.4, .5, 0, 0, 0), (2000, 101.0, 45.4, .5, 0, 1, 0), (8000, 107.0, 45.0, .5, 0, 1, 6), (8001, 107.0, 45.0, .5, -HALF, 0, 0),
            (19000, 107.0, 45.0, .5, -HALF, 0, 3), (19001, 107.0, 45.0, .5, PI, 1, 0), (25000, 101.0, 45.4, .5, PI, 1, 6), (26000, 101.0, 45.4, .5, PI, 0, 0)]
    s.actor(m, 'mus_show', 10, walk)
    s.actor(m, 'mus_show', 12, [(0, 110.0, 45.0, .5, -HALF, 0, 0), (13000, 110.0, 45.0, .5, -HALF, 0, 2), (13001, 110.0, 45.0, .5, PI, 0, 0),
                                (26000, 110.0, 45.0, .5, PI, 0, 3)])
    for ms, line in ((1000, 'NARRATOR: A SCENE IN THREE LINES.'), (8500, 'HE: YOU SAID THE CASES WERE LOCKED.'),
                     (13500, 'SHE: THEY ARE. THAT IS NOT WHERE IT WENT.'), (19500, 'NARRATOR: THE MUSEUM CLOSES AT FIVE.')):
        _, cx_, cy_ = s.local(108.5, 44.0)
        s.rec(m, 'SEQUENCE_CUE', m['index'], 'mus_show', ms, 0, cx_, cy_, 0, 1, line)
    for x, gel in ((103.5, (1, .5, .3)), (108.5, (1, .95, .85)), (113.5, (.4, .55, 1))):
        s.light(x, 42.6, 4.4, 1.6, 6.5, 3400, gel)
    s.light(108.5, 39.2, 5.6, .5, 7, 2700)
    s.zone(96, 38.8, 119, 47, 'THEATRE / a timed scene with actors and captions', 'THE THEATRE')


def works(s):
    """The Waterworks: two rooms (waterworks.py) in a coat of their own, across the end of the park's cross walk."""
    physics = json.load(open(os.path.join(ROOT, 'tools', 'campaign', 'prop_physics.json')))
    rows = waterworks.walls(north=False, west=True)
    for key, name, walls in (((3, 4), 'Waterworks', rows[0]), ((3, 5), 'Waterworks Yard', rows[1]), ((4, 5), 'The Claim', waterworks.claim_walls())):
        m = s.maps[key]
        # the tower's foot came down here first; the room is built round it
        kept = [r for r in m['records'] if r.startswith('STRUCT|')] if key != (4, 5) else []   # (the car park's far lot; nobody will miss it)
        m.update(name=name, outdoor=False, ceiling=waterworks.CEILING, ambient=.3, records=kept, walls=set(walls))
        k = {n: s.mat(m, n) for n in waterworks.MATERIALS}
        room = waterworks.Room(lambda tag, *f, m=m: s.rec(m, tag, m['index'], *f), k, MODELS, physics)
        if key == (3, 4):
            m['walls'] |= {(x, y) for x in range(6) for y in range(6)}
            waterworks.wet(room, corner=True)
        elif key == (3, 5):
            waterworks.dry(room)
        else:
            waterworks.claim(room)
    # the coat: board concrete, blind arches of green tile with a lit slot in each, a copper roof
    h, d1, d2 = 8.8, 117.8, 122.2
    for a in ((70.9, 98, 72, d1), (70.9, d2, 72, 145.1), (72, 144, 121.1, 145.1), (96, 97.4, 97.1, 118.9), (97.1, 118.9, 121.1, 120), (120, 120, 121.1, 144)):
        s.box(*a, 0, h, 'beton')
    s.box(70.9, d1, 72, d2, 3.4, h, 'beton')
    for y in (103.2, 110.8, 129.2, 136.8):
        s.box(70.78, y - 2.2, 70.9, y + 2.2, 1.2, 6.4, 'mint')
        s.box(70.7, y - 2.4, 70.9, y + 2.4, 6.4, 6.7, 'beton_dark')
        s.box(70.7, y - 2.4, 70.9, y + 2.4, .9, 1.2, 'beton_dark')
        s.box(70.74, y - .9, 70.78, y + .9, 2.4, 5.6, 'lamp')
    for y in (98.4, 107, 114.6, 125.4, 133, 140.6, 144.7):
        s.box(70.5, y - .4, 70.9, y + .4, 0, h, 'beton_dark')
    s.box(70.2, 97.9, 97.6, 145.6, h, h + .7, 'verdigris')
    s.box(97.6, 118.4, 121.6, 145.6, h, h + .7, 'verdigris')
    for y in (d1 - .5, d2 + .5):
        s.box(69.6, y - .35, 70.9, y + .35, 0, 4.6, 'beton_dark')
    s.box(68.8, d1 - 1.0, 70.9, d2 + 1.0, 4.6, 5.0, 'verdigris')
    s.box(70.9, d1, 72.1, d2, -.3, .018, 'terrazzo')
    s.light(69.8, 119.6, 4.3, 1.4, 8, 3000)
    s.sign(70.66, 119.6, 6.3, 6.6, .9, 'THE WATERWORKS', 'everything new. shoes optional', -HALF)
    s.zone(66.5, 116, 71.9, 119.9, 'THE WATERWORKS')


def doorsteps(s):
    """Two steps inside every opening from a hall onto the land. The land is walked half a metre above an indoor floor and
    nobody can step up that far, so a hall without them is one you can fall into and not walk out of."""
    def solids(m):
        return [[float(v) for v in r.split('|')[2:8]] for r in m['records'] if r.startswith('STRUCT|') and r.split('|')[10:11] != ['0']]
    for (col, row), m in sorted(s.maps.items()):
        if m['outdoor']:
            continue
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            other = s.maps.get((col + dx, row + dy))
            if not other or not other['outdoor']:
                continue
            here, there = solids(m), solids(other)

            def shut(t):
                """Is a body stopped anywhere from a metre inside to half a metre out, at t along the edge?"""
                for inside, walls, boxes, lo, hi in ((True, m['walls'], here, .6, 1.7), (False, other['walls'], there, .3, 1.3)):
                    for d in (.1, .5, .9) if inside else (.1, .5, .9):
                        x = (24 - d if inside else d) if dx > 0 else (d if inside else 24 - d) if dx < 0 else t
                        y = (24 - d if inside else d) if dy > 0 else (d if inside else 24 - d) if dy < 0 else t
                        if (int(x), int(y)) in walls or any(b[0] <= x <= b[2] and b[1] <= y <= b[3] and b[4] < hi and b[5] > lo for b in boxes):
                            return True
                return False
            free = [not shut(i * .05 + .025) for i in range(480)] + [False]
            begin = None
            for i, f in enumerate(free):
                if f and begin is None:
                    begin = i
                if not f and begin is not None:
                    a, b = begin * .05, i * .05
                    begin = None
                    if b - a < .7:
                        continue
                    print('  doorstep: map %d to %d, %.2f to %.2f' % (m['index'], other['index'], a, b))
                    # (the old room's neighbour has no slab at the edge, so its top step gets a lip to close the crack of daylight)
                    for near, far, top in ((0, .45, .36), (.45, .9, .18)) + (((0, .03, .5),) if m.get('raw') else ()):
                        p, q = (24 - far, 24 - near) if dx + dy > 0 else (near, far)
                        box = (p, a, q, b) if dx else (a, p, b, q)
                        if m.get('raw'):   # a carried-over room wears its own: basalt, as its skirting
                            m['raw']['lines'].append(['STRUCT', ''] + [starter.f(round(v, 3)) for v in box] + ['0', str(top), '0', '201', '1'])
                        else:
                            s.rec(m, 'STRUCT', m['index'], *[round(v, 3) for v in box], 0, top, 0, s.mat(m, 'terrazzo'), 1)


def shell(s):
    """The building outside: board concrete masses that step, hang and bridge."""
    # the north wing's coat, on the lawns round it
    for a in ((23.2, 23.2, 72.8, 24.0), (23.2, 24, 24, 48)):
        s.box(*a, 0, 10.2, 'beton')
    # and the night wing's, lower and darker
    for a in ((72.8, 23.2, 120.8, 24.0), (120, 24, 120.8, 48), (96, 47.4, 120.8, 48)):
        s.box(*a, 0, 7.4, 'beton_dark')
    s.box(72.8, 22.6, 121.4, 47.2, 7.4, 8.2, 'beton')
    for x in range(76, 120, 4):
        s.box(x - .2, 22.5, x + .2, 23.2, 0, 7.4, 'beton')
    s.box(22.4, 22.4, 73.6, 48, 10.2, 11.0, 'beton_dark')                    # its heavy roof slab
    s.box(28, 20.6, 68, 24, 6.4, 9.4, 'beton')                               # a gallery hung off the north face
    s.box(29, 20.5, 67, 20.62, 7.2, 8.8, 'glazing')
    for x in range(30, 68, 6):
        s.box(x - .35, 20.9, x + .35, 23.2, 5.4, 6.4, 'beton', solid=0)
    for x in range(26, 72, 4):
        s.box(x - .18, 22.9, x + .18, 23.25, 0, 10.2, 'beton')
    # the great roof slab over the atrium's walls, and its overhang
    for a in ((22.2, 46.2, 73.8, 49.4), (22.2, 94.6, 73.8, 97.8), (22.2, 49.4, 25.4, 94.6), (70.6, 49.4, 73.8, 94.6)):
        s.box(*a, ROOF + 1.6, ROOF + 3.0, 'beton')
    for t in range(26, 72, 5):
        s.box(t, 46.0, t + .5, 46.2, ROOF + .2, ROOF + 3.2, 'beton_dark')
        s.box(t, 97.8, t + .5, 98.0, ROOF + .2, ROOF + 3.2, 'beton_dark')
    for x in range(76, 96, 4):
        s.box(x - .22, 96.8, x + .22, 97.7, 0, 12.4, 'beton')
    # east: the Science Hall's coat, and three galleries cantilevered off it at different heights and depths
    for a_ in ((72.8, 47.2, 96, 48), (72.8, 96, 96, 96.8)):
        s.box(*a_, 0, 12.4, 'beton')
    s.box(72.8, 47.2, 96, 96.8, 12.4, 13.4, 'beton_dark')
    # corner towers, each stepped and slotted
    for x, y, height in ((20.8, 44.8, 27), (75.2, 20.2, 31), (75.2, 99.2, 24), (20.8, 99.2, 29)):
        s.box(x - 2.4, y - 2.4, x + 2.4, y + 2.4, 0, height, 'beton')
        s.box(x - 2.0, y - 2.0, x + 2.0, y + 2.0, height, height + 2.4, 'beton_dark')
        s.box(x - 2.9, y - 2.9, x + 2.9, y + 2.9, height - .5, height, 'beton_dark')
        for dx, dy in ((-2.46, 0), (2.4, 0), (0, -2.46), (0, 2.4)):
            s.box(x + dx, y + dy, x + dx + (.06 if dx else .7), y + dy + (.7 if dx else .06), 3.0, height - 2.0, 'lamp')
        for z in range(7, height - 2, 6):
            s.box(x - 2.55, y - 2.55, x + 2.55, y + 2.55, z, z + .28, 'beton_dark', solid=0)
    # the entrance: a thirteen metre canopy on round columns, a lit clerestory over the doors
    s.box(36, 96.6, 60, 106.5, 7.6, 8.9, 'beton')
    s.box(35.6, 106.3, 60.4, 106.7, 7.4, 9.1, 'beton_dark')
    for x in (38, 44, 52, 58):
        s.prim('octagon', x, 104.6, 0, 1.1, 1.1, 7.6, 0, 'beton')
        s.box(x - .9, 103.7, x + .9, 105.5, 7.1, 7.6, 'beton_dark')
    for x in range(37, 60, 3):
        s.box(x, 96.6, x + .22, 106.3, 7.28, 7.6, 'beton_dark', solid=0)
    for x in (41, 55):
        for y in (99, 103):
            s.light(x, y, 7.0, 1.3, 8, 3000)
    s.box(40, 96.55, 56, 96.62, 9.6, 14.4, 'glazing')
    for x in range(40, 57, 2):
        s.box(x - .07, 96.62, x + .07, 96.9, 9.6, 14.4, 'bronze')
    s.sign(48, 106.72, 8.2, 12.0, 1.0, 'THE MUSEUM', 'of everything a map can be', 0)
    # south and west faces: deep vertical blades with warm slots between
    for x in range(26, 72, 3):
        if not 34 < x < 62:
            s.box(x, 96.6, x + .4, 98.2, 0, ROOF + .2, 'beton')
            s.box(x + 1.2, 96.6, x + 2.2, 96.66, 2.0, 11.0, 'lamp' if rng.random() < .25 else 'glazing')


def park(s):
    """The way in: lawns, a long reflecting pool, a sculpture walk, trees, lamps, places to sit."""
    s.world.append('GROUND|0|96|120|144|5|2')
    s.world.append('GROUND|96|0|240|48|5|2')
    s.world.append('GROUND|96|96|240|144|5|2')
    s.world.append('GROUND|192|48|240|96|5|2')
    # clipped hedges and planting down both sides of the walk
    for y in range(124, 141):
        for x in (39.4, 56.6):
            s.model('bush_c', x + rng.uniform(-.12, .12), y + .5, 0, .85, solid=0)
    for x1_, x2_ in ((33, 39), (57, 63)):
        s.world.append('GROUND|%d|123|%d|141|8|3' % (x1_, x2_))
        for k in range(26):
            s.model(rng.choice(('fern_a', 'tall_grass_l', 'tall_grass_m', 'bush_d')), rng.uniform(x1_ + .5, x2_ - .5),
                    rng.uniform(123.5, 140.5), 0, rng.uniform(.6, 1.0), solid=0)
    for gx in (2, 20, 62, 80):
        s.world.append('GROUND|%d|100|%d|140|1|3' % (gx, gx + 14))
    s.box(43, 106.5, 53, 142, -.3, .02, 'terrazzo')
    for x in (43, 52.8):
        s.box(x, 106.5, x + .2, 142, -.3, .035, 'brass')
    s.box(24, 118, 72, 122, -.3, .018, 'limewash')                            # the cross walk
    # the reflecting pools either side of the walk
    for px1, px2 in ((29, 40), (56, 67)):
        for a in ((px1, 106, px2, 106.4), (px1, 115.6, px2, 116), (px1, 106, px1 + .4, 116), (px2 - .4, 106, px2, 116)):
            s.box(*a, 0, .42, 'basalt')
        s.water(px1 + .4, 106.4, px2 - .4, 115.6, 0, .3)
        cx = (px1 + px2) / 2
        s.prim('octagon', cx, 111, 0, 1.6, 1.6, .8, 0, 'basalt')
        s.prim('cone' if px1 < 48 else 'dome', cx, 111, .8, 1.5 if px1 < 48 else 2.4, 1.5 if px1 < 48 else 2.4, 3.6 if px1 < 48 else 1.9, 0,
               'verdigris' if px1 < 48 else 'chrome')
    # the sculpture walk
    for n, (kind, name, w, h) in enumerate((('pyramid', 'ember', 2.2, 2.6), ('arch', 'limewash', 3.0, 3.2), ('octagon', 'gilt', 1.1, 3.4),
                                            ('dome', 'obsidian', 2.4, 2.0), ('pillar', 'enamel', .9, 4.2), ('wedge', 'rust', 2.2, 1.8))):
        x = 31 if n % 2 == 0 else 65
        y = 126 + (n // 2) * 6
        s.box(x - 1.7, y - 1.7, x + 1.7, y + 1.7, 0, .4, 'beton_dark')
        s.prim(kind, x, y, .4, w, w if kind != 'arch' else 1.0, h, 1, name)
    for y in range(110, 141, 6):
        for x in (42.2, 53.8):
            s.box(x - .09, y - .09, x + .09, y + .09, 0, 3.4, 'bronze')
            s.box(x - .24, y - .24, x + .24, y + .24, 3.4, 3.56, 'verdigris')
            s.light(x, y, 3.2, .8, 6, 3000)
        for x in (40.6, 55.4):
            s.model('out_bench', x, y + 3, 0, 1.0, yaw=0 if x < 48 else PI)

    def grove(area, trees, shrubs, grass):
        placed = []
        for names, count, gap, scale, solid in ((['oak_a', 'oak_b', 'oak_c', 'leafy_a', 'leafy_b'], trees, 2.6, (.75, 1.1), 1),
                                               (['bush_a', 'bush_b', 'bush_c', 'fern_big'], shrubs, .8, (.8, 1.3), 0),
                                               (['grass_patch', 'grass_a', 'grass_b', 'tall_grass_l'], grass, .3, (.7, 1.2), 0)):
            tries = done = 0
            while done < count and tries < count * 30:
                tries += 1
                x, y = rng.uniform(area[0], area[2]), rng.uniform(area[1], area[3])
                if any((x - a) ** 2 + (y - b) ** 2 < (gap + g) ** 2 for a, b, g in placed):
                    continue
                s.model(rng.choice(names), x, y, 0, rng.uniform(*scale), solid=solid)
                placed.append((x, y, gap))
                done += 1

    grove((2, 100, 26, 140), 14, 22, 40)
    grove((70, 104, 94, 140), 14, 22, 40)
    grove((2, 2, 22, 44), 9, 12, 20)
    grove((80, 2, 118, 17), 12, 16, 28)
    grove((26, 2, 70, 18), 12, 14, 24)
    # pines along the west and north edges, so the city ends in forest and not in a line
    for k in range(23):
        s.model('pine_a' if k % 2 else 'pine_b', 1.2, 3 + k * 6.1, 0, rng.uniform(.8, 1.15))
    for k in range(18):
        s.model('pine_b' if k % 2 else 'pine_a', 4 + k * 6.3, 1.4, 0, rng.uniform(.8, 1.15))
    s.zone(24, 106, 72, 142, 'THE PARK / the way in', 'THE MUSEUM')


def main():
    s = build()
    start = s.maps[(1, 5)]['index']
    out = os.path.join(ROOT, 'custom maps', 'Starter Map.rmc')
    doorsteps(s)
    text = s.text(start, (47.6, 138.0))
    text = museum_repair.repair(text)[0]
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    print('%s: %d maps, %d records' % (out, len(s.maps), text.count('\n')))


if __name__ == '__main__':
    main()
