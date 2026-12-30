"""The Hills: the open-air half of the museum, east of the mine head (x 240-336, y 96-144).

Everything the flat city cannot show, each in use: sculpted land, a mine you walk in one side of the hill and out the
other, a pit cage up the shaft to the lookout, a lake to wade, a cafe with a real shopfront, a pump house somebody has
knocked through, a yard with a crate and a plate, and a range with every gun on the bench. Deathmatch is played here.

Heights: the land is walked half a metre above its whole-metre height, so flat ground is .5. CAVE, CARGO_LIFT and WATER
are absolute; the rest is measured from the ground under it.
"""
import waterworks
import math

PI, HALF = math.pi, math.pi / 2
X1, Y1, X2, Y2 = 240, 96, 336, 144
HILL = (268.0, 119.0, 23.0, 19.5, 9.0)
LAKE = (317.0, 117.0, 13.0, 9.0)
BERM = (330.5, 133.5, 334.5, 143.5)
TOP = HILL[4] + .5
# the way up: it climbs round the south and over the mine mouth, a metre in eight
WAY = ((300, 126), (292, 133), (280, 135), (266, 135), (255, 129), (256, 116), (265, 113))
LIFT = (268.5, 123.0, 271.5, 126.0)


def smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def way_at(x, y):
    """Distance to the path, and how far along it (0-1)."""
    total = sum(math.dist(a, b) for a, b in zip(WAY, WAY[1:]))
    best, run = (1e9, 0), 0
    for a, b in zip(WAY, WAY[1:]):
        length = math.dist(a, b)
        t = min(1, max(0, ((x - a[0]) * (b[0] - a[0]) + (y - a[1]) * (b[1] - a[1])) / length ** 2))
        d = math.dist((x, y), (a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])))
        best = min(best, (d, (run + t * length) / total))
        run += length
    return best


def land(x, y):
    cx, cy, rx, ry, top = HILL
    h = top * smooth((1 - math.hypot((x - cx) / rx, (y - cy) / ry)) / .62)
    d, along = way_at(x, y)
    w = 1 - smooth((d - 1.8) / 2.8)
    h = h * (1 - w) + top * along * w
    lx, ly, lrx, lry = LAKE
    if math.hypot((x - lx) / lrx, (y - ly) / lry) < 1 + .08 * math.sin(3 * math.atan2(y - ly, x - lx)):
        h = -1.0
    bx = min(x - BERM[0], BERM[2] - x, y - BERM[1], BERM[3] - y)
    if bx > 0:
        h = max(h, min(3.0, bx * 2.2))
    return h


def sculpt(s):
    for col in range(X1 // 24, X2 // 24):
        for row in range(Y1 // 24, Y2 // 24):
            cells = [round(land(col * 24 + i + .5, row * 24 + j + .5) * 10) for j in range(24) for i in range(24)]
            out, k = [], 0
            while k < len(cells):
                n = k
                while n < len(cells) and cells[n] == cells[k]:
                    n += 1
                out.append('%d*%d' % (n - k, cells[k]) if n - k > 1 else str(cells[k]))
                k = n
            s.world.append('TERRAIN_SCULPT|%d|%d|24|24|%s' % (col * 24, row * 24, ','.join(out)))


def build(s, rng):
    for row in range(Y1 // 24, Y2 // 24):
        for col in range(X1 // 24, X2 // 24):
            s.add(col, row, 'The Hills', outdoor=True, ceiling=4.0, ambient=.34)
    sculpt(s)
    paint(s)
    mine(s)
    lookout(s)
    cafe(s)
    pump_house(s)
    lake(s, rng)
    crate_yard(s)
    shooting_range(s)
    planting(s, rng)
    arena(s)
    s.zone(264, 100, 288, 112, 'THE HILLS', 'THE HILLS')


def local(s, x, y):
    m = s.at(x, y)
    return m, m['index'], round(x - m['col'] * 24, 3), round(y - m['row'] * 24, 3)


def slab(s, x1, y1, x2, y2, level, name, mode='pad', base='beton_dark'):
    """A level floor laid in the land: walked at exactly `level`."""
    m, i, a, b = local(s, x1, y1)
    s.rec(m, 'STRUCT', i, a, b, round(a + x2 - x1, 3), round(b + y2 - y1, 3), round(level - .2, 3), level, 0, s.mat(m, name), 1, 0, 0,
          'footing=' + mode, 'snap=fixed', 'base=%d' % s.mat(m, base))


def paint(s):
    g = lambda *a: s.world.append('GROUND|' + '|'.join('%g' % v for v in a))
    g(X1, Y1, X2, Y2, 8, 4)
    g(246, 99, 291, 139, 3, 6)                                        # the hill is rough grass
    for a, b in zip(WAY, WAY[1:]):                                    # the way up, in gravel
        steps = int(math.dist(a, b) / 1.5) + 1
        for k in range(steps):
            x, y = a[0] + (b[0] - a[0]) * k / steps, a[1] + (b[1] - a[1]) * k / steps
            g(x - 1.1, y - 1.1, x + 1.1, y + 1.1, 6, .7)
    g(240, 118, 252, 124, 6, 1.5)                                     # in to the mine, and out of it to the lake
    g(288, 108, 300, 112, 6, 1.5)
    g(298, 108, 301, 134, 6, 1.2)
    g(LAKE[0] - 15, LAKE[1] - 11, LAKE[0] + 15, LAKE[1] + 11, 7, 2)
    g(298, 133, 330, 144, 0, 1)


def mine(s):
    """In from the mine head, a cavern in the middle of the hill, a black gallery, and out to the lake."""
    c = lambda op, *v: s.world.append('CAVE|%s|' % op + '|'.join('%g' % n for n in v))
    c('carve', 244, 121, 1.8, 266, 121, 1.8, 2.2, .25)
    c('carve', 270, 118, 3.1, 270, 118, 3.1, 4.4, .35)
    c('carve', 273, 116, 1.8, 294, 110, 1.8, 2.1, .25)
    c('carve', 268, 115, 1.6, 265, 106, 1.6, 1.8, .4)
    for x in range(246, 268, 3):
        c('flatten', x, 121, .5, x, 121, .5, 2.2)
    c('flatten', 270, 118, .5, 270, 118, .5, 4.4)
    for k in range(7):
        x, y = 274 + k * 3, 115.7 - k * .86
        c('flatten', x, y, .5, x, y, .5, 2.1)
    for k in range(4):
        x, y = 267.6 - k * .8, 113.8 - k * 2.4
        c('flatten', x, y, .5, x, y, .5, 1.8)
    # the shaft, and the landing in front of it
    c('carve', 270, 124.5, 1.6, 270, 124.5, 11.5, 1.9, 0)
    c('carve', 270, 122, 1.9, 270, 122, 1.9, 2.0, .1)
    c('flatten', 270, 122, .5, 270, 122, .5, 2.4)

    def inside(name, x, y, yaw=0.0, scale=1.0, solid=1, z=0.0):
        slot, w, d, h = s.models_by_name[name]
        m, i, a, b = local(s, x, y)
        s.rec(m, 'FIXTURE', i, slot, a, b, z, round(w * scale, 4), round(d * scale, 4), round(h * scale, 4), round(yaw, 4), solid, 'cave=1')

    def lamp(x, y, z=2.3, power=1.2, reach=8, kelvin=2200, gel=None):
        m, i, a, b = local(s, x, y)
        tail = [0, '', '', '', '', '', '', '', '', '', '', '', *gel] if gel else []
        s.rec(m, 'LIGHT', i, a, b, z, 0, 0, power, reach, kelvin, *tail, 'cave=1')

    for x in (250.5, 254.5, 258.5, 262.5):
        inside('mine_timber_set', x, 121, HALF, solid=0)
        inside('mine_lantern', x + .3, 122.3, 0, solid=0)
    for x in (252.4, 260.6):
        lamp(x, 121, 2.2, 1.2, 8)
    s.box(240, 119.9, 246, 122.1, .0, .03, 'rust', solid=0)
    for x in (249.5, 257.8):
        inside('mine_rail_straight', x, 121, HALF, solid=0, z=.02)
    s.piece(260, 241.2, 121, .02, 1.8, 8.28, .13, HALF, 0)
    inside('mine_ore_cart', 264.6, 121, HALF)
    for k, (x, y) in enumerate(((277, 114.9), (281.4, 113.6), (285.8, 112.3))):
        inside('mine_timber_set', x, y, HALF + .28, solid=0)
        inside('mine_lantern', x + .2, y + 1.2, 0, solid=0)
    lamp(279, 114.2, 2.2, 1.2, 8)
    lamp(286, 112.2, 2.2, 1.1, 8)
    # the cavern: a working face, with what they were digging for
    for name, x, y, yaw, scale in (('res_crystal_l', 273.2, 119.6, .4, 1.0), ('res_crystal_m', 272.6, 120.8, 1.9, 1.0), ('res_crystal_s', 273.2, 118.3, .7, 1.0),
                                   ('res_rock_low', 273.6, 117.7, 2.1, .7), ('mine_shelving', 267.1, 119.3, HALF, .9), ('mine_barrel', 266.9, 117.5, 0, .8),
                                   ('mine_crate', 267.6, 116.2, .3, .7), ('mine_muck_pile', 272.2, 115.6, .4, 1.0), ('mine_portable_generator', 271.3, 115, 0, .9)):
        inside(name, x, y, yaw, scale)
    inside('mine_pick', 272.4, 118.0, .6, solid=0)
    lamp(269, 117.4, 3.6, 1.5, 10, 2500)
    lamp(272.8, 119.2, 1.3, 1.3, 6, 6500, (.15, .75, 1.0))
    # the black gallery: no lamp, and the torch will not help
    m, i, a, b = local(s, 263.2, 105.0)
    m2, i2, a2, b2 = local(s, 264.01, 105.0)
    s.rec(m2, 'DARK', i2, 0, 8.6, 5.0, 15.0, .0, 5.0, '', '', '', 0)
    inside('cave_gem_pile_blue', 265.2, 106.4, .5, solid=0)
    inside('res_crystal_s', 264.6, 107.0, 1.4)
    lamp(265.2, 106.6, .7, .5, 3.5, 7000, (.15, .7, 1.0))
    # two suits on their hooks by the cage
    m, i, a, b = local(s, 267.3, 120.6)
    s.rec(m, 'HUNG_SUIT', i, a, b, 2.5, 0, 'cave=1')
    s.ambient('water_drip', 270, 118, 2.0, .6, 10)
    # ZONE heights are the world's, not the hill's: the drift floor is at .5 and the grass overhead at 9.5
    s.zone(246, 119.8, 264, 123, 'THE HILLS / the drift', 'NUMBER FIVE DRIFT', .5)
    s.zone(265.6, 113.8, 274.4, 120, 'THE HILLS / the cavern', level=.5)
    s.zone(264, 120, 274.4, 123, 'THE HILLS / the cavern', level=.5)
    s.zone(264, 104.5, 269, 113.8, 'THE HILLS / the black gallery', level=.5)
    s.zone(274.4, 108, 288, 117, 'THE HILLS / the lake drift', level=.5)


def lookout(s):
    """Up the shaft in the pit cage: a deck of grass on top of the hill, a rail round the drop, somewhere to sit."""
    m, i, a, b = local(s, LIFT[0], LIFT[1])
    s.rec(m, 'CARGO_LIFT', i, a, b, a + 3, b + 3, .52, TOP, 1.4, 'hills_cage', 'hills_cage_free', 'hills_cage_mm', 'hills_cage_down',
          'hills_cage_up', 'hills_cage_landed')
    s.terminal(272.6, 122.3, 0, 'PIT CAGE', 'STAND IN THE CAGE AND PRESS.', 'PRESS AGAIN TO SEND IT BACK.', 'hills_cage', PI)
    s.terminal(271.9, 122.3, 0, 'PIT CAGE', 'STAND IN THE CAGE AND PRESS.', 'PRESS AGAIN TO SEND IT BACK.', 'hills_cage', PI)
    m['records'][-1] += '|cave=1'
    for x in (267.5, 272.5):
        s.box(x - .04, 122.8, x + .04, 127.2, 0, 1.1, 'bronze', rail=1)
    s.box(267.5, 127.12, 272.5, 127.2, 0, 1.1, 'bronze', rail=1)
    s.model('out_bench', 265.2, 118.6, 0, 1.0, yaw=0)
    s.model('out_bench', 273.6, 118.0, 0, 1.0, yaw=PI)
    s.model('out_tent', 266.4, 115.6, 0, 1.0, yaw=.5)
    s.model('mine_lantern', 267.9, 114.6, 0, 1.0, yaw=0, solid=0)
    s.light(267.9, 114.6, .9, .9, 6, 2200)
    s.light(270, 121.8, 2.6, 1.0, 7, 3000)
    s.zone(264, 120, 276, 128, 'THE HILLS / the lookout', 'THE LOOKOUT', TOP)


def cafe(s):
    """A shopfront in one GLAZING record, on the lake. Open, with the lights on."""
    x1, y1, x2, y2, f = 296.5, 98.4, 309.5, 105.2, .6
    slab(s, x1 - .4, y1 - .4, x2 + .4, y2 + .4, f, 'terrazzo', 'foundation')
    h = 3.3
    s.box(x1, y1, x2, y1 + .3, 0, h, 'beton')
    s.box(x1, y1 + .3, x1 + .3, y2 - .3, 0, h, 'beton')
    s.box(x2 - .3, y1 + .3, x2, y2 - .3, 0, h, 'beton')
    s.box(x1, y2 - .3, x2, y2, 0, h, 'beton')
    m, i, a, b = local(s, x1, y2 - .3)
    s.rec(m, 'GLAZING', i, a + .6, b, a + 12.4, b + .3, 0, h, 'cols=8', 'rows=2', 'sill=0.4', 'head=2.8', 'door=3', 'door_head=2.2', 'look=dark-steel',
          'panes=cccccccccctccccc')
    s.box(x1 - .7, y1 - .5, x2 + .7, y2 + 1.4, h, h + .3, 'beton_dark')
    s.prim('wedge', 303, 98.0, h + .3, 4, 2, 1.1, 0, 'beton')
    s.box(x1 + 1.2, y1 + 1.5, x1 + 6.0, y1 + 2.1, 0, 1.05, 'timber')
    s.box(x1 + 1.1, y1 + 1.4, x1 + 6.1, y1 + 2.2, 1.05, 1.12, 'basalt')
    for name, x, y, z, yaw, scale in (('coffee_machine', x1 + 2.0, y1 + 1.8, 1.12, PI, .5), ('home_fridge', x1 + 7.2, y1 + .8, 0, PI, 1.0),
                                      ('store_shelf_wood', x1 + 2.2, y1 + .55, 0, PI, 1.0), ('store_shelf_wood', x1 + 3.2, y1 + .55, 0, PI, 1.0)):
        s.model(name, x, y, z, scale, yaw=yaw)
    for x, y in ((x1 + 2.3, y2 - 1.8), (x1 + 7.9, y2 - 1.9), (x1 + 10.8, y2 - 2.6)):
        s.model('wooden_table', x, y, 0, .8, yaw=0)
        s.loose('mug', x + .15, y, .82, .14)
        s.loose('mug', x - .2, y + .1, .82, .14)
        s.model('wooden_chair', x - .9, y, 0, .9, yaw=-HALF)
        s.model('wooden_chair', x + .9, y, 0, .9, yaw=HALF)
    for x in (x1 + 2.3, x1 + 6.5, x1 + 10.7):
        s.light(x, y1 + 3.6, h - .1, 1.2, 7, 2900)
    s.wear('polish', [(303, y2 - .5), (303, y1 + 3.2), (x1 + 1.6, y1 + 3.0)], 1.5, .9)          # door to counter, and along it
    s.sign(303, y2 + 1.42, h - .02, 5.0, .34, 'THE LAKE ROOM', 'coffee, and a window', 0)
    s.zone(x1, y1, x2, y2, 'THE HILLS / the lake cafe', 'THE LAKE ROOM')


def pump_house(s):
    """Brick, and somebody has been through the wall of it: one BREACH record."""
    x1, y1, x2, y2, f = 321.5, 98.4, 330.5, 104.6, .6
    slab(s, x1 - .2, y1 - .2, x2 + .2, y2 + .2, f, 'beton_dark', 'foundation')
    h = 3.2
    s.box(x1, y1, x2, y1 + .4, 0, h, 'beton_dark')
    s.box(x1, y1 + .4, x1 + .4, y2 - .4, 0, h, 'beton_dark')
    s.box(x2 - .4, y1 + .4, x2, y2 - .4, 0, h, 'beton_dark')
    s.box(x1, y2 - .4, x2, y2, 0, h, 'beton_dark')
    m, i, a, b = local(s, x1, y2 - .4)
    s.rec(m, 'BREACH', i, a + 2.0, b, a + 5.4, b + .4, 0, h, 'shape=ragged', 'head=2.6', 'rubble=24', 'seed=7')
    s.box(x1 - .4, y1 - .4, x2 + .4, y2 + .4, h, h + .25, 'beton')
    s.model('mine_dewatering_pump', x1 + 6.4, y1 + 1.7, 0, 1.0, yaw=0)
    s.model('tank_system', x1 + 1.6, y1 + 1.6, 0, 1.0, yaw=0)
    s.model('mine_water_main', x1 + 4.2, y1 + 1.3, 0, 1.0, yaw=0)
    s.light(x1 + 4.5, y1 + 2.6, h - .1, 1.3, 8, 3300)
    m, i, a, b = local(s, x1 + 4, y2 + 1.6)
    s.rec(m, 'WET', i, a, b, 2.2, .9, 1)
    s.wear('oil', [(x1 + 6.4, y1 + 2.4)], 2.2)
    s.wear('dust', [(x1 + 1.2, y1 + 3.2), (x1 + 1.2, y2 - 1.2)], 2.0, .9)
    s.zone(x1, y1, x2, y2, 'THE HILLS / the pump house')


def lake(s, rng):
    cx, cy, rx, ry = LAKE
    s.water(cx - rx - 1.5, cy - ry - 1.5, cx + rx + 1.5, cy + ry + 1.5, -.5, .18)
    # a jetty on stilts from the north shore
    slab(s, 314.2, 105.6, 315.8, 113.8, .7, 'timber', 'stilts', 'timber')
    s.model('out_bench', 315.0, 112.9, 0, .8, yaw=HALF)
    for k in range(70):
        a = rng.uniform(0, 2 * PI)
        r = rng.uniform(.86, 1.12)
        x, y = cx + math.cos(a) * rx * r, cy + math.sin(a) * ry * r
        if 312 < x < 317.5 and y < 115:
            continue
        s.model(rng.choice(('tall_grass_l', 'tall_grass_m', 'grass_c')), x, y, 0, rng.uniform(.9, 1.5), solid=0)
    for x, y, scale in ((308, 124.6, .7), (326.5, 122.8, .8), (327.5, 111, .6)):
        s.model('rock_mid', x, y, 0, scale)
    s.zone(304, 112, 330, 119, 'THE HILLS / the lake', 'THE LAKE')


def crate_yard(s):
    """Shove the crate and it slides till the kerb stops it, on the plate; the lock-up stands open while it rests there."""
    slab(s, 242.6, 135.4, 255.4, 143.4, .5, 'beton')
    s.box(242.6, 143.0, 250, 143.4, 0, .7, 'ember')                    # the kerb that stops it
    for x in (244.5, 247.5):
        m, i, a, b = local(s, x, 138.5)
        s.rec(m, 'CRATE', i, a, b, .5, 1)
    m, i, a, b = local(s, 247.5, 142.5)
    s.rec(m, 'CRATE_PLATE', i, a, b, 'hills_weight')
    s.rec(m, 'CRATE_RESET', i, 'hills_crates_home')
    s.terminal(243.3, 136.2, 0, 'CRATE YARD', 'WEIGHT ON THE PLATE OPENS THE LOCK-UP.', 'PRESS TO PUT THE CRATES BACK.', 'hills_crates_home', -HALF, 0)
    # the lock-up
    x1, y1, x2, y2, h = 250.5, 137.5, 255.2, 143.2, 2.9
    s.box(x1, y1, x2, y1 + .3, 0, h, 'beton_dark')
    s.box(x1, y2 - .3, x2, y2, 0, h, 'beton_dark')
    s.box(x2 - .3, y1 + .3, x2, y2 - .3, 0, h, 'beton_dark')
    s.box(x1, y1 + .3, x1 + .3, 139.5, 0, h, 'beton_dark')
    s.box(x1, 141.5, x1 + .3, y2 - .3, 0, h, 'beton_dark')
    s.box(x1, 139.5, x1 + .3, 141.5, 2.5, h, 'beton_dark')
    s.box(x1 - .3, y1 - .3, x2 + .3, y2 + .3, h, h + .25, 'beton')
    m, i, a, b = local(s, x1 + .15, 139.5)
    s.rec(m, 'DOOR', i, b, b + 2, a, .5, 0, 0, 0, 0, 0, 'hills_weight', 1, '', '', '', '', '', 1, 'LOCK-UP', 'PUT WEIGHT ON THE PLATE', 1, '', '', 3, 1)
    for name, x, y, yaw in (('store_shelf_metal', 252.6, 138.2, PI), ('mine_crate', 254.0, 142.0, .2), ('store_shelf_metal', 254.4, 140.2, HALF)):
        s.model(name, x, y, 0, 1.0, yaw=yaw)
    for x, kind in ((252.2, 0), (253.2, 0)):
        m, i, a, b = local(s, x, 141.6)
        s.rec(m, 'PICKUP', i, kind, a, b)
    s.wear('dust', [(253.6, 138.6), (253.6, 142.2)], 2.6, .9)
    s.light(252.8, 140.4, h - .1, 1.1, 6, 3400)
    s.light(246.5, 140.0, 4.0, 1.0, 8, 3200)
    s.zone(242.6, 135.4, 255.4, 143.4, 'THE HILLS / the crate yard', 'THE CRATE YARD')


def shooting_range(s):
    """Every gun in the game on one bench, its rounds beside it, and things to hit at 8, 16 and 24 metres."""
    slab(s, 299.0, 133.6, 304.6, 143.4, .5, 'beton')
    for y in (133.9, 143.1):
        for x in (299.3, 304.3):
            s.box(x - .12, y - .12, x + .12, y + .12, 0, 2.9, 'bronze')
    s.box(298.7, 133.3, 304.9, 143.7, 2.9, 3.1, 'beton_dark')
    s.box(303.5, 134.2, 304.2, 142.8, 0, .92, 'timber')
    for k, (gun, rounds) in enumerate(((5, 2), (4, 3), (6, 1), (7, 8))):
        y = 135.4 + k * 2.1
        for kind, dy in ((gun, 0), (rounds, .7)):
            m, i, a, b = local(s, 303.85, y + dy)
            s.rec(m, 'PICKUP', i, kind, a, b, .96)
        s.box(304.2, y + 1.3, 304.3, y + 1.4, 0, 2.0, 'bronze') if k < 3 else None
        s.light(302.4, y + .3, 2.8, 1.0, 6, 3600)
        # cans and bottles near, panes in the middle, crates far
        s.box(311.6, y - .5, 312.0 - .01, y + .9, 0, 1.0, 'timber')
        for j in range(4):
            s.loose('glass_bottle' if j % 2 else 'mug', 311.8, y - .3 + j * .33, 1.0, 1.0 if j % 2 else .16)
        s.box(319.9, y - .5, 320.1, y - .44, 0, 2.0, 'bronze')
        s.box(319.9, y + .84, 320.1, y + .9, 0, 2.0, 'bronze')
        s.pane(319.98, y - .44, 320.01, y + .84, .7, 2.0)
        for j in range(3):
            s.loose('store_wooden_crate', 328.0, y + .2, j * .42, 1.0, .1 * j)
    for y in (133.4, 143.6):
        s.box(305, y - .1, 330, y + .1, 0, 1.0, 'beton_dark')
    s.sign(298.68, 138.5, 2.55, 3.4, .5, 'THE RANGE', 'every gun, and something to hit', -HALF)
    s.zone(299, 133.6, 311.9, 143.4, 'THE HILLS / the range', 'THE RANGE')


def arena(s):
    """Deathmatch over all eight tiles: a spawn in every place worth holding, and the guns on the range for whoever gets there.
    Nobody starts in sight of the bench. The engine takes the SPAWNs of every tile that touches (docs/Systems/multiplayer.md)."""
    ground = lambda x, y: land(x, y) + .5
    start = s.at(303, 102)['index']
    s.world.append('MULTIPLAYER|deathmatch=1|coop=1|dmmap=%d|maxplayers=8|fraglimit=20|timelimit=10|friendlyfire=0' % start + waterworks.MULTIPLAYER)
    s.world += [waterworks.SHIFT] + waterworks.shift_says() + waterworks.JOBS
    for x, y, z, yaw in ((303, 103, .6, 90), (327, 102.6, .6, 90), (315, 108, .7, 90), (270, 117, .5, 0), (268.6, 117.6, TOP, -90),
                         (242.2, 121, .5, 0), (245, 137, .5, 60), (280, 135, None, 0), (296.5, 110.5, None, 45), (326, 127, None, 135),
                         (246, 101, None, 45), (292, 140, None, -60)):
        m, i, a, b = local(s, x, y)
        s.world.append('SPAWN|map=%d|x=%g|y=%g|z=%g|yaw=%g|team=0' % (i, a, b, ground(x, y) if z is None else z, yaw))


def planting(s, rng):
    keep = [(240, 117, 254, 125), (244.5, 99.5, 247.5, 102.5), (324.5, 125.5, 327.5, 128.5), (290.5, 138.5, 293.5, 141.5), (242, 134, 256, 144), (295, 97, 311, 108), (320, 97, 332, 108), (287, 106, 302, 114), (298, 132, 336, 144),
            (301, 104, 333, 130), (297, 108, 303, 134), (262, 111, 277, 129)]
    placed = []
    for names, count, gap, scale, solid in ((('pine_a', 'pine_b', 'pine_a', 'oak_a', 'oak_c'), 46, 2.3, (.7, 1.15), 1),
                                            (('bush_a', 'bush_b', 'fern_a', 'fern_big', 'rock_mossy'), 46, .8, (.8, 1.3), 0),
                                            (('grass_patch', 'grass_b', 'tall_grass_l', 'grass_a'), 130, .3, (.8, 1.3), 0)):
        done = tries = 0
        while done < count and tries < count * 40:
            tries += 1
            x, y = rng.uniform(X1 + 1, X2 - 1), rng.uniform(Y1 + 1, Y2 - 1)
            if way_at(x, y)[0] < 2.0 + gap * .4 or any(a < x < c and b < y < d for a, b, c, d in keep) or \
                    any((x - a) ** 2 + (y - b) ** 2 < (gap + g) ** 2 for a, b, g in placed):
                continue
            s.model(rng.choice(names), x, y, 0, rng.uniform(*scale), solid=solid)
            placed.append((x, y, gap))
            done += 1
    s.model('rock_big', 248.6, 126.4, -.5, 1.0, yaw=.4)
    s.model('rock_big', 248.2, 116.2, -.5, .9, yaw=2.0)
