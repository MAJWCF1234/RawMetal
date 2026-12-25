"""Put something on the walls, and something against them.

    python tools/campaign/set_dressing.py 0-67 68-109 180-204 [--reach DIR] [--dry-run]

Finds the bare stretches of each map (src/assets/campaigns/maps/NNN NAME.rmc) and fills them with what would be there:
  runs      a pipe and two conduits along a long empty wall, with a switch, a breaker or a meter dropped off them;
  pieces    an extinguisher, a notice board, a clock, a first aid box: whatever kind of place it is, and only if it has none;
  stores    pallets and crates, drums, a cable reel, filing cabinets: in groups, backed onto a wall, out of the way;
  islands   the same, out on the floor of a hall too big for its furniture;
  overhead  pipes across a long hall under its ceiling, so there is something between the eye and the far wall.
Everything is an ordinary FIXTURE or PIPE record between two DRESSING comments. The Campaign Builder shows, drags and
deletes them like any others. Run it again and it replaces only what is between its own comments.

It keeps off the lines feet have worn (the map's own WEAR records), doors, stairs, ladders, screens and the paths of
anybody who walks a patrol. --reach is a folder of map-audit-N.txt files (RawMetal.exe --map-audit=N): with it, only
floors a player can stand on get dressed. Without it, only the floor they start on.

It does not know what a room is for. If you do, move things; the tool will not argue until it is run again.
"""
import argparse, glob, math, os, random, re, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from floor_history import MAPS, DATA_END, model_names, num, fmt

BEGIN, STOP = '# DRESSING begin (tools/campaign/set_dressing.py)', '# DRESSING end'

# What sort of place, by the name on the door. First match wins.
KINDS = [(r'MEDICAL|TRIAGE|PHARMACY|SURGERY|MORGUE|WARD|AID STATION|QUARANTINE|DECONTAM', 'medical'),
         (r'YARD|GATEHOUSE|TRANSIT', 'works'),
         (r'CONTAINMENT|SPECIMEN|ISOLATION|LAB|CHEMISTRY|INSTRUMENT|DIAGNOSTIC|ANALYTIC|OBSERVATION|RESEARCH|GEOPHYS|SAMPLE|MEASURE', 'lab'),
         (r'OFFICE|ADMINISTRAT|PERSONNEL|SECURITY|MANIFEST|LOAD CONTROL|ACCESS CONTROL|OPERATIONS|FOREMAN|PERSONNEL', 'office')]
# The places a story is told by hand, or that are not indoors, or not a building any more.
LEAVE = {102, 183, 107, 108, 109, 203}

# w, d, h as the maps already use them.
SIZE = {'mine_shelving': (1.975, .542, 2.), 'store_jerrycan': (.452, .24, .617), 'mine_portable_generator': (.87, 1.044, .824), 'store_cement_pallet': (1.226, 1.226, 1.1),
        'dress_bucket': (.43, .436, .465), 'home_trash_can': (.6, .62, .75), 'dress_garbage_bag': (.665, .8, .79), 'pwr_circulation_pump': (.84, .5, .394),
        'urb_cone': (.52, .6, .63), 'barrier': (1.6, .8, .88),
        'fur_cubicle_desk': (2.986, 3., 1.502), 'crt_monitor': (.42, .4, .38), 'office_chair': (.55, .55, .95), 'med_floor_drain': (.5, .5, .01),
        'wall_box': (.67, .2, .91), 'mach_wall_box': (.491, .245, .666), 'pwr_disconnect_switch': (.43, .35, .85), 'pwr_ammeter_box': (.23, .1, .37),
        'pwr_breaker_panel': (.288, .16, .736), 'pwr_fire_cabinet': (.25, .2, .56), 'med_extinguisher': (.24, .16, .66), 'med_first_aid_box': (.37, .12, .35),
        'lab_notice_board': (1.2, .07, .9), 'med_notice_board': (1.2, .07, .9), 'lab_wall_clock': (.4, .03, .4), 'med_wall_clock': (.24, .02, .23),
        'lab_pressure_gauge': (.29, .11, .41), 'valve_wheel': (.32, .12, .32), 'radiator_panel': (1.23, .24, .91), 'art_painting_5': (1.156, .08, .983),
        'lab_pa_horn': (.49, .56, .43), 'pallet': (1.2, 1.15, .16), 'wooden_crate': (1.1, 1., .99), 'packing_crate': (1., 1., .9), 'drum': (.75, .75, 1.08),
        'store_barrel_rusty': (.674, .674, 1.), 'cable_reel': (.85, 1.7, 1.7), 'store_toolbox': (.6, .34, .45), 'pwr_cable_bundle': (2.4, .14, .22),
        'store_shelf_metal': (1.6, .55, 1.8), 'prop_cardboard_box': (.45, .45, .23), 'ind_pallets': (2.213, 1.773, 1.082), 'bench': (1.86, .44, .63),
        'file_cabinet_tall': (.5, .6, 1.3), 'file_cabinet_wide': (.9, .5, .75), 'med_records_cabinet': (.9, .49, 1.), 'med_crash_cart': (.74, .48, 1.),
        'lab_specimen_crate': (1., 1., 1.), 'ind_barrel': (.53, .56, .95), 'trash_can': (.6, .6, .76), 'ind_crate': (.8, .8, .8)}

# A group against a wall: (model, along, out from the wall to its back, up, turn in radians). Along is from the group's middle.
# Nothing solid goes on top of anything solid: two crates and a third beside them are a staircase over the wall.
CRATES = [('pallet', -.75, .12, 0, .04), ('wooden_crate', -.75, .2, .16, .04), ('prop_cardboard_box', -.9, .4, 1.15, -.3), ('pallet', .72, .1, 0, -.05), ('packing_crate', .7, .2, .16, -.1)]
DRUMS = [('drum', -.45, .12, 0, .4), ('drum', .38, .1, 0, 2.1), ('store_barrel_rusty', -.02, .9, 0, 1.2)]
REEL = [('cable_reel', -.6, .15, 0, .06), ('store_toolbox', .55, .12, 0, -.1), ('pwr_cable_bundle', 1.1, .6, 0, .08)]
BOX = 'prop_cardboard_box'
SHELF = [('store_shelf_metal', -.55, .04, 0, 0), (BOX, -.95, .08, .3, .08), (BOX, -.4, .1, .3, -.2), ('store_toolbox', -.8, .12, .8, .1), (BOX, -.15, .07, .8, .25), (BOX, -.85, .09, 1.3, -.1),
         (BOX, .58, .1, 0, .2), (BOX, .6, .13, .23, -.15), (BOX, 1.1, .12, 0, .7)]
RACK = [('mine_shelving', -.1, .04, 0, 0), ('store_jerrycan', -.75, .14, .23, .1), ('store_jerrycan', -.35, .16, .23, -.2), (BOX, .45, .08, .23, .1), (BOX, -.6, .09, .82, -.1), (BOX, -.05, .08, .82, .2),
        ('store_toolbox', .5, .12, .82, 0), (BOX, .3, .08, 1.41, .15), ('store_jerrycan', 1.2, .12, 0, .3)]
POWER = [('mine_portable_generator', -.45, .2, 0, .12), ('store_jerrycan', .35, .12, 0, .3), ('store_jerrycan', .72, .2, 0, -.5), ('pwr_cable_bundle', .1, 1.35, 0, -.1)]
CEMENT = [('store_cement_pallet', -.3, .15, 0, .07), ('dress_bucket', .72, .25, 0, .5)]
BAGS = [('home_trash_can', -.5, .08, 0, .1), ('dress_garbage_bag', .35, .12, 0, .7), (BOX, .95, .12, 0, .4)]
PUMP = [('pwr_circulation_pump', -.6, .2, 0, 0), ('store_toolbox', .3, .25, 0, .4), ('urb_cone', -.7, 1.0, 0, .3), ('urb_cone', .6, .95, 0, 1.1)]
CLOSED = [('barrier', 0, .3, 0, .08), ('urb_cone', -1.3, .4, 0, .3), ('urb_cone', 1.25, .5, 0, 1.2), ('dress_bucket', .6, 1.3, 0, 0)]
PUT_DOWN = {BOX, 'pwr_cable_bundle', 'crt_monitor', 'store_jerrycan', 'store_toolbox', 'dress_bucket', 'dress_garbage_bag'}  # nothing a shin argues with
PALLETS = [('ind_pallets', 0, .15, 0, 0)]
BENCH = [('bench', -.3, .06, 0, 0), ('trash_can', 1.0, .06, 0, .3)]
FILES = [('file_cabinet_tall', -.52, .02, 0, 0), ('file_cabinet_tall', 0, .02, 0, 0), ('file_cabinet_tall', .52, .03, 0, 0), ('prop_cardboard_box', -.5, .1, 1.3, .12)]
WIDE = [('file_cabinet_wide', -.46, .02, 0, 0), ('file_cabinet_wide', .46, .02, 0, 0), ('prop_cardboard_box', .5, .05, .75, -.2)]
RECORDS = [('med_records_cabinet', -.46, .02, 0, 0), ('med_records_cabinet', .46, .02, 0, 0), ('prop_cardboard_box', -.4, .06, 1., .15)]
CART = [('med_crash_cart', 0, .06, 0, .06)]
RADIATOR = [('radiator_panel', 0, .09, 0, 0)]
# Two desks back to back behind their screens, the way an open office is bought: by the yard.
# The chairs are outside because the box it collides with is the whole thing. Somebody got up in a hurry.
CUBICLE = [('fur_cubicle_desk', 0, .3, 0, 0), ('crt_monitor', -.75, 2.05, .9, .1), ('crt_monitor', .7, 1.15, .9, math.pi - .12),
           ('office_chair', -.6, 3.52, 0, .35), ('office_chair', .65, -.45, 0, math.pi - .4)]
SPECIMEN = [('lab_specimen_crate', -.55, .1, 0, .03), ('lab_specimen_crate', .52, .12, 0, -.06), ('prop_cardboard_box', -.5, .3, 1., .2)]
STORES = {'works': [CRATES, DRUMS, REEL, SHELF, PALLETS, BENCH, RACK, POWER, CEMENT, BAGS, PUMP, CRATES], 'office': [FILES, RADIATOR, WIDE, BENCH, BAGS],
          'medical': [RECORDS, RADIATOR, CART, BENCH], 'lab': [SPECIMEN, SHELF, WIDE, RADIATOR]}
ISLANDS = {'works': [CRATES, REEL, DRUMS, PALLETS, CLOSED, CEMENT, PUMP], 'office': [CUBICLE, CUBICLE], 'medical': [], 'lab': [SPECIMEN]}
# One of each for a map that has none: (model, height of its foot, how many the map should have).
# The only notice board in the packs is printed with clinic posters: a ward's, an office's at a stretch, never a works room's.
PIECES = {'works': [('pwr_fire_cabinet', 1.15, 1), ('med_extinguisher', .75, 2), ('lab_pa_horn', 2.3, 1), ('lab_wall_clock', 1.7, 1)],
          'office': [('lab_notice_board', 1.15, 2), ('lab_wall_clock', 2.0, 1), ('med_extinguisher', .75, 1), ('art_painting_5', 1.3, 1)],
          'medical': [('med_notice_board', 1.15, 2), ('med_wall_clock', 2.0, 1), ('med_first_aid_box', 1.3, 1), ('med_extinguisher', .75, 1)],
          'lab': [('lab_notice_board', 1.15, 1), ('lab_wall_clock', 2.0, 1), ('med_extinguisher', .75, 1), ('med_first_aid_box', 1.3, 1), ('lab_pressure_gauge', 1.4, 2)]}
DROPS = [('wall_box', 1.05), ('pwr_disconnect_switch', 1.0), ('mach_wall_box', 1.2), ('pwr_ammeter_box', 1.4), ('pwr_breaker_panel', 1.2)]
RECENT = []  # the last nine groups put down anywhere: the next map gets something else
SKIP_STRUCT = {1, 14, 16}  # liquid, route paint, blood: not in anybody's way


class Room:
    """One map as boxes: what is solid, what hangs, and which way people go."""

    def __init__(self, lines, names):
        self.recs = [l.split('|') for l in lines if '|' in l and not l.startswith('#')]
        self.names = names
        self.map = next(p for p in self.recs if p[0] == 'MAP')
        self.ceiling = num(self.map, 9)
        self.layers = {int(p[2]): (num(p, 4), num(p, 5)) for p in self.recs if p[0] == 'LAYER'}
        self.rows = {}
        for p in self.recs:
            if p[0] == 'ROW':
                self.rows.setdefault(int(p[2]), {})[int(p[3])] = p[4]
        self.ground = self.layers[0][0] if self.layers else 0.
        self.boxes, self.paths, self.count = [], [], {}
        g = self.ground
        add = lambda *b: self.boxes.append(b)
        track = {}
        for p in self.recs:
            t = p[0]
            if t == 'STRUCT' and num(p, 9, -1) not in SKIP_STRUCT:
                add(*(num(p, i) for i in range(2, 8)), 'slab')
            elif t == 'FIXTURE':
                name = names.get(int(num(p, 2)), '')
                self.count[name] = self.count.get(name, 0) + 1
                x, y, b, w, d, h, yaw = (num(p, i) for i in (3, 4, 5, 6, 7, 8, 9))
                c, s = abs(math.cos(yaw)), abs(math.sin(yaw))
                hw, hd = (w * c + d * s) / 2, (w * s + d * c) / 2
                add(x - hw, y - hd, x + hw, y + hd, g + b, g + b + h, 'thing')
            elif t == 'PIPE':
                x1, y1, x2, y2, z1, r, z2 = (num(p, i) for i in range(2, 9))
                add(min(x1, x2) - r, min(y1, y2) - r, max(x1, x2) + r, max(y1, y2) + r, min(z1, z2) - r, max(z1, z2) + r, 'pipe')
            elif t == 'SIGN':
                x, y, z, w, h = (num(p, i) for i in range(2, 7))
                add(x - w / 2, y - w / 2, x + w / 2, y + w / 2, z - h, z + h, 'sign')
            elif t == 'LIGHT':
                add(num(p, 2) - .3, num(p, 3) - .3, num(p, 2) + .3, num(p, 3) + .3, num(p, 4) - .45, num(p, 4) + .45, 'lamp')
            elif t == 'TERMINAL':
                z = g + num(p, 4)
                add(num(p, 2) - .6, num(p, 3) - .6, num(p, 2) + .6, num(p, 3) + .6, z, z + 2, 'screen')
                self.paths.append((num(p, 2), num(p, 3), num(p, 2), num(p, 3), .9))
            elif t == 'DOOR':
                a, b, y, z = num(p, 2), num(p, 3), num(p, 4), g + num(p, 5)
                box = (y - 1.3, a - .45, y + 1.3, b + .45) if num(p, 21) == 1 else (a - .45, y - 1.3, b + .45, y + 2.3)
                add(*box, z - .5, z + 3.2, 'door')
                self.paths.append((*((y, (a + b) / 2) if num(p, 21) == 1 else ((a + b) / 2, y)), *((y, (a + b) / 2) if num(p, 21) == 1 else ((a + b) / 2, y)), 1.5))
            elif t == 'STAIR':
                x1, y1, x2, y2, lo, hi = (num(p, i) for i in range(2, 8))
                add(x1 - .9, y1 - .9, x2 + .9, y2 + .9, min(lo, hi) - 1, max(lo, hi) + 2.4, 'stair')
            elif t in ('WATER', 'COMPACTOR', 'CARGO_LIFT', 'LIFT', 'GLAZING'):
                add(num(p, 2) - .5, num(p, 3) - .5, num(p, 4) + .5, num(p, 5) + .5, -999, 999, 'machine')
            elif t == 'HAZARD':
                add(num(p, 3) - .4, num(p, 4) - .4, num(p, 5) + .4, num(p, 6) + .4, -999, 999, 'machine')
            elif t == 'BREAKABLE':
                add(min(num(p, 2), num(p, 4)) - .2, min(num(p, 3), num(p, 5)) - .2, max(num(p, 2), num(p, 4)) + .2, max(num(p, 3), num(p, 5)) + .2, -999, 999, 'glass')
            elif t in ('CRATE', 'CRATE_PLATE'):
                add(num(p, 2) - 2, num(p, 3) - 2, num(p, 2) + 2, num(p, 3) + 2, -999, 999, 'puzzle')
            elif t == 'PRIM':
                x, y, z, r = num(p, 3), num(p, 4), num(p, 5), max(num(p, 6), num(p, 7), num(p, 8))
                add(x - r, y - r, x + r, y + r, z - r, z + r, 'thing')
            elif t in ('CLUTTER', 'PICKUP', 'CREATURE', 'HUNG_SUIT', 'CHAIN', 'LEAD', 'JOINT', 'ACTOR_PATROL', 'ACTOR_KEY', 'ACTOR_IDLE_KEY', 'ANIM_SPAWN', 'DECAL', 'SEQUENCE_CUE'):
                at = {'HUNG_SUIT': 2, 'CHAIN': 2, 'LEAD': 2, 'ACTOR_PATROL': 3, 'ACTOR_KEY': 4, 'ACTOR_IDLE_KEY': 4, 'ANIM_SPAWN': 4, 'DECAL': 5}.get(t, 3)
                x, y = num(p, at, -99), num(p, at + 1, -99)
                if t in ('ACTOR_PATROL', 'ACTOR_KEY'):
                    last = track.get((t, p[2]))
                    self.paths.append((*(last or (x, y)), x, y, .8))
                    track[(t, p[2])] = (x, y)
                elif t in ('JOINT', 'SEQUENCE_CUE'):
                    pass
                else:
                    r = .45 if t in ('CREATURE', 'ANIM_SPAWN', 'HUNG_SUIT') else .25
                    add(x - r, y - r, x + r, y + r, -999, 999, 'loose')
                    if t == 'LEAD':
                        add(num(p, 5) - .2, num(p, 6) - .2, num(p, 5) + .2, num(p, 6) + .2, -999, 999, 'loose')
            elif t == 'WEAR' and num(p, 2) == 1:
                self.paths.append((*(num(p, i) for i in range(3, 7)), num(p, 7) / 2 + .35))
        self.paths.append((num(self.map, 5), num(self.map, 6), num(self.map, 5), num(self.map, 6), 1.6))

    def tile(self, x, y, layer=0):
        row = self.rows.get(layer, {}).get(int(math.floor(y)), '')
        x = int(math.floor(x))
        return row[x] if 0 <= x < len(row) else ('#' if layer == 0 else '.')

    def floor_at(self, x, y, z):
        """Is the floor at height z under this point one of the map's own?"""
        if any(z + .1 < e < z + 1.9 and k and self.tile(x, y, k) == '=' for k, (e, _) in self.layers.items()):
            return False  # the crawlspace under a raised floor
        for k, (e, _) in self.layers.items():
            if abs(e - z) < .05 and self.tile(x, y, 0) != '#' and (k == 0 or self.tile(x, y, k) == '='):
                return True
        return False

    def head(self, x, y, z):
        """What is overhead at a point: the ceiling, a deck, a slab."""
        top = self.ceiling
        for k, (e, thick) in self.layers.items():
            if k and e - thick > z + 1.5 and self.tile(x, y, k) == '=':
                top = min(top, e - thick)
        for b in self.boxes:
            if b[6] == 'slab' and b[4] > z + 1.9 and b[0] <= x <= b[2] and b[1] <= y <= b[3]:
                top = min(top, b[4])
        return top

    def clear(self, x1, y1, x2, y2, z1, z2, slack=0., kinds=None):
        return not any(b[0] < x2 + slack and b[2] > x1 - slack and b[1] < y2 + slack and b[3] > y1 - slack and b[4] < z2 and b[5] > z1 and (kinds is None or b[6] in kinds) for b in self.boxes)

    def step_up(self, x1, y1, x2, y2, z):
        """A low roof within a jump of here. A crate beside one is a way up, and nobody has dressed the roofs."""
        return any(b[6] in ('slab', 'thing') and z + 1.3 < b[5] < z + 3.2 and (b[2] - b[0]) * (b[3] - b[1]) > 2 and
                   b[0] < x2 + 1.5 and b[2] > x1 - 1.5 and b[1] < y2 + 1.5 and b[3] > y1 - 1.5 for b in self.boxes)

    def off_path(self, x1, y1, x2, y2, extra=0.):
        for a, b, c, d, r in self.paths:
            n = max(1, int(math.hypot(c - a, d - b) / .3))
            for k in range(n + 1):
                px, py = a + (c - a) * k / n, b + (d - b) * k / n
                if math.hypot(max(x1 - px, 0, px - x2), max(y1 - py, 0, py - y2)) < r + extra:
                    return False
        return True


class Wall:
    """A straight piece of wall: `at` along it, seen from the room, n pointing into the room."""

    def __init__(self, face, n, t1, t2, z, top=999.):
        self.face, self.n, self.t1, self.t2, self.z, self.top = face, n, t1, t2, z, top

    def point(self, t, out):
        return (self.face + self.n[0] * out, t) if self.n[0] else (t, self.face + self.n[1] * out)

    def box(self, t1, t2, o1, o2):
        (a, b), (c, d) = self.point(t1, o1), self.point(t2, o2)
        return min(a, c), min(b, d), max(a, c), max(b, d)

    @property
    def yaw(self):
        return math.atan2(*self.n)


def walls(r, floors):
    out = []
    for z in floors:
        for n in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            for line in range(24):
                run = None
                for k in range(25):
                    wall, room = ((line, k), (line + n[0], k)) if n[0] else ((k, line), (k, line + n[1]))
                    good = k < 24 and 0 <= room[0] < 24 and 0 <= room[1] < 24 and r.tile(*wall) == '#' and r.floor_at(room[0] + .5, room[1] + .5, z)
                    if good and run is None:
                        run = k
                    if not good and run is not None:
                        out.append(Wall(line + (1 if sum(n) > 0 else 0), n, run, k, z))
                        run = None
        # Built walls: a slab tall enough to lean on, standing on this floor.
        for b in r.boxes:
            if b[6] != 'slab' or b[5] - z < 2.4 or abs(b[4] - z) > .12 or max(b[2] - b[0], b[3] - b[1]) < 3:
                continue
            for n, face, t1, t2 in (((1, 0), b[2], b[1], b[3]), ((-1, 0), b[0], b[1], b[3]), ((0, 1), b[3], b[0], b[2]), ((0, -1), b[1], b[0], b[2])):
                if t2 - t1 < 3:
                    continue
                w = Wall(face, n, t1, t2, z, b[5])
                if all(r.floor_at(*w.point(t1 + (t2 - t1) * f, .4), z) for f in (.05, .35, .65, .95)):
                    out.append(w)
    return out


def bare(r, w, lo, hi, depth, need, kinds=None, gap=.12):
    """The stretches of a wall with nothing on them between two heights."""
    spans, start, step = [], None, .25
    n = int((w.t2 - w.t1) / step + .01)
    for k in range(n + 1):
        t = w.t1 + k * step
        ok = k < n and r.clear(*w.box(t + .01, t + step - .01, .03, depth), w.z + lo, w.z + hi, 0, kinds)
        if ok and start is None:
            start = t
        if not ok and start is not None:
            if t - start >= need:
                spans.append((start + gap, t - gap))
            start = None
    return spans


class Dresser:
    def __init__(self, r, chunk, names):
        self.r, self.rnd = r, random.Random(chunk * 104729 + 11)  # the same room every time it is run
        self.ids = {v: k for k, v in names.items()}
        self.out, self.spots, self.backs = [], [], []
        warm = sorted(num(p, 9) for p in r.recs if p[0] == 'LIGHT' and num(p, 9) > 1000)
        self.warmth = warm[len(warm) // 2] if warm else 3400
        title = r.map[2].upper()
        self.kind = next((k for p, k in KINDS if re.search(p, title)), 'works')

    def fixture(self, name, x, y, z, yaw, solid):
        w, d, h = SIZE[name]
        self.out.append('FIXTURE|0|%d|%s|%s|%s|%s|%s|%s|%s|%d' % (self.ids[name], fmt(x), fmt(y), '%g' % round(z - self.r.ground, 3), *('%g' % v for v in (w, d, h)), '%g' % round(yaw, 4), solid))
        c, s = abs(math.cos(yaw)), abs(math.sin(yaw))
        hw, hd = (w * c + d * s) / 2, (w * s + d * c) / 2
        self.r.boxes.append((x - hw, y - hd, x + hw, y + hd, z, z + h, 'thing'))

    def pipe(self, a, b, z1, z2, radius, finish):
        self.out.append('PIPE|0|%s|%s|%s|%s|%s|%g|%s|%d' % (*('%g' % round(v, 3) for v in (*a, *b, z1)), radius, '%g' % round(z2, 3), finish))
        self.r.boxes.append((min(a[0], b[0]) - radius, min(a[1], b[1]) - radius, max(a[0], b[0]) + radius, max(a[1], b[1]) + radius, min(z1, z2) - radius, max(z1, z2) + radius, 'pipe'))

    def apart(self, x, y, least):
        return all(math.hypot(x - a, y - b) >= least for a, b in self.spots)

    def runs(self, faces, most):
        """Services: along the wall at the height a fitter on a stepladder would choose."""
        options = []
        for w in faces:
            for t1, t2 in bare(self.r, w, 2.0, 2.75, .3, 3.5, gap=0):
                head = min(w.top - w.z, *(self.r.head(*w.point(t1 + (t2 - t1) * f, .2), w.z) - w.z for f in (.02, .25, .5, .75, .98)))
                if head > 2.55:
                    options.append((t2 - t1, w, t1, t2, min(2.62, head - .16)))
        options.sort(key=lambda o: -o[0])
        done = 0
        for length, w, t1, t2, top in options:
            if done >= most or not self.r.clear(*w.box(t1 + .01, t2 - .01, .03, .3), w.z + 2.0, w.z + 2.75):
                continue
            done += 1
            lines = [(0, .055, .1, 3 if self.kind == 'works' else 4), (.17, .03, .06, 2), (.26, .02, .05, 2)][0 if self.kind in ('works', 'lab') else 1:]
            # Corner to corner the pipe goes into the next wall; stopped short, it turns into this one.
            ends = []
            for t, end, back in ((t1, w.t1, .18), (t2, w.t2, -.18)):
                into = abs(t - end) < .01 and w.top > 900 and self.r.tile(*w.point(t - (.15 if back > 0 else -.15), .1)) == '#'
                ends.append((t if into else t + back, into))
            (t1, in1), (t2, in2) = ends
            for down, radius, out, finish in lines:
                z = w.z + top - down
                self.pipe(w.point(t1, out), w.point(t2, out), z, z, radius, finish)
                for t, into in ((t1, in1), (t2, in2)):
                    if not into:
                        self.pipe(w.point(t, out), w.point(t, 0), z, z, radius, finish)
            at = t1 + self.rnd.uniform(.9, 1.6)
            picks = self.rnd.sample(DROPS, len(DROPS))
            hung = 0
            while at < t2 - .8 and hung < max(1, int(length / 4)):
                name, base = picks[hung % len(picks)]
                wide, deep, high = SIZE[name]
                if self.r.clear(*w.box(at - wide / 2 - .15, at + wide / 2 + .15, .03, deep + .1), w.z + base - .1, w.z + top - .34):
                    x, y = w.point(at, deep / 2 + .004)
                    self.fixture(name, x, y, w.z + base, w.yaw, 0)
                    self.pipe(w.point(at, .05), w.point(at, .05), w.z + base + high - .02, w.z + top - .26, .02, 2)
                    if wide > .4:
                        self.pipe(w.point(at + .12, .05), w.point(at + .12, .05), w.z + base + high - .02, w.z + top - .26, .015, 2)
                    hung += 1
                    at += self.rnd.uniform(3.2, 5.5)
                else:
                    at += .5
        return done

    def mains(self, faces, most):
        """Half way up a tall wall: the big pipes the small ones came from, with a riser down at one end."""
        options = []
        for w in faces:
            for t1, t2 in bare(self.r, w, 4.2, 5.3, .5, 6, gap=.3):
                if w.top > 900 and min(self.r.head(*w.point(t1 + (t2 - t1) * f, .3), w.z + 2) for f in (.02, .25, .5, .75, .98)) > w.z + 6:
                    options.append((t2 - t1, w, t1, t2))
        options.sort(key=lambda o: -o[0])
        for _, w, t1, t2 in options[:most]:
            for up, radius, out in ((4.9, .13, .24), (4.55, .07, .16)):
                z = w.z + up
                self.pipe(w.point(t1, out), w.point(t2, out), z, z, radius, 3 if radius > .1 else 4)
                for t in (t1, t2):
                    self.pipe(w.point(t, out), w.point(t, 0), z, z, radius, 3 if radius > .1 else 4)
            for k in range(1, int((t2 - t1) / 3)):  # something holding it up
                at = t1 + k * 3
                self.pipe(w.point(at, .24), w.point(at, 0), w.z + 4.74, w.z + 4.74, .025, 2)
            for t in (t1 + .6, t2 - .6):
                if self.r.clear(*w.box(t - .15, t + .15, .03, .3), w.z, w.z + 4.4):
                    self.pipe(w.point(t, .16), w.point(t, .16), w.z, w.z + 4.55, .06, 4)
                    break
        return min(most, len(options))

    def pieces(self, faces):
        for name, base, want in PIECES[self.kind]:
            for _ in range(max(0, want - self.r.count.get(name, 0))):
                wide, deep, high = SIZE[name]
                spots = []
                for w in faces:
                    if w.top < w.z + base + high:
                        continue
                    for t1, t2 in bare(self.r, w, base - .1, base + high + .1, max(.35, deep + .1), wide + .5):
                        t = self.rnd.uniform(t1 + wide / 2 + .1, t2 - wide / 2 - .1)
                        x, y = w.point(t, deep / 2 + .004)
                        # By the way in is where an extinguisher belongs, and where a notice gets read.
                        door = min([math.hypot(x - a, y - b) for a, b, c, d, r in self.r.paths] or [9])
                        if self.apart(x, y, 2.2) and self.r.head(x, y, w.z) > w.z + base + high + .1:
                            spots.append((abs(door - 1.6) + self.rnd.random() * 1.5, w, x, y))
                if spots:
                    _, w, x, y = min(spots, key=lambda s: s[0])
                    self.fixture(name, x, y, w.z + base, w.yaw, 0)
                    self.spots.append((x, y))

    @staticmethod
    def extent(group):
        a = [(t - SIZE[m][0] / 2 - .05, t + SIZE[m][0] / 2 + .05, o + SIZE[m][1] + .08, u + SIZE[m][2]) for m, t, o, u, _ in group]
        return min(v[0] for v in a), max(v[1] for v in a), max(v[2] for v in a), max(v[3] for v in a)

    def place(self, group, w, t):
        for name, along, out, up, turn in group:
            x, y = w.point(t + along, out + SIZE[name][1] / 2)
            self.fixture(name, x, y, w.z + up, w.yaw + turn, 0 if name in PUT_DOWN else 1)

    def ground(self, z):
        """A deck is a walkway first, and the scripted walks in the tests agree: nothing goes down on one."""
        return not any(k and abs(e - z) < .05 for k, (e, _) in self.r.layers.items())

    def stores(self, faces, most):
        """Where things get put down by people who meant to come back for them."""
        faces = [w for w in faces if self.ground(w.z)]
        kinds, done = list(STORES[self.kind]), 0
        self.rnd.shuffle(kinds)
        kinds.sort(key=lambda g: RECENT.count(id(g)))
        tries = [(w, t) for w in faces for t in [w.t1 + .5 * k for k in range(int((w.t2 - w.t1) * 2) + 1)]]
        self.rnd.shuffle(tries)
        for _ in range(most * 2):
            if done >= most or not kinds:
                break
            group = kinds.pop(0)
            a, b, deep, high = self.extent(group)
            best = None
            for w, t in tries:
                if t + a < w.t1 + .1 or t + b > w.t2 - .1:
                    continue
                box = w.box(t + a, t + b, .03, deep)
                if not self.r.clear(*box, w.z + .02, w.z + high + .1) or not self.r.off_path(*box, .15) or self.r.step_up(*box, w.z):
                    continue
                # Room to walk past it, with the widest thing in the building.
                front = w.box(t + a, t + b, deep, deep + 1.6)
                room = 1.5
                if not self.r.clear(*front, w.z + .05, w.z + 1.6) or not all(self.r.floor_at(*w.point(t + a + (b - a) * f, deep + room), w.z) for f in (0, .5, 1)):
                    continue
                if not all(self.r.floor_at(*w.point(t + a + (b - a) * f, deep * g), w.z) for f in (0, .5, 1) for g in (.2, 1)):
                    continue
                x, y = w.point(t, deep / 2)
                if not self.apart(x, y, 4.5):
                    continue
                corner = min(t + a - w.t1, w.t2 - t - b)  # into the corner first
                score = corner + self.rnd.random() * 2
                if best is None or score < best[0]:
                    best = (score, w, t, x, y)
            if best:
                _, w, t, x, y = best
                self.place(group, w, t)
                RECENT.append(id(group))
                del RECENT[:-9]
                self.spots.append((x, y))
                self.backs.append((w, t + (a + b) / 2, high))
                done += 1
        return done

    def islands(self, floors, most):
        kinds, done = list(ISLANDS[self.kind]), 0
        self.rnd.shuffle(kinds)
        kinds.sort(key=lambda g: RECENT.count(id(g)))
        for group in kinds:
            if done >= most:
                break
            a, b, deep, high = self.extent(group)
            best = None
            for z in filter(self.ground, floors):
                for i in range(6, 43):
                    for j in range(6, 43):
                        for n in ((0, 1), (1, 0)):
                            x, y = i * .5, j * .5
                            w = Wall((x if n[0] else y) - deep / 2, n, 0, 24, z)
                            t = y if n[0] else x
                            box = w.box(t + a, t + b, 0, deep)
                            wide = (box[0] - 1.7, box[1] - 1.7, box[2] + 1.7, box[3] + 1.7)
                            if not self.apart(x, y, 6) or not self.r.off_path(*box, .3):
                                continue
                            if not all(self.r.floor_at(px, py, z) for px in (wide[0], x, wide[2]) for py in (wide[1], y, wide[3])):
                                continue
                            if self.r.step_up(*box, z) or not self.r.clear(*wide, z + .05, z + 1.9) or not self.r.clear(*box, z + .02, z + high + .2):
                                continue
                            score = self.rnd.random() * 3 + abs(x - 12) * .1 + abs(y - 12) * .1
                            if best is None or score < best[0]:
                                best = (score, w, t, x, y)
            if best:
                _, w, t, x, y = best
                self.place(group, w, t)
                RECENT.append(id(group))
                del RECENT[:-9]
                self.spots.append((x, y))
                done += 1
        return done

    def lamps(self, most):
        """Nobody stacks things in the dark on purpose. A bulkhead over a store with no lamp near it: a pool of light with a reason.
        Not where the lights are on switches: there the dark is the puzzle."""
        if any(p[0] == 'LIGHT' and len(p) > 11 and p[11] for p in self.r.recs):
            return 0
        done = 0
        for w, t, high in self.backs:
            x, y = w.point(t, .02)
            up = min(w.top, self.r.head(*w.point(t, .2), w.z)) - w.z
            near = min([math.hypot(x - b[0] - .3, y - b[1] - .3) for b in self.r.boxes if b[6] == 'lamp' and w.z < b[4] + .45 < w.z + min(up + .3, 9)] or [99])
            if done >= most or near < 3.8 or up < 2.5:
                continue
            for h in (3.1, 2.2, 3.5, 3.9):
                if h < up - .25 and h > high + .2 and self.r.clear(*w.box(t - .2, t + .2, .03, .3), w.z + h - .25, w.z + h + .25):
                    self.out.append('LIGHT|0|%s|%s|%g|1|%g|1.2|7|%d|0' % (fmt(x), fmt(y), round(w.z + h, 2), round(math.atan2(w.n[1], w.n[0]), 5), self.warmth))
                    self.r.boxes.append((x - .3, y - .3, x + .3, y + .3, w.z + h - .45, w.z + h + .45, 'lamp'))
                    done += 1
                    break
        return done

    def drains(self, floors, most):
        """A floor that gets hosed down needs somewhere for it to go."""
        done = 0
        for z in filter(self.ground, floors):
            spots = [(x + .5, y + .5) for x in range(2, 22, 2) for y in range(2, 22, 2)]
            self.rnd.shuffle(spots)
            for x, y in spots:
                if done >= most:
                    return done
                if self.apart(x, y, 5) and self.r.clear(x - .9, y - .9, x + .9, y + .9, z - .02, z + 1.5) and all(self.r.floor_at(x + i, y + j, z) for i in (-1, 1) for j in (-1, 1)):
                    self.fixture('med_floor_drain', x, y, z, 0., 0)
                    self.spots.append((x, y))
                    done += 1
        return done

    def overhead(self, z, most):
        """Pipes across the view. A long hall with nothing hung in it is a shoebox."""
        best = []
        for across in (0, 1):  # 0: the pipe runs along x
            for k in range(6, 43):
                at, run = k * .5, None
                for q in range(0, 49):
                    s = q * .5
                    p = (s + .25, at) if across == 0 else (at, s + .25)
                    good = q < 48 and self.r.floor_at(*p, z)
                    if good and run is None:
                        run = s
                    if not good and run is not None:
                        ends = [(run - .2, at), (s + .2, at)] if across == 0 else [(at, run - .2), (at, s + .2)]
                        if 4 <= s - run <= 24 and all(self.r.tile(*e) == '#' for e in ends):
                            best.append((across, at, run, s))
                        run = None
        self.rnd.shuffle(best)
        done = []
        for across, at, a, b in best:
            if len(done) >= most or any(d[0] != across or abs(d[1] - at) < 5 for d in done):
                continue
            pts = [((a + (b - a) * f / 8, at) if across == 0 else (at, a + (b - a) * f / 8)) for f in range(9)]
            line = [((a + (b - a) * f / 60, at) if across == 0 else (at, a + (b - a) * f / 60)) for f in range(61)]
            top = min(self.r.head(min(max(x, .1), 23.9), min(max(y, .1), 23.9), z) for x, y in line)
            if not 2.9 < top - z < 7.5:
                continue
            h = top - .26
            # A deck lower than head height is not a ceiling, but it is still in the way.
            if any(z + .3 < e < h + .3 and any(self.r.tile(x + i, y + j, k) == '=' for x, y in line for i in (-.3, .4) for j in (-.3, .4)) for k, (e, _) in self.r.layers.items() if k):
                continue
            p, q = pts[0], pts[-1]
            if not self.r.clear(min(p[0], q[0]) - .25, min(p[1], q[1]) - .25, max(p[0], q[0]) + .25, max(p[1], q[1]) + .25, h - .3, h + .2):
                continue
            side = (0, .24) if across == 0 else (.24, 0)
            self.pipe(p, q, h, h, .1, 3)
            self.pipe((p[0] + side[0], p[1] + side[1]), (q[0] + side[0], q[1] + side[1]), h + .03, h + .03, .05, 2)
            done.append((across, at))
        return len(done)


def reached(path, r):
    """The floors a player stands on, from an audit's first line."""
    start = num(r.map, 7)
    levels = [e for e, _ in r.layers.values()]
    near = [z for z in levels if abs(z - start) < .4]
    if path and os.path.exists(path):
        first = open(path, encoding='utf-8', errors='ignore').readline()
        seen = [(float(z), int(c)) for z, c in re.findall(r'(-?[\d.]+):(\d+)@', first)]
        near += [z for z in levels if sum(c for h, c in seen if abs(h - z) < .3) > 500]
    return sorted(set(near))


def save(path, text):
    """Whole or not at all. Windows will refuse a file somebody is reading, and half a map is worse than none."""
    spare = path + '.new'
    with open(spare, 'w', encoding='utf-8', newline='') as f:
        f.write(text)
    for wait in range(20):
        try:
            return os.replace(spare, path)
        except OSError:
            time.sleep(.25)
    os.remove(spare)
    raise SystemExit('%s is open somewhere else; nothing was changed in it' % path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('ranges', nargs='+')
    ap.add_argument('--reach')
    ap.add_argument('--dry-run', action='store_true')
    ap.add_argument('--remove', action='store_true', help='take its own records back out and add nothing')
    o = ap.parse_args()
    want = set()
    for q in o.ranges:
        a, _, b = q.partition('-')
        want |= set(range(int(a), int(b or a) + 1))
    names, total = model_names(), [0] * 6
    for path in sorted(glob.glob(os.path.join(MAPS, '*.rmc'))):
        chunk = int(os.path.basename(path)[:3])
        if chunk not in want:
            continue
        text = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        lines = text.replace('\r\n', '\n').split('\n')
        if BEGIN in lines:
            i, j = lines.index(BEGIN), lines.index(STOP)
            lines = lines[:i] + lines[j + 1:]
        block = []
        r = Room(lines, names)
        outdoors = any(p[0] in ('TERRAIN', 'CAVE') for p in r.recs) or num(r.map, 8) == 1
        if not o.remove and chunk not in LEAVE and not outdoors:
            d = Dresser(r, chunk, names)
            floors = reached(o.reach and os.path.join(o.reach, 'map-audit-%d.txt' % chunk), r)
            faces = walls(r, floors)
            did = [d.stores(faces, 3 if d.kind == 'works' else 2), d.islands(floors, 2), d.runs(faces, {'works': 4, 'lab': 2}.get(d.kind, 0)) + (d.mains(faces, 2) if d.kind == 'works' else 0)]
            before = len(d.out)
            d.pieces(faces)
            did += [len(d.out) - before]
            did += [sum(d.overhead(z, 3) for z in floors[:2]) if d.kind == 'works' and len([p for p in r.recs if p[0] == 'PIPE']) < 120 else 0]
            lit = d.lamps(3)
            if lit:
                print('    %d lamps' % lit)
            if d.kind in ('works', 'medical'):
                d.drains(floors, max(0, 2 - r.count.get('med_floor_drain', 0)))
            block = d.out
            print('%03d %-34s %-8s floors %s: %d stores, %d islands, %d runs, %d pieces, %d overhead, %d records' % (chunk, r.map[2][:34], d.kind, floors, *did, len(block)))
            total = [a + b for a, b in zip(total, did + [len(block)])]
        if block:
            end = lines.index(DATA_END)
            lines = lines[:end] + [BEGIN] + block + [STOP] + lines[end:]
        if not o.dry_run:
            save(path, nl.join(lines))
    print('%d stores, %d islands, %d runs, %d pieces, %d overhead: %d records%s' % (*total, ' (dry run)' if o.dry_run else ''))


if __name__ == '__main__':
    main()
