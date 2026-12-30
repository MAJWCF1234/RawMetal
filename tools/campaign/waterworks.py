"""The Waterworks: everything new since v1.9.18, working, in one place. Both Starter Maps have it.

Three rooms: two of them 24 m by 48, and the Claim beside the second (at the end of this file). The first is wet: a river going round and round an island, a diving tower up a ladder, and a pump
room with nothing in it to breathe. The second is dry: drums and a steel door to dent, a wooden door to burn, a guard to
knock over, and a brute in a pen with things to throw, which you look down at from a gantry it cannot climb.

make_museum.py builds it at the end of the park's cross walk; make_starter_map.py south of SHOWCASE: PHYSICS. This file
only knows its own rooms, in their own metres (y grows south), through the small Room below.
"""
import math

PI, HALF = math.pi, math.pi / 2
S, E, N, W = 0, 1, 2, 3                      # the way a PRIM faces
CEILING = 8.0
MATERIALS = ('basalt', 'limewash', 'mint', 'verdigris', 'bronze', 'brass', 'render', 'rust', 'lamp')
BRICK, TIMBER, GLASS, RUBBER = 10, 12, 17, 18


class Room:
    """One map, whoever is making it. rec(tag, *fields) writes a record on it; k is the made materials' slots;
    models is name -> (slot, w, d, h)."""
    def __init__(self, rec, k, models, physics):
        self.rec, self.k, self.models, self.physics = rec, k, models, physics

    def st(self, x1, y1, x2, y2, z0, z1, name, rail=0, solid=1):
        self.rec('STRUCT', x1, y1, x2, y2, z0, z1, rail, self.k.get(name, name), solid)

    def prim(self, kind, x, y, z, w, d, h, facing, name, *named):
        self.rec('PRIM', kind, x, y, z, w, d, h, facing, self.k.get(name, name), 1, *named)

    def fix(self, name, x, y, z=0, yaw=0.0, k=1.0, solid=1):
        slot, w, d, h = self.models[name]
        self.rec('FIXTURE', slot, x, y, z, w * k, d * k, h * k, yaw, solid)

    def prop(self, name, x, y, z=0, yaw=0.0, k=1.0, *named):
        slot, w, d, h = self.models[name]
        w, d, h = self.physics.get(name, {}).get('size', (w, d, h))
        self.rec('CLUTTER', 7, x, y, z, yaw, slot, round(w * k, 3), round(d * k, 3), round(h * k, 3), 0, 0, '', *named)

    def light(self, x, y, z, power, reach, kelvin, gel=None, state='', off=0, mount=0):
        gate = (state, 1, off) if state else ('', '', '')
        self.rec('LIGHT', x, y, z, mount, 0, power, reach, kelvin, 0, *gate, '', '', '', '', '', '', '', '', *(gel or (1, 1, 1)))

    def zone(self, x1, y1, x2, y2, name, title='', *named):
        self.rec('ZONE', x1, y1, x2, y2, name[:40], '', '', title[:40], *named)

    def terminal(self, x, y, facing, title, line1, line2, state='', toggle=1):
        self.rec('TERMINAL', x, y, 0, 1, title, line1, line2, state, toggle if state else 0, '', {S: PI, N: 0, E: -HALF, W: HALF}[facing])

    def pickup(self, kind, x, y, z, again):
        self.rec('PICKUP', kind, x, y, z, 'respawn=%d' % again)

    def door(self, left, right, y, swinging, leaf, label, *named):
        self.rec('DOOR', left, right, y, 0, 0, 0, swinging, 0, 0, '', '', '', 1 if swinging else '', '', '', '', leaf, label, '', *named)

    def tiled(self, x1, y1, x2, y2, facing):
        """A wall's face, tiled the way a waterworks is: dark skirting, mint to the shoulder, a brass line, white above."""
        for z0, z1, out, name in ((0, .3, .1, 'basalt'), (.3, 1.7, .06, 'mint'), (1.7, 1.78, .09, 'brass'), (1.78, CEILING, .06, 'limewash')):
            if facing == S: self.st(x1, y1, x2, y1 + out, z0, z1, name)
            elif facing == N: self.st(x1, y1 - out, x2, y1, z0, z1, name)
            elif facing == E: self.st(x1, y1, x1 + out, y2, z0, z1, name)
            else: self.st(x1 - out, y1, x1, y2, z0, z1, name)

    def girders(self):
        for y in (3.0, 9.0, 15.0, 21.0):
            self.st(1, y - .2, 23, y + .2, CEILING - .7, CEILING - .1, 'verdigris', solid=0)
            for x in (1.3, 22.7):
                self.st(x - .2, y - .2, x + .2, y + .2, 0, CEILING - .7, 'verdigris')


def walls(north, west):
    """The '#' tiles of the two rooms: open to each other along the middle; `north` and `west` are the ways in."""
    wet = {(x, 0) for x in range(24)} | {(x, y) for x in (0, 23) for y in range(24)} | {(x, 23) for x in (0, 1, 22, 23)}
    dry = {(x, 23) for x in range(24)} | {(x, y) for x in (0, 23) for y in range(24)} | {(x, 0) for x in (0, 1, 22, 23)}
    if north:
        wet -= {(11, 0), (12, 0)}
    dry -= {(23, 4), (23, 5)}                # through to the Claim
    if west:                                 # four metres, half in each room
        wet -= {(0, 22), (0, 23), (1, 23)}
        dry -= {(0, 0), (0, 1), (1, 0)}
    return wet, dry


def wet(r, corner=False, north=False):
    """The river, the tower and the pump room. corner: something big already comes down through the north-west corner."""
    left = 6.0 if corner else 1.0
    if north:
        r.tiled(left, 1, 11, 1, S)
        r.tiled(13, 1, 23, 1, S)
    else:
        r.tiled(left, 1, 23, 1, S)
    r.tiled(23, 1, 23, 23, W)
    r.tiled(1, 6 if corner else 1, 1, 22, E)
    r.girders()

    # ---- the river: four straight reaches, each running into the next, so whatever you throw in comes round again -----
    bed, top, pace = -3.6, -.35, 1.3
    for x1, y1, x2, y2, heading in ((9.5, 7.5, 12.5, 18.5, 270), (9.5, 4.5, 19.5, 7.5, 0), (19.5, 4.5, 22.5, 15.5, 90), (12.5, 15.5, 22.5, 18.5, 180)):
        r.rec('WATER', x1, y1, x2, y2, bed, top, 0, 'current=%g' % pace, 'heading=%d' % heading, 'clarity=9', 'colour=#2f8f84')
    for a in ((9.1, 4.1, 22.9, 4.5), (9.1, 18.5, 22.9, 18.9), (9.1, 4.5, 9.5, 18.5), (22.5, 4.5, 22.9, 18.5)):
        r.st(*a, 0, .06, 'basalt')
    r.st(12.5, 7.5, 19.5, 15.5, 0, .04, 'basalt')
    r.st(12.9, 7.9, 19.1, 15.1, .04, .06, 'mint')
    for x, y in ((11, 8.6), (13.5, 6.0), (21, 7.5), (21, 13.6), (15.0, 17), (11, 15.5)):
        r.light(x, y, -2.4, 1.1, 6, 6500, (.35, 1, .9), mount=2)          # bare: nothing to hang one from down there
    for name, x, y, k in (('wooden_crate', 10.8, 10.0, 1.0), ('prop_cardboard_box', 14.6, 6.2, 1.0), ('market_pumpkin', 21.2, 8.4, 1.0),
                          ('wooden_crate', 20.6, 12.0, .8), ('out_water_barrel', 17.0, 17.2, .8), ('market_pumpkin', 11.2, 15.0, .8)):
        r.prop(name, x, y, -.5, x, k, 'floats=1')
    r.pickup(2, 11.0, 12.5, bed + .02, 30)                                       # worth getting wet for
    r.pickup(1, 21.0, 11.0, bed + .02, 30)
    r.zone(9.1, 4.1, 22.9, 18.9, 'THE RIVER / current, 1.3 m a second', 'THE RIVER')

    # ---- the diving tower on its island: up the ladder, along the board ----------------------------------------------
    r.st(14.4, 9.6, 17.4, 13.4, 0, 3.4, 'render')
    r.st(14.3, 9.5, 17.5, 13.5, 3.4, 3.6, 'basalt')
    r.prim('ladder', 15.9, 13.57, 0, 0, 0, 3.6, S, 'bronze')
    # Out over the north reach, and the board along it, not across: at a run you clear three metres of river.
    r.st(14.3, 5.3, 15.9, 9.5, 3.4, 3.6, 'basalt')
    for x in (14.4, 15.7):
        r.st(x, 7.6, x + .12, 7.72, .04, 3.4, 'bronze')
    r.st(15.9, 5.6, 17.3, 6.4, 3.5, 3.6, TIMBER)
    for a in ((15.9, 9.5, 17.5, 9.56), (14.3, 5.3, 14.36, 13.5), (17.44, 9.5, 17.5, 13.5), (15.84, 6.5, 15.9, 9.5), (14.3, 5.3, 15.9, 5.36)):
        r.st(*a, 3.6, 4.6, 'brass', rail=1)
    r.pickup(0, 15.0, 10.2, 3.62, 20)
    r.light(16, 11.5, 7.2, 1.4, 9, 3600)
    r.zone(13.6, 8.8, 18.2, 14.8, 'LADDER / walk into it, look up or down')

    # ---- the pump room: one breath in there, until the pumps are on --------------------------------------------------
    x1, y1, x2, y2, h = 1.0, 9.0, 7.6, 18.0, 3.4
    r.st(x1, y1, x2, y1 + .3, 0, h, BRICK)
    r.st(x2 - .3, y1 + .3, x2, y2 - .3, 0, h, BRICK)
    r.st(x1, y2 - .3, 3.0, y2, 0, h, BRICK)
    r.st(5.0, y2 - .3, x2, y2, 0, h, BRICK)
    r.st(3.0, y2 - .3, 5.0, y2, 2.5, h, BRICK)
    r.st(x1, y1, x2 + .1, y2 + .1, h, h + .25, 'verdigris')
    r.st(x2, y1 + 1.2, x2 + .03, y2 - 1.2, 2.2, 2.5, 'lamp', solid=0)
    r.door(3, 5, y2 - .15, 0, 0, 'PUMP ROOM')
    r.fix('tank_system', 2.2, 10.5)
    r.fix('mine_dewatering_pump', 5.2, 10.1, 0, 0, .9)
    r.fix('mine_water_main', 6.9, 14.0)
    r.fix('store_shelf_metal', 1.6, 14.6, 0, HALF)
    for kind, y in ((0, 14.2), (6, 15.0)):
        r.pickup(kind, 2.2, y, .02, 20)
    r.light(4.2, 13.6, h - .15, 1.3, 7, 4300, None, 'ww_pumps')
    r.light(4.2, 13.6, h - .15, 1.0, 7, 2600, (1, .12, .08), 'ww_pumps', 1)
    r.rec('AMBIENT', 'mechanical', 5.0, 10.5, 1.0, .8, 8, 0, '', '', 'ww_pumps', 1)
    r.zone(x1, y1 + .3, x2 - .3, y2 - .3, 'NO AIR IN HERE until the pumps are on', '', 'airwhen=ww_pumps')
    r.light(4.2, 19.6, 3.0, .9, 5, 3300, mount=2)
    r.terminal(6.2, 18.6, S, 'PUMP ROOM', 'NO AIR IN THERE. ONE BREATH IS 45 SECONDS.', 'E: PUMPS ON / OFF', 'ww_pumps')

    # ---- by the way in: a look round, and a bench that fills itself -----------------------------------------------------
    r.terminal(9.6, 20.4, S, 'LOOK ROUND', 'THE MAP TAKES THE CAMERA FOR A MOMENT.', 'JUMP SKIPS IT. PHOTO MODE: IN THE PAUSE MENU.', 'ww_look')
    r.rec('# EDITOR_FILM', 'ww_round', 3.0, 21.4, 5.6, -28, -14, 6, 21.0, 21.6, 6.4, -128, -26, 0, 'when=ww_look', 'zoomto=1.2')
    r.rec('# EDITOR_FILM', 'ww_board', 20.6, 14.6, 5.4, -112, -16, 4, 21.6, 9.0, 4.6, 148, -12, 0, 'when=ww_look', 'zoom=1.3', 'zoomto=1.9')
    r.st(14.6, 20.6, 21.4, 21.3, .82, .9, TIMBER)
    for x in (14.8, 18.0, 21.2):
        r.st(x - .06, 20.65, x + .06, 21.25, 0, .82, 'bronze')
    for n, kind in enumerate((6, 1, 5, 2, 0)):
        r.pickup(kind, 15.3 + n * 1.35, 20.95, .92, 10)
    r.zone(14.0, 19.6, 22.0, 22.4, 'PICKUPS THAT COME BACK / ten seconds')
    for x, y in ((8, 3.2) if corner else (5, 5), (12, 2.8), (20, 2.8), (4.5, 20.6), (12, 20.6), (20, 20.6)):
        r.light(x, y, 6.8, 1.6, 10, 4200)
    for y in (6.5, 16.8):
        r.light(8.4, y, 6.8, 1.2, 9, 4200)
    r.rec('AMBIENT', 'water_drip', 16, 6, .5, .6, 10, 0, '', '', '', '')
    r.zone(1, 18.4, 14, 24, 'THE WATERWORKS / everything new', 'THE WATERWORKS')


def glazed_doors(r):
    """Two doors in a wall that keeps nothing in: one latched behind its pane, one somebody boarded up. And a quiet gun.
    They stood by the climbing block first, and it went straight through the second door."""
    r.st(6.5, 7.4, 7.3, 7.7, 0, 2.9, 'render')
    r.st(8.7, 7.4, 10.1, 7.7, 0, 2.9, 'render')
    r.st(11.5, 7.4, 12.3, 7.7, 0, 2.9, 'render')
    r.st(7.3, 7.4, 8.7, 7.7, 2.5, 2.9, 'render')
    r.st(10.1, 7.4, 11.5, 7.7, 2.5, 2.9, 'render')
    r.rec('DOOR', 7.3, 8.7, 7.55, 0, 0, 0, 1, 0, 0, 'ww_latch', 1, '', 1, '', '', '', 4, 'OFFICE', 'LATCHED ON THE INSIDE', '')
    r.rec('DOOR', 10.1, 11.5, 7.55, 0, 0, 0, 1, 0, 0, '', '', '', 1, '', '', '', 4, 'STORE', '', '', '', 120, 'boards=3')
    r.prop('ind_barrel', 12.3, 6.5, 0, 0, 1.0, 'mass=60')
    r.rec('PICKUP', 10, 9.4, 7, .03, 'item=suppressor')
    r.light(9.4, 6.2, 3.2, 1.0, 6, 3800, mount=2)
    r.terminal(6, 7.2, N, 'TWO DOORS', 'ONE IS LATCHED BEHIND GLASS. ONE IS BOARDED UP.', 'ROLL THE DRUM IN FRONT OF EITHER AND TRY IT AGAIN.')
    r.zone(6.3, 5.8, 12.7, 9.6, 'DOORS / glass, boards, and what is in the way', 'TWO DOORS')


def dry(r, east=True):
    """Dents, fire, a man to knock down and a brute with an arm on it. east: the way through to the Claim."""
    r.tiled(23, 1, 23, 4 if east else 23, W)
    if east:
        r.tiled(23, 6, 23, 23, W)
    r.tiled(1, 23, 23, 23, N)
    r.tiled(1, 2, 1, 23, E)
    r.girders()

    # ---- dents: three the map came with, three to spoil, and a steel door that has had a hard life ---------------------
    r.st(1.2, 5.0, 7.6, 6.4, 0, .3, 'basalt')
    for n in range(3):
        r.prop('ind_barrel', 2.4 + n * 1.9, 5.7, .3, 0, 1.0, 'battered=%d' % n)
    for x, z in ((8.6, 0), (9.25, 0), (8.92, .955)):
        r.prop('ind_barrel', x, 5.5, z)
    r.prop('trash_can', 9.9, 6.2)
    r.st(1, 9.8, 2.2, 10.2, 0, 3.0, 'render')
    r.st(4.2, 9.8, 6.6, 10.2, 0, 3.0, 'render')
    r.st(2.2, 9.8, 4.2, 10.2, 2.5, 3.0, 'render')
    r.st(6.2, 10.2, 6.6, 13.0, 0, 3.0, 'render')
    r.st(1, 13.0, 6.6, 13.3, 0, 3.0, 'render')
    r.st(1, 9.7, 6.7, 13.4, 3.0, 3.2, 'basalt')
    r.door(2.2, 4.2, 10.0, 1, 0, 'STORE', 'battered=2')
    r.fix('store_shelf_metal', 2.0, 12.6, 0, PI)
    r.pickup(0, 4.6, 12.0, .02, 20)
    r.light(3.8, 11.6, 2.8, .9, 5, 3300)
    r.light(4.4, 7.8, 3.2, 1.0, 6, 4200, mount=2)
    r.terminal(7.6, 8.6, N, 'DENTS', 'THROW THEM. SHOOT THEM. THE THREE ON THE STEP', 'START AS NEW, KNOCKED ABOUT, AND A WRECK.')
    r.zone(1, 4.2, 10.4, 9.6, 'DENTS / drums, and a steel door', 'DENTS')

    # ---- fire: oil at the foot of a wooden door, a curtain that will go next ---------------------------------------------
    r.st(15.2, 9.4, 17.6, 9.7, 0, 3.0, BRICK)
    r.st(19.6, 9.4, 23, 9.7, 0, 3.0, BRICK)
    r.st(17.6, 9.4, 19.6, 9.7, 2.5, 3.0, BRICK)
    r.st(15.2, 9.7, 15.5, 13.0, 0, 3.0, BRICK)
    r.st(15.2, 13.0, 23, 13.3, 0, 3.0, BRICK)
    r.st(15.1, 9.3, 23, 13.4, 3.0, 3.2, 'rust')
    r.door(17.6, 19.6, 9.55, 1, 3, 'WOODEN DOOR')
    glazed_doors(r)
    for n, x in enumerate((17.8, 18.15, 18.5, 18.85)):
        r.prop('glass_bottle', x, 9.42, 0, n, 1.0, 'p.liquid=oil', 'p.fill=0.95')
    r.prop('prop_cardboard_box', 19.3, 9.2, 0, .1)
    r.prop('wooden_crate', 16.6, 11.4)
    r.prop('prop_cardboard_box', 16.6, 11.4, .6)
    r.prop('glass_bottle', 21.4, 8.9, 0, 0, 1.0, 'p.liquid=water', 'p.fill=0.95')
    r.rec('CLOTH', 'curtain', 20.4, 11.4, 2.7, 22.4, 11.4, 2.7, 'drop=2.4')
    r.st(20.2, 11.37, 22.94, 11.43, 2.7, 2.76, 'bronze', solid=0)
    r.light(19.2, 11.6, 2.8, .9, 5, 3000)
    r.light(18.6, 7.4, 3.2, 1.0, 6, 3600, mount=2)
    r.terminal(16.2, 8.6, N, 'THE WOODEN DOOR', 'SHOOT THE OIL BOTTLES, THEN THE OIL.', 'IT TAKES ABOUT A MINUTE. STAND BACK.')
    r.zone(15, 4.6, 23, 9.6, 'FIRE / a door that burns through', 'FIRE')

    # ---- the pen, and the gantry over it --------------------------------------------------------------------------------
    r.st(1, 14.2, 13.0, 14.5, 0, 1.0, 'render')
    r.st(1, 14.32, 13.0, 14.38, 1.0, 4.2, GLASS)
    for x in (1.1, 4.0, 7.0, 10.0, 12.9):
        r.st(x - .06, 14.26, x + .06, 14.44, 1.0, 4.2, 'bronze')
    r.st(1, 14.26, 13.0, 14.44, 4.2, 4.32, 'bronze')
    r.st(13.0, 14.2, 15.4, 23, 0, 2.8, 'render')
    r.st(12.95, 14.15, 15.45, 23, 2.8, 3.0, 'basalt')
    r.prim('ladder', 15.52, 18.5, 0, 0, 0, 3.0, E, 'bronze')
    r.prim('ladder', 12.88, 21.6, 0, 0, 0, 3.0, W, 'bronze')
    r.rec('CREATURE', 2, 4.5, 19.5, 0, '', 260, 'ww_brute', 'throws=often')
    for name, x, y, yaw in (('wooden_crate', 7.0, 16.0, .2), ('wooden_crate', 9.6, 20.6, .5), ('ind_barrel', 8.4, 18.2, 0), ('ind_barrel', 6.4, 21.6, 0),
                            ('packing_crate', 10.6, 17.0, .9), ('trash_can', 4.0, 16.4, 0), ('wooden_crate', 3.0, 21.8, .1), ('packing_crate', 7.6, 20.0, 1.2)):
        r.prop(name, x, y, 0, yaw)
    r.terminal(16.6, 16.6, E, 'THE PEN', 'WAKE IT, THEN GO UP THE LADDER. IT CANNOT CLIMB.', 'IT CAN THROW. A LADDER LEADS OUT IF YOU FALL IN.', 'ww_brute', 0)
    r.zone(13.0, 14.2, 15.4, 23, 'THE GANTRY / it throws, you duck', 'THE GANTRY')
    r.zone(1, 14.5, 13.0, 23, 'THE PEN')

    # ---- the mat: a guard who gets up again -------------------------------------------------------------------------------
    r.st(17.4, 15.6, 22.6, 22.4, 0, .05, RUBBER)
    r.rec('TIMED_SEQUENCE', 'ww_mat', 'ww_mat_done', 0, 0, 24, 24, -100, 100, 60000, 60000, 0, 0, 0, 0, 1, 1)
    r.rec('ACTOR', 'ww_mat', 4, 1.6, 0, 0, 0)
    for ms, phase in ((0, 0), (60000, 1)):
        r.rec('ACTOR_KEY', 0, ms, 20.4, 20.6, .05, -HALF, 0, phase)
    # At peace until the terminal (or a crate) says otherwise. Switched off altogether he would be scenery, and things
    # thrown at scenery go straight through it.
    r.rec('ACTOR_AI', 0, 3, '', 1.2, 2, 6)
    r.rec('ACTOR_FACTION', 0, 5, 'ww_mat')
    r.rec('ACTOR_STANCE', 0, 'ww_spar')
    r.rec('ACTOR_GUARD', 0, 9, .3, 900, 5000, '')
    r.rec('ACTOR_WEAPON', 0, 2, 1400, 2200, 8, 2)
    r.rec('ACTOR_HEALTH', 0, 400, 'ww_mat_hurt', 'ww_mat_down')
    r.rec('ACTOR_PATROL', 0, 20.4, 20.6, .05, 2600, -HALF)
    r.rec('ACTOR_RISE', 0, 3)
    # Nobody to hit: he makes up his own mind how to pass the time.
    r.rec('DECISION', 'ww_idle', 20.4, 20.6, .05, 'who=guards', 'radius=1.2', 'again=9')
    r.rec('CHOICE', 'ww_idle', 'walk', 18.2, 18.6, .05, 0, 'chance=2')
    r.rec('CHOICE', 'ww_idle', 'wait', 21.8, 18.2, .05, round(-HALF, 4), 'seconds=6')
    r.rec('CHOICE', 'ww_idle', 'look', 16.0, 18.0, .05, 0, 'seconds=5')
    r.rec('CHOICE', 'ww_idle', 'leave', 20.4, 22.0, .05, 0)
    for x, y in ((18.4, 16.4), (19.4, 16.4), (21.6, 16.6)):
        r.prop('wooden_crate', x, y, .05, x, 1.0, 'mass=22')      # packed: an empty one hardly moves him
    # And what he goes over: a low box behind his heels. A blow on bare floor he walks off.
    slot = r.models['wooden_crate'][0]
    r.rec('CLUTTER', 7, 20.4, 21.18, .05, 0, slot, .95, .35, .3, 0, 0, '', 'mass=40')
    r.terminal(17.0, 14.4, N, 'THE MAT', 'THROW A CRATE. MIND THE BOX BEHIND HIM.', 'E: HE STARTS / STOPS FIGHTING BACK', 'ww_spar')
    r.zone(16.0, 14.0, 23, 23, 'THE MAT / knock him down', 'THE MAT')
    # Something of his to burn, where he can see it from anywhere on his round. He goes and has a look. Wouldn't you?
    r.prop('prop_cardboard_box', 22.3, 14.5, 0, .3)
    r.prop('glass_bottle', 21.8, 14.4, 0, 0, 1.0, 'p.liquid=oil', 'p.fill=0.95')

    # ---- what puts it out, what takes the smoke away, and what eats it ------------------------------------------------------
    # The store fills with smoke from the ceiling down once its door goes; the fan in its end wall empties it again.
    slot, w, d, h = r.models['med_extinguisher']
    r.rec('FIXTURE', slot, 15.8, 9.31, .95, w, d, h, PI, 0)
    for z in (2.1, 2.25, 2.4, 2.55, 2.7):
        r.st(22.88, 10.1, 23, 11.3, z, z + .05, 'bronze', solid=0)
    r.st(22.86, 10.0, 23, 10.1, 2.05, 2.8, 'bronze', solid=0)
    r.st(22.86, 11.3, 23, 11.4, 2.05, 2.8, 'bronze', solid=0)
    r.rec('EMITTER', 22.8, 10.7, 2.3, 6.8, 0, 0, 1, .9, -1.4, 12, 11, 2.4, 'ww_fan')
    r.terminal(21.0, 8.6, N, 'THE FAN', 'SMOKE HIDES YOU FROM EVERYBODY. THIS CLEARS IT.', 'E: THE FAN ON / OFF', 'ww_fan')
    # The crystal does not care for warmth. It keeps it, for a while.
    r.st(12.5, 6.1, 13.7, 7.3, 0, .1, 'basalt')
    r.fix('res_crystal_m', 13.1, 6.7, .1, 0, .7)
    r.prop('wooden_crate', 12.1, 6.7)
    r.prop('glass_bottle', 12.1, 6.2, 0, 0, 1.0, 'p.liquid=oil', 'p.fill=0.95')
    r.terminal(12.6, 8.6, N, 'THE CRYSTAL', 'SHOOT THE OIL, THEN LIGHT IT. WATCH THE CRYSTAL.', 'IT DRINKS A FIRE. THEN IT GIVES IT BACK. STAND OFF.')

    # ---- the drill: the crew's own lane along the back wall. Over, over, through, up ---------------------------------------
    r.st(9.0, 1.0, 21.6, 3.7, 0, .05, RUBBER)
    r.st(10.6, 1.0, 10.9, 3.7, .05, 1.05, BRICK)
    r.st(10.55, 1.0, 10.95, 3.7, 1.05, 1.12, 'basalt')
    r.st(12.9, 1.0, 12.96, 3.7, 1.04, 1.1, 'bronze')
    for y in (1.06, 2.35, 3.64):
        r.st(12.9, y - .03, 12.96, y + .03, .05, 1.04, 'bronze')
    r.st(14.9, 1.0, 15.15, 3.7, .05, 1.0, 'render')             # a window with nobody's house round it
    r.st(14.9, 1.0, 15.15, 1.5, 1.0, 2.1, 'render')
    r.st(14.9, 3.2, 15.15, 3.7, 1.0, 2.1, 'render')
    r.st(14.9, 1.0, 15.15, 3.7, 2.1, 2.6, 'render')
    r.st(14.85, 1.5, 15.2, 3.2, 1.0, 1.05, 'bronze')
    r.st(17.4, 1.0, 19.6, 3.7, .05, 1.7, BRICK)
    r.st(17.35, 1.0, 19.65, 3.7, 1.7, 1.78, 'basalt')
    r.terminal(8.3, 2.9, W, 'THE DRILL', 'JUMP AT A WALL. THIN: YOU GO OVER. THICK: YOU GO UP.', 'HOLD JUMP IN THE AIR AND YOU CATCH THE EDGE.')
    for x in (9.8, 12.0, 16.3, 18.5, 20.8):
        r.light(x, 2.35, 4.4, 1.5, 7, 4600)
    r.zone(9.0, 0, 21.8, 4.0, 'THE DRILL / over, through and up', 'THE DRILL')
    # And the long way round it: up the block, onto the store, across the stack, onto the other store or the gantry.
    r.st(6.75, 10.4, 8.3, 12.6, 0, 1.6, BRICK)
    r.st(6.75, 10.35, 8.35, 12.65, 1.6, 1.68, 'basalt')
    r.st(10.7, 10.4, 12.3, 12.4, 0, 2.95, BRICK)
    r.st(10.65, 10.35, 12.35, 12.45, 2.95, 3.03, 'basalt')
    for x in (4.0, 9.3, 13.8, 18.0):
        r.light(x, 11.4, 6.4, 1.6, 8, 4200)

    for x, y in ((5, 3), (12, 3), (19, 3), (8.6, 7.6), (12.4, 8), (19, 6.4), (10.8, 12.2), (4, 18), (10, 18), (14.2, 20), (19.5, 18), (19.5, 21.5)):
        r.light(x, y, 6.9, 1.5, 9.5, 4200)


# ---- the third room: a crew's (Operations.cpp) ----------------------------------------------------------------------------
MULTIPLAYER = '|downed=bleed|bleed=60|bots=3|botskill=1'


def map_fields(name):
    """Named fields for a room's MAP record. In the Claim nobody can run for ever, or the store's meals would be for nothing."""
    return '|stamina=15' if 'Claim' in name else ''


SHIFT = 'SHIFT|start=claim_start|seconds=240|quota=100|counts=claim_ore|warnings=3|lost=claim_lost|chase=90|called=ORE|jobs=2'
# What he thinks of while they are busy (TASK). The captions are the takes, word for word: tools/voice/extra.txt shift_job_*.
JOBS = [
    'TASK|goal=LIGHT THE GALLERY|words=SUPERVISOR: THE GALLERY IS DARK. PLEASE PUT A CELL IN THE GENERATOR. I DO NOT LIKE IT EITHER.|voice=shift_job_power|does=claim_power|pays=15|seconds=60',
    'TASK|goal=THREE CRATES ON THE PAD|words=SUPERVISOR: THREE CRATES ON THE PAD, PLEASE. IT IS FOR MORALE. MINE.|voice=shift_job_pad|does=claim_pad|pays=20|seconds=70',
    'TASK|goal=READ HIM THE GAUGE|words=SUPERVISOR: SOMEBODY READ ME THE GAUGE BY THE SICK BAY. I KNOW WHAT IT SAYS. I WANT TO HEAR IT FROM YOU.|voice=shift_job_gauge|does=claim_gauge|pays=10|seconds=40|again=1',
    'TASK|goal=FIFTY ORE, QUICKLY|words=SUPERVISOR: FIFTY ORE, QUICKLY. I HAVE A BET ON WITH HEAD OFFICE. THEY BET ON ME.|voice=shift_job_rush|does=claim_ore|count=50|pays=20|seconds=60',
]


def shift_says():
    """The supervisor's stock lines (src/world/ShiftSays.h, their only home) as the SHIFT_SAY records of a map."""
    import pathlib, re
    text = (pathlib.Path(__file__).resolve().parents[2] / 'src/world/ShiftSays.h').read_text(encoding='utf-8')
    says = re.findall(r'\{W::(\w+),"([^"]+)","(\w+)"(?:,"(\w+)")?\}', text)
    assert len(says) == text.count('{W::'), 'ShiftSays.h changed shape'
    return ['SHIFT_SAY|when=%s|words=%s|voice=%s%s' % (when.lower(), words, voice, sells and '|sells=' + sells) for when, words, voice, sells in says]


def claim_walls():
    return ({(x, y) for x in range(24) for y in (0, 23)} | {(x, y) for x in (0, 23) for y in range(24)}) - {(0, 4), (0, 5)}


def claim(r):
    """The Claim: a small working mine. A face to dig at, a cart to fill, a gallery that is dark and airless until a cell
    is in the generator, a sick bay with two people who need it, and something asleep in the corner that hears the last
    warning. What is lying about is not enough: it is the pick, or the gallery, or both."""
    r.tiled(1, 1, 1, 4, E)
    r.tiled(1, 6, 1, 23, E)
    r.tiled(1, 1, 12.6, 1, S)
    r.tiled(1, 23, 13.6, 23, N)
    r.girders()

    # ---- the face, all along the north-east: rock, what grows in it, and what has come down ----------------------------------
    for n, (name, x, y, k) in enumerate((('res_rock_crag', 13.7, 1.9, 1.5), ('res_rock_spire', 15.2, 1.7, 1.9), ('res_rock_crag', 16.6, 1.9, 1.9),
                                         ('res_rock_low', 18.5, 2.3, 1.4), ('res_rock_crag', 20.2, 2.0, 2.1), ('res_rock_spire', 21.9, 1.8, 2.2),
                                         ('res_rock_crag', 22.1, 3.8, 1.5), ('res_rock_low', 22.0, 5.6, 1.1))):
        r.fix(name, x, y, 0, n * 1.7, k)
    for name, x, y, k, yaw in (('res_crystal_m', 15.3, 2.9, 1.0, .4), ('res_crystal_l', 18.5, 1.8, 1.1, 2.0), ('res_crystal_m', 21.0, 3.6, .9, 1.1)):
        r.fix(name, x, y, 0, yaw, k)
    for x, y in ((15.4, 4.0), (18.6, 3.9), (21.0, 5.0)):
        r.light(x, y, 1.4, 1.5, 6.5, 6500, (.45, .75, 1), mount=2)
    ore = ('group=ore', 'mass=9', 'breakable=0')
    # Four lumps have come down by themselves. The rest are still in it, and have to be persuaded.
    for n, (x, y) in enumerate(((14.3, 4.4), (16.3, 6.0), (18.9, 4.9), (20.6, 6.3))):
        r.prop('res_crystal_s', x, y, 0, n * .9, .62, 'worth=10', *ore)
    for n, (x, y, z) in enumerate(((13.9, 3.15, .75), (15.25, 3.6, 1.25), (16.7, 3.45, .95), (18.3, 3.87, .45), (20.1, 3.97, 1.1), (21.0, 4.5, .55))):
        r.prop('res_crystal_s', x, y, z, n * 1.1, .7, 'worth=15', 'dig=12', *ore)
    for n, (x, y) in enumerate(((12.9, 5.9), (13.3, 6.5))):
        r.prop('mine_pick', x, y, 0, n * .7, 1, 'digs=4', 'mass=3', 'breakable=0')
    r.fix('mine_muck_pile', 13.4, 4.0, 0, .3)
    r.zone(12.6, 1, 23, 7.4, 'THE FACE / the rest is still in the rock', 'THE FACE')

    # ---- the cart on its rails, and the lever ---------------------------------------------------------------------------------
    for x in (6.2, 14.4):
        r.fix('mine_rail_straight', x, 10.4, 0, HALF, 1, 0)
    r.rec('STATION', 'dropoff', 11.0, 10.4, .1, HALF * 0, 'sets=claim_ore', 'takes=ore', 'radius=1.3')
    r.light(11.0, 10.4, 4.6, 1.7, 7, 3400)
    r.terminal(8.2, 8.0, S, 'THE SHIFT', 'A HUNDRED ORE IN FOUR MINUTES. THREE MISSES', 'AND IT WAKES UP. E: START THE CLOCK', 'claim_start', 0)
    r.zone(6.4, 7.6, 14.2, 12.6, 'THE CART / what lands in it counts', 'THE CLAIM')

    # ---- the company store: against the west wall, between the pad and the power. What it sells is in every map (Goods.h) ------------
    for y in (7.9, 9.4):
        r.rec('FIXTURE', r.models['wooden_table'][0], 1.92, y, 0, 1.367, .724, .78, HALF, 1)   # its real size; the list has no idea
    r.fix('store_shelf_metal', 1.45, 11.1, 0, HALF)
    r.fix('vending_machine', 1.5, 6.3, 0, HALF)
    r.st(1, 7.0, 2.7, 10.3, 2.35, 2.43, 'rust')
    for y in (7.05, 10.2):
        r.st(2.6, y - .05, 2.7, y + .05, 0, 2.35, 'rust')
    for n, item in enumerate(('volt_mine', 'field_meal', 'bandage', 'detta_beer')):
        r.rec('STATION', 'store', 2.02, 7.55 + n * .72, .78, HALF, 'sells=' + item)
    # The rest of the stock, behind the one with the price on it.
    for name, y, n, gap in (('volt_can', 7.34, 6, .085), ('mre_pouch', 8.12, 3, .19), ('item_bandage', 8.86, 3, .17), ('glass_bottle', 9.55, 4, .12)):
        for k in range(n):
            r.fix(name, 1.72 + .03 * (k % 2), y + k * gap, .78, HALF + .2 * ((k * 5) % 3 - 1), solid=0)
    r.rec('SCRIPT_EVENT', 'claim_credit', 1, 6.4, 5.4, 11.6, 0, 3, '', 1, 0)
    r.rec('SCRIPT_TRIGGER', 'claim_credit', 'box', 'all', 0)
    r.rec('SCRIPT_ACTION', 'claim_credit', 'ADD', 'company_credit', 60)
    r.rec('SCRIPT_ACTION', 'claim_credit', 'MESSAGE', 'THE LAST CREW LEFT 60 ORE OF CREDIT HERE. THEY WILL NOT BE NEEDING IT.', 5)
    r.light(1.9, 8.6, 2.2, 1.1, 4.5, 3300)
    r.terminal(2.2, 12.0, E, 'COMPANY STORE', 'OPEN BETWEEN SHIFTS. MAKE THE QUOTA AND WHAT YOU', 'BROUGHT IN IS YOURS TO SPEND. HERE. NOWHERE ELSE.')
    r.zone(1, 6.2, 5.4, 11.7, 'THE COMPANY STORE / look at a thing, E to buy it', 'THE COMPANY STORE')

    # ---- power: a generator with a hole in the top of it, a charger, two cells. What it runs is at the other end of the cable ---
    r.st(1, 12.9, 4.6, 13.2, 0, 2.6, 'render')
    r.rec('STATION', 'socket', 11.4, 14.6, 0, 0, 'sets=claim_power')
    r.rec('STATION', 'charger', 1.4, 15.0, 0, HALF, 'seconds=15')
    for x, y in ((3.6, 14.0), (4.1, 14.3)):
        r.prop('anl_cell_charged', x, y, 0, x, 1.0, 'charge=75', 'mass=6')
    for a, b, l in (((11.8, 14.7, .5), (15.2, 15.0, 2.9), 5.4), ((15.2, 15.0, 2.9), (18.0, 15.0, 3.0), 3.2)):
        r.rec('LEAD', *a, *b, l, .025, 8)
    r.light(3.4, 14.8, 3.6, 1.1, 5, 3600)
    r.light(11.4, 14.6, 3.6, .8, 4.5, 2800)
    r.light(12.1, 14.3, 1.2, .7, 2.2, 5200, (.3, 1, .5), 'claim_power', mount=2)
    r.terminal(9.6, 14.2, S, 'THE GENERATOR', 'A CELL LASTS 75 SECONDS IN HERE. IT RUNS THE', 'GALLERY: THE DOOR, THE LIGHTS, THE AIR. MIND THE TIME.')
    r.zone(1, 13.2, 13.4, 17.4, 'POWER / a cell in the generator, a flat one in the charger', 'POWER')

    # ---- the gallery: worth going in for, not worth staying in -----------------------------------------------------------------
    x1, y1, h = 14.4, 15.2, 3.4
    r.st(x1, y1, 17.0, y1 + .4, 0, h, 'basalt')
    r.st(19.0, y1, 23, y1 + .4, 0, h, 'basalt')
    r.st(17.0, y1, 19.0, y1 + .4, 2.5, h, 'basalt')
    r.st(x1, y1 + .4, x1 + .4, 23, 0, h, 'basalt')
    r.st(x1 - .1, y1 - .1, 23, 23, h, h + .3, 'rust')
    r.rec('DOOR', 17, 19, y1 + .2, 0, 0, 0, 0, 0, 0, 'claim_power', 1, '', '', '', '', '', 0, 'GALLERY', 'NO POWER')
    for x in (17.0, 20.4):
        r.fix('mine_timber_set', x, 19.0, 0, 0, .98)
    for name, x, y, k, yaw in (('res_rock_low', 21.8, 21.8, 1.1, .5), ('res_rock_crag', 15.9, 21.9, .9, 2.2), ('res_crystal_wall', 22.3, 18.2, 1.2, PI)):
        r.fix(name, x, y, 0, yaw, k)
    for n, (x, y) in enumerate(((16.2, 20.4), (18.4, 21.8), (20.4, 21.0), (21.6, 19.6))):
        r.prop('res_crystal_s', x, y, 0, n * 1.3, .85, 'worth=25', *ore)
    r.light(16.4, 17.6, h - .2, 1.2, 6, 4300, None, 'claim_power')
    r.light(20.6, 20.6, h - .2, 1.2, 6, 4300, None, 'claim_power')
    r.light(20.8, 20.6, 1.0, .8, 4, 6500, (.45, .75, 1), mount=2)
    r.rec('AMBIENT', 'mechanical', 11.4, 14.6, .8, .7, 7, 0, '', '', 'claim_power', 1)
    r.zone(x1 + .4, y1 + .4, 23, 23, 'THE GALLERY / twenty-five a lump. no air when the cell dies', 'THE GALLERY', 'airwhen=claim_power')

    # ---- the sick bay: medkits for the one who is bleeding, a bed for the one who is past that --------------------------------------
    r.st(1, 17.6, 6.0, 17.9, 0, 2.6, 'limewash')
    r.rec('STATION', 'medbay', 2.5, 21.4, 0, 0)
    r.fix('med_supply_cabinet', 4.4, 18.2, 0, PI)
    r.fix('med_crash_cart', 4.6, 22.5)
    for y in (19.4, 20.4):
        r.pickup(9, 5.6, y, .02, 15)
    r.rec('STATION', 'teammate', 8.4, 19.6, 0, PI, 'display=PAT', 'begins=hurt', 'again=25', 'character=1')
    r.rec('STATION', 'teammate', 10.8, 21.4, 0, -HALF, 'display=SAM', 'begins=down', 'again=40')
    r.light(3.0, 20.4, 3.4, 1.3, 5.5, 5200)
    r.light(8.8, 20.6, 3.8, 1.2, 6, 4200)
    r.terminal(4.6, 17.3, S, 'PRESSURE', 'NOTHING HAS EVER BEEN CONNECTED TO THIS.', 'IT READS FORTY.', 'claim_gauge', 0)
    r.terminal(7.4, 18.2, N, 'THE SICK BAY', 'PAT IS BLEEDING: A MEDKIT, FROM THE FLOOR BY THE BED.', 'SAM IS PAST THAT: E TAKES HOLD, DRAG THEM TO THE BED.')
    r.zone(1, 17.9, 13.4, 23, 'THE SICK BAY / patch one up, drag the other', 'THE SICK BAY')

    # ---- the pad: three things on it, and it knows -----------------------------------------------------------------------------------
    r.st(4.0, 1.6, 7.0, 4.0, 0, .05, 'brass')
    r.st(4.2, 1.8, 6.8, 3.8, .05, .07, RUBBER)
    for x, y in ((8.6, 2.0), (9.5, 2.6), (8.7, 3.4), (10.3, 1.9)):
        r.prop('wooden_crate', x, y, 0, x, .7)
    for name, op, n, value in (('claim_loaded', '>=', 3, 1), ('claim_light', '<', 3, 0)):
        r.rec('SCRIPT_EVENT', name, 4.0, 1.6, 7.0, 4.0, 0, 2.5, '', 1, 0)
        r.rec('SCRIPT_REQUIRE', name, '@props', op, n)
        r.rec('SCRIPT_REQUIRE', name, 'claim_pad', '=', 1 - value)
        r.rec('SCRIPT_TRIGGER', name, 'box', 'all', 1)
        r.rec('SCRIPT_ACTION', name, 'STATE', 'claim_pad', value)
        r.rec('SCRIPT_ACTION', name, 'MESSAGE', 'THE PAD HAS ITS THREE.' if value else 'THE PAD IS LIGHT.', 3)
    r.light(5.5, 2.8, 3.4, 1.3, 5, 4200, (.4, 1, .55), 'claim_pad')
    r.light(5.5, 2.8, 3.4, .9, 5, 3000, None, 'claim_pad', 1)
    r.zone(3.4, 1, 11.2, 4.8, 'THE PAD / it counts what is on it: three will do')

    # ---- the thing in the corner -----------------------------------------------------------------------------------------------------
    r.st(19.6, 9.0, 23, 9.3, 0, 3.2, 'basalt')
    r.st(19.6, 13.2, 23, 13.5, 0, 3.2, 'basalt')
    r.st(19.5, 8.9, 23, 13.6, 3.2, 3.4, 'rust')
    r.rec('CREATURE', 9, 21.6, 11.2, 0, '', 600, 'claim_lost', '', '', 'faction=enemy', 'texture=631')
    # It learns how you get about, and it does not forget between shifts (Habits.cpp). It pushes nobody and leaves the lamps alone.
    r.rec('AI', 'claim_ear', 'director', 0, 0, 24, 24, -1, 8, 'pressure=0', 'calm=60', 'peak=600', 'lights=0', 'learns=0.9')
    r.light(21.4, 11.2, 3.0, 1.0, 5, 2600, (1, .1, .06), 'claim_lost')
    r.light(20.4, 11.2, 2.9, .35, 3.5, 6500, (.5, .7, 1), 'claim_lost', 1)
    r.zone(18.6, 8.6, 23, 13.8, 'ASLEEP / until the last warning')

    for x, y in ((3.4, 7.4), (8.4, 5.6), (13, 7.6), (17.6, 8.6), (17.2, 12.4), (7.4, 12.0), (12.2, 18.4)):
        r.light(x, y, 6.9, 1.5, 9.5, 4200)
