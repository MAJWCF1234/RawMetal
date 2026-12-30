"""Generate the Starter Map: every part of a custom map lined up, like a debug world.

  python tools/campaign/make_starter_map.py [OUT_TXT] [--index OUT_JSON]

Each part stands on its own plinth with a sign (ID and name) and a HUD label when you
walk up to it. Maps are 24 m cells on a grid, open wherever they touch. Row 0 holds
the rooms, east from the spawn; every later row is one set of models, read eastward,
with a clear corridor down the west side joining the rows:

  WELCOME     map tiles, structure materials, pipes, stairs, doors, water, pickups,
              terminals and signs
  LIGHTS      colour temperatures, tints, gels, flicker, timed and wall lamps, darkness
  HAZARDS     the eight hazard kinds fenced off, a compactor, smoke, cables, glass that
              breaks a piece at a time and holds glass, with things to throw at them
  LIFE        every creature (asleep until hurt) and every actor body, standing still
  LEVELS      a second layer: a deck over the hall, a stair up, a hole to look down
  SCRIPTS     east of Levels: counters, AND/ANY gates, repeat, live values (@kills,
              @remaining, @health) and a campaign-wide event, each one working
  PROPS       the loose clutter kinds and every curated prop you can pick up and throw
  MODELS      every fixture model by set; buildings over 7.5 m shown scaled down
  OUTDOORS    under the model rows: ground paints, terrain, a grove, then the SEAMS
              between maps, north-south and east-west, signed with their open flags
  SHOWCASE    under the rooms, east of Props: DOORS (axes, hinges, leaves, locks, a door
              a Brute beats down), PARTICLES (every EMITTER preset on a switch), LIGHT
              (colour bleed, metals, glass, water, a corner lit by bounce, crystals), THE
              DEAD AND BLOOD (bodies that settle, a creature of each fluid), MACHINE,
              PREDATOR (a hunter and its prey), SOUND (AMBIENT, REVERB, music cues), and south
              of Predator the ATRIUM: a storefront of mixed panes (GLAZING), a ragged hole
              (BREACH) with light through it, and the Growth brush's ivy, moss, creepers and grass;
              west of Physics the SHAPES: every PRIM kind in miniature, the ten newest at full
              size, and a building of overlapping prims in four materials, its seams culled clean;
              south of Physics the WATERWORKS (waterworks.py): what is new since v1.9.18, two rooms of it

Writes "custom maps/Starter Map (old).rmc" by default. The file is also the worked
example for custom maps/GUIDE.html (tools/campaign/make_custom_map_guide.py).
"""
import json, math, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PI, HALF = math.pi, math.pi / 2
NEVER = 'starter_never'          # a state nothing sets: keeps creatures asleep
OX, OY = 1, 1                    # the building's first cell; the forest ring takes column and row 0
FACADE = 14.0                    # height of the building's outer wall, above the tallest hall inside
TOWER = 26.0                     # the stair towers at its outside corners
FOG = (.3, .35, .39, .024)      # outdoor air: blue-grey, thick enough to lose the far wing
SIDES = {'N': (0, -1), 'S': (0, 1), 'W': (-1, 0), 'E': (1, 0)}
OPPOSITE = {'N': 'S', 'S': 'N', 'W': 'E', 'E': 'W'}

# Sizes for the engine's own models (slots 0-62 carry no catalogue size): typical
# placements in the shipped maps, or a measured guess where none exist.
LEGACY_SIZE = {
    0: (2.0, .2, 3.0), 1: (2.0, .2, 3.0), 2: (.6, .6, 3.0), 3: (1.0, .3, .6), 4: (1.0, 1.0, .15), 5: (3.0, .4, 3.0),
    6: (1.87, .6, .99), 7: (1.65, .5, 1.8), 8: (.67, .2, .91), 9: (3.0, .2, 1.5), 10: (3.0, .2, 1.5), 11: (.6, .5, .5),
    12: (2.0, 1.4, 1.6), 13: (.91, .5, 2.2), 14: (1.58, 1.62, 2.2), 15: (1.2, 1.15, .16), 16: (2.05, 4.9, 2.15),
    20: (1.2, .6, 1.2), 22: (.78, .49, 1.3), 23: (1.2, 2.6, 2.2), 24: (1.4, .7, .75), 25: (1.6, 1.6, .75),
    31: (.9, .5, .75), 32: (.5, .6, 1.3), 35: (.35, .35, 1.1), 37: (.9, .3, 1.8), 39: (1.9, 1.4, 2.7), 40: (.4, .4, .7),
    41: (2.4, 1.0, 1.1), 42: (.5, .5, .6), 43: (.3, .3, 4.0), 44: (.4, .1, 4.7), 45: (.32, .12, .32), 46: (3.0, 3.0, 2.5),
    47: (2.44, 6.1, 2.6), 48: (2.44, 10.8, 2.5), 49: (.55, .55, .8), 50: (1.0, .8, 1.9), 51: (1.86, .44, .63),
    52: (1.4, .55, .7), 53: (3.77, 1.72, 2.27), 55: (2.2, 2.8, 2.9), 56: (3.83, 22.4, 5.33), 57: (1.6, .3, 1.1),
    58: (.97, .41, 2.24), 60: (1.29, .08, 1.58), 61: (2.27, .54, .95), 62: (1.5, .68, 2.38)}

SECTIONS = [  # (title, test on the model name); the first that matches wins
    ('ENGINE AND OFFICE', lambda n, s: s < 63 or n.startswith('office_')),
    ('INDUSTRIAL', lambda n, s: n.startswith('ind_')),
    ('MEDICAL', lambda n, s: n.startswith(('med_', 'clinic_'))),
    ('LABS', lambda n, s: n.startswith(('lab_', 'anl_'))),
    ('POWER AND WATER', lambda n, s: n.startswith('pwr_')),
    ('MINES', lambda n, s: n.startswith('mine_')),
    ('CAVERNS', lambda n, s: n.startswith(('cave_', 'rock_'))),
    ('SCRAP CITY', lambda n, s: n.startswith('scrap_')),
    ('OUTDOORS', lambda n, s: True)]

CLUTTER_KINDS = ['paper', 'cardboard', 'bottle', 'electronics A', 'electronics B', 'plastic', 'wood']
CREATURES = ['Huntsman', 'Wasp', 'Brute', 'Warden', 'Mutant', 'Snatcher', 'Chimera', 'Transformed', 'Machine']
ACTORS = ['Worker', 'Wasp', 'Huntsman', 'Cargo', 'Cleanup', 'Cleanup Engineer', 'Cleanup Sharpshooter', 'Cleanup Heavy',
          'Cleanup Medic', 'Cleanup Rusher', 'Scientist', 'Senior Scientist', 'Female Scientist', 'Female Doctor',
          'Lab Tech', 'Investigator', 'Incinerator', 'Riot Guard']
HAZARDS = ['Electricity', 'Steam', 'Crusher', 'Toxic', 'Fire', 'Falling debris', 'Pressure', 'Anomaly']
PICKUPS = ['Health', 'Shotgun ammo', 'Handgun ammo']
MATERIALS = {0: 'default wall', 1: 'water (hidden)', 2: 'steel', 3: 'wall finish', 4: 'rust', 5: 'concrete',
             6: 'hidden', 7: 'grating', 8: 'dark steel', 9: 'hidden', 10: 'brick', 11: 'tread plate', 12: 'timber',
             13: 'hazard stripe', 14: 'yellow paint', 15: 'bunker concrete', 16: 'blood', 17: 'glass', 18: 'rubber',
             19: 'copper', 20: 'pale steel', 21: 'office wall', 22: 'drop ceiling', 23: 'carpet', 24: 'office tile',
             25: 'glow', 26: 'rock', 27: 'clinic tile', 28: 'lab panel', 29: 'corrugated', 30: 'invisible proxy',
             31: 'brick', 32: 'mine timber', 33: 'ancient stone', 34: 'growth', 35: 'crystal',
             36: 'teal dado', 37: 'green dado', 38: 'maroon dado', 39: 'curtain', 40: 'formwork', 41: 'board-form',
             42: 'cast concrete', 43: 'weathered', 44: 'stained', 45: 'ribbed', 46: 'tread plate', 47: 'rusted steel',
             48: 'metal roofing', 49: 'asphalt', 50: 'floor tile', 51: 'plank floor',
             52: 'chain-link mesh', 53: 'light shaft (god rays; facing: the way it falls)'}
# Debug materials 54-80: the prototype grid colours and symbols (tools/library/debug_materials.py).
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'library'))
import debug_materials  # noqa: E402
import waterworks  # noqa: E402
MATERIALS.update({debug_materials.FIRST_MATERIAL + i: name for i, (_, name) in enumerate(debug_materials.DEBUG)})
SURFACES = ['concrete', 'pressure works', 'brick', 'clinic tile', 'lab panel', 'rock', 'corrugated', 'office plaster',
            'mine timber', 'ancient stone', 'clinic teal', 'clinic green', 'clinic maroon', 'foundry', 'pressure hall', 'gantry', 'service']
START_X = 2.2                     # museum rows start east of the section corridor
ACCENT = {'WELCOME': 0x3c8cd8, 'LIGHTS': 0xe0b030, 'HAZARDS': 0xd84030, 'LIFE': 0x50b060, 'PROPS': 0x9070d0}


def f(v):
    if isinstance(v, str): return v
    if isinstance(v, bool): return '1' if v else '0'
    if isinstance(v, int): return str(v)
    s = f'{v:.4f}'.rstrip('0').rstrip('.')
    return '0' if s in ('-0', '') else s


class Starter:
    def __init__(self):
        self.maps = []          # one dict per map: records, rows, walls, meta
        self.index = []         # what stands where, for the guide
        self.world = []         # campaign-wide records (terrain, ground paint, horizon), world metres
        self.doors = {}         # (map index, side) -> [(from, to)] metres along that edge left open to outside
        self.thresholds = []    # TERRAIN_FLATs under the door landings, written last so nothing levels them again
        self.raised = []        # (map, world x, world y, height, FIXTURE fields): plants on ledges, based once the ground is known
        self.absolute = []      # (map, x1, y1, x2, y2, bottom, top, material, rail): outdoor STRUCTs at absolute heights
        self.sloped = 0         # absolute boxes over ground that falls further than they are tall
        self.closed = set()     # pairs of neighbouring cells whose shared edge stays shut
        self.start = 0          # the map you spawn in
        self.format2 = False    # FORMAT|2: some record carries named fields (GLAZING, BREACH)
        self.prefabs = []       # PREFAB blocks (the Kits Gallery's kits), written above the first map
        self.multiplayer = []   # MULTIPLAYER and SPAWN records (docs/Systems/multiplayer.md), under CAMPAIGN

    # --- maps -------------------------------------------------------------------------------
    def new_map(self, name, col, row, ceiling=4.0, surface=None, ambient=.34, shift=True):
        """Maps sit on a grid of 24 m cells; an edge is open wherever a neighbour exists.
        col and row count from the building's corner; the forest ring sits outside it."""
        if shift: col, row = col + OX, row + OY
        m = {'name': name, 'records': [], 'ceiling': ceiling, 'surface': surface, 'ambient': ambient,
             'walls': set(), 'lights': True, 'index': len(self.maps), 'col': col, 'row': row,
             'outdoor': False, 'layers': []}
        self.maps.append(m)
        return m

    def outdoor_map(self, name, col, row, shift=True):
        """Environment 1 under the zone sky: the campaign's TERRAIN shapes the ground and every
        height on the map (props, signs, posts, creatures) is measured from that ground."""
        m = self.new_map(name, col, row, ceiling=2.8, ambient=.2, shift=shift)
        m.update(outdoor=True, lights=False, haze=FOG)
        return m

    def rec(self, m, *fields):
        m['records'].append('|'.join(f(x) for x in fields))

    def zone(self, m, x1, y1, x2, y2, name, title='', bottom='', top=''):
        x1, y1, x2, y2 = max(0, x1), max(0, y1), min(24, x2), min(24, y2)
        self.rec(m, 'ZONE', m['index'], x1, y1, x2, y2, name[:40], bottom, top, title[:40])

    def sign(self, m, x, y, z, w, h, title, sub, accent, yaw=PI):
        self.rec(m, 'SIGN', m['index'], x, y, z, w, h, yaw, title[:28], sub[:34], accent)

    def struct(self, m, x1, y1, x2, y2, bottom, top, material, rail=0):
        self.rec(m, 'STRUCT', m['index'], x1, y1, x2, y2, bottom, top, rail, material)

    def astruct(self, m, x1, y1, x2, y2, bottom, top, material, rail=0):
        """A STRUCT at absolute heights, level with the indoor floors. Outdoors the engine adds
        the lowest ground under a box to its bottom and the highest to its top, so these wait
        for the terrain (settle) and are written with those taken off again."""
        if not m['outdoor']: return self.struct(m, x1, y1, x2, y2, bottom, top, material, rail)
        self.absolute.append((m, x1, y1, x2, y2, bottom, top, material, rail))

    def post_sign(self, m, cx, front, title, sub, accent, width=.9):
        """A label stand at the front of a pad: a short steel post, the sign on its face."""
        self.struct(m, cx - width / 2, front - .06, cx + width / 2, front, 0, .55, 20)
        self.sign(m, cx, front - .07, .34, width - .06, .3, title, sub, accent)

    def fence(self, m, x1, y1, x2, y2):
        for a in ((x1, y1, x2, y1 + .06), (x1, y2 - .06, x2, y2), (x1, y1, x1 + .06, y2), (x2 - .06, y1, x2, y2)):
            self.struct(m, *a, 0, 1.1, 2, rail=1)

    # --- museum rows --------------------------------------------------------------------------
    def museum(self, title, items, accent, surface_cycle, row):
        """Pack items into rows of plinths across as many maps as it takes, eastward along
        one grid row. Each item is a dict with w, d, h, a label and an emit(m, cx, cy, base)
        that writes its own records. x 0-2 stays clear: the corridor between sections."""
        maps = []
        def begin():
            n = len(maps)
            tall = max((it['h'] for it in items), default=2)
            m = self.new_map('%s%s' % (title.title(), ' %d' % (n + 1) if n else ''), n, row,
                             ceiling=min(14.0, max(4.5, tall + 1.2)),
                             surface=surface_cycle[len(self.maps) % min(13, len(surface_cycle))])   # thirteen finishes when these were hung
            if n == 0: self.zone(m, 0, 0, 24, 1.2, '', title)
            maps.append(m)
            return m
        m = begin(); x = START_X; y0 = 2.6; band = []
        def flush():
            nonlocal y0, band
            if not band: return
            depth = max(b[1]['d'] for b in band) + .3
            for cx, it, cw in band:
                cy = y0 + depth / 2
                small = it['h'] < .6 and it['w'] < 1.3 and it['d'] < 1.3
                top = .75 if small else .04
                pw, pd = it['w'] + .2, it['d'] + .2
                self.struct(m, cx - pw / 2, cy - pd / 2, cx + pw / 2, cy + pd / 2, 0, top, 20 if small else 13)
                it['emit'](m, cx, cy, top)
                front = cy - pd / 2
                if small:
                    self.sign(m, cx, front - .01, .42, min(.9, cw - .1), .28, it['title'], it['sub'], accent)
                else:
                    self.post_sign(m, cx, front - .15, it['title'], it['sub'], accent, min(.9, cw - .1))
                self.zone(m, cx - cw / 2, y0 - 2.0, cx + cw / 2, y0 + depth, it['zone'])
                self.index.append({'map': m['index'], 'section': title, 'x': round(cx, 2), 'y': round(cy, 2),
                                   'title': it['title'], 'name': it['sub'], 'w': it['w'], 'd': it['d'], 'h': it['h']})
            y0 += depth + 2.3
            band = []
        for it in items:
            cw = max(it['w'], .85) + .55
            if x + cw > 22.8:
                flush(); x = START_X
            depth = it['d'] + .3
            if y0 + max([depth] + [b[1]['d'] + .3 for b in band]) > 22.6:
                flush(); x = START_X
                if y0 + depth > 22.6:
                    m = begin(); y0 = 2.6
            band.append((x + cw / 2, it, cw)); x += cw
        flush()
        return maps

    # --- output -------------------------------------------------------------------------------
    def settle(self):
        """An outdoor FIXTURE's base is measured from the terrain under it, so a plant on a
        ledge z metres up stands at z less the ground there (Ashfall's port of the terrain)."""
        sys.path.insert(0, os.path.join(ROOT, 'tools', 'ashfall'))
        from build_zone import Terrain
        t = None
        for line in self.world + self.thresholds:
            f = line.split('|')
            if f[0] == 'TERRAIN':
                t = Terrain(seed=int(f[1]), base=float(f[2]), amplitude=float(f[3]), scale=float(f[4]), roughness=float(f[5]))
            elif f[0] == 'TERRAIN_FLAT' and t:
                t.flats.append(tuple(float(v) for v in f[1:7]))
        for m, x, y, z, fields in self.raised:
            fields[5] = z - (t.ground(x, y) if t else 0)
            self.rec(m, *fields)
        self.raised = []
        for m, x1, y1, x2, y2, bottom, top, material, rail in self.absolute:
            ox, oy = 24 * m['col'], 24 * m['row']                       # World::settleExclusionFacilityOnTerrain
            nx, ny = max(1, math.ceil((x2 - x1) * 2)), max(1, math.ceil((y2 - y1) * 2))
            under = [t.ground(ox + x1 + (x2 - x1) * i / nx, oy + y1 + (y2 - y1) * j / ny) if t else 0
                     for i in range(nx + 1) for j in range(ny + 1)]
            low, high = bottom - min(under), top - max(under)
            if high < low: self.sloped += 1                             # ground falls more than the box is tall:
            self.struct(m, x1, y1, x2, y2, min(low, high), high, material, rail)   # it reaches down to meet it
        self.absolute = []

    def write(self, path):
        self.settle()
        out = ['META_LEVEL_ID: 0', 'META_LEVEL_NAME: Starter Map', 'META_DEFAULT_TARGET: CUSTOM',
               'META_CAMPAIGN_NAME: STARTER MAP (OLD)', '',
               '# The Starter Map: every part of a custom map lined up, like a debug world.',
               '# Generated by tools/campaign/make_starter_map.py. Read custom maps/GUIDE.html first;',
               '# every line below is one record of the format it explains. Lines starting # are notes.',
               '', '--- CUSTOM_CAMPAIGN_DATA_START ---', '# Map format 2: records may end in named key=value fields (GUIDE.html, section 9).',
               'FORMAT|2', 'CAMPAIGN|STARTER MAP (OLD)|%d' % self.start]
        if self.multiplayer:
            out += ['', '# ==== Multiplayer: the modes, the deathmatch map and where match players start ====',
                    '# MULTIPLAYER|deathmatch|coop|dmmap|maxplayers|fraglimit (0 none)|timelimit (minutes, 0 none)|friendlyfire',
                    '# SPAWN|map|x|y|z|yaw (degrees, 0 east, 90 south)|team (0 any). All named fields (docs/Systems/multiplayer.md).'] + self.multiplayer
        if self.prefabs:
            out += ['', '# ==== Prefabs: the Campaign Builder\'s kits (tools/campaign/kits.py), in metres from their middle;',
                    '# the Kits Gallery sets each down with a PREFAB_PLACE ===='] + self.prefabs
        if self.world:
            out += ['', '# ==== Campaign-wide: terrain, ground paint, horizon (world metres; outdoor maps only) ===='] + self.world
            if self.thresholds:
                out += ['# Terrain walks half a metre above its TERRAIN_FLAT height, so ground levelled at -1 meets',
                        '# a STRUCT landing at 0 (the indoor floor) with one .25 m step down.'] + self.thresholds
        cells = {(m['col'], m['row']) for m in self.maps}
        for i, m in enumerate(self.maps):
            out += ['', '# ==== Map %d: %s ====' % (i, m['name'])]
            spawn = m.get('spawn', (12, 1.6, HALF))
            c, r = m['col'], m['row']
            # The y=0 edge is "north", y=24 "south".
            def open_to(n):
                return n in cells and frozenset(((c, r), n)) not in self.closed
            north, south, west, east = open_to((c, r - 1)), open_to((c, r + 1)), open_to((c - 1, r)), open_to((c + 1, r))
            # MAP|index|name|originX|originY|spawnX|spawnY|spawnZ|environment|ceiling|ambient|skybox|
            #     openN|openS|openW|openE|lift|residencyGroup|floorMaterial|musicCue|spawnYaw|spawnPitch|startUnarmed
            #     [|hazeR|hazeG|hazeB|hazeDensity[|wetness]]
            out.append('|'.join(f(v) for v in ['MAP', i, 'Starter Map / ' + m['name'], 24 * c, 24 * r, spawn[0], spawn[1], 0,
                                                int(m['outdoor']), m['ceiling'], m['ambient'],
                                                'brutal_wasteland' if m['outdoor'] else 'industrial_night',
                                                int(north), int(south), int(west), int(east), 0, -1, 0, m.get('music', 0), spawn[2], 0, 0,
                                                *m.get('haze', ('', '', '', '') if 'wetness' in m else ()),
                                                *((m['wetness'],) if 'wetness' in m else ())]) + waterworks.map_fields(m['name']))
            if m['surface'] is not None:
                s = SURFACES.index(m['surface'])
                out.append('SURFACE|%d|%d|%d|-1' % (i, s, s if s not in (3, 4, 10, 11, 12) else 0))
            out.append('LAYER|%d|0|%s|0|0' % (i, 'Ground' if m['outdoor'] else 'Hall floor'))
            # Outdoors a closed edge needs no wall: the MAP open flags alone stop you there.
            edge = (lambda x, y: False) if m['outdoor'] else (
                lambda x, y: (y == 0 and not north) or (y == 23 and not south) or (x == 0 and not west) or (x == 23 and not east))
            for y in range(24):
                row = ''.join('#' if edge(x, y) or (x, y) in m['walls'] else m.get('tiles', {}).get((x, y), '.') for x in range(24))
                out.append('ROW|%d|0|%d|%s' % (i, y, row))
            for k, (name, elevation, thickness, deck, *named) in enumerate(m['layers'], 1):
                out.append('LAYER|%d|%d|%s|%s|%s' % (i, k, name, f(elevation), f(thickness)) + ''.join('|' + n for n in named))
                for y in range(24):
                    out.append('ROW|%d|%d|%d|%s' % (i, k, y, ''.join('=' if (x, y) in deck else '.' for x in range(24))))
            if m['lights']:
                z = m['ceiling'] - .15
                for lx in (4, 12, 20):
                    for ly in (4, 12, 20):
                        out.append('LIGHT|%d|%s|%s|%s|0|0|1.1|%s' % (i, lx, ly, f(z), f(min(24, m['ceiling'] + 9))))
            out += m['records']
        out.append('--- CUSTOM_CAMPAIGN_DATA_END ---')
        with open(path, 'w', encoding='ascii', newline='\r\n') as fh:
            fh.write('\n'.join(out) + '\n')
        return len(out)


# The parts imported for 1.5.3 (docs/Assets/library-parts-1.5.3.md): every bld_* building part, and
# these mine and cave pieces. They stand in the Parts Gallery, not the museum rows, so no row grows
# a map and no later map is renumbered.
GALLERY_EXTRA = ('mine_lantern', 'mine_barrel', 'mine_barrel_wide', 'mine_crate', 'mine_crate_long', 'mine_petrol_can',
                 'mine_locker', 'mine_shelving', 'mine_tray', 'mine_gravel_heap', 'cave_rock_boulder_b', 'cave_rock_lump',
                 'cave_rock_pillar', 'cave_rock_tall', 'cave_rock_wall', 'cave_rock_chunk', 'cave_rock_2m_a',
                 'cave_rock_2m_b', 'cave_rock_4m_a', 'cave_rock_4m_b', 'cave_gem_pile_blue', 'cave_gem_pile_red')


def in_gallery(name):
    return (name.startswith('bld_') or name in GALLERY_EXTRA) and name not in PARTS_156


# The parts imported for 1.5.6 (tools/library/batches/parts-1.5.6.json, docs/Assets/library-parts-1.5.6.md):
# they furnish the Kits Gallery's kits, and stay out of the museum rows and the Parts Gallery.
PARTS_156 = {n for job in json.load(open(os.path.join(ROOT, 'tools', 'library', 'batches', 'parts-1.5.6.json')))
             for n in (job['pick'] if 'pick' in job else [job['name']])}
# The 2026-11-23 structure parts (the user's packs: slabs, rebar, the blast-door frame, the bathroom set, facade
# modules) furnish the Kits Gallery's third yard, like the 1.5.6 parts; flat ones have no height to show alone.
PARTS_156 |= {'slab_broken', 'slab_chipped', 'slab_full', 'concrete_block_cracked', 'rebar_bars_a', 'rebar_bars_b', 'blast_door_frame',
              'bath_stall_open', 'bath_drain', 'bath_pipe', 'bath_wall_tile', 'bath_floor_tile', 'facade_stucco_window',
              'facade_concrete', 'facade_brick_window', 'airlock_bulkhead'}


def models():
    t = open(os.path.join(ROOT, 'src', 'world', 'ModelIds.h')).read()
    names = [(int(i), n) for n, i in re.findall(r'inline constexpr int (\w+)=(\d+);', t)]
    sizes = [tuple(map(float, re.findall(r'[-\d.]+', r)))
             for r in re.findall(r'\{([^}]*)\}', re.search(r'float size\[\]\[3\]=\{(.*?)\};', t, re.S).group(1))]
    fronts = json.load(open(os.path.join(ROOT, 'tools', 'dev', 'model_fronts.json')))
    result = []
    for slot, name in sorted(names):
        if name.startswith('gib_'):
            continue   # authored gibs (tools/library/make_gibs.py) are pieces of props, not models to show
        w, d, h = sizes[slot] if slot < len(sizes) and sizes[slot] != (0, 0, 0) else LEGACY_SIZE.get(slot, (1, 1, 1))
        # Unlisted engine models (0-62) face -z: yaw 0 shows their front, as the shipped maps place them.
        front = fronts.get(name, {}).get('front', '+z') if isinstance(fronts.get(name), dict) else '+z' if slot >= 63 else '-z'
        result.append((slot, name, w, d, h, {'+z': PI, '-z': 0, '+x': HALF, '-x': -HALF}.get(front, PI)))
    return result


def animation_corner(s):
    """ANIMATION, the north-west corner of Levels: an authored ambush (ANIM, ANIM_KEY, ANIM_SPAWN, nothing in code).
    Walk up to it: it crouches, rears with both blades and lunges, jolting and drawing the view; step back and it
    waits for the next one. The Builder's Animator opens it as "ambush"."""
    m = next(x for x in s.maps if x['name'] == 'Levels')
    i = m['index']
    s.rec(m, 'ANIM', i, 'ambush', 'skinbot', 2.4, 0)

    def key(channel, t, ease, *v):
        s.rec(m, 'ANIM_KEY', i, 'ambush', channel, t, ease, *v)
    for t, e, v in ((0, 1, (0, 0, -.35, 0, 0, 0)), (.7, 1, (0, -.3, .25, 0, 28, 0)), (1.05, 1, (0, 1.6, 0, 0, -8, 0)), (2.4, 0, (0, 1.5, -.1, 0, -4, 0))):
        key('root', t, e, *v)
    for t, e, v in ((0, 1, (50, -20, 0)), (.5, 0, (0, 0, 25)), (.62, 0, (0, 10, -30)), (1.1, 1, (0, 5, 0))):
        key('head', t, e, *v)
    for leg, side in (('armL', -1), ('armR', 1)):
        for t, e, v in ((0, 1, (0, 0, 0)), (.7, 1, (side * .35, .2, 1.5)), (1.05, 0, (-side * .15, 2.1, .75)), (1.4, 1, (-side * .1, 1.95, .15))):
            key(leg, t, e, *v)
    for leg in ('legL', 'legR'):
        for t, e, v in ((0, 0, (0, 0, 0)), (.8, 1, (0, 0, 0)), (1.1, 1, (0, 1.35, 0))):
            key(leg, t, e, *v)
    key('sound', .55, 0, 153, .8)          # the skinbot's surge
    key('view', 0, 0, 0)
    key('view', .6, 0, .7)
    key('view', 1.6, 0, 0)
    key('shake', 1.1, 0, 1)
    s.rec(m, 'ANIM_SPAWN', i, 'levels_ambush', 'ambush', 3.4, 2.6, 0, 60, '', 1, 4.2, .4, 3.4, 0, 1, 1)
    s.zone(m, 1, 1, 8, 8, 'ANIMATION / walk up to the ambush')
    s.index.append({'map': i, 'section': 'ANIMATION', 'x': 3.4, 'y': 2.6, 'title': 'ANIM_SPAWN', 'name': 'authored ambush (Animator)'})


def build():
    s = Starter()
    allm = models()
    slot = {n: i for i, n, *_ in allm}
    catalogue = {n: (w, d, h) for _, n, w, d, h, _ in allm}
    blue = ACCENT['WELCOME']

    # ---- WELCOME -----------------------------------------------------------------------------
    m = s.new_map('Welcome', 0, 0, ceiling=7.6)
    m['spawn'] = (12, 2.2, HALF)
    # The far wall keeps one gap (x 9-12) into the model sections behind it.
    m['walls'] |= {(x, 23) for x in range(24) if not 9 <= x <= 11}
    s.zone(m, 0, 0, 24, 3.5, 'WELCOME', 'WELCOME')
    s.doors[(m['index'], 'N')] = [(10, 14)]          # the front door, out to the forest
    s.sign(m, 17.5, 22.95, 3.0, 6.0, 1.1, 'STARTER MAP', '< ROOMS    MODELS: THROUGH THE GAP >', blue)
    s.sign(m, 10.5, 22.95, 3.4, 2.4, .4, 'MODELS THIS WAY', 'one row per set, west corridor', blue)
    s.rec(m, 'TERMINAL', 0, 9.5, 2.6, 0, 0, 'STARTER MAP / READ ME',
          'EVERY PART OF A CUSTOM MAP STANDS HERE WITH ITS ID.',
          'ROOMS: WALK EAST. MODELS: THROUGH THE GAP. GUIDE.html', '', 0, '', HALF)
    # Map tiles: characters in ROW records that build blocks by themselves.
    for x, ch, name in ((2, 'C', 'crate tile 0.6 m'), (4, 'B', 'barrel tile (explodes)'), (6, 'T', 'tank tile 2.6 m')):
        m.setdefault('tiles', {})[(x, 6)] = ch
        s.post_sign(m, x + .5, 5.75, 'ROW "%s"' % ch, name, blue, .95)
        s.zone(m, x - .3, 3.8, x + 1.3, 7.2, 'ROW TILE %s / %s' % (ch, name))
        s.index.append({'map': 0, 'section': 'WELCOME', 'x': x + .5, 'y': 6.5, 'title': 'ROW "%s"' % ch, 'name': name})
    # Pipes: the seven finishes, standing as risers.
    for k in range(7):
        x = 14.5 + k * 1.1
        s.rec(m, 'PIPE', 0, x, 5.6, x, 5.6, 0, .09, 2.6, k)
        s.post_sign(m, x, 5.25, 'PIPE %d' % k, ['service', 'rusted', 'steel', 'yellow', 'red', 'pale', 'dark'][k], blue, .95)
        s.zone(m, x - .55, 3.8, x + .55, 6.2, 'PIPE material %d' % k)
    # Stairs: solid, open underside, open with rails; each up to a deck.
    for k, (x, label, extra) in enumerate(((1.5, 'STAIR solid', []), (4.5, 'STAIR open', [1, .08, 0]), (7.5, 'STAIR open+rails', [1, .08, 1]))):
        s.rec(m, 'STAIR', 0, x, 14.5, x + 2, 18, 0, 1.6, 9, 1, 1, *extra)
        s.struct(m, x, 18, x + 2, 20, 1.5, 1.6, 11)
        s.post_sign(m, x + 1, 14.2, label, 'STAIR record', blue, 1.6)
        s.zone(m, x, 13.2, x + 2, 20, label)
    # Water: a basin you can wade in.
    for a in ((13, 13.5, 18, 13.6), (13, 17.4, 18, 17.5), (13, 13.5, 13.1, 17.5), (17.9, 13.5, 18, 17.5)):
        s.struct(m, *a, 0, .5, 5)
    s.rec(m, 'WATER', 0, 13.1, 13.6, 17.9, 17.4, 0, .42)
    s.post_sign(m, 15.5, 13.3, 'WATER', 'wade in', blue, 1.4)
    s.zone(m, 13, 12.4, 18, 17.5, 'WATER volume')
    # What is in it floats or sinks by its density (Buoyancy.cpp): a wooden crate, a cardboard box
    # and a hard hat ride and bob; a monitor lies on the bed. Throw things in, shoot it, wade it.
    physics = json.load(open(os.path.join(ROOT, 'tools', 'campaign', 'prop_physics.json')))
    floating = {n: (i, w, d, h) for i, n, w, d, h, _ in models()}
    for name, x, y, base, yaw in (('wooden_crate', 14.3, 15.9, .13, .3), ('prop_cardboard_box', 16.6, 16.5, .3, 1.1),
                                  ('mine_hard_hat', 15.7, 14.4, .38, 0), ('crt_monitor', 17.0, 14.4, 0, 2.6)):
        sl, w, d, h = floating[name]
        w, d, h = physics.get(name, {}).get('size', (w, d, h))
        s.rec(m, 'CLUTTER', 0, 7, x, y, base, yaw, sl, w, d, h, 0, 0, '')
    # Pickups.
    for k, name in enumerate(PICKUPS):
        x = 19.5 + k * 1.3
        s.rec(m, 'PICKUP', 0, k, x, 15.5)
        s.post_sign(m, x, 14.6, 'PICKUP %d' % k, name, blue, 1.1)
        s.zone(m, x - .6, 13.4, x + .6, 16.4, 'PICKUP kind %d / %s' % (k, name))
    # The sniper rifle (kind 7), set down at the row's end; no sign (a map keeps to three).
    s.rec(m, 'PICKUP', 0, 7, 23.3, 15.5)
    s.zone(m, 22.7, 13.4, 23.9, 16.4, 'PICKUP kind 7 / Sniper rifle')
    # A box of .308 rifle rounds (kind 8) at the row's other end (the map is 24 m wide: nothing past x 23.9).
    s.rec(m, 'PICKUP', 0, 8, 18.2, 15.5)
    s.zone(m, 17.6, 13.4, 18.8, 16.4, 'PICKUP kind 8 / .308 rifle rounds')
    # Doors: a short block wall with a sliding and a swinging door into a closet.
    for x in range(13, 24):
        if x not in (15, 16, 19, 20): m['walls'].add((x, 20))
    m['walls'] |= {(12, 21), (12, 22), (23, 21), (23, 22)}
    s.rec(m, 'DOOR', 0, 15, 17, 20.5, 0, 0, 0, 0, 0, 0)
    s.rec(m, 'DOOR', 0, 19, 21, 20.5, 0, 0, 0, 1, 0, 0)
    s.sign(m, 16, 19.95, 2.75, 1.6, .32, 'DOOR sliding', 'DOOR record', blue)
    s.sign(m, 20, 19.95, 2.75, 1.6, .32, 'DOOR swinging', 'swinging flag 1', blue)
    s.zone(m, 14.5, 18.4, 17.5, 20, 'DOOR / sliding')
    s.zone(m, 18.5, 18.4, 21.5, 20, 'DOOR / swinging')
    # A control terminal that switches a red lamp.
    s.rec(m, 'TERMINAL', 0, 13.6, 18.8, 0, 1, 'LAMP SWITCH', 'A CONTROL TERMINAL SETS A STATE.', 'THE RED LAMP LISTENS FOR IT.', 'starter_lamp', 1, '', -HALF)
    s.rec(m, 'LIGHT', 0, 14.0, 18.8, 4.3, 0, 0, 1.6, 5, 3400, 0, 'starter_lamp', 1, 0, '', '', '', '', '', '', '', '', 1, .1, .06)
    s.zone(m, 12.4, 17.6, 14.4, 20, 'TERMINAL control + switched LIGHT')
    s.sign(m, 13.5, 19.95, 1.4, .9, .3, 'TERMINAL', 'E: red lamp', blue)

    # ---- LIGHTS --------------------------------------------------------------------------------
    m = s.new_map('Lights', 1, 0, ceiling=3.6, ambient=.12)
    m['lights'] = False
    s.zone(m, 0, 0, 2.5, 24, '', 'LIGHTS')
    gold = ACCENT['LIGHTS']
    for y in (16, 17, 18, 19, 20, 21, 22, 1, 2, 3, 4, 5, 6, 7):
        for x in (1, 4, 7, 10, 13, 16, 19, 22):
            m['walls'].add((x, y))
    north = [('2000 K', 'sodium', dict(kelvin=2000)), ('2800 K', 'incandescent', dict(kelvin=2800)), ('4000 K', 'warm tube', dict(kelvin=4000)),
             ('5600 K', 'daylight', dict(kelvin=5600)), ('8000 K', 'cold', dict(kelvin=8000)), ('TINT +0.6', 'fluorescent green', dict(tint=.6)),
             ('TINT -0.6', 'magenta', dict(tint=-.6))]
    south = [('GEL RED', 'gel 1 0.1 0.06', dict(gel=(1, .1, .06))), ('GEL GREEN', 'gel 0.1 1 0.15', dict(gel=(.1, 1, .15))),
             ('GEL BLUE', 'gel 0.15 0.35 1', dict(gel=(.15, .35, 1))), ('FLICKER 0.6', 'failing tube', dict(flicker=.6)),
             ('TIMED', 'period 2 s, on 1 s', dict(period=2, onTime=1)), ('WALL LAMP', 'mount 1, caged', dict(mount=1)),
             ('DARK ZONE', 'no light; torch jams', dict(dark=True))]
    for row, items in ((1, north), (0, south)):
        for k, (title, sub, o) in enumerate(items):
            cx = 2.5 + k * 3 + .5
            y1, y2 = (16, 23) if row else (1, 8)
            ly = 19.5 if row else 4.5
            if o.get('dark'):
                s.rec(m, 'DARK', 1, cx - 1, y1, cx + 1, y2)
            elif o.get('mount') == 1:
                s.rec(m, 'LIGHT', 1, cx, (23.0 if row else 1.0), 1.9, 1, (-HALF if row else HALF), 1.4, 5)
            else:
                g = o.get('gel')
                tail = [o.get('kelvin', 3400), o.get('tint', 0), '', '', '', o.get('period', ''), o.get('onTime', ''), '', o.get('flicker', '')]
                if g: tail += ['', '', '', '', *g]
                s.rec(m, 'LIGHT', 1, cx, ly, 3.4, 0, 0, 1.5, 7, *tail)
            s.sign(m, cx, (22.95 if row else 1.05), 1.0, 1.7, .4, title, sub, gold, PI if row else 0)
            s.zone(m, cx - 1, y1, cx + 1, y2, 'LIGHT / %s / %s' % (title, sub))
            s.index.append({'map': 1, 'section': 'LIGHTS', 'x': cx, 'y': ly, 'title': title, 'name': sub})
    # The hall: a row of warm downlights, each a pool on the floor and a cone in the haze.
    for x in (3.5, 8, 12.5, 17, 21.5):
        s.rec(m, 'LIGHT', 1, x, 12, 3.45, 0, 0, .9, 7, 3000)
    # Ceiling fittings in the aisle, clear of the colour and switch demonstrations.
    fittings = (
        (5.5, 'bld_lamp_cage', 'INDUSTRIAL CAGE LIGHT', 0),
        (9.5, 'clinic_ceiling_lamp_2', 'CAGED FLUORESCENT BANK', HALF),
        (13.5, 'lamp_ceiling_tube', 'FLUSH TWIN-TUBE FLUORESCENT', 0),
        (17.5, 'lamp_suspended_twin_tube', 'SHORT-MOUNTED TWIN-TUBE', 0),
    )
    for x, symbol, title, yaw in fittings:
        w, d, h = catalogue[symbol]
        s.rec(m, 'LIGHT', 1, x, 9.5, m['ceiling'] - .06 - h, 0, yaw, .85, 3.6, 4200,
              '', '', '', '', '', '', '', '', slot[symbol], w, d, h)
        s.zone(m, x - 1.5, 8.5, x + 1.5, 10.5, 'FITTING / ' + title)
        s.index.append({'map': 1, 'section': 'LIGHTS', 'x': x, 'y': 9.5, 'title': title, 'name': symbol})
    m['haze'] = (.05, .055, .065, .012)
    m['wetness'] = .5  # a damp floor: the lamp row runs down the hall in its sheen and puddles

    # ---- HAZARDS -------------------------------------------------------------------------------
    m = s.new_map('Hazards', 2, 0, ceiling=4.5)
    s.zone(m, 0, 0, 2.5, 24, '', 'HAZARDS')
    red = ACCENT['HAZARDS']
    for k, name in enumerate(HAZARDS):
        cx = 3.2 + (k % 4) * 5.2; cy = 5.5 if k < 4 else 18.0
        s.fence(m, cx - 1.7, cy - 1.7, cx + 1.7, cy + 1.7)
        s.rec(m, 'HAZARD', 2, k, cx - 1.4, cy - 1.4, cx + 1.4, cy + 1.4, 0, 2.2, 2)
        # Both rows face the middle aisle: the south row's signs on its north fence, and back.
        if k < 4: s.sign(m, cx, cy + 1.71, .7, 1.6, .36, 'HAZARD %d' % k, name, red, 0)
        else: s.sign(m, cx, cy - 1.71, .7, 1.6, .36, 'HAZARD %d' % k, name, red, PI)
        s.zone(m, cx - 1.9, cy - 1.9 if k < 4 else cy - 3.2, cx + 1.9, cy + 3.2 if k < 4 else cy + 1.9, 'HAZARD kind %d / %s' % (k, name))
        s.index.append({'map': 2, 'section': 'HAZARDS', 'x': cx, 'y': cy, 'title': 'HAZARD %d' % k, 'name': name})
    s.rec(m, 'EMITTER', 2, 16.2, 11.8, .3, .2, .1, 2.4, .3, .1, .5, 7)
    s.post_sign(m, 16.2, 10.9, 'EMITTER', 'smoke plume', red, 1.2)
    s.zone(m, 15.2, 9.6, 17.2, 12.8, 'EMITTER / smoke')
    s.fence(m, 18.4, 9.6, 22.6, 13.6)
    s.rec(m, 'COMPACTOR', 2, 18.7, 9.9, 22.3, 13.3, 0, 2.6, 5)
    s.sign(m, 20.5, 9.59, .7, 1.6, .36, 'COMPACTOR', 'crushes on a cycle', red)
    s.zone(m, 18.4, 8.4, 22.6, 13.6, 'COMPACTOR / crushes every 5 s')
    # Glass breaks a piece at a time: rounds hole it, close holes let pieces fall as shards, a
    # thrown prop punches a hole its size and goes through, a fist or a dive breaks it, and the
    # rest comes down when half is gone. West of it, holds (laminated) glass: it spiderwebs and
    # sags, opens a small hole only where it is hammered, and never comes down (health 0).
    s.rec(m, 'BREAKABLE', 2, 7.0, 11.75, 9.4, 11.8, 0, 2.2, 17, 20, 0, 'starter_glass_broken', NEVER)
    s.rec(m, 'BREAKABLE', 2, 3.6, 11.75, 6.4, 11.8, 0, 2.2, 17, 0, 1, '', NEVER)
    s.post_sign(m, 8.2, 11.1, 'BREAKABLE', 'glass 17; west: holds glass', red, 1.6)
    s.zone(m, 7, 9.9, 9.4, 12.2, 'BREAKABLE / glass: breaks a piece at a time')
    s.zone(m, 3.6, 9.9, 6.4, 12.2, 'BREAKABLE holds / cracks and sags, never falls')
    s.index.append({'map': 2, 'section': 'HAZARDS', 'x': 8.2, 'y': 11.75, 'title': 'BREAKABLE', 'name': 'glass, breaks a piece at a time'})
    s.index.append({'map': 2, 'section': 'HAZARDS', 'x': 5.0, 'y': 11.75, 'title': 'BREAKABLE holds', 'name': 'laminated glass'})
    for x in (11.0, 14.0):
        s.struct(m, x - .05, 11.7, x + .05, 11.8, 0, 1.6, 2)
    s.rec(m, 'LEAD', 2, 11.05, 11.75, 1.3, 13.95, 11.75, 1.3, 3.4, .008, 8, 1)
    s.rec(m, 'LEAD', 2, 11.05, 11.75, .8, 11.6, 12.4, 0, 1.3, .007, '', '', '', '', '', '', '', 1)
    s.post_sign(m, 12.5, 11.0, 'LEAD', 'live cable, loose cable', red, 1.6)
    s.zone(m, 10.6, 9.9, 14.4, 12.6, 'LEAD / live red cable, loose black')

    # ---- LIFE ----------------------------------------------------------------------------------
    m = s.new_map('Life', 3, 0, ceiling=5.0)
    s.zone(m, 0, 0, 2.5, 24, '', 'LIFE')
    green = ACCENT['LIFE']
    # Nine pens, five over four; the Machine (kind 8, the cursed equipment) is dormant anyway and,
    # like the rest, kept asleep by a state nothing sets.
    for k, name in enumerate(CREATURES):
        cx = 3.3 + (k % 5) * 4.35; cy = 5.2 if k < 5 else 12.0
        s.fence(m, cx - 1.95, cy - 2.1, cx + 1.95, cy + 2.1)
        s.rec(m, 'CREATURE', 3, k, cx, cy, 0, '', '', NEVER)
        s.sign(m, cx, cy - 2.16, .7, 1.8, .36, 'CREATURE %d' % k, name + ' / asleep', green)
        s.zone(m, cx - 2.15, cy - 3.6, cx + 2.15, cy + 2.1, 'CREATURE kind %d / %s (asleep)' % (k, name))
        s.index.append({'map': 3, 'section': 'LIFE', 'x': cx, 'y': cy, 'title': 'CREATURE %d' % k, 'name': name})
    s.rec(m, 'TIMED_SEQUENCE', 3, 'starter_clock', 'starter_clock_done', 0, 0, 24, 24, -100, 100, 60000, 60000, 0, 0, 0, 0, 1, 1)
    for k, name in enumerate(ACTORS):
        cx = 1.6 + k * 1.37; cy = 19.6
        s.rec(m, 'ACTOR', 3, 'starter_clock', k, 1.75 if k not in (1, 2) else 1.0, 0, 0, k)
        s.rec(m, 'ACTOR_KEY', 3, k, 0, cx, cy, 0, -HALF, 0, 0)
        s.rec(m, 'ACTOR_KEY', 3, k, 60000, cx, cy, 0, -HALF, 0, 1)
        s.sign(m, cx, 18.3, .42, 1.25, .3, 'ACTOR %d' % k, name, green)
        s.struct(m, cx - .63, 18.31, cx + .63, 18.37, 0, .6, 20)
        s.zone(m, cx - .68, 16.4, cx + .68, 21, 'ACTOR visual %d / %s' % (k, name))
        s.index.append({'map': 3, 'section': 'LIFE', 'x': cx, 'y': cy, 'title': 'ACTOR %d' % k, 'name': name})

    # ---- LEVELS: one map stacked vertically. Layer 0 is the hall floor; layer 1 is a steel
    # deck at 3.5 m drawn with '=' tiles, reached by a stair, with a hole you can look down.
    m = s.new_map('Levels', 4, 0, ceiling=7.5)
    m['lights'] = False
    teal = 0x40b8c0
    deck = {(x, y) for x in range(12, 23) for y in range(1, 23)} - {(x, y) for x in (16, 17) for y in (8, 9)}
    m['layers'].append(('Upper deck', 3.5, .25, deck))
    s.zone(m, 0, 0, 2.5, 24, '', 'LEVELS')
    s.rec(m, 'STAIR', 4, 6, 10, 12, 12, 0, 3.5, 18, 0, 1, 1, .08, 1)
    s.post_sign(m, 7, 9.7, 'STAIR to layer 1', 'rises east to 3.5 m', teal, 1.6)
    s.zone(m, 5, 9, 12, 12.6, 'STAIR 0 to 3.5 m, joins the deck at x 12', bottom=-.5, top=3.4)
    s.sign(m, 22.95, 6, 1.7, 2.4, .5, 'LAYER 0 / elevation 0', 'the ground floor, under the deck', teal, -HALF)
    s.sign(m, 22.95, 18, 5.3, 2.4, .5, 'LAYER 1 / elevation 3.5', "'=' tiles: a deck 0.25 m thick", teal, -HALF)
    s.zone(m, 12, 0, 24, 24, 'LAYER 0 / under the deck (headroom 3.25)', bottom=-.5, top=3.2)
    s.zone(m, 12, 0, 24, 24, "LAYER 1 / the deck, '=' tiles at 3.5 m", bottom=3.3, top=7.5)
    s.zone(m, 15.5, 7.5, 18.5, 10.5, "a hole: '.' tiles in the deck row", bottom=3.3, top=7.5)
    s.struct(m, 15.5, 6.9, 17.5, 6.96, 3.5, 4.05, 20)
    s.sign(m, 16.5, 6.89, 3.84, 1.94, .3, "HOLE: '.' IN LAYER 1", 'look down to layer 0', teal)
    # Fixtures and props count from the bottom layer: base 3.5 stands on the deck.
    for x, y, base, sl, w, d, h, label in ((20, 14, 3.5, 24, 1.4, .7, .75, 'desk on the deck, base 3.5'),
                                           (20, 14, 0, 24, 1.4, .7, .75, 'desk under it, base 0'),
                                           (14.5, 20, 3.5, 6, 1.87, .6, .99, 'generator, base 3.5'),
                                           (14.5, 4, 0, 12, 2.0, 1.4, 1.6, 'compressor, base 0')):
        s.rec(m, 'FIXTURE', 4, sl, x, y, base, w, d, h, 0, 1)
        s.zone(m, x - 1.4, y - 1.4, x + 1.4, y + 1.4, '#%d %s' % (sl, label), bottom=base - .2, top=base + 3.2)
    for x, y in ((14, 4), (20, 4), (14, 12), (20, 12), (14, 20), (20, 20)):
        s.rec(m, 'LIGHT', 4, x, y, 3.05, 0, 0, 1.0, 6)     # under the deck
        s.rec(m, 'LIGHT', 4, x, y, 7.3, 0, 0, 1.1, 8)      # over it
    for y in (4, 12, 20):
        s.rec(m, 'LIGHT', 4, 5, y, 7.3, 0, 0, 1.2, 12)      # the open, double-height west half
    s.index.append({'map': 4, 'section': 'LEVELS', 'x': 17, 'y': 12, 'title': 'LAYER 1', 'name': 'deck at 3.5 m'})

    # ---- PROPS (carryable) and MODELS -----------------------------------------------------------
    physics = json.load(open(os.path.join(ROOT, 'tools', 'campaign', 'prop_physics.json')))
    # Things to throw at the HAZARDS glass: each punches a hole its size and goes on through.
    hz = next(mm for mm in s.maps if mm['name'] == 'Hazards')
    for name, x, y in (('wooden_crate', 8.6, 10.35), ('crt_monitor', 7.5, 10.3), ('mug', 5.0, 10.4), ('wooden_chair', 6.7, 10.2)):
        if name in physics and name in slot:
            w, d, h = physics[name].get('size', catalogue[name])
            s.rec(hz, 'CLUTTER', hz['index'], 7, x, y, 0, 0, slot[name], w, d, h, 0, 0, '')
    props = []
    for k, name in enumerate(CLUTTER_KINDS):
        props.append({'w': .4, 'd': .4, 'h': .3, 'title': 'CLUTTER %d' % k, 'sub': name, 'zone': 'CLUTTER kind %d / %s' % (k, name),
                      'emit': (lambda k: lambda m, cx, cy, base: s.rec(m, 'CLUTTER', m['index'], k, cx, cy, base, 0))(k)})
    for name, p in physics.items():
        if name not in slot or 'material' not in p: continue    # a fixture's padding only (soft), not a prop
        w, d, h = p.get('size', catalogue[name])
        props.append({'w': max(w, .2), 'd': max(d, .2), 'h': h, 'title': 'PROP %d' % slot[name], 'sub': name,
                      'zone': 'CLUTTER 7 / #%d %s / %g kg' % (slot[name], name, p.get('mass', 0)),
                      'emit': (lambda sl, w, d, h: lambda m, cx, cy, base: s.rec(m, 'CLUTTER', m['index'], 7, cx, cy, base, 0, sl, w, d, h, 0, 0, ''))(slot[name], w, d, h)})
    # Props in props (Containers.cpp): a basket of fruit, a crate of bottles and a bin of junk, ordinary
    # props authored on their containers' inner floors. Pick one up, shove it, tip it, throw things in.
    def prop(m, name, x, y, z, yaw=0, k=1.0):
        w, d, h = p_size(name)
        s.rec(m, 'CLUTTER', m['index'], 7, round(x, 3), round(y, 3), round(z, 3), round(yaw, 3), slot[name], round(w * k, 3), round(d * k, 3), round(h * k, 3), 0, 0, '')

    def p_size(name):
        return physics.get(name, {}).get('size', catalogue.get(name))

    def held(m, cx, cy, base):
        basket = .55; bf = physics['market_basket']['container']['floor'] * basket
        prop(m, 'market_basket', cx - 1.1, cy, base, .2, basket)
        for ox, oy in ((-.07, -.08), (.07, -.07), (-.06, .08), (.07, .08)):
            prop(m, 'market_pumpkin', cx - 1.1 + ox, cy + oy, base + bf, ox * 9, .28)
        cf = physics['market_crate']['container']['floor']
        prop(m, 'market_crate', cx, cy, base, HALF)
        for i in range(6):
            prop(m, 'glass_bottle', cx - .24 + .24 * (i % 3), cy + (-.09 if i < 3 else .09), base + cf, i, .75)
        bin_floor = physics['trash_can']['container']['floor']
        prop(m, 'trash_can', cx + 1.0, cy, base)
        prop(m, 'mug', cx + .96, cy - .05, base + bin_floor, .5)
        prop(m, 'med_pill_bottle', cx + 1.04, cy + .06, base + bin_floor, 1)
        prop(m, 'office_paper_stack', cx + 1.0, cy + .02, base + bin_floor + .1, 2, .4)

    def padded(m, cx, cy, base):
        """Soft padding (SoftBodies.cpp): walk on the floor mattress and the bedroll, drop things on them."""
        prop(m, 'med_mattress_stained', cx - .6, cy, base, 0)
        prop(m, 'scrap_bedroll', cx + 1.0, cy, base, HALF)

    props.append({'w': 3.0, 'd': .8, 'h': .5, 'title': 'IN A BOX', 'sub': 'basket, crate, bin',
                  'zone': 'CLUTTER 7 / containers: basket of fruit, crate of bottles, bin', 'emit': held})
    props.append({'w': 3.1, 'd': 2.0, 'h': .2, 'title': 'SOFT', 'sub': 'floor mattress, bedroll',
                  'zone': 'CLUTTER 7 / soft: floor mattress, bedroll', 'emit': padded})
    s.museum('PROPS', props, ACCENT['PROPS'], [None], 1)

    groups = {t: [] for t, _ in SECTIONS}
    for sl, name, w, d, h, yaw in allm:
        if name.startswith('growth_'): continue      # the Growth brush's pieces stand in the Showcase Atrium instead
        if in_gallery(name): continue                # the 1.5.3 parts stand in the Parts Gallery (no museum row grows)
        if name in PARTS_156: continue               # the 1.5.6 parts furnish the Kits Gallery instead (likewise)
        groups[next(t for t, test in SECTIONS if test(name, sl))].append((sl, name, w, d, h, yaw))
    palette = [0xc8a050, 0x60a0d0, 0xd06060, 0x60c0a0, 0xd0b040, 0xa08060, 0x8080c0, 0xc07040, 0x70b050]
    for gi, (title, _) in enumerate(SECTIONS):
        items = []
        for sl, name, w, d, h, yaw in groups[title]:
            scale = min(1.0, 7.5 / max(w, d, .01), 12.4 / max(h, .01))
            sw, sd, sh = w * scale, d * scale, h * scale
            if yaw in (HALF, -HALF): fw, fd = sd, sw
            else: fw, fd = sw, sd
            items.append({'w': fw, 'd': fd, 'h': sh, 'title': '#%d' % sl, 'sub': name + (' x%.2f' % scale if scale < 1 else ''),
                          'zone': ('#%d %s %gx%gx%g' % (sl, name, round(w, 1), round(d, 1), round(h, 1)))[:40],
                          'emit': (lambda sl, sw, sd, sh, yaw: lambda m, cx, cy, base:
                                   s.rec(m, 'FIXTURE', m['index'], sl, cx, cy, base, sw, sd, sh, yaw, int(sh > .05)))(sl, sw, sd, sh, yaw)})
        s.museum(title, items, palette[gi], SURFACES, 2 + gi)
    outdoors(s, slot, catalogue)
    scripts(s)                  # built after the rest so every earlier map keeps its number
    architecture(s)
    architecture_2(s)
    showcase(s, slot, catalogue)
    s.reserved = {(5 + OX, 2 + OY), (6 + OX, 2 + OY)}  # SHOWCASE: PHYSICS and ATRIUM, built after the forest (every earlier number stays)
    building(s, slot, catalogue)
    physics_room(s, slot, catalogue)
    atrium(s, slot, catalogue)  # south of Predator, built last too
    shapes_room(s)              # west of Physics, on the forest's map there (every number stays)
    animation_corner(s)
    materials_hall(s)           # south of Light, on the forest's map there (every number stays)
    grand_lobby(s)
    entrance_yard(s)
    demo_line(s, next(x for x in s.maps if x['name'] == 'Materials Hall'))
    open_house(s)
    interiors(s)
    works(s, catalogue)         # south of Physics, on the forest's maps there (every number stays)
    return s


def works(s, catalogue):
    """SHOWCASE: THE WATERWORKS, in from Physics' south wall, two rooms deep: everything new since v1.9.18 (waterworks.py)."""

    sized = {n: (i, *catalogue[n]) for i, n, *_ in models()}
    physics = json.load(open(os.path.join(ROOT, 'tools', 'campaign', 'prop_physics.json')))
    above = next(x for x in s.maps if x['name'] == 'Showcase Physics')
    above['walls'] -= {(11, 23), (12, 23)}
    rows = waterworks.walls(north=True, west=False)
    rows = (*rows, waterworks.claim_walls())
    cells = [(above['col'], above['row'] + 1), (above['col'], above['row'] + 2), (above['col'] + 1, above['row'] + 2)]
    for n, (cell, name) in enumerate(zip(cells, ('Waterworks', 'Waterworks Yard', 'The Claim'))):
        m = next(x for x in s.maps if (x['col'], x['row']) == cell)
        i = m['index']
        s.raised = [e for e in s.raised if e[0] is not m]
        s.absolute = [e for e in s.absolute if e[0] is not m]
        s.index = [e for e in s.index if e['map'] != i]
        s.doors = {k: v for k, v in s.doors.items() if k[0] != i}
        m.clear()
        m.update(name=name, records=[], ceiling=waterworks.CEILING, surface='concrete', ambient=.3, walls=set(rows[n]), lights=False,
                 index=i, col=cell[0], row=cell[1], outdoor=False, layers=[])
        for other in s.maps:
            there = (other['col'], other['row'])
            if abs(there[0] - cell[0]) + abs(there[1] - cell[1]) == 1 and there not in cells and other is not above:
                s.closed.add(frozenset((cell, there)))
        k = house(s, m, *waterworks.MATERIALS)
        room = waterworks.Room(lambda tag, *f, m=m: s.rec(m, tag, m['index'], *f), k, sized, physics)
        if n == 0: waterworks.wet(room, north=True)
        elif n == 1: waterworks.dry(room)
        else: waterworks.claim(room)
        s.index.append({'map': i, 'section': 'SHOWCASE', 'x': 12, 'y': 12, 'title': name.upper(), 'name': 'what is new since v1.9.18'})
    s.sign(above, 12, 22.94, 3.4, 3.2, .5, 'THE WATERWORKS', 'everything new, through here', SHOW, PI)


def prim_kinds():
    """The PRIM kinds as the engine knows them (src/world/PrimitiveKinds.h, the one table the
    engine, the Campaign Builder and the guide read): name, plain name, palette group, default
    w, d, h, what it builds. The table's order is the Builder's palette order."""
    text = open(os.path.join(ROOT, 'src', 'world', 'PrimitiveKinds.h'), encoding='utf-8').read()
    groups = {'WallsAndOpenings': 'Walls & openings', 'Supports': 'Supports', 'RoofsAndSlabs': 'Roofs & slabs',
              'StairsAndSteps': 'Stairs & steps', 'Details': 'Details', 'NewShapes': 'New shapes'}
    consts = {'GuardHeight': 1.1}
    out = []
    for m in re.finditer(r'\{"(\w+)","([^"]+)",(\w+),([\w.]+?)f?,([\w.]+?)f?,([\w.]+?)f?,Outline::\w+,"([^"]*)"\}', text):
        num = lambda v: consts[v] if v in consts else float(v)
        out.append({'kind': m.group(1), 'label': m.group(2), 'group': groups[m.group(3)],
                    'w': num(m.group(4)), 'd': num(m.group(5)), 'h': num(m.group(6)), 'blurb': m.group(7)})
    return out


def prim_size(k, w=0, d=0, h=0):
    """A kind's size as the engine resolves it (PrimitiveKinds.h resolve): 0 takes the default;
    stairs, big steps and ramps run as deep as their rise needs."""
    w, h = w or k['w'], h or k['h']
    d = d or k['d']
    if d <= 0:
        d = {'stairs': math.ceil(h / .17 - 1e-4) * .28, 'megastep': math.ceil(h / .45 - 1e-4) * .9,
             'ramp': max(1.0, h * 4)}.get(k['kind'], 1.0)
    return w, d, h


def shapes_room(s):
    """SHOWCASE: SHAPES, west of Physics, in from the Dead and Blood's south wall: the shapes the
    Campaign Builder's Shape tool lays (PRIM). The north half stands the ten newest at full size:
    a roof wedge, a pyramid roof, a spire, a buttressed wall, eight-sided pillars and bevelled
    blocks, a spiral stair to climb, a culvert to walk through, a curved wall and a catwalk. The
    south-west quarter is the whole palette in miniature, every kind in the Builder's order behind
    a full-size arch. The south-east quarter is one building made of overlapping prims in four
    materials (a stone base, brick walls and buttresses, a concrete arch, bands and roof, a copper
    dome): where they overlap the engine draws only what shows, so the seams are clean."""
    # Built on the map the forest grew in its cell, as the Hillside is, never a new one: every map keeps its number,
    # the Physics room and the Atrium after it too (a pane's cracks are drawn from its map's number: the Atrium's
    # storefront breaks as it always has).
    m = next(x for x in s.maps if (x['col'], x['row']) == (4 + OX, 2 + OY))
    i = m['index']
    s.raised = [e for e in s.raised if e[0] is not m]
    s.absolute = [e for e in s.absolute if e[0] is not m]
    s.index = [e for e in s.index if e['map'] != i]
    s.doors = {k: v for k, v in s.doors.items() if k[0] != i}
    m.clear()
    m.update(name='Showcase Shapes', records=[], ceiling=7.0, surface='concrete', ambient=.3, walls=set(), lights=True,
             index=i, col=4 + OX, row=2 + OY, outdoor=False, layers=[])
    s.format2 = True                                                  # hand=, rails= on the PRIMs
    dead = next(x for x in s.maps if x['name'] == 'Showcase Dead and Blood')
    dead['walls'] = (dead['walls'] | {(x, 23) for x in range(24)}) - {(11, 23), (12, 23)}
    m['walls'] |= {(x, 0) for x in range(24) if x not in (11, 12)} | {(0, y) for y in range(24)} | {(23, y) for y in range(24)} | {(x, 23) for x in range(24)}
    for other in s.maps:
        if (other['col'], other['row']) in ((m['col'] + 1, m['row']), (m['col'] - 1, m['row']), (m['col'], m['row'] + 1)):
            s.closed.add(frozenset(((m['col'], m['row']), (other['col'], other['row']))))
    s.zone(m, 9, 0, 15, 3, '', 'SHOWCASE: SHAPES')
    kinds = {k['kind']: k for k in prim_kinds()}

    def prim(kind, x, y, z, w, d, h, facing, material, zone=None, named=''):
        s.rec(m, 'PRIM', i, kind, x, y, z, w, d, h, facing, material)
        if named: m['records'][-1] += '|' + named
        if zone:
            k = kinds[kind]
            fw, fd, _ = prim_size(k, w, d, h)
            if facing % 2: fw, fd = fd, fw
            s.zone(m, x - fw / 2 - .3, y - fd / 2 - .3, x + fw / 2 + .3, y + fd / 2 + .3, ('PRIM %s / %s' % (kind, zone))[:40])
            s.index.append({'map': i, 'section': 'SHOWCASE', 'x': x, 'y': y, 'title': 'PRIM %s' % kind, 'name': k['label']})

    # ---- North: the ten newest at their default sizes, sized for the 1.6 m player ----
    prim('wedge', 3.0, 5.0, 0, 0, 0, 0, 0, 48, 'roof wedge, ridge along facing')
    prim('pyramid', 7.8, 5.0, 0, 0, 0, 0, 0, 33, 'pyramid roof')
    prim('cone', 11.9, 5.0, 0, 0, 0, 0, 0, 19, 'spire')
    s.struct(m, 14.4, 3.2, 17.6, 3.6, 0, 3.0, 31)                     # a brick wall the buttresses prop
    prim('buttress', 14.9, 4.35, 0, 0, 0, 0, 0, 33, 'buttress, propping the wall')
    prim('buttress', 17.1, 4.35, 0, 0, 0, 0, 0, 33)
    prim('octagon', 19.8, 4.0, 0, 0, 0, 0, 0, 42, 'eight-sided pillar')
    prim('octagon', 21.6, 4.0, 0, 0, 0, 2.4, 0, 46)
    prim('chamfer', 19.8, 6.6, 0, 0, 0, 0, 0, 33, 'bevelled blocks')
    prim('chamfer', 21.4, 6.6, 0, 1.4, .8, .6, 0, 42)
    prim('spiral', 3.2, 10.6, 0, 0, 0, 0, 0, 47, 'spiral stair: climb it')
    s.struct(m, 1.0, 9.5, 2.15, 10.9, 2.9, 3.0, 7)                    # a grating landing off its 3 m top tread
    prim('pillar', 1.35, 10.55, 0, .14, .14, 2.9, 0, 2)
    prim('culvert', 7.6, 10.4, 0, 0, 0, 0, 0, 42, 'culvert: walk through')
    prim('arcwall', 12.2, 10.0, 0, 0, 0, 0, 2, 31, 'curved wall, bowing north')
    prim('catwalk', 17.6, 9.6, 1.02, 0, 0, 0, 1, 2, 'catwalk on posts')
    for x in (15.9, 19.3):                                             # posts under its stringers
        for y in (9.05, 10.15):
            prim('pillar', x, y, 0, .12, .12, .77, 0, 2)
    prim('stairs', 20.44, 9.6, 0, 1.1, 0, 1.02, 3, 46)                 # up to its east end
    # ---- South-west: the whole palette in miniature, in the Builder's order ----
    prim('arch', 6.0, 13.4, 0, 0, 0, 0, 0, 42, 'the gate: an arch at full size')
    order = [k for k in prim_kinds() if k['kind'] != 'arch']
    for n, k in enumerate(order):
        col, row = n % 7, n // 7
        x, y = 1.6 + col * 1.55, 14.85 + row * 1.25
        w, d, h = prim_size(k)
        scale = min(1.0, 1.05 / max(w, d), 1.2 / h)
        sw, sd, sh = round(w * scale, 3), round(d * scale, 3), round(h * scale, 3)
        z = .3 if k['kind'] in ('window', 'canopy', 'band', 'spout', 'girder', 'waffle', 'corbel') else 0
        prim(k['kind'], x, y, z, sw, sd, sh, 0, [42, 31, 33, 46, 19, 47][n % 6])
        s.zone(m, x - .7, y - .6, x + .7, y + .6, ('%s: %s' % (k['group'], k['label']))[:40])
    s.index.append({'map': i, 'section': 'SHOWCASE', 'x': 6, 'y': 19, 'title': 'EVERY SHAPE', 'name': 'the palette in miniature'})
    # ---- South-east: one building of overlapping prims in four materials ----
    bx, by = 17.6, 18.2
    prim('box', bx, by, 0, 7.0, 6.0, .6, 0, 33, 'a building of prims: seams culled')   # ancient stone base
    for x1, x2, y1, y2 in ((14.6, 16.65, 15.6, 16.0), (18.55, 20.6, 15.6, 16.0),       # brick walls; the south
                           (14.6, 20.6, 20.4, 20.8), (14.6, 15.0, 15.6, 20.8), (20.2, 20.6, 15.6, 20.8)):  # pair stop inside the arch's piers
        prim('box', (x1 + x2) / 2, (y1 + y2) / 2, .5, x2 - x1, y2 - y1, 3.3, 0, 31)
    prim('arch', bx, 15.8, .5, 2.6, .8, 3.4, 0, 42)                   # concrete arch, proud of the brick both sides
    prim('stairs', bx, 14.64, 0, 1.6, 0, .6, 0, 33)                    # stone steps up to it
    for y in (17.0, 19.4):                                             # brick buttresses, east and west, on the floor
        prim('buttress', 14.2, y, 0, .5, 1.2, 3.1, 3, 31)
        prim('buttress', 21.0, y, 0, .5, 1.2, 3.1, 1, 31)
    for (x, y, w, f) in ((15.6, 15.8, 2.0, 0), (19.6, 15.8, 2.0, 0), (bx, 20.6, 6.0, 2), (14.8, 18.2, 5.2, 3), (20.4, 18.2, 5.2, 1)):
        prim('band', x, y, 2.5, w, .4, .2, f, 42)                      # a concrete band flush with the brick (stopping in the arch's piers): drawn once, no z-fighting
    prim('box', bx, by, 3.75, 6.6, 5.8, .3, 0, 42)                     # concrete roof slab over the walls' tops
    prim('dome', bx, by, 3.95, 4.6, 4.0, 2.2, 0, 19)                   # copper dome sunk into the slab
    for x, y in ((3, 6), (12, 6), (19, 6), (5, 13), (18, 13), (5, 20), (17.6, 22.6), (11, 19)):
        s.rec(m, 'LIGHT', i, x, y, 6.6, 0, 0, 1.2, 11, 4300)
    s.sign(m, 12.0, 1.06, 3.4, 3.2, .8, 'SHAPES', 'every PRIM kind; seams culled', SHOW, 0)


def prim_exhibit(s, m, grey=0xa0a8b0):
    """A PRIM writer for an exhibit room: the record, a labelled post in front, a zone, an index entry."""
    i = m['index']
    def prim(kind, x, y, z, w, d, h, facing, material, label, sx=None, sy=None, sign=True):
        s.rec(m, 'PRIM', i, kind, x, y, z, w, d, h, facing, material)
        if not sign: return
        s.post_sign(m, x if sx is None else sx, y - 1.4 if sy is None else sy, 'PRIM %s' % kind, label, grey, 1.2)
        s.zone(m, x - 1.4, y - 2, x + 1.4, y + 2, 'PRIM %s / %s' % (kind, label))
        s.index.append({'map': i, 'section': 'ARCHITECTURE', 'x': x, 'y': y, 'title': 'PRIM %s' % kind, 'name': label})
    return prim


def architecture(s):
    """ARCHITECTURE, east of Scripts: every PRIM kind at its default size, the wall-mounted
    ones on the north wall, and STRUCT materials 36-51 (the pack finishes) as pillars.
    Defaults are sized for the 1.6 m player: 0.17 m risers, 2.2 m doors, 1.1 m guards."""
    m = s.new_map('Architecture', 6, 0, ceiling=5.2, surface='concrete')
    i, grey = m['index'], 0xa0a8b0
    s.zone(m, 0, 0, 24, 1.2, '', 'ARCHITECTURE')
    prim = prim_exhibit(s, m, grey)

    # On the north wall (its face at y 1), facing into the room: 0 sizes take the defaults.
    prim('window', 3.5, 1.15, 1.0, 0, 0, 0, 0, 42, 'ribbon window, sill at z', sy=3.2)
    prim('doorframe', 7.8, 1.15, 0, 0, 0, 0, 0, 46, 'frames a 1.2 x 2.2 door', sy=3.2)
    prim('fins', 11.8, 1.2, 0, 0, 0, 0, 0, 45, 'vertical fins, 3 m', sy=3.2)
    prim('corbel', 15.2, 1.3, 2.4, 0, 0, 0, 0, 40, 'stepped bracket', sy=3.2)
    prim('canopy', 19.5, 1.75, 2.6, 0, 0, 0, 0, 42, 'cantilever, lip at the front', sy=3.2)
    # Free-standing: walk up, round and through them.
    prim('stairs', 2.4, 7.5, 0, 0, 0, 1.0, 0, 41, 'risers of 0.17 m or less')
    prim('ramp', 5.4, 7.7, 0, 0, 0, .6, 0, 49, 'true slope, walkable')
    prim('column', 8.2, 7.5, 0, 0, 0, 0, 0, 42, 'round, 0.6 x 3 m')
    prim('pillar', 10.4, 7.5, 0, 0, 0, 0, 0, 43, 'square, 0.5 x 3 m')
    prim('box', 12.6, 7.5, 0, 0, 0, 0, 0, 47, 'a STRUCT, centred')
    prim('plinth', 15.6, 7.5, 0, 0, 0, 0, 0, 44, 'base with a cap')
    prim('railing', 19.6, 7.5, 0, 0, 0, 0, 0, 20, 'guard rail, 1.1 m')
    prim('arch', 4.0, 14.5, 0, 0, 0, 0, 0, 40, 'opening 2.2 m to spring')
    prim('arch', 9.5, 14.5, 0, 4.0, .8, 4.6, 0, 41, 'arch 4 x 4.6 x 0.8')
    prim('vault', 17.0, 14.5, 0, 4.0, 4.0, 3.0, 1, 42, 'barrel vault, walk under', sy=11.9)
    # STRUCT materials 36-51: the paints, curtain and architectural finishes.
    for n, k in enumerate(range(36, 52)):
        x, y = 1.6 + n * 1.33, 21.2
        s.struct(m, x - .3, y - .3, x + .3, y + .3, 0, 1.4, k)
        s.sign(m, x, y - .31, .25, .56, .3, 'MAT %d' % k, MATERIALS[k], grey)
        s.zone(m, x - .6, y - 1.2, x + .6, y + .4, 'STRUCT material %d / %s' % (k, MATERIALS[k]))
    s.index.append({'map': i, 'section': 'ARCHITECTURE', 'x': 12, 'y': 21.2, 'title': 'MATERIALS 36-51', 'name': 'pack finishes'})
    # Debug materials 54-80: floor swatches to walk over (stepping on one names it), so the row blocks nothing.
    for n, k in enumerate(range(debug_materials.FIRST_MATERIAL, debug_materials.FIRST_MATERIAL + len(debug_materials.DEBUG))):
        x, y = 1.35 + n * .79, 18.0
        s.struct(m, x - .35, y - .35, x + .35, y + .35, 0, .03, k)
        s.zone(m, x - .39, y - .6, x + .39, y + .6, 'STRUCT material %d / %s' % (k, MATERIALS[k]))
    s.index.append({'map': i, 'section': 'ARCHITECTURE', 'x': 12, 'y': 18.0, 'title': 'MATERIALS 54-80', 'name': 'debug (prototype) materials'})


def architecture_2(s):
    """ARCHITECTURE 2, east of Architecture: the brutalist openings, masses and details."""
    m = s.new_map('Architecture 2', 7, 0, ceiling=6.0, surface='concrete')
    s.zone(m, 0, 0, 24, 1.2, '', 'ARCHITECTURE 2')
    prim = prim_exhibit(s, m)
    # Openings through thick walls, standing free so you can look through them.
    prim('slit', 2.2, 5.5, 0, 0, 0, 0, 0, 41, 'too narrow to pass')
    prim('clerestory', 5.8, 5.5, 0, 0, 0, 0, 0, 40, 'light above the eye')
    prim('embrasure', 9.6, 5.5, 0, 0, 0, 0, 0, 43, 'deep, at eye height')
    prim('roundel', 13.0, 5.5, 0, 0, 0, 0, 0, 42, 'round, at eye height')
    prim('lattice', 16.4, 5.5, 0, 0, 0, 0, 0, 42, 'cobogo screen')
    # On the north wall (its face at y 1).
    prim('band', 5.0, 1.04, 3.2, 6, 0, 0, 0, 42, 'string course', sy=3.0)
    prim('spout', 5.0, 1.4, 3.8, 0, 0, 0, 0, 47, 'rain scupper', sy=3.0, sign=False)
    prim('chase', 18.6, 1.1, 0, 0, 0, 0, 0, 40, 'service recess', sy=3.0)
    prim('niche', 20.2, 1.25, .6, 0, 0, 0, 0, 41, 'alcove, 1.3 m inside', sy=3.0)
    prim('hood', 22.0, 1.25, .6, 0, 0, 0, 0, 42, 'hooded alcove', sy=3.0)
    # Masses and structure.
    prim('batter', 2.6, 11.0, 0, 0, 0, 0, 0, 43, 'leans back, unclimbable')
    prim('megastep', 6.6, 11.0, 0, 0, 0, 0, 0, 41, '0.45 m seats, jump up', sy=9.0)
    prim('pilotis', 9.6, 11.0, 0, 0, 0, 0, 0, 42, 'column and capital')
    prim('quadpier', 11.9, 11.0, 0, 0, 0, 0, 0, 40, 'four piers, walk between')
    prim('strut', 15.0, 11.0, 0, 0, 0, 0, 1, 47, 'diagonal brace')
    prim('girder', 20.2, 11.0, 2.6, 0, 0, 0, 1, 47, 'I-beam on two piers')
    for x in (18.45, 21.95):
        prim('pillar', x, 11.0, 0, .3, .3, 2.6, 0, 42, '', sign=False)
    # Big pieces.
    prim('waffle', 3.2, 17.0, 3.2, 0, 0, 0, 0, 40, 'coffered slab on columns')
    for x in (1.6, 4.8):
        for y in (15.4, 18.6):
            prim('column', x, y, 0, .4, .4, 3.2, 0, 42, '', sign=False)
    prim('lightwell', 8.6, 17.0, 0, 0, 0, 0, 0, 41, 'shaft rim, guard height')
    prim('dome', 13.2, 17.0, 0, 0, 0, 0, 0, 42, 'half ellipsoid')
    prim('core', 19.6, 17.0, 0, 0, 0, 5.0, 2, 41, 'tower shaft, 2.2 m door', sx=16.6, sy=14.4)
    prim('bridge', 6.0, 21.5, 0, 2.4, 0, 2.6, 1, 41, 'walk-through span', sx=11.2, sy=20.6)


SHOW = 0xe07838                  # the showcase's signs: orange, against the museum rows' own colours
FLUIDS = {'blood': 0xc02626, 'goo': 0x94a833, 'ichor': 0x2c98a8, 'oil': 0x8a7a64}
AISLE = range(10, 14)            # the showcase's through aisle: tiles y 10-13 open in every map's east and west wall


def showcase(s, slot, catalogue):
    """SHOWCASE, the row under the rooms (in the courtyard the forest used to fill): the engine's
    newer systems, each one working, on a switch where it needs one. West to east, entered from
    Props: DOORS, PARTICLES, LIGHT, THE DEAD AND BLOOD, MACHINE, PREDATOR, SOUND, and the DEAD
    ROOM south of Sound. One aisle (y 10-14) runs through them all; their north edges stay shut
    on the rooms above, so every room keeps its own walls. Creatures sleep until a switch or a
    wound wakes them."""
    rooms = {}

    def room(name, col, title, row=1, title_box=(0, 9, 3, 15), **kw):
        m = s.new_map(name, col, row, **kw)
        rooms[name] = m
        above = (m['col'], m['row'] - 1)
        for other in s.maps:                                  # shut on the rooms row and the model rows,
            if (other['col'], other['row']) in (above, (m['col'], m['row'] + 1)) and other['name'] in KEEP_SHUT:
                s.closed.add(frozenset(((m['col'], m['row']), (other['col'], other['row']))))
        if row == 1:                                          # open only along the aisle, east and west
            m['walls'] |= {(x, y) for x in (0, 23) for y in range(24) if y not in AISLE}
        s.zone(m, *title_box, '', title)
        return m

    def tiles(x1, y1, x2, y2):
        return {(x, y) for x in range(x1, x2 + 1) for y in range(y1, y2 + 1)}

    def label(m, cx, y, title, sub, facing, width=1.4, accent=SHOW):
        """A post sign: facing 'S' reads from the south (+y), 'N' from the north."""
        if facing == 'S':
            s.struct(m, cx - width / 2, y, cx + width / 2, y + .06, 0, .55, 20)
            s.sign(m, cx, y + .07, .34, width - .06, .3, title, sub, accent, 0)
        else:
            s.post_sign(m, cx, y, title, sub, accent, width)

    def plate(m, x, y, z, w, h, title, sub, facing, accent=SHOW):
        """A sign on a wall face, reading toward `facing` (N, S, E or W)."""
        s.sign(m, x, y, z, w, h, title, sub, accent, {'S': 0, 'N': PI, 'W': -HALF, 'E': HALF}[facing])

    def switch(m, x, y, facing, title, line1, line2, state, toggle=1):
        """A control TERMINAL; its screen faces `facing`. A terminal's yaw points the other way from a sign's."""
        s.rec(m, 'TERMINAL', m['index'], x, y, 0, 1, title, line1, line2, state, toggle, '', {'S': PI, 'N': 0, 'E': -HALF, 'W': HALF}[facing])

    def exhibit(m, box, zone, title, name, x=None, y=None):
        x1, y1, x2, y2 = box
        s.zone(m, x1, y1, x2, y2, zone)
        s.index.append({'map': m['index'], 'section': 'SHOWCASE', 'x': round((x1 + x2) / 2 if x is None else x, 2),
                        'y': round((y1 + y2) / 2 if y is None else y, 2), 'title': title, 'name': name})

    def model(m, name, x, y, base, scale=1.0, yaw=None, solid=1, facing='N'):
        """A catalogue model at its own size; yaw None turns its front to `facing` (the museum's
        fronts face north, so south is a half turn more)."""
        w, d, h = catalogue[name]
        h = max(h, .005)                                      # the id card is a few millimetres thick
        if yaw is None:
            yaw = next(y0 for sl, n, *_, y0 in models() if n == name) + (PI if facing == 'S' else 0)
        s.rec(m, 'FIXTURE', m['index'], slot[name], x, y, base, w * scale, d * scale, h * scale, yaw, solid)

    def clock(m, name):
        """A looping minute for a map's ACTOR tracks, as in Life."""
        s.rec(m, 'TIMED_SEQUENCE', m['index'], name, name + '_done', 0, 0, 24, 24, -100, 100, 60000, 60000, 0, 0, 0, 0, 1, 1)

    def actor(m, timer, k, visual, x, y, z, yaw, dead):
        """ACTOR k: two keys at one spot. dead: clip 4 at its end (phase 1), a body the renderer lays
        down as a ragdoll and lets settle the first time it is seen; otherwise standing idle."""
        s.rec(m, 'ACTOR', m['index'], timer, visual, 1.75, 0, 0, k)
        s.rec(m, 'ACTOR_KEY', m['index'], k, 0, x, y, z, yaw, 4 if dead else 0, 1 if dead else 0)
        s.rec(m, 'ACTOR_KEY', m['index'], k, 60000, x, y, z, yaw, 4 if dead else 0, 1)

    def event(m, name, box, actions, gates=(), where='box', repeat=0):
        x1, y1, x2, y2 = box
        s.rec(m, 'SCRIPT_EVENT', m['index'], name, x1, y1, x2, y2, -1, 5, '', 1, 0)
        for g in gates:
            s.rec(m, 'SCRIPT_REQUIRE', m['index'], name, *g)
        if (where, repeat) != ('box', 0):
            s.rec(m, 'SCRIPT_TRIGGER', m['index'], name, where, 'all', repeat)
        for a in actions:
            s.rec(m, 'SCRIPT_ACTION', m['index'], name, *a)

    # ---- DOORS: every leaf, hinge, axis and lock, and one a Brute beats down ----------------------
    m = room('Showcase Doors', 1, 'SHOWCASE: DOORS')
    i = m['index']
    # North: five closets (x 1-4, 6-9, 11-14, 16-19, 21-22), a door along X into each from the aisle,
    # and doors along Y in the walls between the first four.
    m['walls'] |= {(x, 8) for x in range(1, 23) if x not in (2, 3, 7, 8, 12, 13, 17, 18, 21, 22)}
    m['walls'] |= {(x, y) for x in (5, 10, 15, 20) for y in range(1, 8) if not (x < 20 and y in (3, 4))}
    # South: four stores behind locked doors (x 1-5, 7-11, 13-17) and the Brute's pen (x 19-22).
    m['walls'] |= {(x, 15) for x in range(1, 23) if x not in (2, 3, 8, 9, 14, 15, 20, 21)}
    m['walls'] |= {(x, y) for x in (6, 12, 18) for y in range(16, 23)}

    def door(left, right, y, swinging=0, state='', value='', swing='', open_='', leaf='', label_='', locked='',
             axis='', hinge='', strength='', lock=''):
        # DOOR|map|left|right|y|z|entry|transfer|swinging|clear|sign|state|value|control|swing|maxOpen|open|opening|
        #      leaf|label|locked|axis|hinge|strength|lock
        s.rec(m, 'DOOR', i, left, right, y, 0, 0, 0, swinging, 0, 0, state, value, '', swing, '', open_, '',
              leaf, label_, locked, axis, hinge, strength, lock)

    along_x = [(2, 'SLIDING', 'swinging 0, leaf 0', dict(label_='SLIDING DOOR')),
               (7, 'GRILLE', 'leaf 1: see and hear through', dict(leaf=1, label_='GRILLE GATE')),
               (12, 'HINGE LEFT', 'swing 1: opens into the aisle', dict(swinging=1, swing=1, label_='HINGED LEFT')),
               (17, 'HINGE RIGHT', 'hinge 1, swing -1, leaf 2 panel', dict(swinging=1, swing=-1, hinge=1, leaf=2, label_='PANEL, HINGED RIGHT')),
               (21, 'AJAR', 'open 0.4: starts ajar', dict(swinging=1, swing=1, open_=.4, label_='AJAR'))]
    for x, title, sub, kw in along_x:
        door(x, x + 2, 8.5, **kw)
        plate(m, x + 1, 9.02, 2.7, 1.9, .36, 'DOOR ' + title, sub, 'S')
        exhibit(m, (x - .5, 6.5, x + 2.5, 10.5), 'DOOR along X / %s / %s' % (title.lower(), sub), 'DOOR ' + title, sub, x + 1, 8.5)
    along_y = [(5, 'SLIDING ALONG Y', 'axis 1: a wall running N-S', dict(label_='SLIDING, ALONG Y')),
               (10, 'Y, HINGE LEFT', 'axis 1, swing 1: opens east', dict(swinging=1, swing=1, label_='ALONG Y, HINGED LEFT')),
               (15, 'Y, HINGE RIGHT', 'axis 1, hinge 1, swing -1: west', dict(swinging=1, swing=-1, hinge=1, label_='ALONG Y, HINGED RIGHT'))]
    for x, title, sub, kw in along_y:
        door(3, 5, x + .5, axis=1, **kw)
        plate(m, x - .02, 4, 2.7, 1.9, .36, 'DOOR ' + title, sub, 'W')
        exhibit(m, (x - 1.5, 2, x + 2.5, 6), 'DOOR along Y / %s' % sub, 'DOOR ' + title, sub, x + .5, 4)
    # The locks, each with what opens it in front of its door.
    door(2, 4, 15.5, 1, 'sc_keycard', 1, 1, label_='STORE A', locked='KEYCARD READER / FIND THE CARD', lock=1)
    door(8, 10, 15.5, 1, 'sc_key', 1, 1, label_='STORE B', locked='KEY CYLINDER / THE KEY IS ON THE BOARD', lock=2)
    door(14, 16, 15.5, 1, 'sc_door_power', 1, 1, label_='STORE C', locked='POWER RELEASE / NO POWER', lock=3)
    plate(m, 3, 14.98, 2.7, 1.9, .36, 'LOCK 1: KEYCARD', 'the card is on the desk', 'N')
    plate(m, 9, 14.98, 2.7, 1.9, .36, 'LOCK 2: KEY', 'the key is on the board', 'N')
    plate(m, 15, 14.98, 2.7, 1.9, .36, 'LOCK 3: POWER', 'the switch powers the release', 'N')
    model(m, 'desk', 5.3, 14.6, 0)
    model(m, 'item_id_card', 5.1, 14.55, .75, 1.6, solid=0)
    event(m, 'sc_take_card', (4.6, 13.75, 6.0, 14.25), [('ITEM', 'keycard', 1), ('STATE', 'sc_keycard', 1),
                                                       ('MESSAGE', 'KEYCARD TAKEN: STORE A READS IT (LOCK 1)', 4)])
    s.struct(m, 10.4, 14.86, 11.6, 15, 1.1, 1.8, 12)                           # the key board, a key on its hook
    s.struct(m, 10.95, 14.8, 11.05, 14.86, 1.32, 1.5, 19)
    event(m, 'sc_take_key', (10.1, 13.4, 11.9, 14.8), [('STATE', 'sc_key', 1), ('MESSAGE', 'KEY TAKEN: IT TURNS STORE B (LOCK 2)', 4)])
    plate(m, 11, 14.84, 2.05, 1.1, .28, 'KEY BOARD', 'walk up: take the key', 'N')
    model(m, 'pwr_breaker_lever', 17.4, 14.88, 1.2, facing='N', solid=0)
    switch(m, 17.4, 13.9, 'N', 'DOOR POWER', 'POWERS STORE C\'S RELEASE (LOCK 3).', 'E: ON / OFF. THE LAMP OVER IT GOES GREEN.', 'sc_door_power')
    s.rec(m, 'LIGHT', i, 15, 14.3, 3.85, 0, 0, .8, 4, 6500, 0, 'sc_door_power', 1, 0, '', '', '', '', '', '', '', '', .1, 1, .2)
    for x, kind, what in ((3.5, 0, 'keycard'), (9.5, 1, 'key'), (15.5, 2, 'power')):
        s.rec(m, 'PICKUP', i, kind, x, 19)
        plate(m, x, 22.98, 1.6, 1.6, .32, 'OPENED', 'by the ' + what, 'N')
    exhibit(m, (1, 12.5, 6.3, 15), 'LOCK 1 KEYCARD / the card on the desk', 'LOCK 1 KEYCARD', 'desk, store A', 3, 15.5)
    exhibit(m, (7, 12.5, 12, 15), 'LOCK 2 KEY / the key on the board', 'LOCK 2 KEY', 'key board, store B', 9, 15.5)
    exhibit(m, (13, 12.5, 18.3, 15), 'LOCK 3 POWER / DOOR POWER switch', 'LOCK 3 POWER', 'switch, store C', 15, 15.5)
    # The Brute's pen: a door that gives (strength 90, five blows), barred so only it opens it.
    # A grille leaf (1): it sees you through the bars, which is what sets it on the door.
    door(20, 22, 15.5, 1, NEVER, 1, -1, leaf=1, label_='PEN', locked='BARRED / SOMETHING IS IN THERE', strength=90)
    s.rec(m, 'CREATURE', i, 2, 21, 17.4, 0, '', 140, 'sc_brute_wake')
    switch(m, 19.9, 9.5, 'S', 'WAKE THE BRUTE', 'IT WAKES AND COMES FOR YOU: THE PEN DOOR IS', 'STRENGTH 90. STAND BACK AND WATCH IT GIVE.', 'sc_brute_wake', 0)
    plate(m, 21, 14.98, 2.7, 2.0, .36, 'BREAKABLE: STRENGTH 90', 'a Brute beats it down', 'N')
    exhibit(m, (18.5, 12.5, 23, 15), 'DOOR strength 90 / a Brute behind it', 'DOOR STRENGTH', 'Brute batters through', 21, 15.5)
    # The way in: the console's over-the-shoulder camera.
    plate(m, 5.5, 9.02, 2.0, 2.6, .55, 'CONSOLE: THIRDPERSON', 'over the shoulder; ~ opens console', 'S')
    plate(m, 1.0, 9.02, 1.8, 1.5, .4, 'SHOWCASE', 'new systems, east from here', 'S')
    exhibit(m, (0, 9, 7, 15), 'SHOWCASE / console THIRDPERSON: 3rd person', 'THIRDPERSON', 'console command', 5.5, 9)

    # ---- PARTICLES: one plinth per EMITTER preset (CampaignKit.h), each on its own switch ----------
    m = room('Showcase Particles', 2, 'SHOWCASE: PARTICLES', ceiling=5.0)
    i = m['index']

    def emitter(name, x, y, z, drift, rise, life, radius, growth, count, kind, strength, period='', on=''):
        # EMITTER|map|x|y|z|driftX|driftY|rise|rate|radius|growth|count|kind|strength|state|value|invert|period|onTime|phase:
        # on unless its switch sets the state (invert 1).
        s.rec(m, 'EMITTER', i, x, y, z, drift[0], drift[1], rise, round(1 / life, 4), radius, growth, count, kind, strength,
              'sc_fx_' + name, 1, 1, period, on, '')

    north = [('steam_leak', 'STEAM LEAK', 'kind 2: a weeping joint'), ('steam_jet', 'STEAM JET', 'kind 2: a burst main'),
             ('smoke', 'SMOKE COLUMN', 'kind 1: from a burn barrel'), ('sparks', 'SPARK SHOWER', 'kind 3: every 3 s'),
             ('dust', 'DUST MOTES', 'kind 4: in a lamp shaft'), ('drips', 'DRIPS', 'kind 6: from the ceiling'),
             ('timed', 'TIMED WINDOW', 'period 4 s, on 1.5 s')]
    south = [('spray', 'SPRAY', 'kind 7: a split pipe'), ('fire', 'FIRE', 'kind 8: flames, embers, smoke'),
             ('toxic', 'TOXIC POOL', 'kind 9: gas lying low'), ('grit', 'CEILING GRIT', 'kind 5: debris from a crack'),
             ('arc', 'ARC GLOW', 'kind 10: round a live lead'), ('plume', 'PLUME', 'kind 0: the old plume')]
    for band, items, cy in (('N', north, 4.4), ('S', south, 19.6)):
        for k, (name, title, sub) in enumerate(items):
            cx = 3.67 + k * 2.94
            s.struct(m, cx - 1.1, cy - 1.1, cx + 1.1, cy + 1.1, 0, .04, 13)
            if band == 'N':
                label(m, cx - .2, cy + 1.25, title, sub, 'S', 1.5)
                switch(m, cx + .95, 7.0, 'S', title, 'EMITTER kind, strength, state gate.', 'E: OFF / ON (sc_fx_%s)' % name, 'sc_fx_' + name)
                exhibit(m, (cx - 1.47, 1, cx + 1.47, 7.2), 'EMITTER / %s / %s' % (title.lower(), sub), title, sub, cx, cy)
            else:
                label(m, cx - .2, cy - 1.25, title, sub, 'N', 1.5)
                switch(m, cx + .95, 17.0, 'N', title, 'EMITTER kind, strength, state gate.', 'E: OFF / ON (sc_fx_%s)' % name, 'sc_fx_' + name)
                exhibit(m, (cx - 1.47, 16.8, cx + 1.47, 23), 'EMITTER / %s / %s' % (title.lower(), sub), title, sub, cx, cy)
            # The presets, with CampaignKit.h's numbers: life is 1/rate.
            if name == 'steam_leak':
                s.rec(m, 'PIPE', i, cx - .45, cy, cx - .45, cy, 0, .09, 3.2, 2)
                emitter(name, cx - .35, cy, 1.3, (.9, -.2), .25, 1.8, .04, .5, 32, 2, .7)
            elif name == 'steam_jet':
                s.rec(m, 'PIPE', i, cx - .9, cy - .3, cx - .9, cy - .3, 0, .11, 3.2, 3)
                emitter(name, cx - .78, cy - .3, 1.0, (1.6, 0), .35, 1.1, .05, .7, 34, 2, 1)
            elif name == 'smoke':
                model(m, 'scrap_burn_barrel', cx, cy, .04)
                emitter(name, cx, cy, .92, (.15, .08), 2.5, 6, .25, 1.3, 22, 1, .7)
            elif name == 'sparks':
                s.struct(m, cx - .05, cy - .5, cx + .05, cy - .4, .04, 1.9, 2)
                model(m, 'pwr_breaker_panel_open', cx, cy - .24, 1.3, 1.4, facing='S', solid=0)
                emitter(name, cx, cy - .05, 1.5, (0, .7), .4, 3, .01, 0, 24, 3, 1)
            elif name == 'dust':
                emitter(name, cx, cy, .1, (.9, .9), 3.0, 12, .013, .004, 40, 4, .8)
                s.rec(m, 'LIGHT', i, cx, cy, 4.85, 0, 0, 1.7, 6, 4500)
            elif name == 'drips':
                emitter(name, cx, cy, 4.95, (0, 0), 0, 2, .008, 0, 2, 6, 1)
                s.rec(m, 'WATER', i, cx - .6, cy - .6, cx + .6, cy + .6, .04, .07, .3)
            elif name == 'timed':
                s.struct(m, cx - .3, cy - .3, cx + .3, cy + .3, .04, .07, 7)
                emitter(name, cx, cy, .1, (0, 0), 2.4, 1.1, .05, .7, 34, 2, 1, 4, 1.5)
            elif name == 'spray':
                s.rec(m, 'PIPE', i, cx - .5, cy, cx - .5, cy, 0, .09, 3.2, 0)
                emitter(name, cx - .4, cy, 1.1, (.4, 1.0), .3, 1.2, .04, .45, 24, 7, .8)
            elif name == 'fire':
                s.struct(m, cx - .45, cy - .45, cx + .45, cy + .45, .04, .12, 8)
                emitter(name, cx, cy, .12, (0, 0), .6, 1, .3, .6, 20, 8, 1)
                s.rec(m, 'LIGHT', i, cx, cy, .9, 2, 0, 1.0, 5, 1900, 0, 'sc_fx_fire', 1, 1, '', '', '', .45)
            elif name == 'toxic':
                emitter(name, cx, cy, .04, (1.0, 1.0), .5, 7, .3, .8, 6, 9, .8)
            elif name == 'grit':
                emitter(name, cx, cy, 4.95, (0, 0), 0, 2, .02, 0, 20, 5, .8)
            elif name == 'arc':
                for x in (cx - .8, cx + .7):
                    s.struct(m, x, cy - .05, x + .1, cy + .05, .04, 1.0, 2)
                s.rec(m, 'LEAD', i, cx - .7, cy, .95, cx + .7, cy, .95, 1.6, .008, 8, 1)
                emitter(name, cx, cy, .7, (0, 0), .3, 1.2, .3, .1, 8, 10, .8)
            elif name == 'plume':
                emitter(name, cx, cy, .3, (.2, .1), 2.4, 1 / .3, .1, .5, 7, 0, 1)
    # A barrel tile (ROW "B") to shoot: the blast throws its smoke and debris.
    m.setdefault('tiles', {})[(21, 19)] = 'B'
    s.struct(m, 20, 18, 23, 21.8, 0, .02, 13)
    label(m, 20.6, 17.85, 'ROW "B": SHOOT IT', 'blast smoke and debris; stand back', 'N', 2.0)
    exhibit(m, (19.8, 16.8, 23, 23), 'ROW "B" barrel / shoot it: blast smoke', 'BARREL', 'blast smoke and debris', 21.5, 19.5)

    # ---- LIGHT: probes and reflections, a dark corner lit only by bounce ------------------------------
    m = room('Showcase Light', 3, 'SHOWCASE: LIGHT', ambient=.1)
    i = m['index']
    m['lights'] = False
    m['haze'] = (.05, .055, .065, .012)
    m['wetness'] = .35                      # a damp sheen on the tiles: every lamp in the floor
    s.struct(m, 1, 1, 23, 23, 0, .02, 50)  # polished floor tile throughout
    for x in (6, 12, 18):
        s.rec(m, 'LIGHT', i, x, 11.6, 3.85, 0, 0, .9, 7, 3400)
    # Colour bleed: a red gel lamp in a white booth; the white walls and the block take the red.
    s.struct(m, 1, 1, 7, 1.25, 0, 4, 27)
    s.struct(m, 1, 1.25, 1.25, 7.5, 0, 4, 27)
    s.struct(m, 6.75, 1.25, 7, 7.5, 0, 4, 27)
    s.struct(m, 1.25, 1.25, 6.75, 7.5, 0, .03, 27)
    s.struct(m, 4.2, 3.2, 5.2, 4.2, 0, 1.1, 27)
    s.rec(m, 'LIGHT', i, 1.27, 3.4, 2.3, 1, 0, 1.8, 6, 3400, 0, '', '', '', '', '', '', '', '', '', '', '', 1, .08, .05)
    label(m, 4, 7.65, 'COLOUR BLEED', 'red gel lamp on white walls', 'S', 1.8)
    exhibit(m, (1, 1, 7, 8.5), 'LIGHT / colour bleed: a red gel on white', 'COLOUR BLEED', 'red gel, white walls', 4, 4)
    # Steel and chrome: a steel wall, metal pillars and a steel table under one lamp.
    s.struct(m, 8, 1, 15, 1.2, 0, 3.2, 2)
    for k, mat in enumerate((20, 8, 19, 11)):
        x = 9.1 + k * 1.6
        s.struct(m, x - .3, 2.4, x + .3, 3.0, 0, 2.6, mat)
    model(m, 'med_autopsy_table', 11.5, 5.2, .02, facing='S')
    s.rec(m, 'LIGHT', i, 11.5, 4.4, 3.85, 0, 0, 1.4, 8, 5600)
    label(m, 11.5, 7.65, 'STEEL AND CHROME', 'materials 2, 20, 8, 19, 11', 'S', 1.8)
    exhibit(m, (8, 1, 15, 8.5), 'LIGHT / steel, pale steel, copper: specular', 'STEEL AND CHROME', 'metals under a lamp', 11.5, 4)
    # Glass: two panes, one along each axis, with colour behind them.
    # The long one is five colours, and the lamp behind it puts all five on the floor.
    for i, look in enumerate(('glass=c03020', 'glass=d88a20', 'glaze=stained', 'glass=3c8f4a', 'glass=2f6fb5')):
        s.rec(m, 'STRUCT', m['index'], 16.5 + i, 5.0, 17.5 + i, 5.06, 0, 2.6, 0, 17, 1, '', '', look)
    for x in (17.5, 18.5, 19.5, 20.5):
        s.struct(m, x - .03, 4.97, x + .03, 5.09, .06, 2.6, 2)
    s.struct(m, 19, 1.5, 19.06, 4.6, 0, 2.6, 17)
    for a in ((16.42, 4.97, 16.5, 5.09, 0, 2.68), (21.5, 4.97, 21.58, 5.09, 0, 2.68), (16.42, 4.97, 21.58, 5.09, 2.6, 2.68),
              (16.5, 4.97, 21.5, 5.09, 0, .06), (18.97, 4.6, 19.09, 4.68, 0, 2.68), (18.97, 1.5, 19.09, 4.68, 2.6, 2.68),
              (18.97, 1.5, 19.09, 4.6, 0, .06)):
        s.struct(m, *a, 2)
    s.struct(m, 17.2, 2.2, 18.2, 3.2, 0, 1.2, 14)
    s.struct(m, 20, 2.2, 21, 3.2, 0, 1.6, 13)
    s.rec(m, 'LIGHT', i, 19, 6.6, 3.85, 0, 0, 2.4, 9, 4600, 'casts=1')
    label(m, 19, 7.65, 'GLASS', 'material 17: see through it', 'S', 1.6)
    exhibit(m, (16, 1, 22.5, 8.5), 'LIGHT / glass panes, material 17', 'GLASS', 'two panes', 19, 4)
    # Standing water: clear (murk 0) beside dark (murk 0.85), a lamp over them and a blue one beyond.
    for x1, x2, murk in ((1.5, 4.3, 0), (4.7, 7.5, .85)):
        for a in ((x1, 17, x2, 17.15), (x1, 21.35, x2, 21.5), (x1, 17, x1 + .15, 21.5), (x2 - .15, 17, x2, 21.5)):
            s.struct(m, *a, 0, .3, 5)
        s.rec(m, 'WATER', i, x1 + .15, 17.15, x2 - .15, 21.35, .02, .24, murk)
        label(m, (x1 + x2) / 2, 16.85, 'WATER murk %g' % murk, 'clear coolant' if not murk else 'still, dark standing water', 'N', 1.6)
    s.rec(m, 'LIGHT', i, 4.5, 19.2, 3.85, 0, 0, 1.3, 7, 4200)
    s.rec(m, 'LIGHT', i, 4.5, 22.9, 2.0, 1, -HALF, .9, 6, 6500, 0, '', '', '', '', '', '', '', '', '', '', '', .2, .45, 1)
    exhibit(m, (1, 15.5, 8, 23), 'LIGHT / WATER murk 0 and 0.85: reflections', 'STANDING WATER', 'murk 0 and 0.85', 4.5, 19)
    # The dark corner: a white pocket behind a baffle, no lamp in it; the lamp outside lights the
    # white wall and floor in front of it, and only their bounce gets in.
    s.struct(m, 8.7, 16, 9, 23, 0, 4, 27)
    s.struct(m, 11, 18.5, 11.3, 23, 0, 4, 27)
    s.struct(m, 9, 16, 16, 16.3, 0, 4, 27)
    s.struct(m, 9, 16.3, 16, 23, 0, .03, 27)
    s.struct(m, 9.4, 21.4, 10.6, 22.6, 0, 1.0, 27)
    s.rec(m, 'LIGHT', i, 14.5, 18, 3.85, 0, 0, 1.6, 4.5, 5000)
    s.sign(m, 10, 16.32, 2.2, 1.9, .36, 'DARK CORNER', 'no lamp in it: bounce light only', SHOW, 0)
    exhibit(m, (8.7, 16, 16, 23), 'LIGHT / a corner lit only by bounce', 'DARK CORNER', 'bounce light only', 10, 20)
    # Resonance crystals (374-377) burning cyan on the rock they came up through (378-380).
    model(m, 'res_rock_low', 19.4, 20.2, 0, 1.2)
    model(m, 'res_rock_crag', 21.6, 18.4, 0)
    model(m, 'res_rock_spire', 17.6, 21.6, 0)
    model(m, 'res_crystal_l', 19.4, 20.3, .92 - .52 * .75, .75)
    model(m, 'res_crystal_m', 21.6, 18.5, 1.2 - .34 * .7, .7)
    model(m, 'res_crystal_s', 18.2, 19.4, 0, .9)
    model(m, 'res_crystal_s', 20.9, 21.4, 0, .8)
    model(m, 'res_crystal_wall', 17.4, 22.35, .3)
    s.rec(m, 'LIGHT', i, 19.4, 19.2, 1.4, 2, 0, 1.5, 5, 9000, 0, '', '', '', '', '', '', '', '', '', '', '', .25, .85, 1)
    s.rec(m, 'LIGHT', i, 21.2, 19.6, .9, 2, 0, .8, 3.5, 9000, 0, '', '', '', '', '', '', '', '', '', '', '', .3, .9, 1)
    label(m, 19.4, 16.85, 'RESONANCE CRYSTALS', '#374-377 on rock #378-380', 'N', 1.9)
    exhibit(m, (16.3, 15.5, 23, 23), 'LIGHT / resonance crystals 374-377, rock 378-380', 'RESONANCE CRYSTALS', 'cyan glow on rock', 19.4, 20)

    # ---- THE DEAD AND BLOOD: bodies that settle, and a creature of each fluid to shoot ---------------
    m = room('Showcase Dead and Blood', 4, 'SHOWCASE: THE DEAD AND BLOOD', ceiling=4.5)
    i = m['index']
    clock(m, 'sc_dead_clock')
    # A steel table (top 0.8 on four legs), a body laid along its edge: he goes off it.
    s.struct(m, 3, 2.6, 4, 6.4, .74, .8, 2)
    for x, y in ((3.05, 2.65), (3.89, 2.65), (3.05, 6.29), (3.89, 6.29)):
        s.struct(m, x, y, x + .06, y + .06, 0, .74, 2)
    actor(m, 'sc_dead_clock', 0, 4, 4.05, 4.5, .8, HALF, True)
    # A stair down toward the aisle, a body lying on it.
    s.struct(m, 8, 2, 10, 4, 0, 1.2, 11)
    s.rec(m, 'STAIR', i, 8, 4, 10, 7.5, 0, 1.2, 7, 1, 0)
    actor(m, 'sc_dead_clock', 1, 0, 9, 5.4, .9, HALF, True)
    # A step: a body lying across its edge, half on it.
    s.struct(m, 13, 2.5, 16, 6.5, 0, .35, 5)
    actor(m, 'sc_dead_clock', 2, 10, 16.0, 4.5, .35, 0, True)
    # And one on the floor, for comparison.
    actor(m, 'sc_dead_clock', 3, 14, 19.5, 4.5, 0, HALF, True)
    for k, (cx, title, sub) in enumerate(((3.5, 'OVER A TABLE EDGE', 'ACTOR clip 4, phase 1'), (9, 'DOWN A STAIR', 'a body settles where it lies'),
                                          (14.5, 'ACROSS A STEP', 'half on it, half off'), (19.5, 'ON THE FLOOR', 'the same body, flat'))):
        label(m, cx, 7.75, title, sub, 'S', 2.0)
        exhibit(m, (cx - 2.5, 1, cx + 2.5, 8.5), 'DEAD / %s / ragdoll settles' % title.lower(), title, sub, cx, 4.5)
    # Pens: one creature of each fluid, asleep, light enough (60) to drop in a few rounds.
    pens = [(4, 'MUTANT', 'blood'), (5, 'SNATCHER', 'blood'), (7, 'TRANSFORMED', 'blood'), (0, 'HUNTSMAN', 'goo'),
            (1, 'WASP', 'goo'), (2, 'BRUTE', 'ichor'), (3, 'WARDEN', 'ichor'), (6, 'CHIMERA', 'ichor')]
    for k, (kind, name, fluid) in enumerate(pens):
        cx = 2.55 + k * 2.7
        s.fence(m, cx - 1.3, 16.4, cx + 1.3, 22.6)
        s.rec(m, 'CREATURE', i, kind, cx, 19.8, 0, '', 60, NEVER)
        s.sign(m, cx, 16.34, .7, 2.3, .36, '%s: %s' % (fluid.upper(), name), 'kind %d asleep: shoot it' % kind, FLUIDS[fluid], PI)
        exhibit(m, (cx - 1.35, 14.8, cx + 1.35, 22.6), 'BLOOD / %s / %s (asleep, shoot it)' % (fluid, name.lower()), '%s: %s' % (fluid.upper(), name), 'creature kind %d' % kind, cx, 19.8)
    plate(m, 22.98, 8.5, 1.9, 2.2, .45, 'OIL: THE MACHINE', 'next room east: shoot it there', 'W', FLUIDS['oil'])
    for x, kind in ((4, 1), (8, 2), (12, 1), (16, 2), (20, 0)):
        s.rec(m, 'PICKUP', i, kind, x, 12)

    # ---- MACHINE: the cursed equipment, dormant until its power comes on; current kills it -----------
    m = room('Showcase Machine', 5, 'SHOWCASE: MACHINE', ceiling=4.5, ambient=.2)
    i = m['index']
    m['lights'] = False
    s.rec(m, 'CREATURE', i, 8, 12, 3.0, 0, '', '', 'sc_machine_power')
    # The electrodes: a live band across the bay between it and the aisle, on unless cut.
    s.rec(m, 'HAZARD', i, 0, 1, 5.8, 23, 7.2, -.6, 2.2, 30, 'sc_electrodes_cut', 1, 1)
    s.struct(m, 1, 5.8, 23, 7.2, 0, .02, 13)
    for x in (4, 12, 20):
        s.rec(m, 'EMITTER', i, x, 6.5, .15, 0, 0, .3, .8333, .3, .1, 8, 10, .8, 'sc_electrodes_cut', 1, 1, '', '', '')
    for x in (8, 16):
        s.rec(m, 'EMITTER', i, x, 6.5, .1, .5, .3, .4, .4, .01, 0, 16, 3, 1, 'sc_electrodes_cut', 1, 1, '', '', '')
    s.rec(m, 'LEAD', i, 6.5, 6.5, 4.4, 6.5, 6.5, .2, 4.3, .01, 8, 1, '', '', '', '', '', 1)
    # Its room's lamps come on with the power; one dim work lamp shows it standing dark till then.
    for x in (6, 18):
        s.rec(m, 'LIGHT', i, x, 3, 4.35, 0, 0, 1.2, 9, 4000, 0, 'sc_machine_power', 1)
    s.rec(m, 'LIGHT', i, 12, 9.4, 4.35, 0, 0, .8, 9, 3200)
    for x in (4, 20):
        s.rec(m, 'LIGHT', i, x, 12.4, 4.35, 0, 0, .8, 7, 3400)
    # Both switches stand over 8 m from it: a terminal worked any closer wakes it too.
    switch(m, 4, 11.2, 'S', 'MACHINE POWER', 'THE BAY\'S POWER. THE MACHINE WAKES WHEN IT', 'COMES ON (ITS WAKE STATE) AND COMES FOR YOU.', 'sc_machine_power', 0)
    switch(m, 20, 11.2, 'S', 'ELECTRODES', 'THE LIVE BAND (HAZARD 0) IS ON UNTIL CUT HERE.', 'CURRENT IS WHAT KILLS IT: ROUNDS SPARK OFF.', 'sc_electrodes_cut')
    plate(m, 12, 1.02, 3.0, 4.2, .6, 'THE MACHINE', 'kind 8: dormant until power or a wound', 'S')
    label(m, 6, 7.4, 'ELECTRODES', 'HAZARD 0, live: it shorts out', 'S', 2.0)
    label(m, 18, 7.4, 'OIL', 'shoot it: sparks, and it bleeds oil', 'S', 2.0)
    exhibit(m, (1, 1, 23, 5.8), 'MACHINE / kind 8, dormant: power wakes it', 'THE MACHINE', 'creature kind 8', 12, 3)
    exhibit(m, (1, 5.8, 23, 8.5), 'MACHINE / electrodes: live current kills it', 'ELECTRODES', 'live band, a live lead', 12, 6.5)
    exhibit(m, (1, 9.5, 7, 13.5), 'MACHINE POWER / wakes it (sc_machine_power)', 'MACHINE POWER', 'switch', 4, 11.2)
    exhibit(m, (17, 9.5, 23, 13.5), 'ELECTRODES switch / sc_electrodes_cut', 'ELECTRODES SWITCH', 'switch', 20, 11.2)
    s.rec(m, 'PICKUP', i, 1, 12, 13.5)
    m['walls'] |= {(x, 23) for x in range(24) if x not in (11, 12)}      # the way down to PHYSICS

    # ---- PREDATOR: a Chimera hunter and its prey behind glass, released by a switch -----------------
    m = room('Showcase Predator', 6, 'SHOWCASE: PREDATOR', ceiling=4.5)
    i = m['index']
    # The pen (x 7-17, y 1-8) behind two panes of glass you can shoot out; a service run behind
    # its west wall (x 4-6) is where it goes to ground when it runs.
    m['walls'] |= tiles(1, 1, 3, 8) | tiles(18, 1, 22, 8) | {(6, y) for y in range(3, 8)} | {(4, 8), (5, 8), (6, 8)} | {(17, y) for y in range(1, 9)}
    for k in range(2):
        x1 = 7 + k * 5
        s.rec(m, 'BREAKABLE', i, x1, 7.95, x1 + 5, 8.05, 0, 4.5, 17, 20, 0, 'sc_pane_%d' % k, NEVER)
    s.struct(m, 11.95, 7.9, 12.05, 8.1, 0, 4.5, 2)
    clock(m, 'sc_pen_clock')
    actor(m, 'sc_pen_clock', 0, 0, 15.5, 4, 0, PI, False)
    s.rec(m, 'ACTOR_HEALTH', i, 0, 100, 'sc_prey_hurt', 'sc_prey_dead')
    s.rec(m, 'CREATURE', i, 6, 8.5, 3.5, 0, '', 120, 'sc_release', 'sc_beast', 0)   # light (120): a few rounds and it runs
    switch(m, 6.5, 10.2, 'S', 'RELEASE', 'WAKES THE CHIMERA (HUNTER sc_beast, PREY ACTOR 0).', 'IT GOES FOR HIM, TAKES HIS HEAD AND FEEDS.', 'sc_release', 0)
    event(m, 'sc_beast_gone', (0, 0, 24, 24), [('MESSAGE', 'IT RAN AND IS GONE: sc_beast = {sc_beast} ESCAPES', 5)],
          gates=[('sc_beast', '>=', 1)], where='map')
    plate(m, 3.5, 9.02, 2.3, 2.8, .5, 'PREDATOR', 'CREATURE hunter + prey fields', 'S')
    plate(m, 20, 9.02, 2.3, 2.8, .5, 'SHOOT IT: IT RUNS', 'the glass breaks; hurt, it flees', 'S')
    exhibit(m, (7, 1, 17, 8.1), 'PREDATOR / Chimera hunter sc_beast, prey actor 0', 'PREDATOR', 'hunter and prey', 12, 4)
    exhibit(m, (4, 1, 6, 8), 'PREDATOR / the run it goes to ground in', 'THE RUN', 'out of sight: gone', 5, 4)
    exhibit(m, (4, 9, 9, 12), 'RELEASE / sets sc_release: its wake state', 'RELEASE', 'switch', 6.5, 10.2)
    for x in (6, 19):
        s.rec(m, 'PICKUP', i, 1, x, 13)

    # ---- SOUND: a ringing hall with a score, and a dead room in silence south of it -----------------
    m = room('Showcase Sound', 7, 'SHOWCASE: SOUND', ceiling=12.0, surface='concrete')
    i = m['index']
    m['music'] = 6                                     # MusicCue Darkness
    s.rec(m, 'REVERB', i, .6, 4.5)
    m['walls'] |= {(x, 23) for x in range(24) if x not in (11, 12)}
    for x, y in ((6, 6), (18, 6), (6, 18), (18, 18)):
        s.struct(m, x - .5, y - .5, x + .5, y + .5, 0, 12, 42)
    plate(m, 12, 1.02, 4.5, 6.0, 1.0, 'SOUND: REVERB 0.6 / 4.5 S', 'MAP music cue 6 (Darkness); beds and one-shots', 'S')
    # AMBIENT|map|sound|x|y|z|gain|radius|mode|every|spread|state|value
    sounds = [('drone', 4, 3.5, 1.2, .4, 18, 0, '', '', 'BED: drone', 'mode 0: loops in earshot'),
              ('vent_airflow', 9, 3.5, 1.2, .5, 9, 0, '', '', 'BED: vent airflow', 'mode 0, radius 9'),
              ('mechanical', 15, 3.5, 1.2, .4, 12, 0, '', '', 'BED: machinery', 'mode 0, radius 12'),
              ('metal_creak', 4, 20.5, 1.2, .6, 16, 1, 6, 6, 'NOW AND THEN: creak', 'mode 1: every 6-12 s'),
              ('debris', 9, 20.5, 1.2, .6, 12, 1, 9, 6, 'NOW AND THEN: debris', 'mode 1: every 9-15 s'),
              ('distant_yell', 15, 20.5, 1.2, .5, 22, 1, 15, 10, 'NOW AND THEN: a yell', 'mode 1: every 15-25 s')]
    for name, x, y, z, gain, radius, mode, every, spread, title, sub in sounds:
        s.struct(m, x - .5, y - .5, x + .5, y + .5, 0, .75, 20)
        s.rec(m, 'AMBIENT', i, name, x, y, z, gain, radius, mode, every, spread, '', '')
        if y < 12:
            label(m, x, y + .7, title, sub, 'S', 2.0)
        else:
            label(m, x, y - .7, title, sub, 'N', 2.0)
        exhibit(m, (x - 2, y - 2.5, x + 2, y + 2.5), 'AMBIENT %s / %s' % (name, sub), title, sub, x, y)
    s.struct(m, 20.5, 15.5, 21.5, 16.5, 0, .75, 20)
    s.rec(m, 'AMBIENT', i, 'pa_access_granted', 21, 16, 3, .7, 18, 2, '', '', 'sc_pa', 1)
    switch(m, 19.2, 16, 'W', 'PA TEST', 'AMBIENT MODE 2 PLAYS ONCE EACH TIME sc_pa = 1.', 'E: SET IT (AGAIN: CLEAR IT, THEN SET IT).', 'sc_pa')
    label(m, 21, 15.3, 'ON A STATE: PA', 'mode 2: once when sc_pa = 1', 'N', 2.0)
    exhibit(m, (18.5, 14.5, 23, 18.5), 'AMBIENT pa_access_granted / mode 2 on sc_pa', 'ON A STATE: PA', 'mode 2', 21, 16)
    plate(m, 9.4, 22.98, 2.8, 2.8, .5, 'DEAD ROOM THIS WAY >', 'REVERB 0.04 / 0.2 s, music 11: silence', 'N')

    # Showcase the full-size Skinbot and the same obstacle spacing as its walking lab.
    skin = json.load(open(os.path.join(ROOT, 'src', 'assets', 'library', 'catalog.json')))['skinbot']   # a library model
    grow = 2.4 / skin['height']                                           # 2.4 m to the top of its head
    s.rec(m, 'FIXTURE', i, skin['slot'], 6, 12, 0, round(skin['width'] * grow, 3),
          round(skin['depth'] * grow, 3), 2.4, HALF, 0, 'skinbot.route=19.8,12;6,12.4', 'skinbot.hunt=sc_skin_hunt', 'skinbot.service=sc_skin_service')
    for x1, y1, x2, y2, bottom, top in (
        (7.9, 9.8, 8.2, 14.4, 0, .35), (9.3, 9.8, 12.2, 14.4, 0, .28),
        (13.1, 9.8, 13.35, 14.4, 0, .5), (14.3, 9.8, 14.55, 14.4, 0, .3),
        (15.4, 10.2, 16.2, 14, 0, .22), (16.2, 10.2, 17, 14, 0, .44),
        (17, 10.2, 17.8, 14, 0, .22), (11, 12.5, 11.8, 13.2, .28, .62),
        (18.6, 11, 19.3, 11.7, 0, .5),
    ):
        s.struct(m, x1, y1, x2, y2, bottom, top, 42)
    for x in (7, 12, 17):
        s.rec(m, 'LIGHT', i, x, 14.9, 3.5, 2, 0, 1.15, 9, 4100)
    clock(m, 'sc_skin_clock')
    actor(m, 'sc_skin_clock', 0, 0, 15.2, 16.5, 0, 0, False)              # a person, for scale
    switch(m, 11.5, 17.1, 'S', 'SKINBOT HUNT', 'ENABLE LIVE HUNT', 'E: START OR STOP THE HUNT', 'sc_skin_hunt')
    switch(m, 13.6, 17.1, 'S', 'SKINBOT SERVICE', 'PARK FOR JOINT INSPECTION', 'E ON A BLADE: GRAB OR RELEASE', 'sc_skin_service')
    label(m, 9, 16, 'SKINBOT WALK COURSE', '2.4 M TALL / WATCH FROM THIS SIDE', 'S', 4.0)
    exhibit(m, (5, 8, 21, 17), 'SKINBOT / full-size obstacle course, out and back', 'SKINBOT WALK COURSE', 'full size', 12, 16)

    m = room('Showcase Dead Room', 7, 'SHOWCASE: DEAD ROOM', row=2, title_box=(9, 1, 15, 7), ceiling=2.7)
    i = m['index']
    m['music'] = 11                                    # MusicCue Silence: no score at all
    m['lights'] = False
    s.rec(m, 'REVERB', i, .04, .2)
    m['walls'] |= tiles(0, 0, 23, 23) - tiles(9, 1, 14, 6) - {(11, 0), (12, 0)}
    s.struct(m, 9, 1, 15, 7, 0, .03, 23)                                       # carpet, curtains all round
    for a in ((9, 1, 9.12, 7), (14.88, 1, 15, 7), (9, 6.88, 15, 7), (9, 1, 11, 1.12), (13, 1, 15, 1.12)):
        s.struct(m, *a, 0, 2.7, 39)
    s.rec(m, 'LIGHT', i, 12, 4, 2.55, 0, 0, .8, 6, 3000)
    s.rec(m, 'AMBIENT', i, 'light_buzz', 12, 4, 2.4, .3, 6)
    plate(m, 12, 6.86, 1.7, 3.2, .5, 'DEAD ROOM: REVERB 0.04 / 0.2 S', 'music cue 11: silence. hear the buzz', 'N')
    exhibit(m, (9, 1, 15, 7), 'SOUND / dead room: REVERB 0.04, music 11', 'DEAD ROOM', 'reverb and silence', 12, 4)
    # Signs at the way in: the Welcome gap and Props' east side.
    s.sign(s.maps[0], 10.5, 22.95, 2.85, 2.4, .4, 'SHOWCASE THIS WAY', 'through the gap, then east', SHOW)
    props = next(x for x in s.maps if x['name'] == 'Props')
    s.sign(props, 23.97, 9.4, 2.3, 1.8, .45, 'SHOWCASE >', 'doors, particles, light, sound', SHOW, -HALF)


def atrium(s, slot, catalogue):
    """SHOWCASE: ATRIUM, south of Predator through a door in its south wall: a concrete atrium the
    green has come back into. A stair climbs the west wall to a balcony; a storefront of mixed panes
    (GLAZING: clear, dirty, mesh, pre-cracked, frosted, with a doorway bay) closes the shop to the
    south; a ragged hole (BREACH) through the east wall lets the light court's sun-warm light in, with
    dust in it. Ivy and moss climb the walls, creepers hang from the ceiling, the balcony's lip and the
    breach's, grass comes up through the floor where the light falls: the Campaign Builder's Growth
    brush's pieces, placed the way it places them (on a wall's face, turned out; hanging from a top)."""
    import random
    m = s.new_map('Showcase Atrium', 6, 2, ceiling=6.0, surface='concrete', ambient=.26)
    i = m['index']
    m['lights'] = False
    s.format2 = True                                                  # GLAZING and BREACH take named fields
    rng = random.Random(1717)
    # Built after the forest ring and the building's outer walls (every earlier map keeps its number), so it
    # walls itself in: in from Predator's south wall (x 11-12, through the wall building() gave it); the Dead
    # Room, the Physics room and the forest south of it stay shut.
    pred = next(x for x in s.maps if x['name'] == 'Showcase Predator')
    pred['walls'] = (pred['walls'] | {(x, 23) for x in range(24)}) - {(11, 23), (12, 23)}
    m['walls'] |= {(x, 0) for x in range(24) if x not in (11, 12)} | {(0, y) for y in range(24)} | {(x, 23) for x in range(24)}
    for other in s.maps:
        if (other['col'], other['row']) in ((m['col'] + 1, m['row']), (m['col'] - 1, m['row']), (m['col'], m['row'] + 1)):
            s.closed.add(frozenset(((m['col'], m['row']), (other['col'], other['row']))))
    # The light court behind the east wall (x 19-22) and the shop behind the storefront (y 17-22).
    m['walls'] |= {(18, y) for y in range(1, 16)} | {(x, 16) for x in range(1, 23)}
    s.zone(m, 0, 0, 24, 1.6, '', 'SHOWCASE: ATRIUM')
    # ---- The storefront: five bays of 2.4 m in painted metal, two rows, the middle bay a doorway ----
    # Panes bay by bay, bottom to top: dirty, clear | mesh, dirty | the doorway's pre-cracked transom |
    # clear, frosted | mesh, clear.
    s.rec(m, 'GLAZING', i, 4, 16, 16, 17, 0, 6, 'cols=5', 'rows=2', 'sill=0.5', 'head=3', 'door=2', 'door_head=2.3',
          'look=metal', 'panes=dcmdxcfmc')
    # ---- The breach: a ragged hole knocked through the east wall into the light court ----
    s.rec(m, 'BREACH', i, 18, 4.8, 19, 8.8, 0, 6, 'shape=ragged', 'head=3', 'rubble=26', 'seed=5', 'toward=-1')
    # ---- The stair up the west wall to a balcony along the north wall, railed ----
    s.rec(m, 'STAIR', i, 1.2, 5, 3.2, 11, 0, 3.6, 21, 1, 0, 0, .12, 1)
    s.struct(m, 1, 1, 7, 5, 3.3, 3.6, 41)
    s.struct(m, 3.2, 4.94, 7, 5, 3.6, 4.7, 20, rail=1)
    s.struct(m, 6.94, 1, 7, 5, 3.6, 4.7, 20, rail=1)
    for x, y in ((10, 10), (14, 10)):                                 # two columns holding the roof
        s.struct(m, x - .3, y - .3, x + .3, y + .3, 0, 6, 42)
    # ---- Light: warm and dim in the hall, the court bright as day, the shop cold and low ----
    # The hall in shade, neutral and a little warm; the court behind the breach and the shop behind the glass bright as
    # low sun, so the light pours in through the hole and the upper panes.
    for x, y, z, k, r, t in ((5.5, 9, 5.85, 1.0, 13, 3400), (12, 12.5, 5.85, .95, 13, 3400), (12, 4.5, 5.85, .9, 12, 3400),
                             (4.2, 3, 3.15, .7, 7, 3300), (21.2, 3.2, 5.85, 5.0, 16, 4000), (21.2, 11.4, 5.85, 4.5, 16, 4000),
                             (21.8, 6.9, 3.4, 6.0, 17, 3700), (8.5, 22.0, 4.6, 4.2, 14, 3800), (15.5, 22.0, 4.6, 3.8, 14, 3800)):
        s.rec(m, 'LIGHT', i, x, y, z, 0, 0, k, r, t)
    # Dust hanging in the court's light where it comes through the hole.
    s.rec(m, 'EMITTER', i, 18.4, 6.8, .1, 1.4, 1.8, 3.2, .0833, .013, .004, 48, 4, .9)
    s.rec(m, 'EMITTER', i, 10.0, 14.6, .1, 3.4, 1.2, 3.0, .0833, .013, .004, 40, 4, .7)   # and in front of the glass
    s.rec(m, 'EMITTER', i, 15.4, 6.9, .1, 2.0, 1.2, 2.8, .0833, .013, .004, 44, 4, .9)    # and in the breach's shaft
    # Light shafts (STRUCT material 53): sunlight falling on the slant from the court through the hole, across the
    # hall floor (facing 3, down toward -x), and from the shop through the storefront's upper panes (facing 2, -y).
    for x1, y1, x2, y2, top, facing in ((13.0, 5.5, 18.0, 8.3, 3.0, 3), (14.6, 6.3, 18.0, 7.5, 2.8, 3),
                                        (4.5, 12.6, 6.6, 16.0, 3.0, 2), (13.6, 12.4, 15.8, 16.0, 3.0, 2), (11.4, 13.4, 13.4, 16.0, 3.0, 2)):
        s.rec(m, 'STRUCT', i, x1, y1, x2, y2, 0, top, 0, 53, 0, 0, facing)
    # ---- What was left: a bench, a wheelchair, shelving in the shop, rubble ----
    def model(name, x, y, base=0, k=1.0, yaw=0.0, solid=1):
        w, d, h = catalogue[name]
        s.rec(m, 'FIXTURE', i, slot[name], round(x, 3), round(y, 3), round(base, 3), round(w * k, 3), round(d * k, 3), round(h * k, 3), round(yaw, 4), solid)
    model('bench', 12.6, 7.6, yaw=.35)
    model('med_wheelchair', 5.4, 13.2, yaw=2.4)
    for x in (3, 6.5, 13.5):
        model('metal_shelf', x, 22.45, yaw=PI)
    model('office_armchair_green', 18.6, 19.6, yaw=-1.1)
    model('brick_pile', 20.4, 13.4, k=.8, yaw=.6, solid=0)
    model('cave_oldcity_rubble', 9.2, 10.9, k=.45, yaw=1.9, solid=0)
    # ---- Growth (the Growth brush's pieces) ----
    def piece(name, k, x, y, z, yaw):
        w, d, h = catalogue[name]
        # The pack's moss is a bright block green: the brush tints it down to old damp moss.
        tint = ('tint=0.4,0.42,0.3',) if name in ('growth_moss_floor', 'growth_moss_wall') else ()
        s.rec(m, 'FIXTURE', i, slot[name], round(x, 3), round(y, 3), round(z, 3), round(w * k, 3), round(max(d * k, .005), 3), round(max(h * k, .005), 3), round(yaw, 4), 0, *tint)
    def on_face(name, k, at, along, nx, ny, z):
        """Flat on a wall's face at `at` (x for an east/west face, y for a north/south one), turned out along (nx, ny)."""
        w, d, h = catalogue[name]
        out = d * k / 2 + .01
        x, y = (along, at + ny * out) if nx == 0 else (at + nx * out, along)
        piece(name, k, x, y, z, math.atan2(nx, ny))
    def hang(name, k, at, along, nx, ny, top):
        """Hanging down a face from `top` (a ledge's lip, a wall's top)."""
        on_face(name, k, at, along, nx, ny, top - catalogue[name][2] * k)
    def drape(length, at, along, nx, ny, top, single=False):
        """Ivy draping `length` metres down a face from its lip at `top`, as the Growth brush drapes it: a
        curtain of strands of uneven length (the longest `length`), or a single strand."""
        name = 'growth_ivy_single' if single else 'growth_ivy_curtain'
        hang(name, length / catalogue[name][2], at, along, nx, ny, top + .02)
    ceiling = 6.0
    # Ivy: on the north wall over and under the balcony, draping from the top.
    on_face('ivy_wall_a', 1.15, 1, 3.0, 0, 1, 3.62)
    on_face('ivy_wall_b', 1.05, 1, 5.6, 0, 1, ceiling - 1.19 * 1.05 - .02)
    on_face('ivy_wall_a', 1.0, 1, 9.0, 0, 1, ceiling - 1.66 - .02)
    on_face('ivy_wall_b', 1.1, 1, 15.6, 0, 1, ceiling - 1.19 * 1.1 - .02)
    on_face('growth_vine_sheet', .9, 1, 16.6, 0, 1, .05)
    on_face('ivy_wall_b', .9, 1, 5.0, 0, 1, 1.4)
    # The west wall behind the stair, from the floor up.
    on_face('ivy_wall_a', 1.2, 1, 13.4, 1, 0, 0)
    on_face('ivy_wall_b', 1.15, 1, 13.0, 1, 0, 2.1)
    on_face('ivy_wall_a', 1.0, 1, 8.6, 1, 0, 4.2)
    on_face('creeper', .9, 1, 15.0, 1, 0, 0)
    # The east wall over the breach: a mat of ivy across its top and strands over its lip.
    on_face('ivy_wall_a', 1.15, 18, 6.8, -1, 0, 3.05)
    on_face('ivy_wall_b', 1.0, 18, 11.8, -1, 0, 0)
    on_face('ivy_wall_a', .9, 18, 2.8, -1, 0, 4.2)
    drape(1.7, 18, 6.9, -1, 0, 3.1)                                   # over the breach's lip
    # The storefront's head: ivy over it and strands hanging in front of the glass and the doorway.
    on_face('ivy_wall_a', 1.1, 16, 6.2, 0, -1, 3.25)
    on_face('ivy_wall_b', 1.2, 16, 10.0, 0, -1, 3.2)
    on_face('ivy_wall_a', 1.0, 16, 14.2, 0, -1, 3.4)
    on_face('ivy_wall_b', 1.0, 16, 2.4, 0, -1, 0)
    on_face('creeper', .85, 16, 17.0, 0, -1, 0)
    for x, length, single in ((5.6, 1.3, False), (8.95, 1.5, True), (12.4, 1.0, False), (15.1, .7, True), (10.6, .55, True)):
        drape(length, 16, x, 0, -1, 3.1, single)                     # in front of the glass and the doorway
    # The columns: vines up two faces, moss at the foot.
    for cx, cy in ((10, 10), (14, 10)):
        on_face('growth_vine_sheet', .44, cy - .3, cx, 0, -1, .1)
        on_face('growth_vine_sheet', .44, cx + .3, cy, 1, 0, 1.3)
        on_face('growth_moss_wall', .7, cy + .3, cx, 0, 1, 0)
    # Moss low on the walls, where the damp is.
    for name, at, along, nx, ny in (('growth_moss_wall', 16, 1.6, 0, -1), ('growth_moss_wall', 16, 17.2, 0, -1)):
        on_face(name, rng.uniform(.8, 1.2), at, along, nx, ny, rng.uniform(0, .25))
    # The light court: ivy all over its walls.
    on_face('ivy_wall_a', 1.2, 23, 3.2, -1, 0, 0)
    on_face('ivy_wall_b', 1.2, 23, 9.8, -1, 0, 1.4)
    on_face('creeper', 1.0, 23, 13.4, -1, 0, 0)
    on_face('ivy_wall_a', 1.0, 19, 12.4, 1, 0, 0.3)
    on_face('ivy_wall_b', 1.1, 1, 21.0, 0, 1, 3.9)
    # The shop: ivy on its back wall, strands inside the storefront's head.
    on_face('ivy_wall_a', 1.15, 23, 5.4, 0, -1, 0)
    on_face('ivy_wall_b', 1.1, 23, 17.4, 0, -1, .9)
    drape(1.2, 17, 6.0, 0, 1, 3.1)
    drape(.9, 17, 13.6, 0, 1, 3.1, True)
    # Ivy over the balcony's lip, and curtains of it down the walls from the ceiling: always from an edge.
    drape(1.9, 5, 5.0, 0, 1, 3.6)
    drape(1.2, 5, 3.7, 0, 1, 3.6, True)
    drape(.7, 5, 6.6, 0, 1, 3.6, True)
    drape(1.5, 7, 2.8, 1, 0, 3.6)
    drape(2.2, 7, 4.4, 1, 0, 3.6, True)
    for length, at, along, nx, ny, single in ((2.4, 1, 9.6, 0, 1, False), (1.6, 1, 15.4, 0, 1, False), (2.2, 16, 2.2, 0, -1, False),
                                              (2.6, 18, 12.6, -1, 0, False), (2.8, 23, 4.2, -1, 0, False), (2.2, 23, 11.0, -1, 0, False),
                                              (2.0, 23, 9.5, 0, -1, False), (1.6, 23, 16.0, 0, -1, False)):
        drape(length, at, along, nx, ny, ceiling, single)
    # Grass up through the floor: thickest where the light falls through the hole, along the walls,
    # in a crack across the hall, all over the court and the shop, and on the balcony.
    blocked = [(1.2, 5, 3.2, 11), (9.6, 9.6, 10.4, 10.4), (13.6, 9.6, 14.4, 10.4), (12.0, 7.2, 13.2, 8.0), (4.8, 12.6, 6.0, 13.8),
               (2.4, 21.9, 14.4, 23), (18.1, 19.0, 19.1, 20.2)]
    def free(x, y):
        return not any(a - .1 < x < c + .1 and b - .1 < y < d + .1 for a, b, c, d in blocked)
    grasses = ['grass_l', 'grass_l', 'grass_a', 'grass_b', 'grass_c', 'tall_grass_m']
    def tuft(x, y, z=0.0, k=None):
        if not free(x, y) and z == 0: return
        piece(rng.choice(grasses), k or rng.uniform(.55, .95), x, y, z, rng.uniform(-PI, PI))
    def patch(cx, cy, r, n, z=0.0, box=None):
        for _ in range(n):
            a, d = rng.uniform(0, 2 * PI), r * math.sqrt(rng.random())
            x, y = cx + math.cos(a) * d, cy + math.sin(a) * d
            if box and not (box[0] < x < box[2] and box[1] < y < box[3]): continue
            tuft(x, y, z)
    patch(15.6, 6.8, 2.4, 34, box=(1.2, 1.2, 17.8, 15.8))             # in the light from the hole
    patch(20.8, 7.0, 3.6, 46, box=(19.2, 1.2, 22.8, 15.8))            # the court
    for t in range(16):                                               # along the storefront's foot
        tuft(1.6 + t * 1.05 + rng.uniform(-.3, .3), 15.55 + rng.uniform(-.25, .2))
    for t in range(12):                                               # a crack across the hall
        tuft(4.2 + t * .7 + rng.uniform(-.15, .15), 11.4 - t * .32 + rng.uniform(-.2, .2), k=rng.uniform(.45, .75))
    for t in range(10):                                               # the foot of the north wall
        tuft(8 + t * .9 + rng.uniform(-.2, .2), 1.4 + rng.uniform(0, .3))
    patch(10.0, 19.8, 3.4, 26, box=(1.2, 17.2, 22.8, 22.8))           # the shop
    patch(17.8, 21.0, 2.0, 10, box=(1.2, 17.2, 22.8, 22.8))
    patch(4.0, 3.0, 2.4, 16, z=3.6, box=(1.3, 1.3, 6.7, 4.7))        # the balcony
    for name, title, x, y, w in (('GLAZING', 'STOREFRONT', 10, 15.4, 'GLAZING: five bays, mixed panes, a doorway'),
                                 ('BREACH', 'BREACH', 16.8, 6.8, 'BREACH: a ragged hole, light through it'),
                                 ('FIXTURE', 'GROWTH', 4.0, 8.0, 'ivy, moss, creepers, grass (Growth brush)')):
        s.index.append({'map': i, 'section': 'SHOWCASE', 'x': x, 'y': y, 'title': title, 'name': w})
    s.zone(m, 4, 13.6, 16, 16, 'GLAZING / storefront: c d t f w m e x panes')
    s.zone(m, 15, 4, 18, 9.5, 'BREACH / ragged, rebar, rubble; light through it')
    s.zone(m, 19, 1, 23, 16, 'LIGHT COURT / warm lamps, dust (EMITTER 4)')
    s.zone(m, 13, 5.5, 18, 8.3, 'STRUCT 53 / light shaft: god-ray cards')
    s.zone(m, 1, 1, 7, 5, 'GROWTH / grass and creepers on a ledge', bottom=3.3, top=6)
    s.zone(m, 1, 17, 23, 23, 'SHOP / behind the storefront')
    return m


def physics_room(s, slot, catalogue):
    """SHOWCASE: PHYSICS, south of Machine (its south wall's gap at x 11-12), walled off from the forest
    round it: the rigid-body props (game/physics/Rigid.h). Stacks to shoot down, a ramp and stairs for
    barrels, pumpkins for balls, a line of dominoes, chairs and a table to knock over. Built last, so
    every earlier map keeps its number."""
    def plate(m, x, y, z, w, h, title, sub, facing):
        s.sign(m, x, y, z, w, h, title, sub, SHOW, {'S': 0, 'N': PI, 'W': -HALF, 'E': HALF}[facing])

    def exhibit(m, box, zone, title, name, x, y):
        x1, y1, x2, y2 = box
        s.zone(m, x1, y1, x2, y2, zone)
        s.index.append({'map': m['index'], 'section': 'SHOWCASE', 'x': x, 'y': y, 'title': title, 'name': name})

    m = s.new_map('Showcase Physics', 5, 2, ceiling=5.0)
    i = m['index']
    s.zone(m, 9, 0, 15, 3, '', 'SHOWCASE: PHYSICS')
    m['walls'] |= {(x, y) for x in (0, 23) for y in range(24)} | {(x, 23) for x in range(24)} | {(x, 0) for x in range(24) if x not in (11, 12)}
    physics = json.load(open(os.path.join(ROOT, 'tools', 'campaign', 'prop_physics.json')))

    def body(name, x, y, z, yaw=0.0, k=1.0, pitch=0.0, roll=0.0):
        w, d, h = physics.get(name, {}).get('size', catalogue[name])
        s.rec(m, 'CLUTTER', i, 7, round(x, 3), round(y, 3), round(z, 3), round(yaw, 3), slot[name],
              round(w * k, 3), round(d * k, 3), round(h * k, 3), round(pitch, 3), round(roll, 3), '')
        return h * k

    plate(m, 6, 1.02, 3.6, 5.0, .9, 'PHYSICS: RIGID BODIES', 'stacks, a ramp, barrels, balls, dominoes', 'S')
    # North-west: a tower of ten crates, a 4-3-2-1 pyramid and a stack of unlike things. Shoot the bottom.
    for k in range(10):
        body('wooden_crate', 2.5, 5, .24 * k, 0, .4)
    for row in range(4):
        for k in range(4 - row):
            body('packing_crate', 4.6 + .31 * k + .155 * row, 5, .2 * row, 0, .5)
    z = body('packing_crate', 8.5, 5, 0)
    z += body('prop_cardboard_box', 8.5, 5, z, 0, .6)
    z += body('crt_monitor', 8.5, 5, z, 0, .7)
    body('mug', 8.55, 5, z)
    exhibit(m, (1, 3, 10, 7.5), 'PHYSICS / stacks: tower, pyramid, mixed', 'STACKS', 'they stand, sleep, and fall true', 5, 5)
    # North-east: a ramp (17 degrees) down from a landing, barrels and drums lying on their sides to roll down
    # it and off the landing's east edge down a stair; pumpkins for balls.
    s.rec(m, 'PRIM', i, 'ramp', 14, 5, 0, 1.8, 4, 1.2, 2, 40)               # rises toward -y: the foot at y 7
    s.struct(m, 12.8, 1.2, 18.2, 3, 0, 1.2, 40)                                # the landing
    s.rec(m, 'PRIM', i, 'stairs', 19.3, 2.1, 0, 1.6, 0, 1.2, 3, 40)          # down to the east (2.24 m of treads)
    body('ind_barrel', 13.6, 2.1, 1.2, HALF, 1.0, HALF)                        # on its side, axis along y... rolls along x
    body('ind_barrel', 14.2, 2.4, 1.2, 0, 1.0, HALF)                           # axis along x: down the ramp
    body('drum', 16.4, 2.1, 1.2, 0, .8, HALF)
    for k, (x, y) in enumerate(((15.2, 1.8), (15.6, 2.5), (17.4, 1.7))):
        body('market_pumpkin', x, y, 1.2, k, .6)
    body('wooden_crate', 17.3, 2.5, 1.2, .3, .5)
    exhibit(m, (12, 1, 21, 8), 'PHYSICS / ramp and stairs: barrels roll', 'RAMP AND STAIRS', 'kick a barrel off the landing', 15, 4)
    # South-west: a line of dominoes (binders stood on end); push the first.
    for k in range(16):
        body('binder', 2.0 + .3 * k, 17.0, 0, 0, 1.5)
    exhibit(m, (1, 15.5, 8, 18.5), 'PHYSICS / dominoes: push the first', 'DOMINOES', 'sixteen binders on end', 4.5, 17)
    # South-east: chairs and a table to knock over, crates to throw at them, a can and bottles to roll.
    body('office_chair', 12, 18, 0, 0)
    body('wooden_chair', 13.4, 18, 0, .4)
    body('wooden_chair', 14.4, 19.6, 0, PI)
    body('wooden_table', 16.5, 18.6, 0, HALF)
    for k in range(3):
        body('wooden_crate', 11 + .9 * k, 15.2, 0, .2 * k, .6)
    body('trash_can', 18.6, 16.2, 0, 0, 1.0, 0, HALF)                         # a can on its side
    for k in range(4):
        body('glass_bottle', 19.2 + .25 * k, 17.6, 0, 0, 1.0, HALF)
    exhibit(m, (10, 14.5, 21, 22), 'PHYSICS / chairs, a table, a can to roll', 'TUMBLE', 'throw the crates at them', 15, 18)
    for x, y in ((5, 5), (15, 4), (5, 18), (15, 18)):
        s.rec(m, 'LIGHT', i, x, y, 4.6, 0, 0, 1.1, 10, 4300)
    joints_corner(s, m, slot, body)
    phase3_corner(s, m, slot, body, catalogue)
    cloth_corner(s, m, slot)


def cloth_corner(s, m, slot):
    """The cloth corner of SHOWCASE: PHYSICS, east of the joints (x 18-23, y 10-14): CLOTH records (game/Cloth.cpp).
    A curtain hung from a steel frame across the way, to walk through (it parts and sways, then settles); a leather strap
    hanging from the same frame's bar, to shoot (it swings); and a loose cable from a socket on the east wall, falling over
    a crate on the floor and lying on across it."""
    i = m['index']
    s.format2 = True
    # The frame: two posts and a bar 2.6 m up across the way.
    for x in (18.0, 21.2):
        s.struct(m, x - .04, 10.96, x + .04, 11.04, 0, 2.66, 12)
    s.struct(m, 17.96, 10.97, 21.24, 11.03, 2.6, 2.66, 12)
    s.rec(m, 'CLOTH', i, 'curtain', 18.15, 11.0, 2.6, 19.85, 11.0, 2.6, 'drop=2.35')
    s.rec(m, 'CLOTH', i, 'strap', 20.6, 11.0, 2.6, 20.6, 12.0, 2.6, 'length=1.4', 'width=0.06')
    # A cable from a socket on the east wall, its far end loose: it falls over a crate and lies on across the floor.
    s.rec(m, 'CLOTH', i, 'cable', 22.94, 12.8, 1.5, 20.6, 12.8, 0.0, 'length=2.6', 'radius=0.014', 'loose=1')
    s.rec(m, 'CLUTTER', i, 7, 21.95, 12.8, 0, 0, slot['wooden_crate'], .55, .55, .55, 0, 0, '', 'mass=14')
    s.rec(m, 'LIGHT', i, 20.0, 12.0, 4.6, 0, 0, 1.1, 8, 4300)
    # (Inside the joints' zone: no zone of its own.)
    s.index.append({'map': i, 'section': 'SHOWCASE', 'x': 19.5, 'y': 12, 'title': 'CLOTH',
                    'name': 'a curtain to walk through, a strap to shoot, a loose cable over a crate'})


def phase3_corner(s, m, slot, body, catalog):
    """The phase-3 corner of SHOWCASE: PHYSICS, along the south wall west of TUMBLE (x 1-9.6, y 19-23):
    Physgloves targets (things on a high shelf, a crate hung on a rope, mugs in an open crate); a table of
    breakables that come apart in their authored gibs (tools/library/make_gibs.py); bottles of water, oil and a
    green chemical to slosh, pour, shoot and break (Liquids.h: p.liquid, p.fill); a crate to carry in two VR hands."""
    i = m['index']
    s.format2 = True

    physics = json.load(open(os.path.join(ROOT, 'tools', 'campaign', 'prop_physics.json')))

    def s_size(name):
        return physics.get(name, {}).get('size', catalog[name])

    n_clutter = lambda: sum(1 for r in m['records'] if r.startswith('CLUTTER|'))
    # Physgloves: a high shelf against the south wall (its top 1.9 m up) with light things on it to pull down.
    s.struct(m, 1.3, 22.45, 3.5, 22.95, 1.86, 1.9, 40)
    for x in (1.4, 3.4):
        s.struct(m, x - .04, 22.6, x + .04, 22.68, 0, 1.86, 40)
    body('mug', 1.7, 22.7, 1.9)
    body('glass_bottle', 2.15, 22.7, 1.9)
    body('binder', 2.6, 22.7, 1.9, HALF)
    body('mug', 3.1, 22.65, 1.9, .4)
    # A crate hung on a rope from the ceiling: pull it and it swings out to you on its rope.
    crate = n_clutter()
    s.rec(m, 'CLUTTER', i, 7, 4.6, 21.9, 2.3, .2, slot['wooden_crate'], .42, .42, .42, 0, 0, '', 'mass=5')
    s.rec(m, 'JOINT', i, 'rope', crate, -1, 4.6, 21.9, 2.72, 4.6, 21.9, 5.0, 'radius=0.012')
    # An open crate of mugs on the floor: pull them out of it.
    body('market_crate', 1.9, 20.3, 0)
    for x, y in ((1.8, 20.25), (2.0, 20.35)):
        body('mug', x, y, -999)
    # A table of breakables (each breaks into its authored gibs): a monitor and a bottle on it, chairs and crates by it.
    top = body('wooden_table', 6.4, 21.9, 0, 0)
    body('crt_monitor', 6.1, 21.95, top, PI, .9)
    body('glass_bottle', 6.95, 21.8, top)
    body('wooden_chair', 6.0, 20.9, 0, PI)
    body('wooden_chair', 7.1, 20.95, 0, PI + .3)
    body('scrap_chair', 5.0, 20.6, 0, 2.6)
    body('packing_crate', 7.9, 22.4, 0, .1, .6)
    # Bottles of water, oil and a green chemical on a low bench: slosh them, pour them, shoot them (a round holes one
    # and it leaks), break them (it spills).
    s.struct(m, 8.4, 21.4, 9.5, 22.0, 0, .7, 40)
    for k, (kind, fill) in enumerate((('water', .75), ('oil', .7), ('chemical', .8))):
        w, d, h = s_size('glass_bottle')
        s.rec(m, 'CLUTTER', i, 7, round(8.65 + .38 * k, 3), 21.7, .7, 0, slot['glass_bottle'], w, d, h, 0, 0, '',
              'p.liquid=%s' % kind, 'p.fill=%g' % fill)
    # A crate to carry in two VR hands (one alone takes it, the other closing on its far side makes it two-handed).
    body('wooden_crate', 8.9, 19.8, 0, .25, .75)
    s.sign(m, 5.4, 22.96, 2.9, 3.2, .7, 'PHYSICS: PHASE 3', 'Physgloves (G), gibs, liquids, two hands', SHOW, PI)
    s.rec(m, 'LIGHT', i, 5.2, 21.2, 4.6, 0, 0, 1.1, 9, 4300)
    s.zone(m, 1, 19, 9.6, 23, 'PHYSICS / phase 3: Physgloves, gibs, liquids, two hands')
    s.index.append({'map': i, 'section': 'SHOWCASE', 'x': 5, 'y': 21, 'title': 'PHASE 3',
                    'name': 'Physgloves targets, a hung crate, breakables with authored gibs, bottles of water, oil and chemical, a crate for two hands'})


def joints_corner(s, m, slot, body):
    """The joints corner of SHOWCASE: PHYSICS, in the band across the room's middle (y 8-14) and beside the
    landing: Vectra's joints (JOINT records, docs/Systems/physics.md). Cage lamps on chains that swing when hit or
    shot, a crate on a rope to shoot down, a seesaw on a hinge, a gate on a sprung hinge, a rope bridge of planks
    between two plinths, and a lift on a rail hung over a pulley against a counterweight: it rests at the landing,
    takes you (or a load) down, and goes back up empty."""
    i = m['index']
    s.format2 = True                                                  # JOINT takes named fields

    def prop(name, x, y, z, dims=None, yaw=0.0, mass=None, k=1.0, pitch=0.0, extra=()):
        n = sum(1 for r in m['records'] if r.startswith('CLUTTER|'))
        if dims is None:
            h = body(name, x, y, z, yaw, k, pitch)
        else:
            s.rec(m, 'CLUTTER', i, 7, round(x, 3), round(y, 3), round(z, 3), round(yaw, 3), slot[name],
                  dims[0], dims[1], dims[2], round(pitch, 3), 0, '', *(['mass=%g' % mass] if mass else []), *extra)
            h = dims[2]
        return n, h

    def joint(kind, a, b, at, to=None, **named):
        fields = ['JOINT', i, kind, a, b, *[round(v, 3) for v in at]] + ([round(v, 3) for v in to] if to else [])
        s.rec(m, *fields, *['%s=%s' % (k, v) for k, v in named.items()])

    ceiling = 5.0
    # Cage lamps on chains from the ceiling, each with its light riding it (LIGHT's prop): shoot one, or
    # throw something at it, and it swings with its light.
    for x, y, drop in ((2.6, 9.4, 1.5), (8.0, 9.2, 1.9), (15.6, 9.6, 1.6)):
        top = ceiling - drop
        lamp, h = prop('mine_cage_lamp', x, y, top - .36, (.21, .2, .36), 0, 1.5)
        joint('chain', lamp, -1, (x, y, top), (x, y, ceiling))
        s.rec(m, 'LIGHT', i, x, y, top - .2, 2, 0, 1.2, 7, 2700, 0, '', '', '', '', '', '', '', '', '', '', '', '', '', '', 1, lamp)
    # A crate on a rope: shoot the rope and it drops (or hit the crate hard enough and the rope gives).
    crate, h = prop('wooden_crate', 12.0, 11.2, 2.4, (.55, .55, .55), .3, 14)
    joint('rope', crate, -1, (12.0, 11.2, 2.4 + .55), (12.0, 11.2, ceiling), breaks=2600, radius=.012)
    # A seesaw: a plank on a hinge over a low block. Stand on an end, or drop a crate on it.
    s.struct(m, 2.45, 12.2, 2.55, 12.8, 0, .3, 40)                   # a narrow block 5 cm under the pin: room to tip
    plank, h = prop('packing_crate', 2.5, 12.5, .35, (2.6, .4, .05), 0, 12)
    joint('hinge', plank, -1, (2.5, 12.5, .35), axis='y', min=-14, max=14)
    for k in range(2):
        prop('wooden_crate', 1.4 + .6 * k, 13.8, 0, (.4, .4, .4), .2 * k, 9)
    # A gate on a sprung hinge: walk through it and it swings shut behind you.
    gate, h = prop('packing_crate', 13.6, 13.6, .04, (1.1, .05, 1.0), 0, 8)
    joint('hinge', gate, -1, (13.03, 13.6, .54), axis='z', min=-100, max=100, stiffness=.8, damping=.35)
    # A rope bridge: seven wooden planks hinged end to end between two plinths, sagging by its slack, a rope
    # along each side from plank to plank and up to a post at each corner of the plinths.
    s.struct(m, 5.2, 11.9, 6.2, 13.3, 0, .6, 40)
    s.struct(m, 9.8, 11.9, 10.8, 13.3, 0, .6, 40)
    s.rec(m, 'PRIM', i, 'stairs', 4.64, 12.6, 0, 1.0, 0, .6, 1, 40)
    s.rec(m, 'PRIM', i, 'stairs', 11.36, 12.6, 0, 1.0, 0, .6, 3, 40)
    x0, x1, z0, n = 6.2, 9.8, .6, 7
    half, run = (x1 - x0) / 2, .52 * n / 2
    depth = (run * run - half * half) ** .5
    ends = [(x0 + (x1 - x0) * t, z0 - depth * (1 - abs(2 * t - 1))) for t in (k / n for k in range(n + 1))]
    planks, mids = [], []
    for k in range(n):
        (ax, az), (bx, bz) = ends[k], ends[k + 1]
        import math
        tilt = -math.atan2(bz - az, bx - ax)
        l = math.hypot(bx - ax, bz - az) - .02
        mx, mz = (ax + bx) / 2, (az + bz) / 2
        # Its top through the two pins; a prop's z is the bottom of its turned box.
        ext = l / 2 * abs(math.sin(tilt)) + .025 * math.cos(tilt)
        p, _ = prop('scrap_bridge_plank', mx, 12.6, mz - .025 - ext, (round(l, 3), .8, .05), 0, 9, pitch=tilt, extra=('material=wood', 'tint=0.62,0.43,0.26'))   # 8 kg and up bear the player; weathered wood
        planks.append(p)
        mids.append((mx, mz))
    for k in range(n + 1):
        ex, ez = ends[k]
        a = planks[k] if k < n else planks[n - 1]
        b = -1 if k in (0, n) else planks[k - 1]
        joint('hinge', a, b, (ex, 12.6, ez), axis='y')
    for side in (-.36, .36):
        y = 12.6 + side
        for x in (6.14, 9.86):
            s.struct(m, x - .04, y - .04 + side * .15, x + .04, y + .04 + side * .15, .6, 1.35, 12)   # a post
        for k in range(n - 1):
            (ax, az), (bx, bz) = mids[k], mids[k + 1]
            joint('rope', planks[k + 1], planks[k], (bx, y, bz + .03), (ax, y, az + .03), radius=.013)
        for k, x in ((0, 6.14), (n - 1, 9.86)):
            mx, mz = mids[k]
            reach = math.hypot(mx - x, mz + .03 - 1.33)
            joint('rope', planks[k], -1, (mx, y, mz + .03), (x, y + side * .15, 1.33), radius=.013, length=round(reach + .12, 3))
    # The lift: a platform on a rail (a slider) hung over a pulley against a 60 kg counterweight. Empty, it rests
    # at the landing's edge; your weight, or a load, takes it down, and it comes back up empty. The slider's
    # motor holds no speed with 200 N: a brake.
    platform, h = prop('packing_crate', 17.45, 3.5, 1.1, (.9, .9, .1), 0, 40)
    weight, h = prop('packing_crate', 17.45, 6.3, 0, (.5, .5, .5), 0, 60)
    joint('slider', platform, -1, (17.45, 3.5, 1.15), axis='z', min=0, max=1.08, motor='speed', speed=0, force=200)
    joint('pulley', platform, weight, (17.45, 3.5, 1.2), (17.45, 6.3, .5), over='17.45,3.5,4.8', over2='17.45,6.3,4.8')
    prop('wooden_crate', 16.6, 2.2, 1.2, (.45, .45, .45), .4, 25)    # a load on the landing for it
    # A dead man on the top step of the stairs off the landing, facing down them: the first time he is seen he
    # goes down as a body (Carcass) and comes to rest on the steps.
    s.rec(m, 'TIMED_SEQUENCE', i, 'sc_joints_clock', 'sc_joints_clock_done', 0, 0, 24, 24, -100, 100, 60000, 60000, 0, 0, 0, 0, 1, 1)
    s.rec(m, 'ACTOR', i, 'sc_joints_clock', 7, 1.75, 0, 0, 0)
    s.rec(m, 'ACTOR_KEY', i, 0, 0, 18.55, 2.1, 1.0, 0, 4, 1)
    s.rec(m, 'ACTOR_KEY', i, 0, 60000, 18.55, 2.1, 1.0, 0, 4, 1)
    s.zone(m, 1, 8, 22, 14.5, 'PHYSICS / joints: chains, a rope, hinges, a bridge')
    s.index.append({'map': m['index'], 'section': 'SHOWCASE', 'x': 8, 'y': 11, 'title': 'JOINTS', 'name': 'lamps on chains, a crate on a rope, a seesaw, a gate, a rope bridge, a lift'})


KEEP_SHUT = {'Lights', 'Hazards', 'Life', 'Levels', 'Scripts', 'Architecture', 'Architecture 2',
             'Engine And Office 2', 'Engine And Office 3'}


def scripts(s):
    """SCRIPTS, east of Levels: one working station per scripting feature (1.2.2).
    Every station is a SCRIPT_EVENT you can trigger, with a sign naming its records."""
    m = s.new_map('Scripts', 5, 0, ceiling=4.5, surface='lab panel')
    i = m['index']
    pink = 0xd860a0
    levels = next(x for x in s.maps if x['name'] == 'Levels')
    levels['walls'] |= {(23, y) for y in range(24) if not 10 <= y <= 13}   # keep the Levels wall signs on a wall
    m['walls'] |= {(0, y) for y in range(24) if not 10 <= y <= 13} | {(x, 23) for x in range(24)}
    s.zone(m, 0, 9, 2.5, 15, '', 'SCRIPTS')

    def event(name, box, require='', value=1, actions=(), gates=(), where='box', match='all', repeat=0, owner=None):
        o = owner or m
        x1, y1, x2, y2 = box
        s.rec(o, 'SCRIPT_EVENT', o['index'], name, x1, y1, x2, y2, -1, 5, require, value, 0)
        for g in gates:
            s.rec(o, 'SCRIPT_REQUIRE', o['index'], name, *g)
        if (where, match, repeat) != ('box', 'all', 0):
            s.rec(o, 'SCRIPT_TRIGGER', o['index'], name, where, match, repeat)
        for a in actions:
            s.rec(o, 'SCRIPT_ACTION', o['index'], name, *a)

    def label(cx, y, title, sub, facing_south, width=2.4):
        """A post sign facing the middle aisle (y 9-14)."""
        if facing_south:
            s.struct(m, cx - width / 2, y, cx + width / 2, y + .06, 0, .55, 20)
            s.sign(m, cx, y + .07, .34, width - .06, .3, title, sub, pink, 0)
        else:
            s.post_sign(m, cx, y, title, sub, pink, width)

    def station(x1, y1, x2, y2, zone, title, sub):
        s.zone(m, x1, y1, x2, y2, zone)
        s.index.append({'map': i, 'section': 'SCRIPTS', 'x': round((x1 + x2) / 2, 2), 'y': round((y1 + y2) / 2, 2), 'title': title, 'name': sub})

    s.rec(m, 'TERMINAL', i, 3.4, 9.0, 0, 0, 'SCRIPTS / READ ME', 'EACH STATION IS A SCRIPT_EVENT. TRIGGER IT AND WATCH.',
          'THE SIGN NAMES ITS RECORDS. FILE: SEARCH starter_', '', 0, '', 0)

    # Counter: three pads, each ADDs one and shows the running count.
    for k, x in enumerate((5, 8, 11)):
        s.struct(m, x - .6, 3.4, x + .6, 4.6, 0, .05, 35)
        event('starter_pad_%d' % k, (x - .6, 3.4, x + .6, 4.6), actions=[
            ('ADD', 'starter_crystals', 1), ('MESSAGE', 'ADD: CRYSTALS {starter_crystals} / 3', 3)])
    s.rec(m, 'LIGHT', i, 8, 4, 4.3, 0, 0, 1.6, 6, 6500, 0, 'starter_crystals', 3, 0, '', '', '', '', '', '', '', '', .2, .9, 1)
    label(8, 7.4, 'ADD + MESSAGE', 'a counter: step on all 3 pads', True, 3.0)
    station(3.5, 2.5, 12.5, 8, 'ADD + MESSAGE / a counter, step on each pad', 'ADD + MESSAGE', 'counter pads')

    # AND: the vault opens on the lever AND three crystals (SCRIPT_REQUIRE >=).
    m['walls'] |= {(14, y) for y in range(1, 8)} | {(x, 7) for x in range(14, 23) if not 17 <= x <= 19}
    s.rec(m, 'DOOR', i, 17, 20, 7.5, 0, 0, 0, 0, 0, 0, 'starter_vault', 1)
    s.rec(m, 'TERMINAL', i, 15.5, 8.6, 0, 1, 'VAULT LEVER', 'PULL THE LEVER. THE VAULT ALSO WANTS',
          'THREE CRYSTALS: SCRIPT_REQUIRE starter_crystals >= 3.', 'starter_lever', 0, '', PI)
    event('starter_vault_open', (0, 0, 24, 24), 'starter_lever', 1, gates=[('starter_crystals', '>=', 3)], where='map', actions=[
        ('STATE', 'starter_vault', 1), ('MESSAGE', 'VAULT OPEN: LEVER AND CRYSTALS >= 3 (ALL GATES)', 4)])
    s.sign(m, 21.45, 8.05, 1.9, 2.3, .45, 'SCRIPT_REQUIRE', 'lever = 1 AND crystals >= 3', pink, 0)
    s.rec(m, 'PICKUP', i, 0, 17.5, 3.5)
    s.rec(m, 'PICKUP', i, 1, 19.5, 3.5)
    s.rec(m, 'LIGHT', i, 18.5, 4, 4.3, 0, 0, 1.4, 6, 3400, 0, 'starter_vault', 1)
    station(14, 1, 23, 9.5, 'SCRIPT_REQUIRE / lever AND crystals >= 3', 'SCRIPT_REQUIRE', 'vault: all gates')

    # ANY: either switch lights the lamp; both off puts it out again (two repeating events).
    for x, name, colour in ((4, 'starter_red', 'RED'), (8, 'starter_blue', 'BLUE')):
        s.rec(m, 'TERMINAL', i, x, 15.6, 0, 1, '%s SWITCH' % colour, 'FLIPS %s ON AND OFF.' % name.upper(),
              'EITHER SWITCH LIGHTS THE LAMP: MATCH ANY.', name, 1, '', 0)
    s.rec(m, 'LIGHT', i, 6, 16.5, 4.3, 0, 0, 1.6, 6, 6500, 0, 'starter_either', 1, 0, '', '', '', '', '', '', '', '', .1, 1, .15)
    event('starter_any_on', (0, 0, 24, 24), gates=[('starter_red', '=', 1), ('starter_blue', '=', 1)], where='map', match='any', repeat=1,
          actions=[('STATE', 'starter_either', 1), ('MESSAGE', 'MATCH ANY: ONE SWITCH IS ENOUGH', 3)])
    event('starter_any_off', (0, 0, 24, 24), gates=[('starter_red', '=', 0), ('starter_blue', '=', 0)], where='map', repeat=1,
          actions=[('STATE', 'starter_either', 0)])
    label(6, 14.6, 'MATCH ANY', 'either switch lights the lamp', False, 3.0)
    station(3, 14.5, 9.5, 18.5, 'SCRIPT_TRIGGER any / either switch', 'MATCH ANY', 'two switches, one lamp')

    # Repeat: a doormat that counts every visit, not every frame.
    s.struct(m, 11, 15.5, 13, 17.5, 0, .03, 13)
    event('starter_mat', (11, 15.5, 13, 17.5), repeat=1, actions=[
        ('ADD', 'starter_visits', 1), ('MESSAGE', 'REPEAT 1: VISIT {starter_visits}', 2)])
    label(12, 14.6, 'REPEAT', 'counts each visit', False, 2.0)
    station(10.5, 14.5, 13.5, 18.5, 'SCRIPT_TRIGGER repeat 1 / the doormat', 'REPEAT', 'doormat visit counter')

    # Live values: a sleeping Huntsman; once it is dead, @kills and @remaining say so.
    s.fence(m, 16, 15, 22.5, 21.5)
    s.rec(m, 'CREATURE', i, 0, 19.2, 18.8, 0, '', '', 'starter_wake')
    s.rec(m, 'TERMINAL', i, 17.2, 14.2, 0, 1, 'WAKE THE HUNTSMAN', 'IT SLEEPS UNTIL starter_wake IS SET.',
          'KILL IT: @kills >= 1 AND @remaining = 0 FIRE.', 'starter_wake', 0, '', 0)
    s.rec(m, 'LIGHT', i, 19.2, 18.2, 4.3, 0, 0, 1.5, 7, 6500, 0, 'starter_pen_clear', 1, 0, '', '', '', '', '', '', '', '', .1, 1, .15)
    event('starter_pen', (0, 0, 24, 24), gates=[('@kills', '>=', 1), ('@remaining', '=', 0)], where='map', actions=[
        ('STATE', 'starter_pen_clear', 1), ('MESSAGE', 'LIVE VALUES: @kills >= 1, @remaining = 0', 4)])
    label(20.5, 14.4, '@kills  @remaining', 'live values: clear the pen', False, 2.6)
    station(15.5, 14.2, 23, 22, '@kills / @remaining / the Huntsman pen', '@kills @remaining', 'creature pen')

    # @health: a strip of gas; dropping under half health warns you, every time.
    s.rec(m, 'HAZARD', i, 3, 3.5, 20.2, 9.5, 22.6, 0, 2.2, 12)
    for x in (3.5, 9.5):
        s.struct(m, x - .05, 20.2, x + .05, 22.6, 0, 1.1, 2, rail=1)
    s.rec(m, 'PICKUP', i, 0, 11.5, 21)
    s.rec(m, 'PICKUP', i, 0, 12.5, 21)
    event('starter_hurt', (0, 0, 24, 24), gates=[('@health', '<', 50)], where='map', repeat=1, actions=[
        ('MESSAGE', '@health < 50: GET OUT OF THE GAS', 3)])
    label(6.5, 19.6, '@health', 'gas strip: warns under 50', False, 2.6)
    station(3, 19, 13, 23, '@health / a gas strip that warns you', '@health', 'gas strip')

    # Campaign scope: the event lives on map 0 (Welcome) but hears this switch from here.
    s.rec(m, 'TERMINAL', i, 21.5, 11.8, 0, 1, 'CALL MAP 0', 'SETS starter_call. THE EVENT THAT ANSWERS',
          'IS ON MAP 0: SCRIPT_TRIGGER campaign.', 'starter_call', 0, '', -HALF)
    event('starter_call_heard', (0, 0, 24, 24), 'starter_call', 1, where='campaign', owner=s.maps[0], actions=[
        ('MESSAGE', 'MAP 0 HEARD YOU: SCRIPT_TRIGGER CAMPAIGN', 4)])
    s.sign(m, 22.95, 11.8, 2.2, 2.4, .45, 'CAMPAIGN SCOPE', 'an event on map 0 answers here', pink, -HALF)
    station(19.5, 10, 23, 13.8, 'SCRIPT_TRIGGER campaign / call map 0', 'CAMPAIGN SCOPE', 'cross-map event')


GROUNDS = ['short grass', 'leafy grass', 'clover', 'wild', 'dry dirt', 'forest litter', 'gravel', 'mud', 'meadow']


def outdoors(s, slot, catalogue):
    """Outdoor maps under the last model row, and the seams between maps made visible.
    Terrain records are campaign-wide and in world metres (map origin + local x, y)."""
    row = 1 + len(SECTIONS) + 1                       # the first row under the model rows
    oy = 24 * (row + OY)                              # its world y
    x0 = 24 * OX                                      # world x of the building's west edge
    olive = 0x8aa040
    # The indoor row above opens onto these maps only where its west corridor runs.
    for m in s.maps:
        if m['row'] == row + OY - 1 and m['col'] <= 2 + OX:
            s.doors[(m['index'], 'S')] = [(0, 3)]
    s.world += ['# TERRAIN|seed|base|amplitude|scale|roughness: rolling ground, 1 m +- 2.5 m, hills ~30 m apart.',
                'TERRAIN|2026|1|2.5|30|0.45',
                '# TERRAIN_FLAT|x1|y1|x2|y2|height|blend: level at 0 where the indoor rows open onto the outdoors.',
                'TERRAIN_FLAT|%d|%d|%d|%d|0|8' % (x0, oy, x0 + 72, oy + 2),
                '# HORIZON|depth|spacing|rise|models: woods past every closed outdoor edge.',
                'HORIZON|110|5|9|%d,%d,%d,%d,%d,%d' % (slot['pine_a'], slot['pine_b'], slot['pine_a'], slot['oak_a'], slot['aspen_a'], slot['oak_c'])]

    # Ground paint: the nine GROUND kinds, 5 m squares on a level pad.
    m = s.outdoor_map('Ground paint', 0, row)
    s.zone(m, 0, 0, 24, 2, '', 'OUTDOORS')
    s.world.append('TERRAIN_FLAT|%d|%d|%d|%d|0|5' % (x0 + 1, oy + 3, x0 + 23, oy + 23))
    for k, name in enumerate(GROUNDS):
        x1, y1 = 2 + (k % 3) * 7, 4 + (k // 3) * 6.5
        s.world.append('GROUND|%g|%g|%g|%g|%d|1' % (x0 + x1, oy + y1, x0 + x1 + 5, oy + y1 + 5, k))
        s.post_sign(m, x1 + 2.5, y1 - .2, 'GROUND %d' % k, name, olive, 1.2)
        s.zone(m, x1 - .5, y1 - 1.3, x1 + 5.5, y1 + 5.2, 'GROUND kind %d / %s' % (k, name))
        s.index.append({'map': m['index'], 'section': 'OUTDOORS', 'x': x1 + 2.5, 'y': y1 + 2.5, 'title': 'GROUND %d' % k, 'name': name})
    # Multiplayer: deathmatch plays in this level yard. Eight spawns ring its middle (12, 12.5), 6.5 m
    # out between the ground squares, each facing the middle, on the pad (terrain walks 0.5 m over its level 0);
    # co-op starts where the campaign does.
    s.multiplayer += ['MULTIPLAYER|deathmatch=1|coop=1|dmmap=%d|maxplayers=8|fraglimit=20|timelimit=10|friendlyfire=0' % m['index'] + waterworks.MULTIPLAYER, waterworks.SHIFT] + waterworks.shift_says() + waterworks.JOBS
    for k in range(8):
        a = math.radians(45 * k)
        x, y = 12 - 6.5 * math.cos(a), 12.5 - 6.5 * math.sin(a)
        s.multiplayer.append('SPAWN|map=%d|x=%g|y=%g|z=0.5|yaw=%d|team=0' % (m['index'], round(x, 2), round(y, 2), 45 * k))

    # Terrain: the noise as it comes, a raised plateau and a level road cut through it.
    m = s.outdoor_map('Terrain', 1, row)
    ox = x0 + 24
    s.world += ['TERRAIN_FLAT|%d|%d|%d|%d|3.5|5' % (ox + 13, oy + 11, ox + 20, oy + 17),
                'TERRAIN_FLAT|%d|%d|%d|%d|1|3' % (ox, oy + 20, ox + 24, oy + 22),
                'GROUND|%d|%d|%d|%d|6|1' % (ox, oy + 20, ox + 24, oy + 22),
                'GROUND|%d|%d|%d|%d|8|3' % (ox + 13, oy + 11, ox + 20, oy + 17)]
    s.post_sign(m, 6, 6, 'TERRAIN', 'seed, base, amplitude, scale', olive, 1.6)
    s.zone(m, 0, 2, 12, 12, 'TERRAIN / noise: base 1, amplitude 2.5')
    s.post_sign(m, 16.5, 12.3, 'TERRAIN_FLAT 3.5', 'a plateau, blend 5', olive, 1.6)
    s.zone(m, 12, 10, 21, 18, 'TERRAIN_FLAT / plateau at 3.5 m')
    s.post_sign(m, 4, 19.6, 'TERRAIN_FLAT 1', 'a road, blend 3, gravel', olive, 1.6)
    s.zone(m, 0, 19, 24, 23, 'TERRAIN_FLAT + GROUND 6 / a level road')
    s.index.append({'map': m['index'], 'section': 'OUTDOORS', 'x': 16.5, 'y': 14, 'title': 'TERRAIN', 'name': 'plateau, road, noise'})

    # Grove: outdoor models placed as they would be in a real map, not on plinths.
    m = s.outdoor_map('Grove', 2, row)
    ox = x0 + 48
    s.world.append('GROUND|%d|%d|%d|%d|5|4' % (ox + 2, oy + 4, ox + 22, oy + 22))
    rng = __import__('random').Random(7)
    trees = ['pine_a', 'pine_b', 'oak_a', 'oak_b', 'oak_c', 'aspen_a', 'aspen_b', 'dead_tree_a', 'dead_tree_b']
    under = ['bush_a', 'bush_b', 'bush_c', 'fern_a', 'fern_big', 'grass_patch', 'tall_grass_m', 'stump', 'log']
    def plant(name, x, y, scale, solid):
        w, d, h = catalogue[name]
        s.rec(m, 'FIXTURE', m['index'], slot[name], x, y, 0, w * scale, d * scale, h * scale, rng.uniform(-PI, PI), solid)
    for k in range(16):
        plant(trees[k % len(trees)], 4 + (k % 4) * 5 + rng.uniform(-1.2, 1.2), 6 + (k // 4) * 4.5 + rng.uniform(-1, 1),
              rng.uniform(.8, 1.15), 1)
    for k in range(30):
        plant(under[k % len(under)], rng.uniform(3, 21), rng.uniform(5, 22), rng.uniform(.8, 1.2), 0)
    s.post_sign(m, 12, 2.6, 'GROVE', 'trees: FIXTURE, base 0 on terrain', olive, 1.8)
    s.zone(m, 0, 2, 24, 24, 'GROVE / FIXTURE base 0 sits on the ground')

    # Seams: a north-south seam (Ground paint above, Seams below), an east-west seam
    # (between the two seam maps) and a closed edge; the seams are painted dirt, the closed edge mud.
    a = s.outdoor_map('Seams', 0, row + 1)
    b = s.outdoor_map('Seams 2', 1, row + 1)
    sy = oy + 24
    s.world += ['TERRAIN_FLAT|%d|%d|%d|%d|0|6' % (x0, sy + 1, x0 + 48, sy + 21),
                'GROUND|%d|%g|%d|%g|4|0' % (x0, sy - 1, x0 + 24, sy + 1),
                'GROUND|%d|%d|%d|%d|4|0' % (x0 + 23, sy, x0 + 25, sy + 24),
                'GROUND|%d|%d|%d|%d|7|0' % (x0 + 46, sy, x0 + 48, sy + 24)]
    s.closed.add(frozenset(((b['col'], b['row']), (b['col'] + 1, b['row']))))   # the exhibit's closed edge stays closed
    north = next(m['index'] for m in s.maps if (m['col'], m['row']) == (OX, row + OY))
    s.post_sign(a, 12, 2.2, 'SEAM NORTH-SOUTH', 'map %d openS=1 / map %d openN=1' % (north, a['index']), olive, 2.2)
    s.zone(a, 0, 0, 24, 3, 'SEAM N-S / map %d south edge = map %d north' % (north, a['index']))
    s.post_sign(a, 21.2, 12, 'SEAM EAST-WEST', 'map %d openE=1 / map %d openW=1' % (a['index'], b['index']), olive, 2.0)
    s.zone(a, 20, 9, 24, 15, 'SEAM E-W / map %d east edge' % a['index'])
    s.zone(b, 0, 9, 4, 15, 'SEAM E-W / map %d west edge' % b['index'])
    s.post_sign(b, 20.5, 12, 'CLOSED EDGE', 'openE=0: no neighbour, no way on', olive, 2.0)
    s.zone(b, 19, 9, 24, 15, 'CLOSED EDGE / openE=0 stops you here')
    for m in (a, b):
        s.index.append({'map': m['index'], 'section': 'SEAMS', 'x': 12, 'y': 12, 'title': m['name'].upper(), 'name': 'map seams'})


def hillside(s, slot, catalogue, m):
    """Building on a slope (STRUCT footing=, Footing.h; flooring trim= and drape=): a house on
    a foundation on the low side, raised 0.3 m on brick with a stone edge, steps from its door,
    stairs inside to a gallery (step tops, step fronts, side rails, balcony floor, edge and
    railing in their own materials) and a rug; a stilted deck; steps up the slope in terraces;
    a level patio with a brick edge and a path down to it that follows the ground. The house's
    planks run turned a quarter (turn=90)."""
    i, ox, oy = m['index'], 24 * m['col'], 24 * m['row']
    olive = 0x8aa040
    # The hill: 3 m to the north, 0 to the south, a slope between; the flats' blends end at
    # the map's edges, so no neighbour's ground moves.
    s.world += ['# Hillside (map %d): a hill falling 3 m from north to south, in level strips that blend into one slope.' % i]
    for k in range(9):
        y = 3 + 2 * k
        s.world.append('TERRAIN_FLAT|%d|%d|%d|%d|%g|2' % (ox + 3, oy + y, ox + 21, oy + y + 2, round(3 - k * 3 / 8, 3)))
    s.world.append('GROUND|%d|%d|%d|%d|1|1' % (ox + 2, oy + 2, ox + 22, oy + 22))
    s.zone(m, 0, 0, 24, 2, '', 'HILLSIDE')
    m['spawn'] = (12, 22.5, -HALF)
    # The house, x 3-11, y 7-14: walls, a door on its low (south) side.
    m['walls'] |= {(x, y) for x in range(3, 11) for y in range(7, 14) if x in (3, 10) or y in (7, 13)}
    m['walls'] -= {(6, 13), (7, 13)}
    s.rec(m, 'STRUCT', i, 3, 7, 11, 14, 0, .1, 0, 51,
          'footing=foundation|snap=high|raise=0.3|base=31|cap=33|capwidth=0.12|turn=90')  # planks turned a quarter (turn=, the Builder's R)
    s.rec(m, 'DOOR', i, 6, 8, 13.5, 0, 0, 0, 1, 0, -1, '', '', '', 1, '', '', '', '', '', '', 0)
    # Inside: stairs up the west wall to a gallery along the north wall, a rug by the door.
    s.rec(m, 'STAIR', i, 4, 9, 5, 12.9, 0, 2.6, 13, 1, 0, 0, .12, 1, 'tread=51|riser=31|stringer=19')
    m['layers'].append(('Gallery', 2.6, .25, {(x, y) for x in range(4, 10) for y in range(8, 9)} | {(4, y) for y in range(8, 9)},
                        'deck=51', 'edge=31', 'railing=19'))
    s.rec(m, 'STRUCT', i, 6, 10, 9, 12.5, 0, .02, 0, 23, 'trim=12|trimwidth=0.15')
    s.rec(m, 'LIGHT', i, 7, 10.5, 2.4, 0, 0, 1.2, 9)
    s.zone(m, 3, 7, 11, 14, 'FOOTING foundation / raise 0.3, brick, stone edge')
    # A stilted deck east of it, its floor 1.6 m over the highest ground under it: walk under it.
    s.rec(m, 'STRUCT', i, 12.5, 9, 17.5, 13, 0, .12, 0, 51, 'footing=stilts|snap=high|raise=1.6|base=32')
    s.zone(m, 12.5, 9, 17.5, 13, 'FOOTING stilts / walk under it')
    # Steps up the slope in terraces, x 21-23, from the patio level to the top.
    s.rec(m, 'STRUCT', i, 19, 3.5, 21, 20.5, 0, .1, 0, 33, 'footing=stepped|terrace=2.5|base=33')
    s.zone(m, 19, 3.5, 21, 20.5, 'FOOTING stepped / terraces up the slope')
    # A level patio at the bottom with a brick edge, and a path up to the deck that follows the ground.
    s.rec(m, 'STRUCT', i, 3, 16.5, 11, 20.5, 0, .15, 0, 50, 'footing=pad|cap=31|capwidth=0.2')
    s.rec(m, 'STRUCT', i, 11.5, 13.2, 13, 19.5, 0, .04, 0, 31, 'drape=1|trim=33|trimwidth=0.2')
    s.zone(m, 3, 14.5, 13, 20.5, 'FOOTING pad + drape / patio and path')
    s.post_sign(m, 13.5, 19.6, 'FOOTINGS', 'foundation, stilts, steps, pad', olive, 1.6)
    s.index.append({'map': i, 'section': 'OUTDOORS', 'x': 7, 'y': 10.5, 'title': 'HILLSIDE', 'name': 'footings, finishes, flooring'})
    return m


GALLERY_ORDER = (('walls', ('bld_wall',)), ('pillars and beams', ('bld_pillar', 'bld_beam')),
                 ('stairs and ramps', ('bld_stairs', 'bld_ramp')), ('doors and windows', ('bld_door', 'bld_gate', 'bld_window')),
                 ('decks and rails', ('bld_catwalk', 'bld_railing', 'bld_scaffold', 'bld_ladder', 'bld_metal_fence', 'bld_barricade')),
                 ('pipes and tunnels', ('bld_pipe', 'bld_culvert', 'bld_service', 'bld_cable')),
                 ('tanks and machines', ('bld_tank', 'bld_cage', 'bld_switch', 'bld_air', 'bld_vent')),
                 ('lamps', ('bld_lamp', 'bld_ceiling', 'mine_lantern')), ('rubble', ('bld_brick', 'bld_gravel', 'mine_gravel')),
                 ('mine stores', ('mine_',)), ('cave rock', ('cave_rock',)), ('cave gems', ('cave_gem',)))


def parts_gallery(s, slot, catalogue, yards, names=None, version='1.5.3', tabs='Building, Mine and Caves tabs'):
    """PARTS GALLERY: the parts imported for 1.5.3 set out on two levelled gravel yards, north and
    south, each part at its own size (the biggest brought down to 2.9 m across, 3.4 m tall), shelf
    by shelf: walls, pillars and beams, stairs, doors and windows, decks and rails, pipes and
    tunnels, tanks and machines, lamps, rubble, the mine's stores, cave rock and gems. Every part
    has a zone with its slot and name; the Campaign Builder lists them under Building, Mine and
    Caves."""
    for m in yards:
        ox, oy = 24 * m['col'], 24 * m['row']
        s.world += ['# Parts Gallery (map %d): a level gravel yard for the %s parts.' % (m['index'], version)]
        s.world.append('TERRAIN_FLAT|%d|%d|%d|%d|0|2' % (ox + 2, oy + 1, ox + 22, oy + 23))
        s.world.append('GROUND|%d|%d|%d|%d|6|1' % (ox + 1, oy + 1, ox + 23, oy + 23))
    s.zone(yards[0], 0, 0, 24, 1.5, '', 'PARTS GALLERY')
    names = [n for n in catalogue if in_gallery(n)] if names is None else [n for n in catalogue if n in names]
    yaw_of = {n: y0 for _, n, *_, y0 in models()}

    def group(n):
        return next((k for k, (_, heads) in enumerate(GALLERY_ORDER) if n.startswith(heads)), len(GALLERY_ORDER))
    names.sort(key=lambda n: (group(n), n))
    yard, x, y, row_d = 0, 1.6, 3.2, 0.0
    for n in names:
        w, d, h = catalogue[n]
        k = min(1.0, 2.9 / max(w, d, .01), 3.4 / max(h, .01))
        sw, sd, sh = w * k, d * k, h * k
        yaw = yaw_of.get(n, PI)
        fw, fd = (sd, sw) if yaw in (HALF, -HALF) else (sw, sd)
        if x + fw > 22.6:                                                    # the next shelf
            x, y, row_d = 1.6, y + row_d + 1.1, 0.0
        if y + fd > 22.4:                                                    # the next yard
            yard, x, y, row_d = yard + 1, 1.6, 1.6, 0.0
            if yard == len(yards): raise SystemExit('the Parts Gallery overflows its yards')
        m = yards[yard]
        cx, cy = x + fw / 2, y + fd / 2
        solid = int(sh > .3 and not n.startswith(('bld_lamp', 'bld_ceiling', 'bld_brick_rubble')))
        s.rec(m, 'FIXTURE', m['index'], slot[n], cx, cy, 0, sw, sd, sh, yaw, solid)
        s.zone(m, x - .2, y - .2, x + fw + .2, y + fd + .2, ('#%d %s' % (slot[n], n))[:40])
        x, row_d = x + fw + .7, max(row_d, fd)
    s.post_sign(yards[0], 12, 2.2, 'PARTS GALLERY', tabs, 0xc8a050, 2.0)
    for m in yards:
        s.index.append({'map': m['index'], 'section': 'OUTDOORS', 'x': 12, 'y': 12, 'title': 'PARTS GALLERY',
                        'name': '%d parts from the packs' % len(names)})


def underground(s, slot, catalogue, mouth, works, south, pool):
    """THE MINE: a hill east of the Parts Gallery with a cave mouth in its west face (CAVE records,
    src/world/CaveField.h). The mouth slopes down into a timbered drift with rails and an ore cart,
    lit by lanterns, to a cavern of crystals, then a passage south to a second cavern with a pool in
    a basin. Everything down there stands on the cave floor (cave=1); under the rock it is dark but
    for the lamps. Four forest cells: the mouth's (cleared), the works', the passage's and the pool's;
    the trees on the hill over them stay where they grew."""
    ox, oy = 24 * mouth['col'], 24 * mouth['row']
    s.world += ['# The Mine (maps %d, %d, %d, %d): a hill, a cave mouth, a drift, two caverns and a pool, carved with CAVE records.'
                % (mouth['index'], works['index'], south['index'], pool['index'])]
    # The hill over the workings: a plateau at 4 m, its blends kept inside the four cells.
    s.world.append('TERRAIN_FLAT|%d|%d|%d|%d|4|5' % (ox + 10, oy + 8, ox + 42, oy + 38))
    def cave(op, a, b, r, rough='', strength=''):
        tail = [str(rough)] if rough != '' or strength != '' else []
        if strength != '': tail.append(str(strength))
        s.world.append('|'.join(['CAVE', op] + [f(v) for v in (*a, *b, r)] + tail))
    y = oy + 14
    cave('carve', (ox + 4, y, 1.6), (ox + 14, y, -2.6), 2.0)                        # the mouth, down from the hillside
    cave('carve', (ox + 14, y, -2.6), (ox + 28, y, -2.6), 1.8, .25)                 # the drift, east
    for x in range(16, 29, 3):
        cave('flatten', (ox + x, y, -3.7), (ox + x, y, -3.7), 2.2)                  # its floor level for the rails
    cave('carve', (ox + 34, y, -1.6), (ox + 34, y, -1.6), 3.6)                      # the crystal cavern
    cave('carve', (ox + 30, y - 1, -2.4), (ox + 30.5, y, -2.4), 2.0)                # where the drift opens into it
    cave('flatten', (ox + 34, y, -3.7), (ox + 34, y, -3.7), 4.0)
    cave('move', (ox + 37.5, y + 2, -2.2), (ox + 38.5, y + 2.5, -2.2), 2.0)          # its east wall pushed out
    cave('carve', (ox + 34, y + 2, -2.6), (ox + 34, y + 18, -2.6), 1.7, .4)         # the passage south
    cave('carve', (ox + 34, y + 22, -1.8), (ox + 34, y + 22, -1.8), 3.4)            # the pool cavern
    cave('carve', (ox + 35, y + 23, -4.6), (ox + 35, y + 23, -4.6), 1.6, .1)        # its basin
    cave('smooth', (ox + 34, y + 22, -2.6), (ox + 34, y + 22, -2.6), 3.0, .35, .5)
    mouth['name'], works['name'] = 'Mine Mouth', 'Mine Works'

    def fix(m, name, x, y, k=1.0, yaw=0.0, solid=1, size=None):
        w, d, h = size or catalogue[name]
        s.rec(m, 'FIXTURE', m['index'], slot[name], x, y, 0, w * k, d * k, h * k, yaw, solid)
        m['records'][-1] += '|cave=1'

    def lamp(m, x, y, z=1.1, kelvin=2200, rng=7.0):
        fix(m, 'mine_lantern', x, y, solid=0)
        s.rec(m, 'LIGHT', m['index'], x, y, z, 0, 0, 1.3, rng, kelvin)
        m['records'][-1] += '|cave=1'
    s.format2 = True
    # ---- The mouth's map: the hill's foot, the mouth, the first timber sets and rails.
    i = mouth['index']
    s.zone(mouth, 0, 9, 24, 19, 'THE MINE / a cave mouth (CAVE records)', 'THE MINE')
    s.post_sign(mouth, 4.5, 10.6, 'THE MINE', 'CAVE records: walk in', 0xc8a050, 1.6)
    for x in (16, 19, 22):
        fix(mouth, 'mine_timber_set', x, 14, yaw=HALF, solid=0, size=(2.7, .27, 2.7))
    fix(mouth, 'mine_rail_straight', 18.5, 14.6, yaw=HALF, solid=0)
    lamp(mouth, 15.2, 12.9)
    fix(mouth, 'mine_crate', 20.5, 15.2, .7, .3)
    s.index.append({'map': i, 'section': 'OUTDOORS', 'x': 8, 'y': 14, 'title': 'THE MINE', 'name': 'cave mouth, CAVE records'})
    # ---- The works: the drift's end, the ore cart on its rails, the crystal cavern.
    i = works['index']
    s.zone(works, 0, 9, 24, 19, 'MINE WORKS / drift, cart, crystals', '', -9, 1)
    for x in (1.0, 4.0):
        fix(works, 'mine_timber_set', x, 14, yaw=HALF, solid=0, size=(2.7, .27, 2.7))
    fix(works, 'mine_rail_straight', 2.6, 14.6, yaw=HALF, solid=0)
    fix(works, 'mine_ore_cart', 3.2, 14.6, .9, 0)
    lamp(works, 5.6, 12.8)
    fix(works, 'mine_barrel', 6.4, 14.9, .8)
    fix(works, 'mine_shelving', 8.2, 11.8, .8, .6)
    fix(works, 'cave_gem_pile_blue', 12.4, 16.0, .8, .5, 0)
    fix(works, 'res_crystal_m', 12.6, 12.0, 1.0, .4)
    fix(works, 'res_crystal_s', 11.6, 11.4, 1.0, 1.9)
    fix(works, 'res_crystal_s', 8.0, 16.4, .9, -.7)
    fix(works, 'cave_crystal_bed_blue', 10.8, 16.6, 1.0, 2.2, 0)
    fix(works, 'cave_stalagmite', 12.8, 15.8, size=(1.0, 1.1, 2.0))
    fix(works, 'cave_rock_lump', 7.2, 15.0, .8, 1.1)
    lamp(works, 10.0, 12.2, kelvin=2600, rng=9.0)
    s.rec(works, 'AMBIENT', i, 'water_drip', 10, 14, -2.5, .7, 10, '', '', '', '', '')
    s.index.append({'map': i, 'section': 'OUTDOORS', 'x': 10, 'y': 14, 'title': 'MINE WORKS', 'name': 'cart on rails, crystals'})
    # ---- The pool cavern, at the end of the passage south.
    i = pool['index']
    s.zone(pool, 5, 0, 15, 16, 'THE POOL / a cave pool (WATER)', '', -9, 1)
    s.rec(pool, 'WATER', i, 9.6, 11.6, 12.4, 14.4, -5.6, -4.0, .35)
    lamp(pool, 7.6, 11.2, kelvin=2400)
    fix(pool, 'res_crystal_s', 12.2, 10.2, 1.0, .9)
    fix(pool, 'cave_gem_pile_red', 8.2, 10.6, .7, 0, 0)
    fix(pool, 'cave_rock_boulder_b', 7.6, 13.8, .8, 1.4)
    fix(pool, 'mine_petrol_can', 8.4, 12.6, 1.0, .6)
    s.rec(pool, 'AMBIENT', i, 'water_drip', 10.5, 12.5, -3.5, .8, 9, '', '', '', '', '')
    s.index.append({'map': i, 'section': 'OUTDOORS', 'x': 10, 'y': 12, 'title': 'THE POOL', 'name': 'a pool in a cave'})


TREES = [('pine_a', 8, 1.15, 1.75), ('pine_b', 8, 1.15, 1.75), ('aspen_a', 2, 1.0, 1.45), ('oak_a', 1, .9, 1.2),
         ('dead_tree_a', 1, .9, 1.3), ('dead_tree_b', 1, .9, 1.3)]
UNDER = [('fern_a', 6), ('fern_big', 5), ('bush_a', 2), ('bush_b', 2), ('bush_c', 2), ('grass_a', 1), ('tall_grass_l', 1),
         ('rock_mossy', 2), ('mushrooms', 1), ('stump', 1)]
WALL, STAIN, DARK = 41, 8, 8     # board-formed concrete, dark streaks, ribbon windows
CAST, DAMP = 42, 43              # cast concrete (canopies, columns), weathered concrete up the damp foot of the wall
IVY = ('ivy_wall_a', 'ivy_wall_b', 'ivy_strand', 'ivy_strand')
FACING = {'N': 0, 'S': 2, 'W': 1, 'E': 3}           # PRIM facing away from the building on that side
IVY_YAW = {'N': 0, 'S': PI, 'W': -HALF, 'E': HALF}  # ivy leaves turned out from the wall
FLOORS = (4.4, 8.0, 11.6)        # the outer wall's floor ledges; a ribbon window under each


def building(s, slot, catalogue):
    """Every indoor map is one building: the edges that face outside are walled (with the
    doors in s.doors), the outdoor maps around it carry its outer wall as STRUCT boxes, and
    every free cell in a ring around it all is forest. The front door faces the spawn."""
    cells = {(m['col'], m['row']): m for m in s.maps}
    inside = {c for c, m in cells.items() if not m['outdoor']}
    cols = [c for c, _ in cells]; rows = [r for _, r in cells]
    welcome = s.maps[0]
    olive, blue = 0x8aa040, ACCENT['WELCOME']

    # The forest: every free cell in the bounding box, grown by one cell all round. The cell
    # east of the Grove becomes the Hillside (building on a slope) once the forest is grown:
    # grown as forest first, so every map keeps its number and every other tree its place.
    forest = []
    hill_cell = (OX + 3, 1 + len(SECTIONS) + 1 + OY)
    for r in range(min(rows) - 1, max(rows) + 2):
        for c in range(min(cols) - 1, max(cols) + 2):
            if (c, r) in cells or (c, r) in getattr(s, 'reserved', ()): continue
            entrance = (c, r) == (welcome['col'], welcome['row'] - 1)
            m = s.outdoor_map('Entrance' if entrance else 'Forest', c, r, shift=False)
            cells[(c, r)] = m
            forest.append(m)
            if entrance: s.start = m['index']

    # Walls on every indoor edge that faces outside, except the doors.
    for (c, r) in inside:
        m = cells[(c, r)]
        for side, (dx, dy) in SIDES.items():
            if (c + dx, r + dy) in inside: continue
            gaps = s.doors.get((m['index'], side), [])
            for t in range(24):
                if any(a <= t + .5 <= b for a, b in gaps): continue
                m['walls'].add({'N': (t, 0), 'S': (t, 23), 'W': (0, t), 'E': (23, t)}[side])

    rng = __import__('random').Random(2026)
    for m in [x for x in s.maps if x['outdoor']]:
        c, r = m['col'], m['row']
        wx, wy = 24 * c, 24 * r
        is_forest = m in forest
        keep_clear = []                          # (x1, y1, x2, y2): no trees here
        sides = [side for side, (dx, dy) in SIDES.items() if (c + dx, r + dy) in inside]

        def box(side, a, b, d0, d1, z0, z1, mat):
            """A box d0-d1 metres out from the building along this map's edge, a-b along it."""
            a, b = max(0, a), min(24, b)
            if b - a < .01: return
            if z0 == 0: z0 = -1.2                                              # under the lowered ground at doors
            if side == 'N': s.astruct(m, a, d0, b, d1, z0, z1, mat)
            elif side == 'S': s.astruct(m, a, 24 - d1, b, 24 - d0, z0, z1, mat)
            elif side == 'W': s.astruct(m, d0, a, d1, b, z0, z1, mat)
            else: s.astruct(m, 24 - d1, a, 24 - d0, b, z0, z1, mat)

        def strip(side, d0, d1):
            """The world-metre box d0-d1 out from this map's edge on that side."""
            return {'N': (wx, wy + d0, wx + 24, wy + d1), 'S': (wx, wy + 24 - d1, wx + 24, wy + 24 - d0),
                    'W': (wx + d0, wy, wx + d1, wy + 24), 'E': (wx + 24 - d1, wy, wx + 24 - d0, wy + 24)}[side]

        for side in sides:
            dx, dy = SIDES[side]
            gaps = s.doors.get((cells[(c + dx, r + dy)]['index'], OPPOSITE[side]), [])
            solid, at = [], 0
            for a, b in sorted(gaps):
                solid.append((at, a)); at = b
            solid.append((at, 24))
            def at(t, d):
                """Map metres t along this edge, d out from the building."""
                return {'N': (t, d), 'S': (t, 24 - d), 'W': (d, t), 'E': (24 - d, t)}[side]

            def prim(kind, t, d, z, w, dd, h, material):
                """A PRIM at absolute height z, facing out from the wall (raised like a ledge plant)."""
                x, y = at(t, d)
                s.raised.append((m, wx + x, wy + y, z, ['PRIM', m['index'], kind, x, y, None, w, dd, h, FACING[side], material]))

            def ivy(t, z, face=.3):
                """An ivy patch or strand flush on a face this far out, hanging with its top at z (absolute)."""
                name = rng.choice(IVY); k = rng.uniform(.8, 1.3); w, dd, h = catalogue[name]
                x, y = at(t, face + dd * k / 2)
                s.raised.append((m, wx + x, wy + y, z - h * k, ['FIXTURE', m['index'], slot[name], x, y, None,
                                                                w * k, dd * k, h * k, IVY_YAW[side], 0]))

            # The outer wall: a basalt plinth, piers every four metres, glazed bays with brass frames (a few of
            # them lit: somebody is still working), and a verdigris coping on top.
            k = house(s, m, 'render', 'basalt', 'bronze', 'verdigris', 'glazing', 'lamp')
            piers = [t for t in range(0, 25, 4) if not any(ga - 1.4 < t < gb + 1.4 for ga, gb in gaps)]
            for a, b in solid:
                box(side, a, b, 0, .3, 0, FACADE, k['render'])
                box(side, a, b, 0, .5, 0, 1.0, k['basalt'])
                box(side, a, b, .3, .54, 1.0, 1.08, k['bronze'])
            for t in piers:
                box(side, t - .3, t + .3, .0, .72, 0, FACADE + 1.2, k['basalt'])
                box(side, t - .38, t + .38, 0, .8, FACADE + 1.2, FACADE + 1.36, k['verdigris'])
            for t in range(0, 24, 4):
                if any(t < gb + 1.4 and t + 4 > ga - 1.4 for ga, gb in gaps): continue
                for n, (z0, z1) in enumerate([(1.08, 3.5)] + [(z - 2.7, z - .5) for z in FLOORS[1:] + (FACADE,)]):
                    glass = k['lamp'] if rng.random() < (.12 if n == 0 else .17) else k['glazing']
                    box(side, t + .55, t + 3.45, .3, .34, z0, z1, glass)
                    for u in (.55, 1.5, 2.45, 3.4):
                        box(side, t + u, t + u + .05, .3, .42, z0, z1, k['bronze'])
                    box(side, t + .5, t + 3.5, .3, .44, z1, z1 + .09, k['bronze'])
                    box(side, t + .5, t + 3.5, .3, .5, z0 - .1, z0, k['basalt'])
            for a, b in gaps:
                box(side, a, b, 0, .3, 4.4, FACADE, k['render'])              # over the door
                box(side, a, b, .3, .34, 4.62, 6.0, k['lamp'])                 # a lit transom under the name
                for u in range(0, int((b - a) / .8) + 1):
                    box(side, a + u * .8, a + u * .8 + .05, .3, .42, 4.62, 6.0, k['bronze'])
                box(side, a, b, .3, .34, 8.4, FACADE - .6, k['glazing'])      # and a tall window over that
                for p0 in (a - 1.1, b + .3):                                   # the portal: two basalt jambs...
                    box(side, p0, p0 + .8, 0, 1.25, 0, 9.4, k['basalt'])
                    box(side, p0 + (.72 if p0 < a else 0), p0 + (.8 if p0 < a else .08), 1.25, 1.31, 0, 8.4, k['bronze'])
                box(side, a - 1.1, b + 1.1, 0, 1.25, 8.4, 9.4, k['basalt'])    # ...and a lintel across them
                box(side, a - 1.1, b + 1.1, 1.25, 1.31, 8.4, 8.5, k['bronze'])
                box(side, a - 1.2, b + 1.2, 0, 4.0, 4.1, 4.4, k['verdigris'])  # the canopy, copper gone green
                box(side, a - 1.25, b + 1.25, 3.96, 4.06, 4.0, 4.46, k['bronze'])
                for t in (a - .8, b + .8):
                    prim('octagon', t, 3.4, -1.2, .46, .46, 5.3, k['bronze'])
                    box(side, t - .4, t + .4, 3.0, 3.8, -1.2, .5, k['basalt'])
                box(side, a, b, -.4, .4, -1.2, .01, k['basalt'])               # a sill across the seam, so the
                box(side, a, a + .1, -.4, .4, 0, 4.4, k['bronze'])              # doorway is one primitive from
                box(side, b - .1, b, -.4, .4, 0, 4.4, k['bronze'])              # room to landing, without a rip
                box(side, a, b, -.4, .4, 4.3, 4.4, k['bronze'])
                box(side, a - .6, b + .6, 0, 2.2, -1.2, 0, k['basalt'])        # a landing level with the floor
                box(side, a - .6, b + .6, 2.2, 2.8, -1.2, -.17, k['basalt'])   # two steps down: the player only
                box(side, a - .6, b + .6, 2.8, 3.4, -1.2, -.34, k['basalt'])   # walks up .215 m without a jump
                a1, b1, d1 = max(0, a - 2), min(24, b + 2), 5
                s.thresholds.append('TERRAIN_FLAT|%g|%g|%g|%g|-1|4' % {
                    'N': (wx + a1, wy, wx + b1, wy + d1), 'S': (wx + a1, wy + 24 - d1, wx + b1, wy + 24),
                    'W': (wx, wy + a1, wx + d1, wy + b1), 'E': (wx + 24 - d1, wy + a1, wx + 24, wy + b1)}[side])
            def overgrow(base, depth, count, hang, face=.3):
                """The building going back to the forest: ivy hanging down the wall from a ledge
                (its underside at hang), and a little grass rooted on top of it."""
                for _ in range(count):
                    ivy(rng.uniform(1.4, 22.6), hang, face)
                for _ in range(rng.randint(0, 2)):
                    t, name = rng.uniform(.6, 23.4), rng.choice(('grass_a', 'grass_b', 'grass_l'))
                    x, y = at(t, depth)
                    k = rng.uniform(.7, 1.2); w, d, h = catalogue[name]
                    s.raised.append((m, wx + x, wy + y, base, ['FIXTURE', m['index'], slot[name], x, y, None,
                                                               w * k, d * k, h * k, rng.uniform(-PI, PI), 0]))
            for z in FLOORS:
                box(side, 0, 24, 0, .62, z - .3, z, k['render'])               # a floor ledge, brass on its nose
                box(side, 0, 24, .62, .67, z - .08, z, k['bronze'])
                overgrow(z, .45, rng.randint(0, 2), z - .3)
            box(side, 0, 24, 0, .45, FACADE, FACADE + 1.0, k['render'])        # the parapet
            box(side, 0, 24, 0, .58, FACADE + 1.0, FACADE + 1.16, k['verdigris'])
            overgrow(FACADE + 1.16, .25, rng.randint(0, 2), FACADE + 1.1, .58)
            for _ in range(rng.randint(0, 1)):                                 # one climber, no more
                t = rng.uniform(1.4, 22.6)
                if any(ga - 2.5 < t < gb + 2.5 for ga, gb in gaps): continue
                base = 0
                for _ in range(rng.randint(2, 3)):
                    name = rng.choice(('ivy_wall_a', 'ivy_wall_b')); n = rng.uniform(.9, 1.3); w, dd, h = catalogue[name]
                    x, y = at(t + rng.uniform(-.3, .3), .74 + dd * n / 2)
                    s.rec(m, 'FIXTURE', m['index'], slot[name], x, y, base, w * n, dd * n, h * n, IVY_YAW[side], 0)
                    base += h * n * .85
            if is_forest:
                t = rng.uniform(0, 1.2)
                while t < 23.4:                                                # ferns crowd the foot of the wall
                    if not any(ga - 1 < t < gb + 1 for ga, gb in gaps):
                        d = rng.uniform(.9, 2.1); name = rng.choice(('fern_big', 'fern_a', 'fern_a', 'fern_big'))
                        x, y = {'N': (t, d), 'S': (t, 24 - d), 'W': (d, t), 'E': (24 - d, t)}[side]
                        k = rng.uniform(.9, 1.4); w, dd, h = catalogue[name]
                        s.rec(m, 'FIXTURE', m['index'], slot[name], x, y, 0, w * k, dd * k, h * k, rng.uniform(-PI, PI), 0)
                    t += rng.uniform(1.1, 2.0)
                x1, y1, x2, y2 = strip(side, 0, 9)
                s.world.append('TERRAIN_FLAT|%g|%g|%g|%g|-1|10' % (x1, y1, x2, y2))   # walks at -.5, below the floor
                s.world.append('GROUND|%g|%g|%g|%g|6|1' % strip(side, 2.2, 5.8))
                keep_clear.append(strip(side, 0, 8))
                fx1, fy1, fx2, fy2 = strip(side, 0, 3)
                s.zone(m, fx1 - wx, fy1 - wy, fx2 - wx, fy2 - wy, "FACADE / STRUCT boxes on the forest's map")

        # Outside corners of the building: a stair tower standing above the roof, with the
        # site's emblem high on its face, the path bending round it.
        for (cx, cy), (dx, dy) in (((0, 0), (-1, -1)), ((24, 0), (1, -1)), ((0, 24), (-1, 1)), ((24, 24), (1, 1))):
            if (c + dx, r + dy) in inside and (c + dx, r) not in inside and (c, r + dy) not in inside:
                tx1, tx2 = (0, 6) if cx == 0 else (18, 24)
                ty1, ty2 = (0, 6) if cy == 0 else (18, 24)
                sx, sy = (1, 1) if cx == 0 else (-1, 1)
                sy = 1 if cy == 0 else -1
                fx, fy = (tx2 if sx > 0 else tx1), (ty2 if sy > 0 else ty1)
                k = house(s, m, 'render', 'basalt', 'bronze', 'verdigris', 'lamp')
                s.astruct(m, tx1, ty1, tx2, ty2, -1.2, TOWER, k['render'])
                s.astruct(m, tx1 - .08, ty1 - .08, tx2 + .08, ty2 + .08, -1.2, 1.1, k['basalt'])
                for ex in (tx1, tx2):
                    for ey in (ty1, ty2):
                        s.astruct(m, ex - .35, ey - .35, ex + .35, ey + .35, -1.2, TOWER + .3, k['basalt'])
                for z in (8.0, 14.0, 20.0):
                    s.astruct(m, tx1 - .1, ty1 - .1, tx2 + .1, ty2 + .1, z, z + .14, k['bronze'])
                s.astruct(m, tx1 - .45, ty1 - .45, tx2 + .45, ty2 + .45, TOWER, TOWER + .35, k['verdigris'])
                s.raised.append((m, wx + (tx1 + tx2) / 2, wy + (ty1 + ty2) / 2, TOWER + .35,
                                 ['PRIM', m['index'], 'pyramid', (tx1 + tx2) / 2, (ty1 + ty2) / 2, None, 6.4, 6.4, 3.4, 0, k['verdigris']]))
                mx, my = (ty1 + ty2) / 2, (tx1 + tx2) / 2        # a lit stair slit up each open face
                s.astruct(m, min(fx, fx + .04 * sx), mx - .45, max(fx, fx + .04 * sx), mx + .45, 2.5, TOWER - 7, k['lamp'])
                s.astruct(m, my - .45, min(fy, fy + .04 * sy), my + .45, max(fy, fy + .04 * sy), 2.5, TOWER - 7, k['lamp'])
                s.sign(m, (tx1 + tx2) / 2, fy + .05 * sy, TOWER - 3.6, 5.2, 1.7, 'SITE-01', 'STARTER MAP FACILITY', 0xb8c0bc,
                       0 if sy > 0 else PI)
                if is_forest:
                    sq = lambda d: (wx + (0 if cx == 0 else 24 - d), wy + (0 if cy == 0 else 24 - d),
                                    wx + (d if cx == 0 else 24), wy + (d if cy == 0 else 24))
                    s.world.append('TERRAIN_FLAT|%g|%g|%g|%g|-1|10' % sq(14))
                    s.world.append('GROUND|%g|%g|%g|%g|6|1' % sq(10))
                    keep_clear.append(sq(13))

        # A bridge where the forest runs between two wings, as high as the second floor.
        if is_forest and {'N', 'S'} <= set(sides) or is_forest and {'W', 'E'} <= set(sides):
            along_y = {'N', 'S'} <= set(sides)
            def span(a, b, z0, z1, mat):
                if along_y: s.astruct(m, a, 0, b, 24, z0, z1, mat)
                else: s.astruct(m, 0, a, 24, b, z0, z1, mat)
            k = house(s, m, 'render', 'basalt', 'bronze', 'glazing', 'lamp')
            span(9.5, 14.5, 7.6, 10.6, k['render'])
            span(9.4, 14.6, 7.5, 7.75, k['basalt'])
            span(9.4, 14.6, 10.6, 10.8, k['basalt'])
            span(9.47, 9.5, 8.3, 9.9, k['lamp'])
            span(14.5, 14.53, 8.3, 9.9, k['glazing'])
            span(9.4, 9.47, 9.9, 9.98, k['bronze'])
            span(14.53, 14.6, 9.9, 9.98, k['bronze'])
            s.zone(m, *((9.5, 0, 14.5, 24) if along_y else (0, 9.5, 24, 14.5)), 'BRIDGE / one STRUCT 24 m long, 7.6 m up')

        if not is_forest: continue
        # Forest floor: litter everywhere, a patch of something greener.
        s.world.insert(0, 'GROUND|%d|%d|%d|%d|5|2' % (wx, wy, wx + 24, wy + 24))
        px, py, pw = rng.uniform(2, 14), rng.uniform(2, 14), rng.uniform(5, 9)
        s.world.insert(1, 'GROUND|%g|%g|%g|%g|%d|4' % (wx + px, wy + py, wx + px + pw, wy + py + pw, rng.choice((1, 3, 2, 8))))
        if m['name'] == 'Entrance':
            m['spawn'] = (12, 7, HALF)
            s.world.append('GROUND|%d|%d|%d|%d|6|1' % (wx + 10, wy + 4, wx + 14, wy + 24))
            s.world.append('TERRAIN_FLAT|%d|%d|%d|%d|-1|8' % (wx + 6, wy + 2, wx + 18, wy + 24))
            keep_clear.append((wx + 5, wy + 1, wx + 19, wy + 24))
            s.zone(m, 0, 0, 24, 24, 'ENTRANCE / the front door is ahead', 'STARTER MAP')
            s.sign(m, 12, 22.62, 7.2, 8.0, 1.5, 'STARTER MAP', 'every part of a custom map, inside', 0xb8c0bc)
            s.post_sign(m, 16.2, 7.0, 'OUTSIDE', 'FIXTURE trees, STRUCT walls', olive, 1.8)
            s.index.append({'map': m['index'], 'section': 'FOREST', 'x': 12, 'y': 12, 'title': 'ENTRANCE', 'name': 'spawn, front door'})
        else:
            s.zone(m, 0, 0, 24, 24, 'FOREST / FIXTURE trees, GROUND 5 litter')

        def free(x, y, gap, placed):
            gx, gy = wx + x, wy + y
            if any(a <= gx <= b2 and b <= gy <= d for a, b, b2, d in keep_clear): return False
            return all((x - px) ** 2 + (y - py) ** 2 >= (gap + pg) ** 2 for px, py, pg in placed)

        def pick(table):
            total = sum(t[1] for t in table); k = rng.uniform(0, total)
            for t in table:
                k -= t[1]
                if k <= 0: return t
            return table[-1]

        placed = []
        for _ in range(140):                     # trees: trunks block, canopies do not
            if len(placed) >= 24: break
            x, y = rng.uniform(1.8, 22.2), rng.uniform(1.8, 22.2)
            if not free(x, y, 1.6, placed): continue
            name, _, lo, hi = pick(TREES)
            k = rng.uniform(lo, hi); w, d, h = catalogue[name]
            s.rec(m, 'FIXTURE', m['index'], slot[name], x, y, 0, w * k, d * k, h * k, rng.uniform(-PI, PI), 1, .1)
            placed.append((x, y, 1.6))
        for _ in range(120):                     # undergrowth: walk-through
            if len(placed) >= 24 + 30: break
            x, y = rng.uniform(.8, 23.2), rng.uniform(.8, 23.2)
            if not free(x, y, .6, placed): continue
            name, _ = pick(UNDER)
            k = rng.uniform(.8, 1.3); w, d, h = catalogue[name]
            s.rec(m, 'FIXTURE', m['index'], slot[name], x, y, 0, w * k, d * k, h * k, rng.uniform(-PI, PI), 0)
            placed.append((x, y, .6))
        for name in rng.sample(['rock_big', 'rock_mid', 'rock_small', 'log', 'fallen_pine', 'rock_mossy'], 2):
            x, y = rng.uniform(3, 21), rng.uniform(3, 21)
            if not free(x, y, 1.5, placed): continue
            w, d, h = catalogue[name]
            s.rec(m, 'FIXTURE', m['index'], slot[name], x, y, 0, w, d, h, rng.uniform(-PI, PI), 1, .8)
            placed.append((x, y, 1.5))

    # The Hillside: its forest cleared, the slope built on (hillside()).
    hill = cells.get(hill_cell)
    if hill is not None and hill in forest:
        hill['name'], hill['records'] = 'Hillside', []
        s.raised = [e for e in s.raised if e[0] is not hill]
        s.absolute = [e for e in s.absolute if e[0] is not hill]
        hillside(s, slot, catalogue, hill)
    # The Parts Gallery: south-west of the Hillside, on the forest's map there (every number stays).
    yards = [cells.get((OX + 2, 1 + len(SECTIONS) + 2 + OY + k)) for k in (0, 1)]
    if all(y is not None and y in forest for y in yards):
        for yard, name in zip(yards, ('Parts Gallery', 'Parts Gallery 2')):
            yard['name'], yard['records'] = name, []
            s.raised = [e for e in s.raised if e[0] is not yard]
            s.absolute = [e for e in s.absolute if e[0] is not yard]
        parts_gallery(s, slot, catalogue, yards)
    # The 1.5.6 parts (the ones the kits are built from, and the rest): two more yards east of the Kits
    # Gallery, on the forest's maps there (every number stays).
    yards = [cells.get((OX + 7 + k, 1 + len(SECTIONS) + 1 + OY)) for k in (0, 1)]
    if all(y is not None and y in forest for y in yards):
        for yard, name in zip(yards, ('Parts Gallery 3', 'Parts Gallery 4')):
            yard['name'], yard['records'] = name, []
            s.raised = [e for e in s.raised if e[0] is not yard]
            s.absolute = [e for e in s.absolute if e[0] is not yard]
        parts_gallery(s, slot, catalogue, yards, PARTS_156, '1.5.6', 'Furniture, Kitchen, Storage, Outdoor, Horror tabs')
        for m in yards:                          # level to the shelves' far ends (they reach 22.6 m)
            s.world.append('TERRAIN_FLAT|%d|%d|%d|%d|0|2' % (24 * m['col'] + 1, 24 * m['row'] + 1, 24 * m['col'] + 23, 24 * m['row'] + 23))
    # The Mine: under a hill east of the gallery, on the forest's maps there (every number stays).
    mine = [cells.get((OX + 3 + dc, 1 + len(SECTIONS) + 2 + OY + dr)) for dc, dr in ((0, 0), (1, 0), (0, 1), (1, 1))]
    if all(c is not None and c in forest for c in mine):
        mine[0]['records'] = []                                        # the mouth's map: its forest cleared
        s.raised = [e for e in s.raised if e[0] is not mine[0]]
        s.absolute = [e for e in s.absolute if e[0] is not mine[0]]
        underground(s, slot, catalogue, mine[0], mine[1], mine[2], mine[3])
    # The Kits Gallery: east of the Hillside past one more stand of forest, on the forest's maps there.
    # The fourth yard, the crawlspaces, is the forest map south of the second.
    yards = [cells.get((OX + 5 + k, 1 + len(SECTIONS) + 1 + OY)) for k in (0, 1, 2)] + [cells.get((OX + 6, 1 + len(SECTIONS) + 2 + OY))]
    if all(y is not None and y in forest for y in yards):
        for yard, name in zip(yards, ('Kits Gallery', 'Kits Gallery 2', 'Kits Gallery 3', 'Kits Gallery 4')):
            yard['name'], yard['records'] = name, []
            s.raised = [e for e in s.raised if e[0] is not yard]
            s.absolute = [e for e in s.absolute if e[0] is not yard]
        kits_gallery(s, slot, yards)


# Where each kit stands in the Kits Gallery: yard, middle x, y and its turn in quarters. The first yard
# holds the rooms, doors south; the second the corridors joined into one run, the building pieces and
# the outdoor kits.
KIT_SPOTS = {
    'kit_office': (0, 4.5, 4.5, 0), 'kit_ward': (0, 12, 4.5, 0), 'kit_lab': (0, 19.5, 4.5, 0),
    'kit_bathroom': (0, 4.5, 12, 0), 'kit_storage': (0, 12, 12, 0), 'kit_control_room': (0, 19.5, 12, 0),
    'kit_server_room': (0, 4.5, 19.5, 0), 'kit_kitchen': (0, 12, 19.5, 0), 'kit_lift_lobby': (0, 19.5, 19.5, 0),
    'kit_loading_dock': (1, 5.5, 4.5, 0), 'kit_stairwell': (1, 12.5, 4.5, 0), 'kit_ruin_corner': (1, 19.5, 4.5, 0),
    'kit_corridor': (1, 3.5, 12, 0), 'kit_corridor_cross': (1, 3.5, 16.5, 0), 'kit_corridor_tee': (1, 6.5, 16.5, 0),
    'kit_corridor_corner': (1, 9.5, 16.5, 1), 'kit_catwalk': (1, 17, 10.5, 0), 'kit_doorway': (1, 14.5, 14.5, 0),
    'kit_doorway_wide': (1, 19.5, 14.5, 0), 'kit_doorway_double': (1, 14.5, 17.5, 0), 'kit_campsite': (1, 19, 20, 0), 'kit_yard_fence': (1, 8, 22.4, 0),
    'kit_escalator': (2, 4, 7, 0), 'kit_airlock': (2, 10.5, 5.5, 0), 'kit_shower': (2, 15.5, 3.5, 0), 'kit_rebar': (2, 20, 4, 0),
    'kit_cracked_slab': (2, 17.5, 9.5, 0), 'kit_curtain_wall': (2, 6, 18, 0), 'kit_megafacade': (2, 17, 19, 0),
    'kit_fluorescent_bank': (2, 12, 14, 0), 'kit_heavy_door': (2, 6, 13, 0), 'kit_mesh_door': (2, 21.5, 14.5, 0), 'kit_ticket_gate': (2, 12, 21.5, 0),
    # The fourth yard: the crawlspace kits joined into one vent run (a fifth field is the height it is set at).
    'kit_vent_entry': (3, 6, 16.85, 0, 1.2), 'kit_vent_duct': (3, 6, 15.2, 0, 1.2), 'kit_vent_corner': (3, 6, 13.2, 0, 1.2),
    'kit_vent_grate': (3, 7.5, 13.2, 1, 1.2), 'kit_vent_drop': (3, 12.5, 13.2, 1, 0),
    'kit_crawl_tunnel': (3, 18.5, 5, 0), 'kit_crouch_pipe': (3, 18.5, 17, 0)}
# More of a kit in a yard, after its KIT_SPOTS place: yard, middle x, y, quarters, height.
KIT_MORE = [('kit_vent_duct', 3, 10, 13.2, 1, 1.2)]


def vent_run(s, slot, m):
    """The crawlspace yard's vent run (KIT_SPOTS yard 3): up the steps onto a deck 1.2 m high, through the Wall
    vent's grille, north along a Vent duct on legs, round the Vent corner, east over the yard on a Vent grate (a
    drum and a lamp under it to look down on), along a second duct and down the Vent drop to the ground. The
    duct's lid is 0.8 m over its floor all the way, so she crawls the whole run (the lab tube crawl-kits)."""
    s.struct(m, 3.5, 16.7, 8.5, 21, 0, 1.2, 15)                         # the deck the wall vent stands on
    s.rec(m, 'PRIM', m['index'], 'stairs', 6, 22.05, 0, 1.6, 0, 1.2, 2, 15)   # steps up its south side, rising north
    for x, y in ((6, 15.2), (6, 13.2), (10, 13.2)):                    # legs under the raised ducts
        s.struct(m, x - .04, y - .04, x + .04, y + .04, 0, 1.2, 8)
    s.rec(m, 'FIXTURE', m['index'], slot['drum'], 7.3, 12.9, 0, .749, .749, 1.08, .4, 1)
    s.rec(m, 'LIGHT', m['index'], 8.4, 12.2, .5, 2, 0, .9, 4, 2600)    # a bare glow low under the grate


def kits_gallery(s, slot, yards):
    """KITS GALLERY: every level-design kit the Campaign Builder offers (tools/campaign/kits.py), set
    down as the Builder sets one: a PREFAB block written once at the top of the file and a
    PREFAB_PLACE where it stands. The first yard holds the eight rooms and the lift lobby, the second
    the corridors joined into one run, the stairwell, doorways, catwalk, loading dock, yard fence, ruin
    corner and campsite. One sign per yard."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import kits as kitlib
    catalog = kitlib.load_catalog()
    built = kitlib.build(catalog)
    if set(KIT_SPOTS) != {k.key for k in built}:
        raise SystemExit('KIT_SPOTS and tools/campaign/kits.py name different kits')
    for m in yards:
        ox, oy = 24 * m['col'], 24 * m['row']
        s.world += ['# Kits Gallery (map %d): a level gravel yard for the Campaign Builder\'s kits.' % m['index']]
        s.world.append('TERRAIN_FLAT|%d|%d|%d|%d|0|2' % (ox + 1, oy + 1, ox + 23, oy + 23))
        s.world.append('GROUND|%d|%d|%d|%d|6|1' % (ox + 1, oy + 1, ox + 23, oy + 23))
    for k in built:
        s.prefabs += ['# Kit: %s (%s)' % (k.title, k.note), 'PREFAB|' + k.key] + kitlib.prefab_lines(k, slot) + ['PREFAB_END']
        yard, x, y, quarters, z = (KIT_SPOTS[k.key] + (0,))[:5]
        m = yards[yard]
        s.rec(m, 'PREFAB_PLACE', m['index'], k.key, x, y, z, quarters * HALF)
        w, d = (k.d, k.w) if quarters % 2 else (k.w, k.d)
        s.zone(m, x - w / 2, y - d / 2, x + w / 2, y + d / 2, ('KIT / %s' % k.title)[:40])
    for key, yard, x, y, quarters, z in KIT_MORE:
        m = yards[yard]
        s.rec(m, 'PREFAB_PLACE', m['index'], key, x, y, z, quarters * HALF)
    vent_run(s, slot, yards[3])
    s.post_sign(yards[0], 8.25, 8.2, 'KITS GALLERY', 'rooms: the Builder\'s Kits tab', 0x70b0c8, 2.0)
    s.post_sign(yards[1], 9, 12.6, 'KITS GALLERY', 'corridors, stairs, docks, outdoors', 0x70b0c8, 2.0)
    s.post_sign(yards[2], 12, 12.6, 'KITS GALLERY', 'escalator, airlock, shower, ruins, facades', 0x70b0c8, 2.0)
    s.post_sign(yards[3], 11, 23.2, 'KITS GALLERY', 'vents, a crawl tunnel, a big pipe', 0x70b0c8, 2.0)
    for m in yards:
        s.index.append({'map': m['index'], 'section': 'OUTDOORS', 'x': 12, 'y': 12, 'title': 'KITS GALLERY',
                        'name': '%d kits from the Builder' % len(built)})


# The house materials (MATERIAL records, docs/Systems/map-format.md): slot, name, base finish, dye, then
# tint, brightness, contrast, shine, metal, glow, bumps, size. One list, so the lobby, the yard and the hall agree.
HOUSE = {
    'brass':    (200, 'Polished brass',  2,  (214, 168, 76),  .92, 1.15, 1.2, .85, 1,   0,   1.0, 1),
    'basalt':   (201, 'Polished basalt', 33, (38, 40, 48),    .8,  .8,   1.3, .8,  .15, 0,   .6,  1.5),
    'enamel':   (202, 'Oxblood enamel',  15, (150, 32, 28),   .9,  1.05, 1,   .75, 0,   0,   .5,  1),
    'limewash': (203, 'Limewash',        31, (222, 214, 196), .85, 1.25, .7,  0,   0,   0,   1.2, 1),
    'verdigris': (204, 'Verdigris',      19, (64, 150, 128),  .8,  1.0,  1.4, .35, .6,  0,   1.3, 1),
    'coldglow': (205, 'Cold glow',       31, (70, 215, 235),  .85, 1.0,  1.3, 0,   0,   .55, 1,   .5),
    'ember':    (206, 'Ember brick',     31, (240, 110, 40),  .75, 1.05, 1.5, .1,  0,   .22, 1.6, 1),
    'obsidian': (207, 'Obsidian',        26, (66, 48, 96),    .85, 1.05, 1.5, .9,  .35, 0,   .9,  2),
    'mint':     (208, 'Mint tile',       27, (150, 214, 188), .7,  1.15, 1,   .65, 0,   0,   1,   1),
    'rust':     (209, 'Deep rust',       29, (150, 76, 36),   .8,  1.0,  1.5, .05, .35, 0,   1.8, 1),
    'chrome':   (210, 'Chrome',          20, (205, 214, 224), .8,  1.3,  .8,  1,   1,   0,   .3,  1),
    'gilt':     (211, 'Gilded stone',    33, (232, 190, 96),  .65, 1.2,  1.2, .6,  .75, 0,   1.4, 1),
    'render':   (212, 'Warm render',     41, (178, 170, 156), .55, 1.12, 1.1, 0,   0,   0,   1.3, 1),
    'lamp':     (213, 'Lit window',      15, (255, 190, 112), .95, 1.2,  .5,  .4,  0,   .5,  .2,  2),
    'glazing':  (214, 'Window glass',    20, (70, 98, 128),   .95, .8,   .25, .72, .05, .03, 0,   2),
    'bronze':   (215, 'Outdoor bronze',  2,  (150, 104, 56),  .92, .9,   1.2, .4,  .3,  0,   1.0, 1),
}


# The demonstration line: one plain brick and the same brick with one of the artist's controls turned up.
# The tail is weather, dirt, wet, red2, green2, blue2, two, world, seamless, stretch.
def _demo(slot, label, base=31, tail=(), size=1, dye=(186, 150, 122)):
    entry = (slot, label, base, dye, .35, 1.05, 1.1, .1, 0, 0, 1.2, size)
    return entry + (tail,) if tail else entry


HOUSE.update({
    'demo_plain':     _demo(216, 'Plain brick'),
    'demo_weather':   _demo(217, 'Weathered',        tail=(.95, 0, 0, 60, 60, 60, 0, 0, 0, 0)),
    'demo_dirt':      _demo(218, 'Dirty',            tail=(0, .9, 0, 60, 60, 60, 0, 0, 0, 0)),
    'demo_wet':       _demo(219, 'Wet',              tail=(0, 0, .95, 60, 60, 60, 0, 0, 0, 0)),
    'demo_two':       _demo(220, 'Two-tone',         tail=(0, 0, 0, 36, 92, 108, .95, 0, 0, 0)),
    'demo_loose':     _demo(221, 'Box by box',       base=13, size=.8, dye=(220, 190, 90)),
    'demo_world':     _demo(222, 'World aligned',    base=13, size=.8, dye=(220, 190, 90), tail=(0, 0, 0, 60, 60, 60, 0, 1, 0, 0)),
    'demo_seam':      _demo(223, 'Seams showing',    base=13, size=.8, dye=(220, 190, 90), tail=(0, 0, 0, 60, 60, 60, 0, 1, 0, 0)),
    'demo_seamless':  _demo(224, 'Seams repaired',   base=13, size=.8, dye=(220, 190, 90), tail=(0, 0, 0, 60, 60, 60, 0, 1, 1, 0)),
    'demo_smear':     _demo(225, 'Stretched',        base=13, size=.8, dye=(220, 190, 90)),
    'demo_nostretch': _demo(226, 'No stretching',    base=13, size=.8, dye=(220, 190, 90), tail=(0, 0, 0, 60, 60, 60, 0, 0, 0, 1)),
})


def demo_line(s, m):
    """The artist's seven controls, each beside the same thing without it, either side of the runway and
    facing it: a visitor walks in and reads them left and right without leaving the aisle."""
    i = m['index']
    k = house(s, m, *[n for n in HOUSE if n.startswith('demo_')])
    WEST, EAST = 7.2, 16.8                      # the faces that look at the aisle

    def block(face, y1, y2, top, name):
        x1, x2 = (face - .6, face) if face < 12 else (face, face + .6)
        s.struct(m, x1, y1, x2, y2, 0, top, k[name])

    def stand(y, face, title, say):
        x = face + .03 if face < 12 else face - .03
        s.sign(m, x, y, .33, 2.2, .36, title, say, SHOW, HALF if face < 12 else -HALF)
        s.zone(m, x - 1.9, y - 1.5, x + 1.9, y + 1.5, ('%s / %s' % (title, say))[:40])
        s.index.append({'map': i, 'section': 'SHOWCASE', 'x': round(x, 2), 'y': y, 'title': title, 'name': say})

    for n, (name, title) in enumerate((('demo_weather', 'WEATHERING'), ('demo_dirt', 'DIRT'), ('demo_wet', 'WETNESS'), ('demo_two', 'SECOND DYE'))):
        y = 3.3 + n * 3.5
        block(WEST, y - 1.35, y - .08, 1.7, 'demo_plain')
        block(WEST, y + .08, y + 1.35, 1.7, name)
        stand(y, WEST, title, 'one plain, one treated')
    # World aligned: three blocks of different sizes standing together, the pattern restarting or running on.
    for y, name, title, say in ((3.3, 'demo_loose', 'NOT ALIGNED', 'each box starts over'), (6.8, 'demo_world', 'WORLD ALIGNED', 'one pattern runs across')):
        for y1, y2, z0, z1 in ((y - 1.4, y - .45, 0, 1.9), (y - .45, y + .35, 0, .73), (y - .45, y + .35, .73, 1.9),
                               (y + .35, y + 1.4, 0, .41), (y + .35, y + 1.4, .41, 1.9)):
            s.struct(m, EAST, y1, EAST + .6, y2, z0, z1, k[name])
        stand(y, EAST, title, say)
    for y1, y2, name in ((14.2, 15.75, 'demo_seam'), (15.95, 17.5, 'demo_seamless')):
        s.struct(m, EAST, y1, EAST + .2, y2, 0, 2.2, k[name])
    stand(15.85, EAST, 'SEAMS REPAIRED', 'one plain, one fixed')
    # Stretching shows on slopes and round things.
    for y, name in ((11.0, 'demo_smear'), (12.75, 'demo_nostretch')):
        s.struct(m, EAST, y - .8, EAST + 1.6, y + .8, 0, .5, k['demo_plain'])
        s.rec(m, 'PRIM', i, 'pyramid', EAST + .8, y, .5, 1.6, 1.6, .8, 0, k[name])
    stand(11.88, EAST, 'NO STRETCHING', 'one plain, one fixed')


def open_house(s):
    """What a visitor needs on the way in: a directory to read, and two lines on the floor to follow."""
    m = s.maps[0]
    i = m['index']
    k = house(s, m, 'coldglow', 'ember')

    def line(x1, y1, x2, y2, name):
        s.rec(m, 'STRUCT', i, x1, y1, x2, y2, 0, .034, 0, k[name], 0)
    line(11.0, 3.6, 11.14, 22.8, 'coldglow')      # south, through the gap: models and the showcase wing
    line(11.14, 3.6, 23.0, 3.74, 'ember')         # east: the rooms
    s.rec(m, 'TERMINAL', i, 13.2, 2.6, 0, 0, 'OPEN HOUSE / DIRECTORY',
          'BLUE LINE: THE MODEL ROWS AND THE SHOWCASE WING.',
          'ORANGE LINE: THE ROOMS. MATERIALS: SOUTH OF LIGHT.', '', 0, '', -HALF)
    s.index.append({'map': i, 'section': 'WELCOME', 'x': 13.2, 'y': 2.6, 'title': 'DIRECTORY', 'name': 'where everything is'})

    # The sculpture walk: four pieces in the yard, each a shape the Builder offers in a material it can make.
    yard = next(x for x in s.maps if x['index'] == s.start)
    j = yard['index']
    wx, wy = 24 * yard['col'], 24 * yard['row']
    k = house(s, yard, 'chrome', 'verdigris', 'ember', 'gilt', 'basalt')
    for x, y, kind, w, h, name in ((4.9, 8.6, 'cone', 1.2, 3.2, 'verdigris'), (19.1, 8.6, 'dome', 2.0, 1.5, 'chrome'),
                                   (4.9, 20.6, 'octagon', 1.1, 2.6, 'gilt'), (19.1, 20.6, 'pyramid', 1.8, 2.2, 'ember')):
        s.astruct(yard, x - 1.2, y - 1.2, x + 1.2, y + 1.2, -1.2, .35, k['basalt'])
        s.raised.append((yard, wx + x, wy + y, .35, ['PRIM', j, kind, x, y, None, w, w, h, 0, k[name]]))


def house(s, m, *names):
    """Gives a map the house materials it uses and returns name -> slot."""
    slots = {}
    have = {int(r.split('|')[2]) for r in m['records'] if r.startswith('MATERIAL|')}
    for name in names:
        slot, label, base, dye, tint, bright, contrast, shine, metal, glow, bumps, size = HOUSE[name][:12]
        tail = HOUSE[name][12] if len(HOUSE[name]) > 12 else ()
        if slot not in have:
            s.rec(m, 'MATERIAL', m['index'], slot, label, base, *dye, tint, bright, contrast, shine, metal, glow, bumps, size, *tail)
        slots[name] = slot
    return slots


def materials_hall(s):
    """SHOWCASE: MATERIALS, in from the Light room's south wall: every house material full size on its
    own piece of architecture, the same shape in its plain base finish beside it to compare, a polished
    floor underfoot, and along the south wall the built-in finishes that used to crowd the Welcome room."""
    # On the map the forest grew in its cell (as Shapes and the Hillside are): every map keeps its number.
    col, row = 3 + OX, 2 + OY
    m = next(x for x in s.maps if (x['col'], x['row']) == (col, row))
    i = m['index']
    s.raised = [e for e in s.raised if e[0] is not m]
    s.absolute = [e for e in s.absolute if e[0] is not m]
    s.index = [e for e in s.index if e['map'] != i]
    s.doors = {k: v for k, v in s.doors.items() if k[0] != i}
    m.clear()
    m.update(name='Materials Hall', records=[], ceiling=8.0, surface='concrete', ambient=.26, walls=set(), lights=True,
             index=i, col=col, row=row, outdoor=False, layers=[])
    light = next(x for x in s.maps if x['name'] == 'Showcase Light')
    light['walls'] = (light['walls'] | {(x, 23) for x in range(24)}) - {(11, 23), (12, 23)}
    m['walls'] |= {(x, 0) for x in range(24) if x not in (11, 12)} | {(0, y) for y in range(24)} | {(23, y) for y in range(24)} | {(x, 23) for x in range(24)}
    for other in s.maps:
        if (other['col'], other['row']) in ((col + 1, row), (col - 1, row), (col, row + 1)):
            s.closed.add(frozenset(((col, row), (other['col'], other['row']))))
    s.format2 = True
    k = house(s, m, *[n for n in HOUSE if not n.startswith('demo_')])
    s.zone(m, 9, 0, 15, 3, '', 'SHOWCASE: MATERIALS')
    # The floor: a basalt runway from the door with brass inlays, and a chrome ring in the middle.
    s.struct(m, 9.5, 1, 14.5, 17, 0, .02, k['basalt'])
    for x in (9.5, 14.38):
        s.struct(m, x, 1, x + .12, 17, 0, .028, k['brass'])
    for y in (4.9, 10.9):
        s.struct(m, 9.62, y, 14.38, y + .2, 0, .028, k['brass'])
    s.rec(m, 'PRIM', i, 'octagon', 12, 8, 0, 2.2, 2.2, .35, 0, k['obsidian'])
    s.rec(m, 'PRIM', i, 'dome', 12, 8, .35, 1.4, 1.4, 1.1, 0, k['chrome'])
    # Twelve plinths: six down each side, a shape in the made material and a small block in its base beside it.
    shapes = [('octagon', 'brass', 0, 0, 2.4), ('arch', 'limewash', 0, 0, 0), ('pillar', 'enamel', .8, .8, 2.4),
              ('cone', 'verdigris', 0, 0, 2.2), ('chamfer', 'coldglow', 1.3, 1.3, 1.3), ('buttress', 'ember', 0, 0, 2.3),
              ('pyramid', 'obsidian', 1.7, 1.7, 1.8), ('dome', 'mint', 1.8, 1.8, 1.4), ('wedge', 'rust', 1.6, 1.6, 1.3),
              ('octagon', 'chrome', 1.1, 1.1, 2.0), ('arcwall', 'gilt', 0, 0, 2.0), ('pillar', 'basalt', 1.0, 1.0, 2.2)]
    for n, (kind, name, w, d, h) in enumerate(shapes):
        side, along = (n % 2), n // 2
        x, y = (2.4 if side == 0 else 21.6), 2.6 + along * 2.75
        s.struct(m, x - 1.15, y - 1.05, x + 1.15, y + 1.05, 0, .3, k['basalt'] if name != 'basalt' else k['limewash'])
        s.rec(m, 'PRIM', i, kind, x, y, .3, w, d, h, 3 if side == 0 else 1, k[name])
        _, label, base = HOUSE[name][:3]
        s.zone(m, x - 1.4, y - 1.3, x + 2.4, y + 1.3, ('%s / made from %d' % (label, base))[:40]) if side == 0 else \
            s.zone(m, x - 2.4, y - 1.3, x + 1.4, y + 1.3, ('%s / made from %d' % (label, base))[:40])
        s.index.append({'map': i, 'section': 'SHOWCASE', 'x': x, 'y': y, 'title': 'MATERIAL %d' % k[name], 'name': label})
        s.rec(m, 'LIGHT', i, x + (1.6 if side == 0 else -1.6), y, 3.8, 0, 0, 1.2, 5.5, 4200)
    # The built-in finishes, two rows along the south wall (moved here from the Welcome room).
    for n in range(36):
        x = 1.6 + (n % 18) * 1.22
        y = 19.3 if n < 18 else 21.4
        if n != 30:
            s.struct(m, x - .3, y - .3, x + .3, y + .3, 0, 1.2 if n < 18 else 1.8, n)
        else:
            s.struct(m, x - .3, y - .3, x + .3, y + .3, 0, .02, 13)
        s.zone(m, x - .61, y - 1.0, x + .61, y + .4, ('STRUCT material %d / %s' % (n, MATERIALS[n]))[:40])
    # Overhead: brass beams across, and four lamps high up.
    for y in (3.5, 9.0, 14.5):
        s.struct(m, 1, y, 23, y + .3, 6.4, 6.8, k['brass'])
    for x, y in ((12, 3), (12, 8), (12, 13), (6, 20), (12, 20), (18, 20)):
        s.rec(m, 'LIGHT', i, x, y, 6.2, 0, 0, 1.3, 11, 4000)
    s.sign(m, 12.0, 17.2, 3.6, 4.6, .9, 'MATERIALS', 'made here; built-ins behind', SHOW, PI)
    s.index.append({'map': i, 'section': 'SHOWCASE', 'x': 12, 'y': 20, 'title': 'BUILT-IN FINISHES', 'name': 'materials 0-35'})


def grand_lobby(s):
    """The Welcome room, now that the finish pillars live in the Materials Hall: a colonnade of brass
    columns on basalt either side of the aisle, a polished floor, brass beams under a tall ceiling."""
    m = s.maps[0]
    i = m['index']
    k = house(s, m, 'brass', 'basalt', 'limewash', 'enamel', 'verdigris')
    # The polished court where the pillars stood, bordered in brass.
    s.struct(m, 1.2, 8.2, 22.8, 12.9, 0, .02, k['basalt'])
    for y in (8.2, 12.78):
        s.struct(m, 1.2, y, 22.8, y + .12, 0, .028, k['brass'])
    # The aisle from the front door to the gap at the back.
    s.struct(m, 9.2, 1, 12.8, 8.2, 0, .016, k['limewash'])
    s.struct(m, 9.2, 12.9, 12.8, 22.6, 0, .016, k['limewash'])
    for x in (3.0, 8.4, 13.6, 20.8):
        for y in (8.9, 12.2):
            s.struct(m, x - .5, y - .5, x + .5, y + .5, 0, .45, k['basalt'])
            s.rec(m, 'PRIM', i, 'octagon', x, y, .45, .55, .55, 5.6, 0, k['brass'])
            s.struct(m, x - .45, y - .45, x + .45, y + .45, 6.05, 6.35, k['limewash'])
    for y in (8.9, 12.2):
        s.struct(m, 1.2, y - .2, 22.8, y + .2, 6.35, 6.8, k['enamel'])
    s.rec(m, 'PRIM', i, 'octagon', 17.2, 10.55, 0, 2.0, 2.0, .5, 0, k['verdigris'])
    s.rec(m, 'PRIM', i, 'dome', 17.2, 10.55, .5, 1.2, 1.2, .9, 0, k['brass'])
    for x, y in ((6, 10.5), (11, 10.5), (17.2, 10.5), (11, 4), (11, 18)):
        s.rec(m, 'LIGHT', i, x, y, 5.6, 0, 0, 1.2, 10, 3600)
    s.zone(m, 1.2, 8.2, 22.8, 12.9, '', 'THE LOBBY / Materials Hall: east, south')


def entrance_yard(s):
    """The way up to the front door: a paved promenade between brass lamp standards and still pools, and a
    colonnade under the door's canopy."""
    welcome = s.maps[0]
    m = next(x for x in s.maps if x['index'] == s.start)
    i = m['index']
    wx, wy = 24 * m['col'], 24 * m['row']
    k = house(s, m, 'bronze', 'basalt', 'limewash', 'verdigris')
    del welcome
    s.thresholds.append('TERRAIN_FLAT|%g|%g|%g|%g|-1|5' % (wx + 2, wy + 7, wx + 22, wy + 24))

    def slab(x1, y1, x2, y2, z0, z1, mat):
        s.astruct(m, x1, y1, x2, y2, z0, z1, mat)
    slab(8.5, 9, 15.5, 20.6, -1.2, .02, k['basalt'])
    for x in (8.5, 15.35):
        slab(x, 9, x + .15, 20.6, -1.2, .05, k['bronze'])
    for y in (11.5, 14.5, 17.5):
        slab(8.65, y, 15.35, y + .15, -1.2, .035, k['limewash'])
    for y in (10.2, 13.0, 16.0, 19.0):
        for x in (7.6, 16.4):
            slab(x - .35, y - .35, x + .35, y + .35, -1.2, .5, k['limewash'])
            slab(x - .07, y - .07, x + .07, y + .07, .5, 3.2, k['bronze'])
            slab(x - .22, y - .22, x + .22, y + .22, 3.2, 3.34, k['verdigris'])
            s.rec(m, 'LIGHT', i, x, y, 3.05, 0, 0, .9, 5.5, 3000)
    for x1 in (3.2, 17.4):
        slab(x1, 11, x1 + 3.4, 18.4, -1.2, .06, k['basalt'])
        for a in ((x1, 11, x1 + 3.4, 11.2), (x1, 18.2, x1 + 3.4, 18.4), (x1, 11, x1 + .2, 18.4), (x1 + 3.2, 11, x1 + 3.4, 18.4)):
            slab(*a, -1.2, .45, k['limewash'])
        s.rec(m, 'WATER', i, x1 + .2, 11.2, x1 + 3.2, 18.2, 0, .36, .6)


def interiors(s):
    """Architecture for every room: a basalt skirting, a brass rail at hand height, a cornice under the
    ceiling, piers down the long walls and beams across the tall rooms. All of it hugs the walls or the
    ceiling, none of it is solid, and a pier is left out wherever it would crowd something on show."""
    for m in s.maps:
        if m['outdoor'] or m['name'] in ('Showcase Atrium', 'Showcase Shapes'):
            continue          # the atrium and the shapes are about their own openings and silhouettes
        i = m['index']
        walls = m['walls']
        if not walls:
            continue
        # What a pier must stay clear of.
        busy, doors_ = [], []
        for record in m['records']:
            f_ = record.split('|')
            try:
                tag = f_[0]
                if tag in ('STRUCT', 'STAIR', 'GLAZING', 'BREACH', 'WATER'):
                    busy.append((float(f_[2]), float(f_[3]), float(f_[4]), float(f_[5])))
                elif tag == 'SIGN':
                    x, y, half = float(f_[2]), float(f_[3]), float(f_[5]) / 2
                    busy.append((x - half, y - half, x + half, y + half))
                elif tag in ('FIXTURE', 'PRIM'):
                    x, y, half = float(f_[3]), float(f_[4]), max(float(f_[6] or 1), float(f_[7] or 1)) / 2
                    busy.append((x - half, y - half, x + half, y + half))
                elif tag == 'TERMINAL':
                    x, y = float(f_[2]), float(f_[3])
                    busy.append((x - .5, y - .5, x + .5, y + .5))
                elif tag == 'DOOR':
                    left, right, at = float(f_[2]), float(f_[3]), float(f_[4])
                    along_y = len(f_) > 22 and f_[22] == '1'
                    doors_.append((at - .25, left, at + .25, right) if along_y else (left, at - .25, right, at + .25))
                    busy.append((at - .8, left - .5, at + .8, right + .5) if along_y else (left - .5, at - .8, right + .5, at + .8))
            except (ValueError, IndexError):
                continue

        def clear(x1, y1, x2, y2):
            return not any(x1 < bx2 + .35 and x2 > bx1 - .35 and y1 < by2 + .35 and y2 > by1 - .35 for bx1, by1, bx2, by2 in busy)

        k = house(s, m, 'basalt', 'brass', 'render')
        ceiling = m['ceiling']

        def box(x1, y1, x2, y2, z0, z1, mat):
            s.rec(m, 'STRUCT', i, round(x1, 3), round(y1, 3), round(x2, 3), round(y2, 3), z0, z1, 0, mat, 0)
        faces = {}
        for (x, y) in walls:
            for nx, ny, key, at in ((x, y + 1, ('S', y + 1), x), (x, y - 1, ('N', y), x), (x + 1, y, ('E', x + 1), y), (x - 1, y, ('W', x), y)):
                if 0 <= nx < 24 and 0 <= ny < 24 and (nx, ny) not in walls:
                    faces.setdefault(key, []).append(at)
        for (side, line), cells in sorted(faces.items()):
            cells = sorted(cells)
            runs, start = [], cells[0]
            for here, after in zip(cells, cells[1:] + [None]):
                if after != here + 1:
                    runs.append((start, here + 1))
                    start = after
            for a_, b_ in runs:
                if b_ - a_ < 2:
                    continue          # a jamb or a wall's end: trim there pokes into the doorway
                def strip(u0, u1, depth, z0, z1, mat):
                    if side == 'S': box(u0, line, u1, line + depth, z0, z1, mat)
                    elif side == 'N': box(u0, line - depth, u1, line, z0, z1, mat)
                    elif side == 'E': box(line, u0, line + depth, u1, z0, z1, mat)
                    else: box(line - depth, u0, line, u1, z0, z1, mat)
                # Low trim breaks wherever a door stands against this face.
                gaps_ = []
                for x1, y1, x2, y2 in doors_:
                    near, lo, hi = ((y1 - .3 <= line <= y2 + .3), x1, x2) if side in 'NS' else ((x1 - .3 <= line <= x2 + .3), y1, y2)
                    if near and lo < b_ and hi > a_:
                        gaps_.append((lo - .08, hi + .08))
                pieces, at_ = [], a_
                for lo, hi in sorted(gaps_):
                    if lo > at_:
                        pieces.append((at_, min(lo, b_)))
                    at_ = max(at_, hi)
                if at_ < b_:
                    pieces.append((at_, b_))
                for u0, u1 in pieces:
                    strip(u0, u1, .05, 0, .28, k['basalt'])
                    strip(u0, u1, .03, 1.02, 1.07, k['brass'])
                strip(a_, b_, .12, round(ceiling - .32, 2), round(ceiling - .14, 2), k['render'])
                u = a_ + 2.0
                while u <= b_ - 1.5:
                    depth = .16
                    rect = {'S': (u - .28, line, u + .28, line + depth), 'N': (u - .28, line - depth, u + .28, line),
                            'E': (line, u - .28, line + depth, u + .28), 'W': (line - depth, u - .28, line, u + .28)}[side]
                    if clear(*rect):
                        strip(u - .28, u + .28, depth, 0, round(ceiling - .32, 2), k['render'])
                        strip(u - .33, u + .33, depth + .04, 0, .42, k['basalt'])
                        strip(u - .33, u + .33, depth + .04, round(ceiling - .5, 2), round(ceiling - .32, 2), k['brass'])
                    u += 4.0
        if ceiling >= 4.4 and m['name'] not in ('Materials Hall', 'Welcome'):
            for y in (4.0, 12.0, 20.0):
                box(0, y - .15, 24, y + .15, round(ceiling - .34, 2), round(ceiling - .04, 2), k['basalt'])


def main():
    argv = sys.argv[1:]
    index = None
    if '--index' in argv:
        at = argv.index('--index'); index = argv[at + 1]; del argv[at:at + 2]
    out = argv[0] if argv else os.path.join(ROOT, 'custom maps', 'Starter Map (old).rmc')
    s = build()
    lines = s.write(out)
    if index:
        json.dump({'maps': [{'name': m['name'], 'col': m['col'], 'row': m['row']} for m in s.maps], 'items': s.index},
                  open(index, 'w'), indent=1)
    print('%s: %d maps, %d lines, %d labelled parts' % (out, len(s.maps), lines, len(s.index)))


if __name__ == '__main__':
    main()
