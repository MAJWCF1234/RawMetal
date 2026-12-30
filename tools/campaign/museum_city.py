"""The city round the museum: roads with traffic, a parking lot, a gas station, a neighbourhood, a works, a rail
halt, a mine head, a scrapyard and a building site. Every big model of the library is somewhere in it, doing its job.
make_museum.py calls build(); coordinates are world metres, x east, y south.
"""
import math, os

PI, HALF = math.pi, math.pi / 2
FACE = {'S': PI, 'N': 0.0, 'E': -HALF, 'W': HALF}
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


class City:
    def __init__(self, s, models, rng):
        self.s, self.rng = s, rng
        self.models = {n: (slot, w, d, h, front) for slot, n, w, d, h, front in models}
        self.used = set()
        self.clips = set()

    def put(self, name, x, y, face='S', z=0.0, solid=1, scale=1.0):
        slot, w, d, h, front = self.models[name]
        self.used.add(name)
        self.s.piece(slot, x, y, z, w * scale, d * scale, max(h, .01) * scale, front + FACE[face], solid)

    def road(self, x1, y1, x2, y2):
        self.s.box(x1, y1, x2, y2, -.3, .02, 'nightwall')

    def pavement(self, x1, y1, x2, y2):
        self.s.box(x1, y1, x2, y2, -.3, .1, 'beton')

    def sound(self, name, x, y, volume, reach, every=0, spread=0):
        m = self.s.at(x, y)
        self.s.rec(m, 'AMBIENT', m['index'], name, round(x - m['col'] * 24, 2), round(y - m['row'] * 24, 2), 1.4, volume, reach,
                   1 if every else 0, every or '', spread or '', '', '')

    def mesh_width(self, name):
        xs = []
        with open(os.path.join(ROOT, 'src', 'assets', 'library', name + '.obj'), encoding='utf-8', errors='replace') as f:
            for line in f:
                if line.startswith('v '):
                    xs.append(float(line.split()[1]))
        return max(xs) - min(xs)

    def drive(self, tag, name, x, y, heading, run, speed, head_start):
        """One car of a stream: it covers `run` metres and starts again where the next map's car set off."""
        slot, w, d, h, front = self.models[name]
        self.used.add(name)
        m = self.s.at(x, y)
        clip = '%s_%d' % (tag, m['index'])
        seconds = round(run / speed, 3)
        turn = round(math.degrees(PI - front), 1)             # nose along the road, whichever way the mesh was made
        self.s.rec(m, 'ANIM', m['index'], clip, 'model:%d' % slot, seconds, 1)
        self.s.rec(m, 'ANIM_KEY', m['index'], clip, 'root', 0, 0, 0, 0, 0, turn, 0, 0)
        self.s.rec(m, 'ANIM_KEY', m['index'], clip, 'root', seconds, 0, 0, run, 0, turn, 0, 0)
        scale = round(w / self.mesh_width(name), 4)
        self.s.rec(m, 'ANIM_SPAWN', m['index'], clip + '_car', clip, round(x - m['col'] * 24, 3), round(y - m['row'] * 24, 3), .02,
                   heading, '', 1, 0, head_start, 0, 0, 0, scale)


def streets(c):
    s = c.s
    # the avenue, east to west, in front of the park
    c.road(0, 150, 240, 160)
    for y1, y2 in ((148, 150), (160, 162)):
        c.pavement(0, y1, 196, y2)
        c.pavement(208, y1, 240, y2)
    for x in range(2, 238, 6):
        s.box(x, 154.9, x + 3, 155.1, .02, .03, 'limewash', solid=0)
    for y in range(150, 160, 2):                                   # the crossing at the museum's front walk
        s.box(43.5, y + .4, 52.5, y + 1.4, .02, .035, 'limewash', solid=0)
    # the east street, north from the avenue
    c.road(198, 0, 206, 150)
    c.pavement(196, 0, 198, 148)
    c.pavement(206, 0, 208, 148)
    for y in range(3, 146, 6):
        s.box(201.9, y, 202.1, y + 3, .02, .03, 'limewash', solid=0)
    # traffic: one car every 48 m in each lane
    for n, x in enumerate(range(0, 240, 48)):
        c.drive('east', 'car_a', x + .01, 157.5, 0, 48, 8.0, 0)
        c.drive('west', 'car_b', x + 47.99, 152.5, 180, 48, 9.0, 2.5)
    for y in (0, 48, 96):
        c.drive('south', 'car_c', 200.0, y + .01, 90, 48, 7.0, 1.0)
        c.drive('north', 'car_b', 204.0, y + 47.99, 270, 48, 6.0, 4.0)
    for x in range(12, 240, 24):
        c.put('lamp_street', x, 148.6, 'S', .1)
        c.put('lamp_street', x + 12 if x + 12 < 240 else x, 161.4, 'N', .1)
        s.light(x, 149.6, 5.6, .9, 9, 3000)
        c.sound('car_pass', x, 155, .5, 22, 7, 9)
    for x in range(24, 240, 48):
        c.sound('street_day', x, 156, .3, 20)
    for y in range(24, 140, 48):
        c.sound('car_pass_fast', 202, y, .4, 22, 11, 12)
    c.sound('car_horn', 150, 152, .35, 20, 23, 31)
    c.sound('siren_far', 20, 186, .3, 24, 55, 60)


def parking(c):
    """The museum's own lot, south of the Collection's side doors."""
    s = c.s
    c.road(100, 100, 134, 142)
    c.pavement(113, 96.8, 123, 104)                                 # from the doors
    c.road(110, 142, 122, 148)                                      # the way out to the avenue
    for row, (y, face) in enumerate(((108, 'S'), (121, 'N'), (130, 'S'))):
        for k in range(10):
            x = 102 + k * 3.2
            s.box(x - 1.55, y - 3.2, x - 1.45, y + 3.2, .02, .03, 'limewash', solid=0)
            if (k * 7 + row * 3) % 10 < 6:
                c.put(('car_a', 'car_b', 'car_c')[(k + row) % 3], x, y, face)
    c.put('service_van', 130.5, 139, 'W')
    c.put('ticket_gate', 112, 141, 'S')
    c.put('trash_can', 114, 103, 'S')
    for x, y in ((106, 114.5), (126, 114.5), (106, 136), (126, 136)):
        c.put('lamppost', x, y, 'S')
        s.light(x, y, 7.0, 1.1, 11, 3600)
    c.sound('car_door', 112, 120, .45, 12, 14, 18)
    s.sign(118, 104.2, 2.4, 4.4, .6, 'MUSEUM PARKING', 'the doors are straight ahead', 0)
    s.zone(100, 100, 134, 142, 'CITY / the museum car park')


def gas_station(c):
    s = c.s
    c.road(138, 112, 192, 148)
    for x in (150, 170):
        for y in (124, 136):
            s.box(x - .2, y - .2, x + .2, y + .2, 0, 4.4, 'beton')
    c.put('gas_canopy', 160, 130, 'S', 4.4, solid=0)
    for x in (153, 167):
        s.box(x - .5, 127.5, x + .5, 132.5, 0, .18, 'beton')
        for y in (128.8, 131.2):
            c.put('fuel_pump', x, y, 'E', .18)
        s.light(x, 130, 4.2, 1.4, 8, 4800)
    c.put('car_b', 156, 130, 'N')
    c.put('car_c', 170.5, 130, 'S')
    c.put('gas_store', 182, 108.5, 'S')                             # walk in: it is a shop
    c.put('gas_sign', 141, 146, 'S')
    c.put('vending_machine', 174, 118, 'S')
    c.put('trash_can', 172.5, 118, 'S')
    for k in range(4):
        c.put('tire', 187 + k * .5, 119 + (k % 2) * .5, 'S', solid=0)
    c.put('dumpster', 143, 104, 'E')
    c.sound('car_engine', 156, 130, .3, 9)
    s.light(182, 109, 3.2, 1.2, 9, 4200)
    s.sign(143, 147.0, 2.2, 3.4, .6, 'DEPTH FUEL', 'open all night', 0, )
    s.zone(138, 100, 192, 148, 'CITY / the gas station')


def house(c, x, y, w, d, wall, roof, n):
    """A house you can walk into: walls with a door and windows, a pitched roof, a few things inside. Faces north."""
    s = c.s
    s.box(x, y, x + w, y + d, -.3, .06, 'timber')
    door = x + w / 2
    # front (north) with a doorway and two windows
    for a, b in ((x, door - .8), (door + .8, x + w)):
        s.box(a, y, b, y + .22, 0, .9, wall)
        s.box(a, y, b, y + .22, 2.1, 3.0, wall)
        mid = (a + b) / 2
        for p, q in ((a, mid - .7), (mid + .7, b)):
            s.box(p, y, q, y + .22, .9, 2.1, wall)
        s.pane(mid - .7, y + .08, mid + .7, y + .14, .9, 2.1)
    s.box(door - .8, y, door + .8, y + .22, 2.35, 3.0, wall)
    s.box(x, y + d - .22, x + w, y + d, 0, 3.0, wall)
    for a in (x, x + w - .22):
        s.box(a, y + .22, a + .22, y + d - .22, 0, .9, wall)
        s.box(a, y + .22, a + .22, y + d - .22, 2.1, 3.0, wall)
        s.box(a, y + .22, a + .22, y + d / 2 - .9, .9, 2.1, wall)
        s.box(a, y + d / 2 + .9, a + .22, y + d - .22, .9, 2.1, wall)
        s.pane(a + .08, y + d / 2 - .9, a + .14, y + d / 2 + .9, .9, 2.1)
    s.box(x - .1, y - .1, x + w + .1, y + d + .1, 3.0, 3.12, 'beton')
    s.prim('wedge', x + w / 2, y + d / 2, 3.12, w + .5, d + .6, 1.7 + (n % 3) * .3, 0, roof, solid=0)
    furniture = [('home_sofa', 'home_bed', 'home_dresser'), ('fur_desk_worn', 'office_chair', 'office_bookcase'), ('wooden_table', 'wooden_chair', 'bookcase')]
    names = [f for f in furniture[n % 3] if f in c.models] or ['wooden_table', 'wooden_chair', 'bookcase']
    spots = [(x + 1.4, y + d - 1.3), (x + w - 1.4, y + d - 1.3), (x + w - 1.3, y + 1.6)]
    for name, (px, py) in zip(names, spots):
        c.put(name, px, py, 'N', .06)
    s.light(x + w / 2, y + d / 2, 2.7, 1.0, 6, 2800)
    # the plot: a path to the pavement, a bush or two, a fence at the side
    s.box(door - .7, 162, door + .7, y, -.3, .08, 'limewash')
    for px in (x - 1.2, x + w + 1.2):
        c.put(('bush_a', 'bush_b', 'bush_c')[n % 3], px, y + .5, 'S', solid=0)
    for k in range(4):
        c.put('fence_wood', x - 2.0, y + .6 + k * 2.2, 'E', solid=0)


def neighbourhood(c):
    s = c.s
    walls = ['limewash', 'oxblood', 'render', 'mint', 'beton', 'timber']
    roofs = ['rust', 'basalt', 'oxblood', 'verdigris', 'beton_dark']
    x, n = 6.0, 0
    while x < 128:
        if n == 4:                                                  # the old cottage among the new houses
            c.put('cottage', x + 8, 177, 'N')
            x += 20
            n += 1
            continue
        w = 8.0 + (n % 3)
        house(c, x, 167.0 + (n % 2) * 1.5, w, 8.0 + (n % 2), walls[n % len(walls)], roofs[n % len(roofs)], n)
        if n % 2 == 0:
            c.put(('car_a', 'car_b', 'car_c')[n % 3], x + w + 2.6, 170, 'N')
        x += w + 5.4
        n += 1
    for k in range(18):
        c.put(('oak_a', 'oak_b', 'oak_c', 'leafy_a', 'aspen_a', 'aspen_b')[k % 6], 6 + k * 7.4, 186 + (k % 3) * 1.6, 'S')
    for x in (20, 70, 120):
        c.sound('suburb_birds', x, 176, .35, 18)
    s.zone(0, 163, 140, 192, 'CITY / the neighbourhood', 'MAPLE STREET')


def warehouse(c, x1, y1, x2, y2):
    """A warehouse built from walls, so you walk in: two tall doors, a roof, racking, a forklift."""
    s = c.s
    s.box(x1, y1, x2, y2, -.3, .05, 'beton_dark')
    mid = (x1 + x2) / 2
    for y in (y1, y2 - .3):
        s.box(x1, y, mid - 2.2, y + .3, 0, 6.0, 'render')
        s.box(mid + 2.2, y, x2, y + .3, 0, 6.0, 'render')
        s.box(mid - 2.2, y, mid + 2.2, y + .3, 4.2, 6.0, 'rust')
    for x in (x1, x2 - .3):
        s.box(x, y1 + .3, x + .3, y2 - .3, 0, 6.0, 'render')
    s.prim('wedge', mid, (y1 + y2) / 2, 6.0, x2 - x1 + .6, y2 - y1 + .6, 2.4, 0, 'rust', solid=0)
    for k in range(int((x2 - x1 - 4) // 3.4)):
        x = x1 + 2.4 + k * 3.4
        if abs(x - mid) > 3.0:
            c.put('metal_shelf', x, y1 + 1.0, 'S', .05)
            c.put('packing_crate', x, y2 - 1.4, 'N', .05)
    c.put('forklift', mid + 3.5, (y1 + y2) / 2, 'W', .05)
    c.put('pallet', mid - 3.5, (y1 + y2) / 2, 'S', .05)
    for x in (x1 + 5, x2 - 5):
        s.light(x, (y1 + y2) / 2, 5.2, 1.4, 10, 4400)


def works(c):
    """The industrial district north of the museum: yards you cross, sheds you enter, the big stacks behind."""
    s = c.s
    c.road(122, 22, 196, 30)
    # the walk-in ones face the road
    c.put('ind_hall', 136, 38, 'N')
    c.put('ind_shed', 152, 36, 'N')
    c.put('ind_works', 170, 38, 'N')
    c.put('ind_cargo_open', 186, 34, 'N')
    warehouse(c, 146, 6, 170, 19)
    # the painted shells and tall plant stand along the north edge
    c.put('ind_warehouse', 226, 9, 'S')
    c.put('ind_long', 226, 28, 'S')
    c.put('ind_annex', 126, 9, 'S')
    c.put('ind_block', 188, 12, 'S')
    c.put('ind_tower', 226, 44, 'N') if False else c.put('ind_tower', 214, 12, 'S')
    c.put('ind_hut', 178, 18, 'S')
    c.put('ind_stack', 140, 12, 'S')
    c.put('ind_cooling', 176, 6, 'S')
    c.put('ind_reservoir', 214, 38, 'S')
    c.put('ind_pipe_arch', 162, 26, 'E')
    for k in range(5):
        c.put('ind_fence', 124 + k * 6, 20.6, 'E')
        c.put('ind_barrier_wall', 128 + k * 11, 31.2, 'E')
    c.put('container_closed', 190, 44, 'E')
    c.put('container_open', 181, 44, 'E')
    for x, y in ((130, 21), (158, 31), (184, 21)):
        c.put('pole_light', x, y, 'S')
        s.light(x, y + 1.5, 7.0, 1.2, 12, 3800)
    c.sound('mechanical', 136, 30, .4, 14)
    c.sound('metal_bang', 170, 30, .4, 18, 17, 25)
    s.zone(122, 2, 196, 46, 'CITY / the works', 'THE WORKS')


def rail_halt(c):
    s = c.s
    s.box(210, 50, 238, 96, -.3, .03, 'basalt')
    for x in (219.0, 231.0):
        for k in range(6):
            c.put('mine_rail_straight', x, 54 + k * 8.0, 'S', .03, solid=0)
    c.put('metro_car', 219.0, 66, 'S', .1)
    c.put('scrap_train_car', 231.0, 82, 'S', .1)
    s.box(222, 52, 227.4, 94, 0, .5, 'beton')
    s.box(221.8, 52, 222, 94, .5, .52, 'ember', solid=0)
    for y in (58, 70, 82):
        c.put('bench', 224.6, y, 'W', .5)
        c.put('billboard', 226.9, y + 5, 'W', .5, solid=0)
        s.box(223.0, y - 2.2, 223.2, y - 2.0, .5, 3.4, 'bronze')
        s.box(222.4, y - 3.4, 227.0, y + 1.4, 3.4, 3.56, 'rust', solid=0)
        s.light(224.6, y, 3.2, 1.0, 7, 4000)
    s.stair(223.5, 94, 225.9, 95.5, 0, .5, 3, 1, 0)
    c.put('ticket_gate', 212, 94, 'N')
    c.sound('metal_creak', 231, 82, .4, 16, 13, 17)
    s.sign(224.6, 94.2, 2.4, 3.4, .55, 'MUSEUM HALT', 'platform 1', 0)
    s.zone(210, 50, 238, 96, 'CITY / the rail halt')


def mine_head(c):
    s = c.s
    s.box(209, 98, 238, 146, -.3, .02, 'rust')
    c.put('mine_headframe', 216, 106, 'S')
    c.put('mine_tunnel_straight', 232, 104, 'S')                    # walk through
    c.put('mine_entrance', 232, 114, 'S')
    c.put('mine_tunnel_tee', 218, 138, 'S')
    c.put('mine_timber_lining', 232, 135, 'S')
    c.put('mine_shield_ring', 224, 122, 'S')
    c.put('mine_shaft_ladder', 213, 107, 'E')
    for k in range(3):
        c.put('mine_rail_straight', 226, 108 + k * 8, 'S', .02, solid=0)
    c.put('mine_rail_curve', 224, 133, 'S', .02, solid=0)
    c.put('mine_rail_switch', 220, 117, 'S', .02, solid=0)
    c.put('mine_ore_cart', 226, 112, 'S', .1)
    c.put('mine_ore_cart', 226, 118, 'S', .1)
    c.put('cave_rock_4m_a', 213, 122, 'S')
    c.put('cave_rock_4m_b', 235, 129, 'S')
    c.put('cave_oldcity_dais', 213, 131, 'S')
    c.put('cave_calcified_tree', 213, 131, 'S', 1.2)
    c.put('dead_tree_a', 236, 144, 'S')
    s.light(216, 108, 6.0, 1.2, 10, 2600)
    s.light(232, 104, 2.6, .9, 6, 2400)
    c.sound('metal_moan', 216, 106, .45, 18, 15, 20)
    s.zone(209, 98, 238, 146, 'CITY / the mine head', 'NUMBER FOUR SHAFT')


def scrapyard(c):
    s = c.s
    s.box(144, 164, 192, 192, -.3, .02, 'rust')
    c.put('scrap_foundry_shed', 154, 177, 'N')                      # walk in
    c.put('scrap_shack', 168, 172, 'N')                             # walk in
    c.put('scrap_shack', 176, 178, 'W')
    c.put('scrap_van_husk', 184, 170, 'E')
    c.put('bus_wreck', 178, 187, 'S')
    c.put('scrap_cable_pole', 146, 165, 'S')
    c.put('scrap_cable_pole', 190, 165, 'S')
    for k in range(5):
        c.put('scrap_drum', 163 + k * 1.1, 183 + (k % 2), 'S')
    c.put('scrap_burn_barrel', 170, 180, 'S')
    m = s.at(170, 180)
    s.emitter(170, 180, .9, 0, 0, .6, 1.0, .3, .6, 20, 8, 1, '')
    s.light(170, 180, 1.4, 1.2, 8, 1900)
    # Something is coming up behind the bus, and there is a man for that. He starts when you are near enough to watch.
    for name, x, y, yaw, scale in (('cave_fungus_bulbs', 171.6, 187.6, .5, .6), ('cave_fungus_funnel', 169.9, 188.4, 2.1, .42),
                                   ('cave_nest_pod', 172.9, 186.7, 1.2, .7), ('cave_nest_pod', 170.6, 187.0, 3.0, .5),
                                   ('grow_fungal_tower', 168.7, 187.5, .4, 1.0), ('grow_polyp_spire', 170.9, 188.7, 1.9, .85), ('grow_spore_pod', 167.8, 186.0, 2.6, .8),
                                   ('grow_slime_blob', 169.0, 184.9, .9, .3), ('grow_angler_plant', 172.2, 189.0, 3.6, .9), ('grow_alien_fungus', 166.6, 187.6, 0, .6)):
        s.model(name, x, y, 0, scale, yaw, solid=0)
    # Three more over by the fence, with a drum that goes off. Well out of his way: he would set it off before anybody had walked over.
    for name, x, y, yaw, scale in (('grow_spore_pod', 185.9, 180.2, 1.2, .8), ('grow_slime_blob', 188.7, 180.0, .4, .3), ('grow_fungal_tower', 187.2, 183.6, 2.2, 1.0)):
        s.model(name, x, y, 0, scale, yaw, solid=0)
    m = s.at(187.5, 180.5)
    _, lx, ly = s.local(187.5, 180.5)
    m.setdefault('drums', set()).add((int(lx), int(ly)))
    m = s.at(171.4, 183.6)
    i = m['index']
    s.clock(m, 'city_burner_clock')
    n = s.actor(m, 'city_burner_clock', 16, [(0, 171.4, 183.6, 0, 0, 0, 0), (60000, 171.4, 183.6, 0, 0, 0, 1)])
    s.rec(m, 'ACTOR_AI', i, n, 3, '', 1.1, 2, 6)
    s.rec(m, 'ACTOR_FACTION', i, n, 5, 'city_burner')
    s.rec(m, 'ACTOR_GUARD', i, n, 9, .6, 600, 7000, '')
    s.rec(m, 'ACTOR_WEAPON', i, n, 3, 650, 1000, 5.2, 18)
    s.rec(m, 'ACTOR_ROLE', i, n, 7)
    _, lx, ly = s.local(171.4, 183.6)
    s.rec(m, 'ACTOR_PATROL', i, n, lx, ly, 0, 60000, 0)
    s.rec(m, 'ACTOR_HEALTH', i, n, 90, 'city_burner_hurt', 'city_burner_down')
    # The man with the plate, in the open north of the shed. He minds his own business until the terminal says otherwise, and he gets up again.
    m = s.at(161, 167.4)
    i = m['index']
    s.clock(m, 'city_riot_clock')
    n = s.actor(m, 'city_riot_clock', 17, [(0, 161, 167.4, 0, -PI / 2, 0, 0), (60000, 161, 167.4, 0, -PI / 2, 0, 1)])
    s.rec(m, 'ACTOR_AI', i, n, 3, '', 1.3, 2, 6)
    s.rec(m, 'ACTOR_FACTION', i, n, 5, 'city_riot')
    s.rec(m, 'ACTOR_STANCE', i, n, 'city_riot_spar')
    s.rec(m, 'ACTOR_GUARD', i, n, 12, .3, 900, 5000, '')
    s.rec(m, 'ACTOR_WEAPON', i, n, 1, 650, 1000, 9, 18)
    s.rec(m, 'ACTOR_ROLE', i, n, 6)
    _, lx, ly = s.local(161, 167.4)
    s.rec(m, 'ACTOR_PATROL', i, n, lx, ly, 0, 60000, -PI / 2)
    s.rec(m, 'ACTOR_HEALTH', i, n, 90, 'city_riot_hurt', 'city_riot_down')
    s.rec(m, 'ACTOR_RISE', i, n, 6)
    s.light(157, 167, 4.2, 1.3, 9, 3400)
    s.terminal(152, 169.2, 0, 'THE PLATE', 'HE STOPS WHAT YOU PUT IN FRONT OF HIM. MIND HIS SHINS.', 'E: HE STARTS / STOPS', 'city_riot_spar', PI)
    c.sound('metal_tapping', 154, 177, .35, 10)
    s.zone(144, 164, 192, 192, 'CITY / the scrapyard')


def building_site(c):
    s = c.s
    s.box(210, 164, 238, 192, -.3, .02, 'beton_dark')
    c.put('bld_garage_frame', 218, 168, 'S')
    c.put('bld_stairs_landing', 230, 172, 'S')
    c.put('bld_tunnel_cross', 218, 182, 'S')
    c.put('bld_tunnel_tee', 229, 184, 'S')
    for k in range(5):
        c.put('bld_pillar_tall', 212 + k * 3.0, 175, 'S')
    c.put('bld_pipe_riser_tall', 236, 178, 'W')
    c.put('bld_ladder', 213, 167.8, 'S', solid=0)
    c.put('pwr_coolant_main', 224, 189.5, 'E')
    c.put('brick_pile', 235, 190, 'S')
    s.light(224, 176, 6.0, 1.1, 12, 5000)
    s.zone(210, 164, 238, 192, 'CITY / the building site')


def build(s, models, big, rng):
    c = City(s, models, rng)
    s.world.append('GROUND|0|144|240|192|5|2')
    streets(c)
    parking(c)
    gas_station(c)
    neighbourhood(c)
    works(c)
    rail_halt(c)
    mine_head(c)
    scrapyard(c)
    building_site(c)
    # whatever big thing is not yet in a scene stands in the park among the trees
    missing = sorted(big - c.used)
    for k, name in enumerate(missing):
        c.put(name, 100 + (k % 4) * 8, 168 + (k // 4) * 8, 'S')
    print('city: %d of %d big models in scenes; left for the green: %s' % (len(big) - len(missing), len(big), missing or 'none'))
