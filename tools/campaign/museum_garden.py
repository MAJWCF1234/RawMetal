"""The Water Garden: south of the mine hill (x 264-288, y 144-168), one tile, everything the land could not do before
December 2026. The bank is fine land, so it is a slope and not a staircase; the sunken court is a TERRAIN_CUT; the pool over
its ceiling is a tank with a glass floor (go down and look up); the tower has a waist; the stones lean; the shelter's
brackets are the right way up for a bracket; and it is spring.

Heights here are absolute (fixed=1) wherever a thing has to meet another thing. The lawn is walked at .5.
"""
import math
import random

HALF = math.pi / 2
X, Y = 264, 144
CUT = (268, 150, 276, 157)
LOW = -3.0
TOWER = (281.6, 160.6)
GLASS = 17


def smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def land(x, y):
    """The lawn, level to the north where the hill's grass meets it, and a bank round the south to sit on."""
    h = 2.6 * smooth((y - 157.5) / 8.5) * (1 - smooth((8.5 - math.dist((x, y), TOWER)) / 3.2))
    away = min(smooth((y - 146.5) / 3), smooth(max(CUT[0] - x, x - CUT[2], CUT[1] - y, y - CUT[3]) / 2.5))
    return h + .22 * away * math.sin(x * .55 + 1) * math.sin(y * .47)


def fixed(s, x1, y1, x2, y2, z0, z1, name):
    m = s.at((x1 + x2) / 2, (y1 + y2) / 2)
    material = s.mat(m, name) if isinstance(name, str) else name
    s.rec(m, 'STRUCT', m['index'], *[round(v, 3) for v in (x1 - X, y1 - Y, x2 - X, y2 - Y)], z0, z1, 0, material, 1, '', '', 'fixed=1')


def shape(s, kind, x, y, z, w, d, h, facing, name, *more):
    m = s.at(x, y)
    s.rec(m, 'PRIM', m['index'], kind, round(x - X, 3), round(y - Y, 3), z, w, d, h, facing, s.mat(m, name), 1, *more)


def court(s):
    x1, y1, x2, y2 = CUT
    s.world.append('TERRAIN_CUT|%d|%d|%d|%d|%g' % (*CUT, LOW))
    step = 151.6                                                        # north of this the stair, south of it the room
    fixed(s, x1, y1, x2, y2, LOW - .2, LOW + .04, 'terrazzo')
    fixed(s, x1, y1, x2, y1 + .15, LOW, 1.4, 'beton')
    fixed(s, x1, y1 + .15, x1 + .15, step + .2, LOW, 1.4, 'beton')
    fixed(s, x1, step + .2, x1 + .15, y2, LOW, .3, 'beton')
    fixed(s, x2 - .15, step + .2, x2, y2, LOW, .3, 'beton')
    fixed(s, x1, y2 - .15, x2, y2, LOW, .3, 'beton')
    fixed(s, 270.9, step, x2, step + .2, LOW, 1.4, 'beton')
    fixed(s, x1 + .15, step, 270.9, step + .2, -.6, 1.4, 'beton')          # the lintel over the way in
    m = s.at(272, 153)
    s.rec(m, 'STAIR', m['index'], 269.95 - X, y1 + .15 - Y, 275.98 - X, step - Y, .04, 3.5, 21, 0, 1, 0, .16, 0,
          'tread=%d' % s.mat(m, 'terrazzo'), 'riser=%d' % s.mat(m, 'beton'), 'stringer=%d' % s.mat(m, 'beton_dark'))
    # the ceiling, with a hole in it, with a pool in the hole
    a, b, c, d = 269.5, 152.7, 274.5, 156.2
    for box in ((x1, step + .2, x2, b), (x1, d, x2, y2), (x1, b, a, d), (c, b, x2, d)):
        fixed(s, *box, .3, .5, 'beton')
    fixed(s, a, b, c, d, .36, .48, GLASS)
    for box in ((a - .2, b - .2, c + .2, b), (a - .2, d, c + .2, d + .2), (a - .2, b, a, d), (c, b, c + .2, d)):
        fixed(s, *box, .5, 1.3, 'beton_dark')
    s.rec(m, 'WATER', m['index'], a - X, b - Y, c - X, d - Y, .48, 1.12, 0, 'tank=yes', 'clarity=9', 'waves=1.2')
    s.model('out_bench', 272, 155.7, .04, .8, yaw=HALF)
    for x in (269.2, 274.8):
        s.light(x, 154.4, 2.7, 1.1, 6, 3300)
    s.zone(x1, step + .2, x2, y2, 'THE WATER GARDEN / under the pool', 'UNDER THE POOL', level=LOW)


def shelter(s):
    s.box(279, 147.0, 285, 147.3, 0, 2.55, 'beton')
    for x in (279.8, 282, 284.2):
        shape(s, 'overhang', x, 148.1, 1.55, .3, 1.6, 1.0, 2, 'beton_dark')
    shape(s, 'tilt', 282, 148.2, 2.55, 6.6, 2.6, .14, 0, 'bronze', 'tilt=5')
    for x, facing in ((278.55, 0), (285.45, 1)):
        shape(s, 'corner', x, 147.45, 0, .9, .9, 1.4, facing, 'beton')
    s.model('out_bench', 282, 148.0, 0, .8, yaw=HALF)


def tower(s):
    x, y = TOWER
    shape(s, 'tower', x, y, 0, 8, 8, 9, 2, 'beton', 'top=0.68', 'waist=0.6', 'thick=0.25', 'arc=310')
    s.emitter(x, y, 1.5, .6, .2, 11, .12, 1.5, 3.0, 36, 2, .8, '')


def stones(s):
    for x, y, tilt, lean, facing in ((267.6, 159.6, 70, 6, 0), (271.2, 160.6, 74, -9, 0), (274.4, 159.4, 66, 3, 2)):
        shape(s, 'tilt', x, y, -.25, 1.5, .85, .42, facing, 'basalt', 'tilt=%g' % tilt, 'lean=%g' % lean)


def planting(s, rng):
    for name, x, y, scale in (('blossom_tree_a', 266.6, 148.6, 1.15), ('blossom_tree_b', 277.6, 152.8, 1.0), ('blossom_tree_a', 286.2, 153.2, 1.25), ('blossom_tree_b', 266.3, 163.8, 1.3),
                              ('blossom_tree_a', 272.8, 165.2, 1.2), ('blossom_tree_c', 277.4, 164.8, 1.1), ('blossom_tree_b', 276.6, 147.2, .9), ('blossom_tree_a', 286.4, 166.0, 1.2)):
        s.model(name, x, y, 0, scale, yaw=rng.uniform(-3, 3))
    for k in range(26):
        x, y = (rng.uniform(265, 278), rng.uniform(161.5, 166.8)) if k < 16 else (rng.uniform(265, 267.4), rng.uniform(150, 158)) if k < 21 else (rng.uniform(276.8, 279), rng.uniform(154.5, 158))
        s.model('flower_bush_' + 'abcdf'[k % 5] if k % 9 else 'flower_bush_e', x, y, 0, rng.uniform(.55, .95), yaw=rng.uniform(-3, 3), solid=0)
    for k in range(60):
        x, y = rng.uniform(265, 287), rng.uniform(157.6, 167)
        if math.dist((x, y), TOWER) > 5:
            s.model(rng.choice(('grass_b', 'grass_a', 'clover_patch', 'grass_l')), x, y, 0, rng.uniform(.7, 1.2), yaw=rng.uniform(-3, 3), solid=0)


def build(s):
    rng = random.Random(31)                                             # its own dice: the rest of the museum keeps its trees
    s.add(X // 24, Y // 24, 'The Water Garden', outdoor=True, ceiling=4.0, ambient=.34)
    cells = [round(land(X + i + .5, Y + j + .5) * 10) for j in range(24) for i in range(24)]
    s.world.append('TERRAIN_SCULPT|%d|%d|24|24|%s' % (X, Y, ','.join(str(c) for c in cells)))
    for g in ((X, Y, X + 24, Y + 24, 0, 1), (275.5, 149.6, 279, 152, 6, .8), (277, 145, 279, 160, 6, .8), (277, 158, 282, 161, 6, .8)):
        s.world.append('GROUND|' + '|'.join('%g' % v for v in g))
    court(s)
    shelter(s)
    tower(s)
    stones(s)
    planting(s, rng)
    s.zone(X, Y, X + 24, Y + 6, 'THE WATER GARDEN', 'THE WATER GARDEN')
