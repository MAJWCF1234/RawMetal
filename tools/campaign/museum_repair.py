"""The Workshop Wing as a repair shop. The thirteen old exhibits still work exactly as they did; what has changed is what they
are standing in: benches, parts racks, a hoist, robots with their insides out, and no placards. The same rooms with every
number on a sign are still in "Starter Map (old).rmc", for anybody who came for the numbers.

repair(text) takes a whole Starter Map and gives it back. It takes out what it put in last time first, so running it twice is
the same as running it once. python tools/campaign/museum_repair.py does it to the file.
"""
import json, math, os

PI, HALF = math.pi, math.pi / 2
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAPFILE = os.path.join(ROOT, 'custom maps', 'Starter Map.rmc')
BEGIN, END = '# repair shop: begin (tools/campaign/museum_repair.py)', '# repair shop: end'
STEEL, DARK, RUST = 2, 201, 4
LIT = 60                                   # more light than this room has by itself, less than a torch
N, S, E, W = PI, 0.0, -HALF, HALF        # which wall it stands against; it faces away from it
TITLES = {'Hazards': 'THE MACHINE SHOP', 'Life': 'THE INTAKE BAY', 'Levels': 'THE LIFT SHOP', 'Scripts': 'THE PANEL BENCH',
          'Showcase Doors': 'THE DOOR SHOP', 'Showcase Particles': 'PIPES AND BURNERS', 'Showcase Light': 'THE LAMP SHOP',
          'Showcase Dead and Blood': 'STRIPPING', 'Showcase Machine': 'HEAVY REPAIR', 'Showcase Predator': 'CAGE REPAIR',
          'Showcase Sound': 'THE SPEAKER HALL', 'Showcase Physics': 'THE PARTS YARD', 'Showcase Dead Room': 'THE QUIET ROOM'}


class Room:
    models = json.load(open(os.path.join(ROOT, 'src', 'assets', 'library', 'catalog.json'), encoding='utf-8'))

    def __init__(self, index):
        self.i, self.out = index, []

    def rec(self, kind, *v):
        self.out.append('|'.join([kind, str(self.i)] + [('%g' % round(x, 4)) if isinstance(x, float) else str(x) for x in v]))

    def st(self, x1, y1, x2, y2, z0, z1, m, solid=1):
        self.rec('STRUCT', x1, y1, x2, y2, z0, z1, 0, m, solid)

    def fix(self, name, x, y, z=0, yaw=0.0, k=1.0, solid=1):
        c = self.models[name]
        self.rec('FIXTURE', c['slot'], x, y, z, c['width'] * k, c['depth'] * k, c['height'] * k, yaw, solid)

    def lamp(self, x, y, z=2.35, power=.95, reach=5, kelvin=3300):
        """A tube over a job, on two rods from whatever is up there."""
        self.fix('lamp_suspended_twin_tube', x, y, z, 0, 1, 0)
        for dx in (-.5, .5):
            self.st(x + dx - .01, y - .01, x + dx + .01, y + .01, z + .2, self.top, DARK, 0)
        self.rec('LIGHT', x, y, z - .08, 2, 0, power, reach, kelvin)

    def at(self, x, y, wall, along, out):
        """along: to the right as you face the wall; out: away from it."""
        c, s = math.cos(wall), math.sin(wall)
        return x + along * c + out * s, y + along * s - out * c

    def bench(self, x, y, wall, *things, lamp=True):
        """A bench against a wall, with what is being mended on it: (name, along, out, yaw[, scale[, above]])."""
        self.fix('home_prep_table', x, y, 0, wall)
        for t in things:
            name, a, o, yaw = t[:4]
            k = t[4] if len(t) > 4 else 1
            px, py = self.at(x, y, wall, a, o)
            self.fix(name, px, py, .925 + (t[5] if len(t) > 5 else 0), wall + yaw, k, 0)
        if lamp:
            self.lamp(*self.at(x, y, wall, 0, .15))

    def rack(self, x, y, wall, *things):
        """Shelves of parts: (name, along, shelf 0-3, yaw[, scale])."""
        self.fix('store_shelf_metal', x, y, 0, wall)
        for t in things:
            px, py = self.at(x, y, wall, t[1], 0)
            self.fix(t[0], px, py, (.12, .62, 1.12, 1.8)[t[2]], wall + t[3], t[4] if len(t) > 4 else 1, 0)

    def stand(self, name, x, y, yaw, w=2.0, d=1.6, h=.45, k=1.0, turn=0.0):
        """Something big up off the floor where people can get at it."""
        self.st(x - w / 2, y - d / 2, x + w / 2, y + d / 2, h - .07, h, RUST)
        for dx in (-w / 2 + .06, w / 2 - .06):
            for dy in (-d / 2 + .06, d / 2 - .06):
                self.st(x + dx - .05, y + dy - .05, x + dx + .05, y + dy + .05, 0, h - .07, DARK)
        self.fix(name, x, y, h, yaw + turn, k, 0)

    def hang(self, x, y, wall, *names, z=1.05):
        """Limbs on hooks along a rail, the way a butcher would."""
        n = len(names)
        a, b = self.at(x, y, wall, -.2 * n, -.02), self.at(x, y, wall, .2 * n, .02)
        self.st(min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1]), z + 1.2, z + 1.25, RUST, 0)
        for k, name in enumerate(names):
            px, py = self.at(x, y, wall, (k - (n - 1) / 2) * .4, .16)
            self.fix(name, px, py, z, wall + PI + .12 * (k % 3 - 1), 1, 0)

    def oil(self, x, y, across=1.4, much=.8):
        self.rec('WEAR', 2, x, y, x + .3, y + .2, across, much)

    def sparks(self, x, y, z, dx, dy, period, on, phase=0):
        """Somebody has left something live, or is not finished with it."""
        self.rec('EMITTER', x, y, z, dx, dy, .4, .5, .01, 0, 18, 3, 1, '', '', '', period, on, phase)

    def people(self, *who):
        """(visual, x, y, heading): standing at the job. One clock for the lot, like the row in the Intake bay."""
        self.rec('TIMED_SEQUENCE', 'repair_clock', 'repair_clock_done', 0, 0, 24, 24, -100, 100, 60000, 60000, 0, 0, 0, 0, 1, 1)
        for n, (visual, x, y, heading) in enumerate(who):
            self.rec('ACTOR', 'repair_clock', visual, 1.75, 0, 0, n)
            self.rec('ACTOR_KEY', n, 0, x, y, 0, heading, 0, 0)
            self.rec('ACTOR_KEY', n, 60000, x, y, 0, heading, 0, 1)

    def hoist(self, x, y, name, up, yaw=0.0, span=3.4):
        """A beam on two posts and something hanging from it."""
        for dx in (-span / 2, span / 2):
            self.st(x + dx - .09, y - .09, x + dx + .09, y + .09, 0, 3.3, RUST)
            self.st(x + dx - .35, y - .5, x + dx + .35, y + .5, 0, .06, DARK)
        self.st(x - span / 2 - .1, y - .1, x + span / 2 + .1, y + .1, 3.3, 3.55, RUST)
        self.st(x - .16, y - .14, x + .16, y + .14, 3.0, 3.3, DARK, 0)
        top = up + self.models[name]['height']
        for dx in (-.35, .35):
            self.st(x + dx - .015, y - .015, x + dx + .015, y + .015, top - .15, 3.05, STEEL, 0)
        self.st(x - .4, y - .03, x + .4, y + .03, 2.98, 3.05, DARK, 0)
        self.fix(name, x, y, up, yaw, 1, 0)



def hazards(r):
    r.hang(8.0, 22.94, S, 'd4_leg', 'd4_leg', 'd4_leg')
    r.people((0, 3.1, 21.55, HALF))
    r.sparks(3.0, 22.3, 1.05, .1, -.5, 9, 2.4)
    r.oil(3.2, 21.6)
    r.oil(10.4, 21.4, 1.8, .6)
    r.oil(18.4, 21.2, 2)
    r.bench(3.2, 22.4, S, ('d4_arm', -.3, .05, .2), ('store_toolbox', .5, 0, .1, .8), ('d4_arm', -.2, -.22, -.1))
    r.rack(5.6, 22.6, S, ('store_toolbox', -.4, 1, .1), ('mach_pipe_valve', .3, 1, .3), ('mach_pipe_valve', .05, 2, 2), ('store_toolbox', .4, 2, -.1, .8))
    r.fix('out_sawbuck', 10.2, 21.6, 0, .1)
    r.st(9.2, 21.52, 11.3, 21.68, .72, .86, RUST, 0)
    r.bench(13.4, 22.4, S, ('hor_saw_blade', -.45, 0, .3), ('hor_saw_blade', -.4, .04, 1.1, .8, .03), ('vent_duct_fan_rotor', .4, -.1, .1, .75))
    r.fix('mach_generator', 18.6, 22.2, 0, N)
    r.fix('cable_reel', 22.0, 21.4, 0, .3, .6)
    r.fix('pwr_switchgear_cabinet', 21.8, 1.7, 0, N)


def life(r):
    r.hang(23.0, 22.94, S, 'd4_leg', 'd4_leg')
    r.oil(20.8, 13.4, 1.8, .7)
    r.oil(19.4, 10.6, 1.0, .5)
    r.stand('skinbot', 20.9, 11.6, 2.2, 2.4, 2.4, .4)
    r.lamp(20.9, 11.6, 2.9, 1.2, 6)
    r.st(19.2, 11.9, 19.8, 12.6, 0, .7, DARK)
    r.fix('lab_scope_monitor', 19.5, 12.25, .7, -1.2, 1, 0)
    r.st(19.75, 12.0, 20.3, 12.03, .36, .39, DARK, 0)
    r.fix('store_toolbox', 22.4, 10.1, 0, .6)
    for x in (3.0, 11.0, 19.0):
        r.rack(x, 22.65, S, ('d4_arm', -.1, 1, .1), ('store_toolbox', -.45, 2, 0, .8), ('d4_arm', .15, 2, -.1))
    r.fix('wreck_slump', 7.2, 22.3, 0, PI)
    r.fix('mine_crate_long', 15.0, 22.2, 0, HALF)


def levels(r):
    r.people((14, 5.6, 17.0, PI))
    r.oil(4.2, 16.8, 2)
    r.oil(3.0, 21.4, 1.2, .5)
    r.bench(3.0, 22.4, S, ('mach_pipe_valve', -.5, 0, .2, 1.3), ('store_toolbox', .4, 0, 0))
    r.rack(5.6, 22.6, S, ('mach_pipe_valve', -.4, 1, .4), ('tire', .3, 3, .1, .7), ('store_toolbox', .3, 1, 0), ('mach_pipe_valve', -.2, 2, 2))
    r.hoist(4.2, 16.6, 'lab_clean_bench', 1.0, .15, 3.0)
    r.fix('ind_pallets', 7.2, 21.6, 0, .1, .8)
    # Six lifts nobody would mistake for each other, side by side along the edge of the deck, all of them running.
    for look, y in (('scissor', 1.3), ('slab', 3.9), ('birdcage', 6.5), ('lantern', 13.1), ('screw', 15.7), ('grown', 18.3)):
        r.rec('LIFT', 9.65, y, 11.95, y + 2.3, 'look=' + look, 'sides=w,e', 'stops=0,3.5', 'floors=SHOP FLOOR,DECK', 'name=shop_' + look)
    r.fix('store_barrel_rusty', 1.7, 20.2)
    r.fix('store_barrel_rusty', 1.75, 19.4, 0, 1)


def signals(r):
    """A board of signal boxes on the south wall, wired up and left running: one of each thing a hand, an ear or an eye can start,
    what it goes through, and a lamp over it that does as it is told."""
    y = 22.99

    def box(kind, x, z, deep, **named):
        r.rec('SIGNAL', kind, x, y - deep / 2, z, PI, *('%s=%s' % ('in' if k == 'hears' else k, v) for k, v in named.items()))

    def lead(x1, z1, x2, z2, lit):
        r.rec('LEAD', x1, y - .03, z1, x2, y - .03, z2, max(.3, math.hypot(x2 - x1, z2 - z1) * 1.02), .01, 7, 0, 'lit=' + lit)

    def lamp(x, state, gel):
        r.rec('LIGHT', x, y - .02, 3.35, 1, PI, 1.5, 3.2, 3200, 0, '', '', '', '', '', '', '', '', '', '', '', *gel, 0, 'dims=' + state)

    box('button', 11.65, 1.15, .03, out='bench_button', seconds=1.5)
    box('latch', 11.65, 2.2, .15, hears='bench_button', out='bench_kept')
    box('switch', 12.3, 1.15, .2, out='bench_switch')
    box('clock', 12.3, 2.2, .15, hears='bench_switch', out='bench_beat', seconds=.6)
    box('dial', 12.95, 1.15, .09, out='bench_dial')
    box('fade', 12.95, 2.2, .15, hears='bench_dial', out='bench_level', seconds=2)
    box('sound', 13.6, 1.25, .28, out='bench_noise', radius=5, seconds=2)
    box('delay', 13.6, 2.2, .15, hears='bench_noise', out='bench_echo', seconds=1)
    box('light', 14.25, 1.15, .1, out='bench_light', level=LIT)
    box('not', 14.25, 2.2, .15, hears='bench_light', out='bench_dark')
    for x, top, low, high, gel in ((11.65, 1.6, 'bench_button', 'bench_kept', (1, .75, .4)), (12.3, 1.48, 'bench_switch', 'bench_beat', (1, .2, .12)), (12.95, 1.51, 'bench_dial', 'bench_level', (1, .85, .6)),
                                   (13.6, 1.5, 'bench_noise', 'bench_echo', (.35, .7, 1)), (14.25, 1.53, 'bench_light', 'bench_dark', (.4, 1, .55))):
        lead(x, top, x, 2.2, low)
        lead(x, 2.6, x, 3.3, high)
        lamp(x, high, gel)


def scripts(r):
    r.oil(4.4, 2.8, 1.2, .5)
    r.bench(3.4, 1.65, N, ('lab_scope_monitor', -.45, -.05, .1), ('gib_crt_monitor_casing', .15, 0, -.2), ('mach_pipe_valve', .6, .1, .3))
    r.rack(6.0, 1.5, N, ('gib_crt_monitor_casing', -.4, 1, 0), ('gib_crt_monitor_casing', .35, 1, .3), ('lab_scope_monitor', 0, 2, .1), ('store_toolbox', .3, 3, 0))
    r.fix('pwr_switchgear_cabinet', 8.6, 1.6, 0, N)
    r.fix('cable_reel', 11.4, 2.4, 0, .5, .55)
    signals(r)


def doors(r):
    r.people((0, 8.4, 14.0, -HALF))
    r.rec('WEAR', 5, 7.8, 13.0, 9.4, 13.1, 1.6, .7)
    r.fix('store_toolbox', 4.6, 13.75, .75, .2, .8, 0)
    r.fix('hor_saw_blade', 5.2, 13.6, .75, .4, .7, 0)
    # A leaf off its hinges, across the horses.
    r.fix('out_sawbuck', 8.6, 13.0, 0, 0, .8)
    r.st(7.6, 12.6, 9.7, 13.5, .82, .87, DARK)


def particles(r):
    r.oil(12.2, 20.9, 1.6)
    r.oil(3.0, 21.2, 1.2, .6)
    r.bench(3.0, 22.3, S, ('mach_pipe_valve', -.5, 0, .1, 1.4), ('mach_pipe_valve', -.1, .1, 1.2), ('store_toolbox', .5, 0, 0, .8))
    r.rack(9.6, 22.5, S, ('mach_pipe_valve', -.5, 1, .1), ('mach_pipe_valve', 0, 1, 1), ('mach_pipe_valve', .5, 1, 2), ('mach_pipe_valve', -.3, 2, 2.6), ('store_toolbox', .3, 2, 0))
    r.fix('scrap_burn_barrel', 12.2, 21.6, 0, .4)
    r.bench(20.0, 22.3, S, ('vent_duct_fan_rotor', -.3, -.1, 0, .75), ('mach_pipe_valve', .5, 0, .4))
    for k in range(4):
        r.st(14.4 + k * .17, 21.0, 14.52 + k * .17, 22.7, .02, .14, RUST)


def light(r):
    r.bench(13.4, 21.6, S, ('lab_desk_lamp', -.6, 0, .2), ('lab_desk_lamp', -.25, -.05, -.4), ('lamp_gooseneck', .4, 0, .3, .6), lamp=False)
    r.rec('LIGHT', 12.9, 21.3, 1.7, 2, 0, .8, 3.6, 2900)
    r.rack(15.2, 21.7, S, ('lamp_suspended_twin_tube', 0, 1, 0), ('lamp_suspended_twin_tube', .1, 2, .1), ('lab_desk_lamp', -.3, 3, .5), ('lab_desk_lamp', .3, 3, -.7))
    r.fix('store_toolbox', 12.2, 21.0, 0, .5)


def dead(r):
    r.hang(23.0, 5.2, E, 'd4_leg', 'd4_leg', 'd4_leg')
    r.oil(18.4, 4.6, 1.8)
    r.oil(6.4, 4.4, 1.4, .7)
    r.fix('med_autopsy_table', 18.6, 3.4, 0, HALF)
    r.fix('wreck_torso', 18.6, 3.4, 1.0, .3, .8, 0)
    r.lamp(18.6, 3.4, 2.7, 1.1, 5, 4300)
    r.rack(21.6, 1.7, N, ('d4_arm', 0, 1, .1), ('d4_arm', .1, 3, -.2), ('store_toolbox', -.4, 3, 0, .7))
    r.fix('store_supply_crate_open', 20.2, 4.4, 0, .4, 1.3)
    r.fix('wreck_limbs', 6.2, 4.0, 0, .4, .8)
    r.fix('store_barrel_rusty', 1.7, 6.6)


def machine(r):
    r.hang(23.0, 20.8, E, 'd4_leg', 'd4_leg', 'd4_leg', 'd4_leg')
    r.people((0, 11.2, 17.3, HALF), (14, 3.5, 21.4, HALF))
    r.sparks(11.5, 18.2, 1.55, 0, -.5, 7, 2.6)
    r.sparks(4.6, 17.0, .9, .3, -.4, 11, 1.4, 5)
    r.oil(12, 18.4, 2.6, .9)
    r.oil(4.2, 16.2, 1.6, .7)
    r.oil(19.4, 17.4, 2.8, .8)
    r.oil(3.4, 21.3, 1.2, .6)
    r.hoist(12.0, 18.6, 'wreck_dog', 1.15, .25, 4.4)
    r.lamp(9.0, 18.6, 3.2, 1.1, 6)
    r.lamp(15.0, 18.6, 3.2, 1.1, 6)
    r.bench(3.4, 22.3, S, ('store_toolbox', .45, 0, .1), ('d4_arm', 0, -.2, .1))
    r.rack(6.0, 22.4, S, ('d4_arm', 0, 1, .1), ('d4_arm', .1, 2, -.15))
    r.fix('mach_generator', 18.4, 22.0, 0, N)
    r.stand('wreck_prone', 4.2, 17.6, .4, 2.6, 2.2, .5)
    r.lamp(4.2, 17.6, 2.8, 1.1, 5)
    r.fix('pwr_switchgear_cabinet', 22.3, 18.0, 0, E)
    r.fix('wreck_heap', 19.4, 17.6, 0, .6, .75)
    r.fix('store_toolbox', 10.4, 17.2, 0, .8)


def predator(r):
    r.sparks(2.1, 17.2, 1.2, .5, .1, 8, 2, 3)
    r.oil(17.0, 21.2, 1.2, .6)
    r.oil(3, 17.4, 1.4, .5)
    r.fix('mine_crate_long', 3.4, 21.6, 0, 0, 1.3)
    r.fix('mine_crate', 5.6, 22.0, 0, .2)
    r.fix('ind_pallets', 20.6, 21.4, 0, HALF, .8)
    r.bench(17.0, 22.2, S, ('store_toolbox', -.4, 0, .1), ('hor_saw_blade', .4, 0, .2))
    # A cage front, off the wall and bent. It was a good cage.
    for k in range(9):
        r.st(2.0, 16.0 + k * .28, 2.05, 16.05 + k * .28, .06, 2.1, RUST)
    r.st(1.96, 15.95, 2.09, 18.35, 0, .06, DARK)
    r.st(1.96, 15.95, 2.09, 18.35, 2.1, 2.16, DARK)


def sound(r):
    r.oil(20.6, 21.0, 1.0, .4)
    r.bench(20.6, 21.9, S, ('gib_crt_monitor_casing', -.4, 0, .1), ('lab_scope_monitor', .3, 0, -.1))
    r.rack(18.2, 22.1, S, ('gib_crt_monitor_casing', -.4, 1, 0), ('gib_crt_monitor_casing', .3, 2, .2), ('store_toolbox', .3, 1, 0), ('lab_scope_monitor', -.3, 2, 0))
    r.fix('cable_reel', 21.2, 2.6, 0, .4, .6)


def physics(r):
    r.oil(20.6, 20.8, 1.6, .6)
    r.rack(21.4, 21.9, S, ('d4_arm', 0, 1, 0), ('store_toolbox', -.4, 2, 0), ('mach_pipe_valve', .3, 2, .4), ('tire', .2, 3, .2, .7))


def quiet(r):
    r.fix('fur_stool_square', 11.5, 4.6)
    r.fix('lab_scope_monitor', 9.3, 5.4, 0, 2.3)


def shown(name):
    return 'Starter Map / ' + ' '.join(w.capitalize() if w != 'AND' else 'and' for w in TITLES[name].split())


OLD_NAME = {shown(k): k for k in TITLES}         # so it can be run on its own work
ROOMS = {'Hazards': hazards, 'Life': life, 'Levels': levels, 'Scripts': scripts, 'Showcase Doors': doors, 'Showcase Particles': particles,
         'Showcase Light': light, 'Showcase Dead and Blood': dead, 'Showcase Machine': machine, 'Showcase Predator': predator,
         'Showcase Sound': sound, 'Showcase Physics': physics, 'Showcase Dead Room': quiet}


def placard(f, signs):
    """Is this STRUCT the little board one of the signs hung on?"""
    try:
        x0, y0, x1, y1, z0, z1 = map(float, f[2:8])
    except ValueError:
        return False
    if z1 - z0 > 1.3 or max(x1 - x0, y1 - y0) > 3.2 or min(x1 - x0, y1 - y0) > .12:
        return False
    return any(x0 - .12 <= x <= x1 + .12 and y0 - .12 <= y <= y1 + .12 and z0 - .1 <= z <= z1 + .1 for x, y, z in signs)


def repair(text):
    lines, skip = [], False
    for l in text.split('\n'):
        if l == BEGIN:
            skip = True
        if not skip:
            lines.append(l)
        if l == END:
            skip = False
    rooms, tops = {}, {}
    for l in lines:
        f = l.split('|')
        if f[0] == 'MAP' and OLD_NAME.get(f[2], f[2]).replace('Starter Map / ', '') in ROOMS:
            rooms[f[1]] = OLD_NAME.get(f[2], f[2]).replace('Starter Map / ', '')
            tops[f[1]] = float(f[9])
    signs = {k: [] for k in rooms}
    for l in lines:
        f = l.split('|')
        if f[0] == 'SIGN' and len(f) > 2 and f[1] in rooms:
            signs[f[1]].append((float(f[2]), float(f[3]), float(f[4])))
    out, last = [], {}
    for l in lines:
        f = l.split('|')
        if len(f) > 1 and f[1] in rooms and f[0] != 'MAP':
            if f[0] == 'SIGN' and f[1] in rooms:
                continue
            if f[0] == 'STRUCT' and placard(f, signs[f[1]]):
                continue
            if f[0] == 'ZONE' and len(f) > 9 and f[9]:
                f[9] = TITLES[rooms[f[1]]]
                l = '|'.join(f)
        if f[0] == 'MAP' and f[1] in rooms:
            f[2] = shown(rooms[f[1]])
            l = '|'.join(f)
        if l.startswith('SIGN|') and 'THE WORKSHOP WING' in l:
            l = l.replace('THE WORKSHOP WING|where things are shown working', 'REPAIRS|leave it at the door')
        if l.startswith('ZONE|') and 'THE WORKSHOP WING' in l:
            l = l.replace('THE WORKSHOP WING', 'THE REPAIR SHOP')
        out.append(l)
        if len(f) > 1 and f[1] in rooms and f[0].isupper():
            last[f[1]] = len(out)
    added = 0
    for index, at in sorted(last.items(), key=lambda kv: -kv[1]):
        r = Room(index)
        r.top = tops[index]
        ROOMS[rooms[index]](r)
        added += len(r.out)
        out[at:at] = [BEGIN] + r.out + [END]
    return '\n'.join(out), added


if __name__ == '__main__':
    text = open(MAPFILE, encoding='utf-8', newline='').read()
    new, n = repair(text)
    open(MAPFILE, 'w', encoding='utf-8', newline='').write(new)
    print('%d records of repair shop; %d lines, was %d' % (n, new.count('\n'), text.count('\n')))
