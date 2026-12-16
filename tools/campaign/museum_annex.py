"""The Workshop Wing: the old Starter Map's working exhibits (doors, particles, light, bodies and blood, the machine, the
predator, sound, physics, scripts, hazards, life, levels), carried over as they are and hung in the same order as a gallery
run east of the rail halt. Their records are read back from "Starter Map (old).rmc", so every script, joint and sound
works as it did; only the doorways, the entrance and the front of the building are new.

make_museum.py calls annex(); the rooms are written as raw map text by Museum.text().
"""
import math, os

PI, HALF = math.pi, math.pi / 2
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OLD = os.path.join(ROOT, 'custom maps', 'Starter Map (old).rmc')
SHIFT = 8                                      # the old column 2 (Doors) becomes column 10
WANT = ('Hazards', 'Life', 'Levels', 'Scripts', 'Showcase Doors', 'Showcase Particles', 'Showcase Light',
        'Showcase Dead and Blood', 'Showcase Machine', 'Showcase Predator', 'Showcase Sound', 'Showcase Dead Room', 'Showcase Physics')
WORLD = {'GROUND', 'TERRAIN_FLAT', 'TERRAIN', 'HORIZON', 'CAVE', 'MULTIPLAYER', 'SPAWN', 'CAMPAIGN', 'FORMAT', 'PREFAB', 'PREFAB_END', 'PREFAB_PLACE', 'MAP', 'SIGN_ART'}


def read():
    rooms, order = {}, {}
    maps = {}
    for line in open(OLD, encoding='utf-8').read().split('\n'):
        f = line.split('|')
        if f[0] == 'MAP':
            maps[f[1]] = f
    for index, f in maps.items():
        name = f[2].replace('Starter Map / ', '')
        if name in WANT:
            rooms[index] = {'name': name, 'map': f, 'lines': [], 'col': int(float(f[3]) // 24), 'row': int(float(f[4]) // 24)}
    for line in open(OLD, encoding='utf-8').read().split('\n'):
        f = line.split('|')
        if len(f) > 1 and f[1] in rooms and f[0] not in WORLD:
            rooms[f[1]]['lines'].append(f)
    return rooms


def annex(s):
    rooms = read()
    placed = {}
    for index, r in sorted(rooms.items(), key=lambda kv: (kv[1]['row'], kv[1]['col'])):
        col, row = r['col'] + SHIFT, r['row']
        s.add(col, row, r['name'], outdoor=False, ceiling=float(r['map'][9]), ambient=float(r['map'][10]))
        m = s.maps[(col, row)]
        m['raw'] = r
        placed[(col, row)] = m
    # ---- doorways: keep the old ones where a neighbour stands; wall the rest up -------------------------------------
    for (col, row), m in placed.items():
        rows = {}
        for f in m['raw']['lines']:
            if f[0] == 'ROW' and f[2] == '0':
                rows[int(f[3])] = list(f[4])
        side = {'N': (col, row - 1), 'S': (col, row + 1), 'W': (col - 1, row), 'E': (col + 1, row)}
        for name, key in side.items():
            if key in s.maps and (key in placed or name == 'W'):
                continue
            cells = [(x, 0) for x in range(24)] if name == 'N' else [(x, 23) for x in range(24)] if name == 'S' else \
                [(0, y) for y in range(24)] if name == 'W' else [(23, y) for y in range(24)]
            for x, y in cells:
                rows[y][x] = '#'
        m['raw']['rows'] = {y: ''.join(c) for y, c in rows.items()}
    # Doorways the old layout made some other way, or never needed: the machine bay down to Physics, and the upper run of
    # rooms (Hazards to Scripts) to the gallery, between Levels and Dead and Blood. Each is two cells, in both walls.
    for (col, row), side in (((14, 2), 'S'), ((13, 1), 'S'), ((13, 2), 'N')):
        if (col, row) in placed:
            rows = [list(placed[(col, row)]['raw']['rows'][y]) for y in range(24)]
            for x in (11, 12):
                rows[23 if side == 'S' else 0][x] = '.'
            placed[(col, row)]['raw']['rows'] = {y: ''.join(r) for y, r in enumerate(rows)}
    return placed


def facade(s, placed):
    """The front of the wing, on the rail halt's side: a deep concrete face with the doorway cut in it and a canopy."""
    door = None
    first = placed.get((10, 2))
    if first:
        rows = first['raw']['rows']
        open_rows = [y for y in range(24) if rows[y][0] != '#']
        door = (48 + min(open_rows), 48 + max(open_rows) + 1) if open_rows else (58, 62)
    d1, d2 = door or (58, 62)
    s.box(238.4, 48, 240, d1 - .3, 0, 9.0, 'beton')
    s.box(238.4, d2 + .3, 240, 96, 0, 9.0, 'beton')
    s.box(238.4, d1 - .3, 240, d2 + .3, 4.2, 9.0, 'beton')
    for y in (d1 - .3, d2 + .3):
        s.box(236.8, y - .3, 238.4, y + .3, 0, 5.6, 'beton_dark')
    s.box(236.2, d1 - .6, 240, d2 + .6, 5.6, 6.1, 'beton_dark')
    s.light(238.4, (d1 + d2) / 2, 5.2, 1.2, 8, 3400)
    s.box(227.4, d1, 238.4, d2, -.3, .05, 'beton')                   # the way over from the platform
    s.sign(238.35, (d1 + d2) / 2, 6.6, 6.0, .8, 'THE WORKSHOP WING', 'where things are shown working', -HALF)
    s.zone(236, 48, 240, 96, 'THE WORKSHOP WING')

