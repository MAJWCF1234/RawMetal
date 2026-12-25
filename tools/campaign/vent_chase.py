"""The way out of Engineering: the blast door jams, and the only other way through is the air duct. Something follows you in.

  python tools/campaign/vent_chase.py        writes map 204 whole, and its own block in 189, 202 and 203 (safe to run twice)

  189  the blast door gets half a metre up and stops. There is a lamp on the other side of it, near the floor.
  203  the grille is hanging off a duct in the north wall, and it is swinging, because there is air coming out.
  204  the air handling hall. You never get to stand in it until you are through it: an upper run, a drop, a lower run, a fan.
  202  a hole in the passage wall, on the far side of the door that would not open.

Everything is ordinary records (CHASE, LIGHT rides= casts=, ANIM_SPAWN while=, FIXTURE, SCRIPT_*), so the Builder opens all of it.
The duct is laid on a 1.3 m grid from the owned duct pack, and its solid walls are worked out from the same path, so the metal you
see and the metal you hit cannot come apart. Once an artist has edited 204 by hand, stop running this.
"""
import math, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import engineering_scenes as scenes
from engineering_scenes import key, walk, MAPS

BEGIN, END = '# ---- vent chase (vent_chase.py) ----', '# ---- end vent chase ----'
LONG, SHORT, BEND, DROP, TEE, GRILLE, TORN, PLATE, FOOT, FRAME, ROTOR = range(650, 661)
LINK, PROXY = 52, 30
CONCRETE, STEEL, PLATEWORK = 3, 12, 8
FLOOR, CEIL = -18.2, -11.2
U, HALF, SKIN = 1.3, .65, .08            # the grid, half the inside of a duct, how thick its solid wall is
X0, Y0 = 11.25, 24.                      # where the duct crosses the border into 203, between two of its columns
UP, LOW = -13.75, -16.35                 # the two runs' centre lines
PI = math.pi
BANG, CLANG, CREAK, FALL, DRAG, SCRAPE, JOINT, SURGE = 107, 3, 105, 109, 108, 154, 150, 153

UPPER = [(0, 0), (0, 3), (6, 3), (6, 8), (-1, 8), (-1, 12), (-6, 12)]
LOWER = [(-6, 12), (-6, 5), (4, 5), (4, 12)]
# Windows: which run, where on the grid, which way they look, what is over them.
WINDOWS = [('up', (3, 3), (0, -1), GRILLE), ('up', (4, 8), (0, -1), GRILLE),
           ('low', (-6, 9), (1, 0), GRILLE), ('low', (-1, 5), (0, -1), TORN)]
FAN = (4, 10.5)


# This one is not like the others. At their size it was a dot at the far end of the duct; it has to fill the thing.
BIG = 1.6


def n(v):
    return '%g' % round(v, 4)


def rec(tag, *f, **named):
    return '|'.join([tag, '0'] + [x if isinstance(x, str) else n(x) for x in f] + ['%s=%s' % (k.rstrip('_'), v) for k, v in named.items()])


def world(p):
    return X0 + p[0] * U, Y0 - p[1] * U


def sign(v):
    return (v > 0) - (v < 0)


def struct(x1, y1, x2, y2, z1, z2, mat, collide=1, rail=0):
    return rec('STRUCT', x1, y1, x2, y2, z1, z2, rail, mat, collide)


def piece(model, x, y, z, w, d, h, yaw, floor=FLOOR, **named):
    return rec('FIXTURE', model, x, y, z - floor, w, d, h, yaw, 0, **named)


def turned(v, yaw):   # the renderer's own turn (Scene3D facility): model x and y to the map's
    c, s = math.cos(yaw), math.sin(yaw)
    return v[0] * c + v[1] * s, -v[0] * s + v[1] * c


def facing(arms, wanted):
    """The quarter turn that points a piece's arms where the path goes."""
    want = {(int(sign(a)), int(sign(b))) for a, b in wanted}
    for q in range(4):
        got = {tuple(int(round(v)) for v in turned(a, q * PI / 2)) for a in arms}
        if got == want:
            return q * PI / 2
    raise ValueError((arms, wanted))


def shifted(x, y, off, yaw):
    ox, oy = turned(off, yaw)
    return x + ox, y + oy


def lay(path, z, level, start=None, end=None, floor=FLOOR):
    """The sheet metal of one run: bends at its corners, windows where they are asked for, straights in between."""
    out, joints = [], []
    tees = {w[1]: w for w in WINDOWS if w[0] == level}
    for k, (a, b) in enumerate(zip(path, path[1:])):
        dx, dy = sign(b[0] - a[0]), sign(b[1] - a[1])
        span = abs(b[0] - a[0]) + abs(b[1] - a[1])
        first = 0 if k == 0 and start is None else 1
        last = span if k == len(path) - 2 and end is None else span - 1
        yaw = PI / 2 if dx else 0
        at = first
        while at < last:
            tee = next((t for t in tees if (t[0] - a[0]) * dx + (t[1] - a[1]) * dy == at + 1 and (t[0] - a[0]) * dy == 0 and (t[1] - a[1]) * dx == 0), None)
            ahead = min([(t[0] - a[0]) * dx + (t[1] - a[1]) * dy - 1 for t in tees if (t[0] - a[0]) * dy == 0 and (t[1] - a[1]) * dx == 0 and
                         (t[0] - a[0]) * dx + (t[1] - a[1]) * dy - 1 > at] + [last])
            if tee:
                x, y = world(tee)
                look, cover = tees[tee][2], tees[tee][3]
                ty = facing([(1, 0)], [look])
                cx, cy = shifted(x, y, (.3114, 0), ty)
                out.append(piece(TEE, cx, cy, z - .6855, 1.978, 2.6, 1.371, ty, floor, hollow=1))
                gx, gy = x + look[0] * (U - .02), y + look[1] * (U - .02)
                out.append(piece(cover, gx, gy, z - HALF, 1.3, .074 if cover == GRILLE else .171, 1.3, math.atan2(look[0], look[1]), floor))
                at += 2
            else:
                size = 2 if ahead - at >= 2 else 1
                mid = at + size / 2
                x, y = world((a[0] + dx * mid, a[1] + dy * mid))
                out.append(piece(LONG if size == 2 else SHORT, x, y, z - .6775, 1.355, U * size, 1.355, yaw, floor, hollow=1))
                at += size
            joints.append((a[0] + dx * at, a[1] + dy * at, dx, dy))
        if k + 2 < len(path):
            c = path[k + 2]
            nx, ny = sign(c[0] - b[0]), sign(c[1] - b[1])
            x, y = world(b)
            by = facing([(1, 0), (0, -1)], [(-dx, dy), (nx, -ny)])
            cx, cy = shifted(x, y, (.3114, -.3114), by)
            out.append(piece(BEND, cx, cy, z - .6775, 1.978, 1.978, 1.355, by, floor, hollow=1))
    return out, joints


def inside(path, level):
    """The plan of the air in one run, as rectangles."""
    rects = []
    for a, b in zip(path, path[1:]):
        (x1, y1), (x2, y2) = world(a), world(b)
        rects.append((min(x1, x2) - HALF, min(y1, y2) - HALF, max(x1, x2) + HALF, max(y1, y2) + HALF))
    for lv, at, look, _ in WINDOWS:
        if lv == level:
            x, y = world(at)
            ex, ey = x + look[0] * (U - .04), y + look[1] * (U - .04)
            rects.append((min(x - HALF * abs(look[1]), ex - HALF * abs(look[1])), min(y - HALF * abs(look[0]), ey - HALF * abs(look[0])),
                          max(x + HALF * abs(look[1]), ex + HALF * abs(look[1])), max(y + HALF * abs(look[0]), ey + HALF * abs(look[0]))))
    return rects


def solid(rects, z, clip, hole=None, over=False):
    """Walls, floor and lid round the air. The walls are whatever is within a skin of it and is not it."""
    grown = [(a - SKIN, b - SKIN, c + SKIN, d + SKIN) for a, b, c, d in rects]
    xs = sorted({min(max(v, clip[0]), clip[2]) for r in rects + grown for v in (r[0], r[2])})
    ys = sorted({min(max(v, clip[1]), clip[3]) for r in rects + grown for v in (r[1], r[3])})
    has = lambda rs, x, y: any(a < x < c and b < y < d for a, b, c, d in rs)
    bars = []
    for y1, y2 in zip(ys, ys[1:]):
        if y2 - y1 < 1e-6:
            continue
        run = None
        for x1, x2 in zip(xs, xs[1:]):
            x, y = (x1 + x2) / 2, (y1 + y2) / 2
            wall = has(grown, x, y) and not has(rects, x, y)
            if wall and run and abs(run[2] - x1) < 1e-6:
                run[2] = x2
            elif wall:
                run = [x1, y1, x2, y2]
                bars.append(run)
            else:
                run = None
    merged = []
    for b in bars:   # stack the rows that line up
        for m in merged:
            if abs(m[0] - b[0]) < 1e-6 and abs(m[2] - b[2]) < 1e-6 and abs(m[3] - b[1]) < 1e-6:
                m[3] = b[3]
                break
        else:
            merged.append(list(b))
    out = [struct(*m, z - HALF - SKIN, z + HALF + SKIN, PROXY) for m in merged]

    def slab(z1, z2, cut):
        for a, b, c, d in rects:
            a, b, c, d = max(a, clip[0]), max(b, clip[1]), min(c, clip[2]), min(d, clip[3])
            if cut and a < cut[2] - 1e-3 and c > cut[0] + 1e-3 and b < cut[3] - 1e-3 and d > cut[1] + 1e-3:
                for r in ((a, b, cut[0], d), (cut[2], b, c, d), (max(a, cut[0]), b, min(c, cut[2]), cut[1]), (max(a, cut[0]), cut[3], min(c, cut[2]), d)):
                    if r[2] - r[0] > 1e-3 and r[3] - r[1] > 1e-3:
                        out.append(struct(*r, z1, z2, PROXY))
            else:
                out.append(struct(a, b, c, d, z1, z2, PROXY))
    slab(z - HALF - SKIN, z - HALF, None if over else hole)
    slab(z + HALF, z + HALF + SKIN, hole if over else None)
    return out


def corners(path, z):
    """The rounded bends cut their outer corner, so the solid does too: no eye through the sheet metal."""
    out = []
    for a, b, c in zip(path, path[1:], path[2:]):
        x, y = world(b)
        ox = sign(b[0] - a[0]) or -sign(c[0] - b[0])
        oy = -(sign(b[1] - a[1]) or -sign(c[1] - b[1]))
        for w, d in ((.30, .12), (.12, .30), (.2, .2)):
            xs, ys = sorted((x + ox * HALF, x + ox * (HALF - w))), sorted((y + oy * HALF, y + oy * (HALF - d)))
            out.append(struct(xs[0], ys[0], xs[1], ys[1], z - HALF, z + HALF, PROXY))
    return out


def duct():
    up, uj = lay(UPPER, UP, 'up', end='drop')
    low, lj = lay(LOWER, LOW, 'low', start='foot')
    out = up + low
    dx, dy = world((-6, 12))
    yaw = facing([(1, 0)], [(1, 0)])
    cx, cy = shifted(dx, dy, (.3114, 0), yaw)
    out.append(piece(DROP, cx, cy, UP - 1.3, 1.978, 1.355, 1.978, yaw, hollow=1))
    yaw = facing([(1, 0)], [(0, 1)])
    cx, cy = shifted(dx, dy, (.3114, 0), yaw)
    out.append(piece(FOOT, cx, cy, LOW - .6775, 1.978, 1.355, 1.978, yaw, hollow=1))
    hole = (dx - HALF, dy - HALF, dx + HALF, dy + HALF)
    room = (0, 0, 24, 24)
    out += solid(inside(UPPER, 'up'), UP, room, hole) + corners(UPPER, UP)
    mx, my = world(LOWER[-1])
    for s in solid(inside(LOWER, 'low'), LOW, room, hole, True):   # its far end is open: nothing solid past the mouth
        f = s.split('|')
        if abs(float(f[2]) - mx) < 2 and abs(float(f[4]) - mx) < 2:
            if float(f[5]) <= my + 1e-3:
                continue
            f[3] = n(max(float(f[3]), my))
        out.append('|'.join(f))
    out += corners(LOWER, LOW)
    a, b, c, d = hole
    for r in ((a - SKIN, b - SKIN, a, d + SKIN), (c, b - SKIN, c + SKIN, d + SKIN), (a, b - SKIN, c, b), (a, d, c, d + SKIN)):
        out.append(struct(*r, LOW + HALF, UP - HALF, PROXY))
    # Nobody hangs forty metres of duct on good intentions: a saddle at every joint, rods from the roof above, legs under the lower run.
    for i, j, ddx, ddy in uj:
        x, y = world((i, j))
        if y > 23:
            continue
        w, h = (.05, .8) if ddx else (.8, .05)
        out.append(struct(x - w, y - h, x + w, y + h, UP - .75, UP - .69, STEEL, 0))
        for s in (-1, 1):
            px, py = x + (0 if ddx else s * .76), y + (s * .76 if ddx else 0)
            out.append(rec('PIPE', px, py, px, py, UP - .72, .016, CEIL, 6))
    for i, j, ddx, ddy in lj:
        x, y = world((i, j))
        w, h = (.05, .8) if ddx else (.8, .05)
        out.append(struct(x - w, y - h, x + w, y + h, LOW - .76, LOW - .69, STEEL, 0))
        for s in (-1, 1):
            px, py = x + (0 if ddx else s * .74), y + (s * .74 if ddx else 0)
            out.append(struct(px - .04, py - .04, px + .04, py + .04, FLOOR, LOW - .69, STEEL))
            out.append(struct(px - .11, py - .11, px + .11, py + .11, FLOOR, FLOOR + .03, STEEL, 0))
    return out


def fan():
    x, y = world(FAN)
    out = [piece(FRAME, x, y, LOW - HALF, 1.3, .26, 1.3, 0, editorlabel='Extract fan')]
    # A third of the blades are gone. It stands with the gap at the top while it is stopped, and that is how you get through.
    out += ['ANIM|0|vent_fan_rest|model:%d|3|1' % ROTOR, key('vent_fan_rest', 'root', 0, 0, 0, 0, 0, 0, -3, ease=1),
            key('vent_fan_rest', 'root', 1.4, 0, 0, 0, 0, 0, 4, ease=1), key('vent_fan_rest', 'root', 3, 0, 0, 0, 0, 0, -3, ease=1),
            'ANIM|0|vent_fan_wakes|model:%d|1.5|0' % ROTOR, key('vent_fan_wakes', 'root', 0, 0, 0, 0, 0, 0, 0)]
    out += [key('vent_fan_wakes', 'root', t, 0, 0, 0, 0, 0, 360 * 2 * (t / 1.5) ** 2) for t in (.3, .6, .9, 1.2, 1.5)]
    out += [key('vent_fan_wakes', 'sound', 0, SURGE, 1.0), key('vent_fan_wakes', 'sound', .5, CREAK, .8),
            'ANIM|0|vent_fan_runs|model:%d|0.42|1' % ROTOR, key('vent_fan_runs', 'root', 0, 0, 0, 0, 0, 0, 0), key('vent_fan_runs', 'root', .42, 0, 0, 0, 0, 0, 360)]
    z = LOW - .5515
    out += [rec('ANIM_SPAWN', 'vent_fan_rest', 'vent_fan_rest', x, y, z, 90, 'eng_vent_fan', 0, 0, 0, 0, 0, 0, 1, while_=1),
            rec('ANIM_SPAWN', 'vent_fan_wakes', 'vent_fan_wakes', x, y, z, 90, 'eng_vent_fan', 1, 0, 0, 0, 1, 0, 1),
            rec('ANIM_SPAWN', 'vent_fan_runs', 'vent_fan_runs', x, y, z, 90, 'eng_vent_spin', 1, 0, 0, 0, 0, 0, 1, while_=1),
            rec('HAZARD', 2, x - HALF, y - .2, x + HALF, y + .25, LOW - HALF, LOW + HALF, 120, 'eng_vent_spin', 1),
            rec('AMBIENT', 'fan_large', x, y, LOW, .95, 20, 0, 8, 8, 'eng_vent_spin', 1),
            # What is left of it comes out of the front, and stays where it lands.
            rec('EMITTER', x, y - .3, LOW, 0, -1.6, .4, 1.4, .3, .4, 24, 3, 2.2, 'eng_vent_sparks', 1)]
    for i, (model, tx, ty, spin, t) in enumerate(((649, -1.5, -3.1, 250, .75), (649, 1.2, -4.4, -190, .95), (649, .2, -2.1, 420, .6))):
        a = 'vent_scrap_%d' % (i + 1)
        out.append('ANIM|0|%s|model:%d|600|1' % (a, model))
        for u in (0, .25, .5, .75, 1):
            zz = (LOW - .3 - FLOOR) * (1 - u * u) + .55 * 4 * u * (1 - u) * .6
            out.append(key(a, 'root', u * t, -tx * u, -ty * u, zz, spin * u, 0, 0))
        out += [key(a, 'root', 600, -tx, -ty, 0, spin, 0, 0), key(a, 'sound', t, FALL if i else CLANG, .9)]
        out.append(rec('ANIM_SPAWN', a, a, x, y - .5, FLOOR, -90, 'eng_vent_over', 1, 0, .05 + .12 * i, 0, 0, 0, .8))
    return out


def stalker():
    """Two looks at the big one. It cannot fit. It has worked out that it does not need to."""
    a = 'vent_stalk'
    top = LOW + .6775
    out = ['ANIM|0|%s|skinbot|6.4|0' % a] + walk(a, [(0, 0), (3.1, 5.6), (6.4, 5.6)], stride=.36, lift=.3)
    out += [key(a, 'head', 0, 0, 0, 0), key(a, 'head', 3.3, 0, 0, 0), key(a, 'head', 3.55, 90, 0, 0, ease=1), key(a, 'head', 4.2, 90, -8, 0),
            key(a, 'head', 4.55, 90, -8, 34, ease=1), key(a, 'head', 6.4, 90, -8, 34)]
    out += [key(a, 'sound', t, s, g) for t, s, g in ((.2, SCRAPE, .7), (1.5, SCRAPE, .6), (3.35, JOINT, 1.), (4.5, JOINT, .7), (6.2, SURGE, .9))]
    out += ['ANIM_KEY|0|%s|state|%g|0|%d|eng_vent_dark' % (a, t, v) for t, v in ((5.3, 1), (5.4, 0), (5.6, 1), (5.7, 0), (5.85, 1))]
    wx, wy = world((3, 3))
    out.append(rec('ANIM_SPAWN', a, a, wx - 5.7, 17.5, top, 0, 'eng_vent_stalk', 1, 0, 0, 0, 1, 0, 1, editorlabel='It walks along the lower duct'))
    # And then it is on your roof, going the way you are going.
    b = 'vent_overhead'
    out += ['ANIM|0|%s|none|5|0' % b, key(b, 'root', 0, 0, 0, 0, 0, 0, 0), key(b, 'root', 4.6, 0, 7.5, 0, 0, 0, 0)]
    for t, g, s in ((.05, 1., .7), (.95, .8, .3), (1.7, .75, .26), (2.5, .65, .2), (3.3, .55, .14), (4.1, .5, .1)):
        out += [key(b, 'sound', t, BANG if g > .9 else CLANG, g), key(b, 'shake', t, s)]
    out += [key(b, 'sound', 1.3, SCRAPE, .7), key(b, 'sound', 4.5, DRAG, .7), 'ANIM_KEY|0|%s|state|4.9|0|0|eng_vent_dark' % b]
    out.append(rec('ANIM_SPAWN', b, b, wx - .6, wy, UP + .7, 0, 'eng_vent_stalk', 1, 0, 7.4, 0, 1, 0, 1, editorlabel='On the roof of the duct'))
    # The torn grille. First arm in front of you, second where you would have been.
    c = 'vent_stab'
    sx, sy = world((-1, 5))
    out += ['ANIM|0|%s|skinbot|3|0' % c, key(c, 'root', 0, 0, -1.1, 0, 0, 0, 0), key(c, 'root', .28, 0, 0, 0, 0, 14, 0, ease=1), key(c, 'root', .9, 0, -.25, 0, 0, 8, 0),
            key(c, 'root', 1.2, 0, 0, 0, 0, 16, 0, ease=1), key(c, 'root', 2.1, 0, -.1, 0, 0, 10, 0), key(c, 'root', 3, 0, -2.6, 0, 0, 0, 0)]
    level = LOW - .15 - FLOOR
    for arm, s, hits in (('armR', -1, ((0, .5), (.24, .5), (.36, 2.1), (.62, 2.), (.9, .7), (3, .4))), ('armL', 1, ((0, .4), (1.15, .5), (1.3, 2.2), (1.7, 2.1), (2.1, .8), (3, .4)))):
        out += [key(c, arm, t, s * .25, f, level + (.1 if f > 1.5 else 0)) for t, f in hits]
    out += [key(c, 'head', 0, 0, 10, 0), key(c, 'head', 3, 0, 10, 20)]
    out += [key(c, 'sound', t, s, g) for t, s, g in ((.05, SURGE, .9), (.34, BANG, 1.), (.4, SCRAPE, 1.), (1.28, BANG, .9), (1.5, SCRAPE, .9), (2.3, DRAG, .7))]
    out += [key(c, 'shake', .34, .8), key(c, 'shake', 1.28, .5)]
    out += ['ANIM_KEY|0|%s|state|%g|0|%d|eng_vent_blade' % (c, t, v) for t, v in ((.36, 1), (.7, 0), (1.3, 1), (1.8, 0))]
    out += [rec('ANIM_SPAWN', c, c, sx, sy - U - .75, FLOOR, 90, 'eng_vent_stab', 1, 0, 0, 0, 1, 0, 1, editorlabel='Arm through the torn grille'),
            rec('HAZARD', 6, sx - .3, sy - HALF, sx + .3, sy + .4, LOW - HALF, LOW + HALF, 45, 'eng_vent_blade', 1)]
    return out


def lamp(x, y, z, power, reach, kelvin, state='', value='', invert='', **named):
    return rec('LIGHT', x, y, z, 2, 0, power, reach, kelvin, 0, state, value, invert, **named)


def lights():
    wx, _ = world((3, 3))
    sx, sy = world((-1, 5))
    fx, _ = world(FAN)
    red = '|||||||1|0.16|0.08'
    out = [lamp(X0 + .4, 20.6, UP + .4, .22, 3.6, 2500),
           # Behind the big one as it goes by, so that what reaches you through the grille is mostly its shape.
           lamp(wx, 14.9, -12.9, 1.9, 9, 5600, 'eng_vent_dark', 1, 1, casts=1),
           # What it keeps in here.
           rec('LIGHT', 7.6, 11.9, -14.4, 2, 0, 1.5, 7.5, 2000, 0, '', '', '', '', '', '', .25, '', '', '', '', 1, .2, .1),
           lamp(sx, sy - 3.1, -15.3, 1.7, 7, 5200, 'eng_vent_stab', 1, casts=1),
           # The fan room. It is the only place in here with the lights on, and you can see it from the second window.
           lamp(18.5, 3.2, -12.2, 1.5, 11, 4300),
           lamp(fx, 4.4, LOW + .1, .5, 13, 4300, casts=1),
           lamp(21.6, 11.4, -12.0, .9, 6, 3600),
           # Its own.
           rec('LIGHT', X0, 23, UP, 2, 0, 1.25, 11, 5000, 0, 'eng_vent_hunt', 1, 0, '', '', '', .12, '', '', '', '', 1, .93, .82, rides='vent_hunter', casts=1),
           # Two inspection lamps somebody left in the upper run. They still work, which is how you get to see it go under one.
           rec('LIGHT', 19.05, 16.9, UP + .5, 2, 0, .3, 4.4, 2300, 0, '', '', '', '', '', '', .3, casts=1),
           rec('LIGHT', 9.95, 10.9, UP + .5, 2, 0, .34, 4.6, 2300, 0, '', '', '', '', '', '', .55, casts=1),
           # And one in each of the two long black stretches. Dark is frightening; black is a loading screen.
           rec('LIGHT', 13.1, 13.6, UP + .5, 2, 0, .24, 4, 4600, 0, '', '', '', '', '', '', .4),
           rec('LIGHT', 6.1, 17.5, LOW + .5, 2, 0, .36, 4.8, 2300, 0, '', '', '', '', '', '', .5, casts=1),
           # Through the second window: the fan room's light, cut into bars.
           lamp(17.2, 11.0, -13.0, .95, 5.5, 4300, casts=1),
           # Light comes up out of the hole, so that you find it before you fall down it.
           rec('LIGHT', 3.45, 8.9, LOW + .1, 2, 0, .42, 4.8, 4600, 0),
           # A dead lamp on the floor, still trying.
           rec('LIGHT', fx - .2, 5.4, FLOOR + .5, 2, 0, .7, 3.4, 5000, 0, 'eng_vent_over', 1, 0, '', '', '', .85)]
    for x, y, z in ((14.2, 12.2, UP), (6.6, 10.4, UP - .4), (6.2, 15.6, LOW), (13.4, 19.2, LOW), (18.7, 15.2, LOW)):   # the hall wakes up with it
        out.append(rec('LIGHT', x, y, z, 2, 0, 1.15, 5.5, 1800, 0, 'eng_vent_hunt', 1, 0, 1.6, .8, round((x * 7 + y) % 1.6, 2), .1, '', '', '', '', 1, .14, .07))
    return out


def chase():
    z1, z2 = UP - HALF, LOW - HALF
    pts = [world(p) + (z1,) for p in UPPER] + [world(p) + (z2,) for p in LOWER]
    pts[0] = (X0, 23.6, z1)
    pts[-1] = (pts[-1][0], world(FAN)[1] + .55, z2)
    out = [rec('CREATURE', 9, 2.1, 2.1, FLOOR + .1, BIG, 400, 'eng_vent_hunt', name='vent_hunter', editorlabel='What follows you in'),
           rec('CHASE', 'vent_run', 'vent_hunter', 'eng_vent_hunt', slow=1.4, fast=3.5, near=2.6, far=8.5, hurts=42, done='eng_vent_over', ends='breaks')]
    return out + [rec('CHASE_POINT', 'vent_run', *p) for p in pts]


def event(name, box, needs, acts, trigger=None, label=''):
    out = [rec('SCRIPT_EVENT', name, *box, '', 1, 0, **({'editorlabel': label} if label else {}))]
    out += [rec('SCRIPT_REQUIRE', name, *r) for r in needs]
    if trigger:
        out.append(rec('SCRIPT_TRIGGER', name, trigger, 'all', 0))
    return out + [rec('SCRIPT_ACTION', name, *a) for a in acts]


def script():
    wx, _ = world((3, 3))
    x3, y3 = world((6, 6))
    xh, yh = world((-1, 8))
    xs, ys = world((-1, 5))
    fx, fy = world(FAN)
    every = (0, 0, 24, 24, -100, 100)
    up, low = (UP - .8, UP + .8), (LOW - .8, LOW + .8)
    return (event('vent_in', (X0 - .7, 21.8, X0 + .7, 23.9, *up), [], [('CHECKPOINT',), ('NOISE', 'metal_moan', .7, 'ahead', 0)], label='Into the duct') +
            event('vent_seen', (wx - 1.1, 19.4, wx + 1.2, 20.8, *up), [], [('STATE', 'eng_vent_stalk', 1)], label='Something at the grille') +
            event('vent_half', (x3 - .7, y3 - 1.3, x3 + .7, y3 + 1.6, *up), [], [('CHECKPOINT',), ('NOISE', 'monster_breath', .5, 'behind', 0)], label='Before it comes') +
            event('vent_comes', (xh - .7, yh - .7, xh + 2.4, yh + .7, *up), [],
                  [('STATE', 'eng_vent_hunt', 1), ('NOISE', 'metal_fall', 1.6, 'behind', 0), ('SHAKE', .5), ('LATER', 'eng_vent_howl', 1, 1.3)], label='It comes in behind you') +
            event('vent_howls', every, [('eng_vent_howl', '=', 1)], [('NOISE', 'metal_drag', 1.4, 'behind', 0), ('NOISE', 'monster_growl', .7, 'behind', 0)], 'map') +
            event('vent_blade', (xs - 3.1, ys - .7, xs - 1.5, ys + .7, *low), [], [('STATE', 'eng_vent_stab', 1)], label='The torn grille') +
            event('vent_through', (fx - 1.6, 5, fx + 1.6, fy - .9, FLOOR - .2, LOW + .8), [],
                  [('LATER', 'eng_vent_fan', 1, .25), ('LATER', 'eng_vent_spin', 1, 1.75)], label='You are past the fan') +
            event('vent_done', every, [('eng_vent_over', '=', 1)],
                  [('NOISE', 'metal_fall', 1.8, 'ahead', 0), ('NOISE', 'metal_bang', 1.6, 'ahead', 0), ('SHAKE', 1.1), ('STATE', 'eng_vent_sparks', 1), ('LATER', 'eng_vent_sparks', 0, 2.6),
                   ('STATE', 'eng_vent_hunt', 0), ('LATER', 'eng_vent_quiet', 1, 4)], 'map', 'The fan takes it') +
            event('vent_quiet', every, [('eng_vent_quiet', '=', 1)], [('OBJECTIVE', 'eng_obj_vent', 2), ('CHECKPOINT',)], 'map'))


def hall():
    fx, fy = world(FAN)
    out = []
    # The south wall's opening, closed round the duct; the east one, a way out at the passage's height.
    d = .69
    out += [struct(10, 23, X0 - d, 24, FLOOR, CEIL, CONCRETE), struct(X0 + d, 23, 14, 24, FLOOR, CEIL, CONCRETE),
            struct(X0 - d, 23, X0 + d, 24, FLOOR, UP - d, CONCRETE), struct(X0 - d, 23, X0 + d, 24, UP + d, CEIL, CONCRETE)]
    out += [struct(23, 10, 24, 14, FLOOR, -15, CONCRETE), struct(23, 10, 24, 10.3, -15, CEIL, CONCRETE), struct(23, 12.6, 24, 14, -15, CEIL, CONCRETE),
            struct(23, 10.3, 24, 12.6, -12.5, CEIL, CONCRETE)]
    # The fan room is a cage, because the drives are live and nobody trusted the night shift.
    out += [struct(20, 9.4, 23, 13, FLOOR, -15, CONCRETE), rec('STAIR', 21, 4, 23, 9.4, FLOOR, -15, 18, 1, 1, 0, '', 1, tread=46, stringer=12)]
    cage, r = 8.6, .72
    link = lambda x1, y1, x2, y2, z1, z2: struct(x1, y1, x2, y2, z1, z2, LINK)
    out += [link(13, cage - .02, fx - r, cage + .02, FLOOR, CEIL), link(fx + r, cage - .02, 20, cage + .02, FLOOR, CEIL),
            link(fx - r, cage - .02, fx + r, cage + .02, FLOOR, LOW - r), link(fx - r, cage - .02, fx + r, cage + .02, LOW + r, CEIL),
            link(12.98, 1, 13.02, cage, FLOOR, CEIL), link(19.98, cage, 20.02, 13, FLOOR, CEIL), link(20, 12.98, 23, 13.02, FLOOR, CEIL)]
    for x, y in ((13, 1.04), (13, 4.8), (13, cage), (fx - r, cage), (fx + r, cage), (20, cage), (20, 13), (22.96, 13)):
        out.append(struct(x - .035, y - .035, x + .035, y + .035, FLOOR, CEIL, STEEL))
    for x1, y1, x2, y2 in ((13, cage - .03, 20, cage + .03), (12.97, 1, 13.03, cage), (19.97, cage, 20.03, 13), (20, 12.97, 23, 13.03)):
        for z in (FLOOR + .02, -14.9 if x1 < 20 else -13.9):
            if z > FLOOR + 1 and y1 > 8 and y2 < 9:
                z = -14.6
            out.append(struct(x1, y1, x2, y2, z, z + .06, STEEL, 0))
    # Columns, their feet, and the crane beams they carry.
    for x, y in ((7, 3.2), (7, 11.4), (7, 20.9), (13.1, 11.2)):
        out += [struct(x - .19, y - .13, x + .19, y + .13, FLOOR, CEIL, PLATEWORK), struct(x - .25, y - .19, x + .25, y + .19, FLOOR, FLOOR + .35, 47, 0)]
    for y in (3.2, 11.4, 22.2):
        out.append(struct(1, y - .12, 23, y + .12, CEIL - .32, CEIL, STEEL, 0))
    # The machines the ducts belong to.
    for x in (3.4, 5.2, 8.8, 10.6):
        out.append(rec('FIXTURE', 284, x, 1.95, 0, .79, 1.49, 1.95, 0, 1))
    out += [rec('FIXTURE', 475, 18.4, 2.1, 0, 1.69, 1.93, .52, 0, 1), rec('FIXTURE', 475, 15.6, 2.1, 0, 1.69, 1.93, .52, PI, 1),
            rec('FIXTURE', 248, 5.2, 21.9, 0, 3.06, .94, 1.75, 0, 1), rec('FIXTURE', 87, 22.2, 1.7, 0, .53, .56, .95, .6, 1), rec('FIXTURE', 87, 21.6, 1.6, 0, .53, .56, .95, 2.1, 1)]
    for x, r in ((9.0, .14), (12.2, .09), (17.8, .14)):
        out.append(rec('PIPE', x, 1.25, x, 1.25, FLOOR, r, CEIL, 3))
    out += [rec('PIPE', 1, 22.6, 23, 22.6, -16.4, .11, -16.4, 3), rec('PIPE', 1.35, .95, 1.35, 23.05, -12.3, .16, -12.3, 3), rec('PIPE', 1.75, .95, 1.75, 23.05, -12.5, .08, -12.5, 2)]
    # People. They were people.
    for x, y, drop, turn in ((6.1, 12.9, 2.5, 1.7), (7.3, 13.4, 2.9, 1.3), (8.3, 12.6, 2.3, 2.0), (6.5, 10.1, 2.7, 1.5), (8.0, 10.6, 3.1, 1.9)):
        out += [rec('CHAIN', x, y, CEIL, drop, .014), rec('HUNG_SUIT', x, y, CEIL - drop - .05, turn)]
    # Years of condensation off cold ducts, and nobody to mop.
    out += [rec('WEAR', *w) for w in ((0, 3.4, 8, 3.5, 18, 1.6, .7), (0, 5, 17.5, 16, 17.4, 1.5, .7), (0, 13.5, 7.6, 19.5, 7.8, 1.2, .6), (0, 7, 12, 8, 12.5, 2.2, .9), (0, 16.4, 3, 16.6, 7.5, 1.4, .7),
                                      (0, 21.4, 10, 22.8, 12.2, .9, .6))]
    return out


def sounds():
    fx, fy = world(FAN)
    return [rec('AMBIENT', 'vent_airflow', X0, 20.5, UP, .7, 11, 0), rec('AMBIENT', 'vent_airflow', 12, 13.6, UP, .55, 12, 0), rec('AMBIENT', 'drone', 12, 12, -15, .6, 26, 0),
            rec('AMBIENT', 'metal_tapping', 4, 14.5, LOW, .5, 13, 0), rec('AMBIENT', 'haunting', 7.3, 12.4, -15.6, .55, 9, 0), rec('AMBIENT', 'mechanical', 17, 4, -17, .45, 11, 0)]


def objective(text='THE BLAST DOOR JAMMED. AIR IS MOVING IN THE VENT TRUNK, SO IT GOES SOMEWHERE.'):
    return rec('OBJECTIVE_TEXT', 'eng_obj_vent', text)


def build204():
    rows = []
    for y in range(24):
        if y == 0:
            r = '#' * 24
        elif y == 23:
            r = '#' * 10 + '....' + '#' * 10
        else:
            r = '#' + '.' * 22 + ('.' if 10 <= y <= 13 else '#')
        rows.append('ROW|0|0|%d|%s' % (y, r))
    name = 'ENGINEERING / AIR HANDLING'
    head = ['META_LEVEL_ID: 0', 'META_LEVEL_NAME: ' + name, 'META_DEFAULT_TARGET: CUSTOM', 'META_CAMPAIGN_NAME: ' + name, '',
            '# Campaign chunk 204, written by tools/campaign/vent_chase.py. Edit it in the Campaign Builder like any custom map,',
            '# and then never run that script again.', '',
            '--- CUSTOM_CAMPAIGN_DATA_START ---', 'FORMAT|2', 'CAMPAIGN|%s|0' % name, '',
            'MAP|0|%s|49|1392|18|4|%g|0|%g|0.2|industrial_night|0|1|0|1|0|97|0|9|3.1415927|0|0|0.07|0.07|0.075|0.0125' % (name, FLOOR, CEIL),
            'SURFACE|0|2|0|6', 'LAYER|0|0|%s|%g|0' % (name, FLOOR)] + rows
    body = hall() + duct() + fan() + lights() + chase() + stalker() + script() + sounds()
    body += ['ZONE|0|0|0|24|24|%s|-1000|1000||0.06|0.06|0.075|0.006' % name, 'REVERB|0|0.75|2.6', objective()]
    path = os.path.join(MAPS, '204 ENGINEERING - AIR HANDLING.rmc')
    open(path, 'w', encoding='utf-8', newline='').write('\n'.join(head + body + ['--- CUSTOM_CAMPAIGN_DATA_END ---']) + '\n')
    print(204, len(body), 'records')


def swap(text, old, new):
    if new in text:
        return text
    assert text.count(old) == 1, old
    return text.replace(old, new)


def put(number, lines, edit):
    scenes.BEGIN, scenes.END = BEGIN, END
    scenes.put(number, lines, edit)


def trunk():
    """203. A duct mouth between two columns, its grille hanging by one corner."""
    def edit(t):
        t = swap(t, 'ROW|0|0|0|########################', 'ROW|0|0|0|##########....##########')
        t = swap(t, '|49|1416|18|18|-15|0|-11.2|0.2|industrial_night|0|0|0|1|0|97', '|49|1416|18|18|-15|0|-11.2|0.2|industrial_night|1|0|0|1|0|97')
        return t.replace('FIXTURE|0|300|11.77|1.04|1.9|0.82|0.06|0.8|0|0\n', '')
    d, lo, hi = .69, -15., -11.2
    out = [struct(10, 0, X0 - d, 1, lo, hi, CONCRETE), struct(X0 + d, 0, 14, 1, lo, hi, CONCRETE), struct(X0 - d, 0, X0 + d, 1, lo, UP - d, CONCRETE), struct(X0 - d, 0, X0 + d, 1, UP + d, hi, CONCRETE)]
    out.append(piece(SHORT, X0, .65, UP - .6775, 1.355, 1.3, 1.355, 0, lo, hollow=1))
    for x1, x2, z1, z2 in ((X0 - .73, X0 - HALF, UP - .73, UP + .73), (X0 + HALF, X0 + .73, UP - .73, UP + .73), (X0 - HALF, X0 + HALF, UP - .73, UP - HALF), (X0 - HALF, X0 + HALF, UP + HALF, UP + .73)):
        out.append(struct(x1, 0, x2, 1.3, z1, z2, PROXY))
    for y, h in ((1.62, .4), (2.05, .2)):
        out.append(struct(X0 - .8, 1.02, X0 + .8, y, lo, lo + h, STEEL))     # the plinth it is stood on: a step, by luck
    # Hung by its top right corner and moving. Nothing in this room has moved for six hundred days.
    a, hx, hz = 'vent_grille_swings', X0 + .6, UP + .62
    out.append('ANIM|0|%s|model:%d|3.6|1' % (a, GRILLE))
    for t, r in ((0, 47), (.9, 53), (1.8, 48), (2.7, 43), (3.6, 47)):
        q = math.radians(r)
        cx, cz = .6, -.6        # hinge to the middle of the grille, in its own frame
        out.append(key(a, 'root', t, -(cx * math.cos(q) - cz * math.sin(q)), 0, cx * math.sin(q) + cz * math.cos(q) - HALF, 0, 0, r, ease=1))
    out += [key(a, 'sound', .95, CREAK, .35), rec('ANIM_SPAWN', a, a, hx, 1.36, hz, 90, 'eng_blast_jam', 1, editorlabel='Hanging grille', **{'while': 1})]
    # Until the blast door jams it is bolted over the mouth, or you could leave before anything had happened to you.
    out.append(rec('DOOR', X0 - .65, X0 + .65, .85, UP - HALF + 15 - .04, 0, 0, 0, 0, -1, 'eng_blast_jam', 1, '', '', '', '', '', 1,
                   'GRILLE', 'BOLTED ON / COLD AIR COMES THROUGH IT', '', '', '', '', 1, editorlabel='Grille over the duct mouth'))
    out += [rec('AMBIENT', 'vent_airflow', X0, 1.2, UP, .95, 15, 0),
            rec('EMITTER', X0, 1.9, UP - .45, .5, .9, .9, .16, .011, .004, 30, 4, .8), objective()]
    out += event('vent_air', (X0 - 3, 1, X0 + 3, 4.5, -100, 100), [('eng_power_restored', '=', 1)], [('NOISE', 'metal_moan', .6, 'ahead', 0)], label='The air sounds like something')
    put(203, out, edit)


def passage():
    """202. The hole in its west wall. You come out behind the door that beat you."""
    y1, y2, top = 10.3, 12.6, -12.5

    def edit(t):
        t = swap(t, '|73|1392|12|12|-15|0|-11.2|0.2|industrial_night|0|1|0|0|0|97', '|73|1392|12|12|-15|0|-11.2|0.2|industrial_night|0|1|1|0|0|97')
        for r in range(10, 14):
            t = swap(t, 'ROW|0|0|%d|#......................#' % r, 'ROW|0|0|%d|.......................#' % r)
        for old in ('STRUCT|0|0|0|10|24|-15|-11.2|0|3\n', 'STRUCT|0|9.96|2|10|24|-15|-13.8|0|38|0\n', 'STRUCT|0|9.95|2|10.01|24|-13.8|-13.74|0|20|0\n'):
            t = t.replace(old, '')
        return t
    out = [struct(0, 0, 10, y1, -15, CEIL, CONCRETE), struct(0, y2, 10, 24, -15, CEIL, CONCRETE), struct(0, y1, 10, y2, top, CEIL, CONCRETE)]
    for a, b in ((2, y1), (y2, 24)):
        out += [struct(9.96, a, 10, b, -15, -13.8, 38, 0), struct(9.95, a, 10.01, b, -13.8, -13.74, 20, 0)]
    for y in (y1, y2 - .08):
        out.append(struct(9.9, y, 10.06, y + .08, -15, top, STEEL, 0))
    out += [struct(9.9, y1, 10.06, y2, top - .08, top, STEEL, 0), rec('PIPE', 0, y1 + .2, 10, y1 + .2, top - .16, .07, top - .16, 3), rec('PIPE', 0, y1 + .38, 10, y1 + .38, top - .12, .035, top - .12, 2),
            lamp(4.6, y1 + .3, top - .25, .8, 6, 3400), rec('WEAR', 0, .5, 11.5, 9.6, 11.4, 1.1, .7), rec('AMBIENT', 'vent_airflow', 1, 11.4, -14, .4, 9, 0), objective()]
    out += event('vent_passage', (8.6, 10.3, 13.8, 13, -100, 100), [], [('CHECKPOINT',)], label='Out in the passage')
    put(202, out, edit)


def door():
    """189. Up it goes. Half a metre."""
    def edit(t):
        old = 'DOOR|0|10|14|0.5|0|1|0|0|0|-1|eng_power_restored|1|||||||BLAST DOOR|SEALED. NO POWER TO THE DOOR.'
        t = swap(t, old, 'DOOR|0|10|14|0.5|0|1|0|0|0|-1|eng_blast_lift|1|||0.2||||BLAST DOOR|SEALED. NO POWER TO THE DOOR.|||||1')
        # Green means go. It should stop saying so when the door does.
        for lampy, state in (('LIGHT|0|12|1.6|-12.2|0|0|1.2|6|3000||%s|1|1|', 'amber'), ('LIGHT|0|12|1.6|-12.2|2|0|1.7|8|3000||%s|1|0|', 'green')):
            t = swap(t, lampy % 'eng_power_restored', lampy % 'eng_blast_green')
        return t
    every = (0, 0, 24, 24, -100, 100)
    out = event('blast_lift', every, [('eng_power_restored', '=', 1)], [('STATE', 'eng_blast_green', 1), ('LATER', 'eng_blast_lift', 1, 15.5)], 'map', 'The blast door tries')
    out += event('blast_jam', every, [('eng_blast_lift', '=', 1)], [('NOISE', 'metal_moan', 1., 'ahead', 0), ('STATE', 'eng_blast_green', 0), ('LATER', 'eng_blast_jam', 1, .35), ('LATER', 'eng_blast_told', 1, 5.4)], 'map')
    out += event('blast_told', every, [('eng_blast_told', '=', 1)], [('OBJECTIVE', 'eng_obj_out', 2), ('OBJECTIVE', 'eng_obj_vent', 1)], 'map')
    # On the other side: a lamp at floor height, and hands.
    a = 'blast_hands'
    out += ['ANIM|0|%s|creature:9|6.2|0' % a]
    # Face and arms under the edge, scrabbling. Tipped forward, it is lower than the gap; its feet are in the air behind the door.
    out += [key(a, 'root', t, r, f, u, 0, n, 0) for t, r, f, u, n in ((0, .5, -3.2, 0, 0), (1.3, .2, -1.05, -.6, 28), (1.7, .2, -.84, -.66, 28), (4.3, .1, -.76, -.66, 28), (6.2, .6, -4.2, 0, 0))]
    out += [key(a, 'clip', t, 5, p) for t, p in ((0, 0), (1.5, .99), (1.52, 0), (2.4, .99), (2.42, 0), (3.2, .99), (3.22, 0), (4.3, .99), (4.32, .99), (6.2, 0))]
    out += [key(a, 'sound', t, s, g) for t, s, g in ((.02, BANG, 1.), (.9, SCRAPE, .7), (1.95, BANG, 1.), (2.65, BANG, .9), (2.8, SCRAPE, .9), (3.5, BANG, 1.), (5., DRAG, .7))]
    out += [key(a, 'shake', t, v) for t, v in ((.02, .5), (1.95, .35), (2.65, .3), (3.5, .45))]
    out += ['ANIM_KEY|0|%s|state|%g|0|%d|eng_blast_lamp' % (a, t, v) for t, v in ((.4, 1), (5.9, 0))]
    out += [rec('ANIM_SPAWN', a, a, 11.7, .1, -15, 90, 'eng_blast_jam', 1, 0, 0, 0, 1, 0, BIG, editorlabel='A face under the door'),
            rec('LIGHT', 12, 1.6, -12.2, 2, 0, 1.5, 8, 1800, 0, 'eng_blast_jam', 1, 0, 1.5, .8, '', '', '', '', '', '', 1, .13, .06),
            rec('LIGHT', 12.6, .1, -13.6, 2, 0, 1.0, 5.5, 5000, 0, 'eng_blast_lamp', 1, 0, '', '', '', .15, casts=1), objective()]
    put(189, out, edit)


if __name__ == '__main__':
    build204()
    trunk()
    passage()
    door()
