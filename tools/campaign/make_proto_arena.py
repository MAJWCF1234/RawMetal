"""Writes custom maps/Prototype Arena.rmc: a deathmatch arena in the prototype finishes.

Four maps in a square (48 x 48 m), each with a lower and an upper storey (the engine does not stack chunks, so the
four "upper maps" are the upper storeys), plus a nest on top of the middle:

  ground   a courtyard with cover, rooms and passages under the upper ring, the pit under the middle platform
  3.6 m    a ring deck round the walls, four gantries to the middle platform, stairs up at the corners and middle
  7.2 m    the nest, with the rifle

Each quarter has its own colour (NW red, NE blue, SW green, SE orange) and is the same quarter turned, so no side
is better. 16 spawns on three floors; guns, ammunition and first aid laid out the same way in every quarter.

    python tools/campaign/make_proto_arena.py
"""
import math
import os

OUT = os.path.join(os.path.dirname(__file__), '..', '..', 'custom maps', 'Prototype Arena.rmc')
SIZE, MID = 48.0, 24.0
UP, TOP, CEIL = 3.6, 7.2, 11.0
GREY, DARKGREY, WHITE, BLACK, RED, ORANGE, YELLOW, GREEN, CYAN, BLUE, PURPLE = 54, 55, 56, 57, 58, 60, 62, 64, 66, 68, 70
CHECK1, CHECK2, CHECK3, CHECK4, WATER = 72, 73, 74, 75, 76
QUARTER = (RED, BLUE, ORANGE, GREEN)                       # NW, NE, SE, SW: the order the turns visit
GEL = ((1, .25, .2), (.25, .45, 1), (1, .58, .18), (.25, 1, .45))
# PICKUP kinds.
HEALTH, SHELLS, ROUNDS, MACAMMO, MAC, PISTOL, SHOTGUN, SNIPER, SNIPERAMMO = range(9)


def g(v):
    return ('%.3f' % v).rstrip('0').rstrip('.') or '0'


rec = [[] for _ in range(4)]
spawns = []


def where(x, y):
    col, row = int(min(x, SIZE - .001) // 24), int(min(y, SIZE - .001) // 24)
    return row * 2 + col, x - col * 24, y - row * 24


def turn(x, y, k):
    for _ in range(k):
        x, y = SIZE - y, x
    return x, y


def turned(x1, y1, x2, y2, k):
    a, b = turn(x1, y1, k), turn(x2, y2, k)
    return min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])


def box(x1, y1, x2, y2, b, t, mat, rail=0, solid=1):
    for row in range(2):
        for col in range(2):
            a1, a2 = max(x1, col * 24) - col * 24, min(x2, col * 24 + 24) - col * 24
            b1, b2 = max(y1, row * 24) - row * 24, min(y2, row * 24 + 24) - row * 24
            if a2 - a1 > .02 and b2 - b1 > .02:
                m = row * 2 + col
                rec[m].append('STRUCT|%d|%s|%s|%s|%s|%s|%s|%d|%d|%d' % (m, g(a1), g(b1), g(a2), g(b2), g(b), g(t), rail, mat, solid))


def stair(x1, y1, x2, y2, bottom, top, along_y, up, k):
    """A flight in the NW quarter, turned k quarters."""
    lo, hi = ((x1, y1), (x2, y2)) if up else ((x2, y2), (x1, y1))
    a, b = turn(*lo, k), turn(*hi, k)
    ay = 1 - along_y if k % 2 else along_y
    rising = (b[1] > a[1]) if ay else (b[0] > a[0])
    bx1, by1, bx2, by2 = turned(x1, y1, x2, y2, k)
    m, lx, ly = where((bx1 + bx2) / 2, (by1 + by2) / 2)
    ox, oy = (bx1 + bx2) / 2 - lx, (by1 + by2) / 2 - ly
    rec[m].append('STAIR|%d|%s|%s|%s|%s|%s|%s|20|%d|%d|1|0.16|1|tread=%d|riser=%d' % (
        m, g(bx1 - ox), g(by1 - oy), g(bx2 - ox), g(by2 - oy), g(bottom), g(top), ay, rising, YELLOW, DARKGREY))


def rail(x1, y1, x2, y2, z, mat=YELLOW):
    """A guard rail along a line: a top bar, a mid bar and posts."""
    w = .07
    if abs(x2 - x1) >= abs(y2 - y1):
        box(x1, y1 - w / 2, x2, y1 + w / 2, z + .96, z + 1.04, mat)
        box(x1, y1 - w / 2, x2, y1 + w / 2, z + .48, z + .54, mat)
        n = max(1, int((x2 - x1) / 1.6))
        for i in range(n + 1):
            x = x1 + (x2 - x1 - w) * i / n
            box(x, y1 - w / 2, x + w, y1 + w / 2, z, z + .96, mat)
    else:
        box(x1 - w / 2, y1, x1 + w / 2, y2, z + .96, z + 1.04, mat)
        box(x1 - w / 2, y1, x1 + w / 2, y2, z + .48, z + .54, mat)
        n = max(1, int((y2 - y1) / 1.6))
        for i in range(n + 1):
            y = y1 + (y2 - y1 - w) * i / n
            box(x1 - w / 2, y, x1 + w / 2, y + w, z, z + .96, mat)


def lamp(x, y, z, rng, kelvin=4300, power=1.0, gel=None, shadows=0):
    m, lx, ly = where(x, y)
    f = ['LIGHT', str(m), g(lx), g(ly), g(z), '0', '0', g(power), g(rng), str(kelvin)] + [''] * 8 + [''] * 4
    f += [g(c) for c in gel] if gel else ['', '', '']
    f.append(str(shadows))
    rec[m].append('|'.join(f))


def pickup(kind, x, y, z, k):
    px, py = turn(x, y, k)
    m, lx, ly = where(px, py)
    rec[m].append('PICKUP|%d|%d|%s|%s|%s' % (m, kind, g(lx), g(ly), g(z)))
    # A pad under it, so a runner reads where things lie.
    pad = {HEALTH: GREEN, SHELLS: PURPLE, ROUNDS: PURPLE, MACAMMO: PURPLE, SNIPERAMMO: PURPLE}.get(kind, CYAN)
    box(px - .45, py - .45, px + .45, py + .45, z, z + .012, pad, 0, 0)


def spawn(x, y, z, yaw, k):
    px, py = turn(x, y, k)
    m, lx, ly = where(px, py)
    spawns.append('SPAWN|map=%d|x=%s|y=%s|z=%s|yaw=%d|team=0' % (m, g(lx), g(ly), g(z), (yaw + 90 * k) % 360))


def quarter(k):
    colour = QUARTER[k]

    def b(x1, y1, x2, y2, lo, hi, mat, r=0, s=1):
        box(*turned(x1, y1, x2, y2, k), lo, hi, mat, r, s)

    def r(x1, y1, x2, y2, z, mat=YELLOW):
        rail(*turned(x1, y1, x2, y2, k), z, mat)

    def l(x, y, z, *a, **kw):
        lamp(*turn(x, y, k), z, *a, **kw)

    # Floor, outer walls with a colour band, the lid.
    b(0, 0, 24, 24, 0, .006, GREY, 0, 0)
    b(0, 0, 8, 8, .006, .01, colour, 0, 0)
    b(0, 0, 24, .4, 0, CEIL, DARKGREY)
    b(0, .4, .4, 24, 0, CEIL, DARKGREY)
    b(.4, .4, 24, .46, 2.2, 2.9, colour, 0, 0)
    b(.4, .46, .46, 24, 2.2, 2.9, colour, 0, 0)
    b(.4, .4, 24, .46, 5.8, 6.5, colour, 0, 0)
    b(.4, .46, .46, 24, 5.8, 6.5, colour, 0, 0)
    b(0, 0, 24, 24, CEIL - .02, CEIL, BLACK, 0, 0)
    # The ring deck, 6 m wide, along this quarter's two outer walls.
    b(.4, .4, 24, 6, UP - .3, UP, WHITE)
    b(.4, 6, 6, 24, UP - .3, UP, WHITE)
    b(6, 5.9, 24, 6.02, UP - .3, UP - .02, colour, 0, 0)
    b(5.9, 6, 6.02, 24, UP - .3, UP - .02, colour, 0, 0)
    for px, py in ((5.55, 5.55), (11.8, 5.55), (18, 5.55), (5.55, 11.8), (5.55, 18)):
        b(px, py, px + .45, py + .45, 0, UP - .3, colour)
    # Rooms under the ring: two partitions with a doorway, and a window slot to the courtyard.
    for x in (12, 18.6):
        b(x, .4, x + .3, 1.6, 0, UP - .3, CHECK2)
        b(x, 3.6, x + .3, 5.55, 0, UP - .3, CHECK2)
        b(x, 1.6, x + .3, 3.6, 2.35, UP - .3, CHECK2)
    b(.4, 13, 1.8, 13.3, 0, UP - .3, CHECK2)
    b(3.8, 13, 5.55, 13.3, 0, UP - .3, CHECK2)
    b(1.8, 13, 3.8, 13.3, 2.35, UP - .3, CHECK2)
    b(12.3, 5.65, 15, 5.95, 0, 1.15, CHECK3)
    b(12.3, 5.65, 15, 5.95, 2.1, UP - .3, CHECK3)
    b(5.65, 15.5, 5.95, 18, 0, 1.15, CHECK3)
    b(5.65, 15.5, 5.95, 18, 2.1, UP - .3, CHECK3)
    # Cover up on the ring.
    b(14, 2.4, 15.2, 3.6, UP, UP + 1.15, CHECK4)
    b(2.4, 16, 3.6, 17.2, UP, UP + 1.15, CHECK4)
    b(3.4, 3.4, 4.2, 4.2, UP, UP + 2.2, colour)
    # Ring rails: open where the corner stair lands and where the gantries leave.
    r(6, 5.96, 22.8, 5.96, UP)
    r(5.96, 7.8, 5.96, 22.8, UP)
    # The corner stair, courtyard to ring.
    stair(6, 6, 13, 7.8, 0, UP, 0, 0, k)
    # Gantries to the middle (half of each, the neighbouring quarter lays the other half).
    b(22.8, 6, 24, 18, UP - .22, UP, YELLOW)
    b(6, 22.8, 18, 24, UP - .22, UP, YELLOW)
    r(22.84, 6, 22.84, 18, UP)
    r(6, 22.84, 18, 22.84, UP)
    b(22.6, 11.8, 23.0, 12.2, 0, UP - .22, DARKGREY)
    b(11.8, 22.6, 12.2, 23.0, 0, UP - .22, DARKGREY)
    # The middle platform and the pit under it.
    b(18, 18, 24, 24, UP - .3, UP, WHITE)
    b(18, 18, 18.6, 18.6, 0, UP - .3, colour)
    b(17.9, 19.9, 18.1, 22.8, UP - .3, UP - .02, colour, 0, 0)
    r(18.04, 19.8, 18.04, 22.8, UP)
    r(18.04, 18.04, 22.8, 18.04, UP)
    b(20.2, 20.2, 22.4, 20.55, 0, 1.15, CHECK1)
    b(20.2, 20.55, 20.55, 22.4, 0, 1.15, CHECK1)
    stair(11, 18, 18, 19.8, 0, UP, 0, 1, k)
    b(21.6, 21.6, 22, 22, UP, TOP - .25, DARKGREY)
    # The nest.
    b(21, 21, 24, 24, TOP - .25, TOP, PURPLE)
    # Courtyard cover: an L wall, a block, crates, a low step block.
    b(10, 13.4, 14.2, 13.8, 0, 1.35, colour)
    b(13.8, 10, 14.2, 13.4, 0, 1.35, colour)
    b(9, 17.2, 10.2, 18.4, 0, 1.2, CHECK4)
    b(17.4, 9, 18.6, 10.2, 0, 1.2, CHECK4)
    b(18.6, 9.3, 19.5, 10.2, 0, .6, CHECK4)
    b(16, 15, 17, 16, 0, 2.6, DARKGREY)
    b(9, 21, 9.4, 24, 0, 2.4, CHECK1)
    b(21, 9, 24, 9.4, 0, 2.4, CHECK1)
    # Lights: under the ring, over the courtyard, a wash of the quarter's colour, over and under the middle.
    for x, y in ((6.5, 3), (15.3, 3), (21.5, 3), (3, 8.5), (3, 17), (3, 22)):
        l(x, y, UP - .36, 8.5, 4300, 1.15)
    l(12, 12, CEIL - .12, 18, 5200, 1.7, shadows=1)
    l(23, 10, CEIL - .12, 14, 5200, 1.2)
    l(10, 23, CEIL - .12, 14, 5200, 1.2)
    l(3.5, 3.5, 8.6, 13, 4000, 2.0, gel=GEL[k])
    l(16, 2.5, 7.4, 10, 4000, 1.4, gel=GEL[k])
    l(2.5, 16, 7.4, 10, 4000, 1.4, gel=GEL[k])
    l(21.3, 21.3, UP - .36, 7, 2800, 1.0)
    l(19.5, 19.5, CEIL - .12, 12, 4600, 1.2, shadows=1)
    # Spawns: the corner room, the ring (both sides) and the courtyard.
    # Coming out of the middle there are three ideas worth having, and one for people who are leaking.
    for n, (tag, word, x, y, z, yaw, extra) in enumerate((
            ('DECISION', '', 8.5, 15.5, 0, 0, 'who=players|radius=3|again=25'),
            ('CHOICE', 'run', 20.5, 2.4, UP, 160, 'chance=1.5'),
            ('CHOICE', 'hide', 2.4, 20.5, UP, 290, 'seconds=7|only=fit'),
            ('CHOICE', 'hide', 2.2, 2.2, 0, 45, 'chance=4|seconds=5|only=hurt'),
            ('CHOICE', 'leave', 8.5, 17.0, 0, 0, 'chance=1.5'))):
        px, py = turn(x, y, k)
        m, lx, ly = where(px, py)
        faces = round(math.radians((yaw + 90 * k + 180) % 360 - 180), 4)
        rec[m].append('|'.join([tag, str(m), 'quarter_%d' % k] + ([word] if word else []) + [g(lx), g(ly), g(z)] + ([str(faces)] if word else []) + [extra]))
    spawn(2.2, 2.2, 0, 45, k)
    spawn(20.5, 2.4, UP, 160, k)
    spawn(2.4, 20.5, UP, 290, k)
    spawn(8.5, 15.5, 0, 0, k)
    # Pickups, the same in every quarter; the heavy gun alternates.
    pickup(PISTOL, 12, 12, 0, k)
    pickup(SHOTGUN if k % 2 else MAC, 3, 4.5, UP, k)
    pickup(MAC if k % 2 else SHOTGUN, 15.3, 2, 0, k)
    pickup(SHELLS, 9, 3, 0, k)
    pickup(ROUNDS, 3, 10, 0, k)
    pickup(MACAMMO, 18, 3, UP, k)
    pickup(ROUNDS, 16, 12, 0, k)
    pickup(SHELLS, 3, 21, UP, k)
    pickup(HEALTH, 2, 16, 0, k)
    pickup(HEALTH, 9, 2, UP, k)
    pickup(HEALTH, 11.5, 15.5, 0, k)


def main():
    for k in range(4):
        quarter(k)
    # Up to the nest: two flights beside it, one from each side. A flight never crosses a map seam: the map the
    # climber walks into would not have it.
    for k in (0, 2):
        stair(18.5, 19.2, 22.6, 20.95, UP, TOP, 0, 1, k)
        x1, y1, x2, y2 = turned(22.6, 19.2, 24, 21.02, k)
        box(x1, y1, x2, y2, TOP - .25, TOP, PURPLE)
    rail(21, 21.04, 22.6, 21.04, TOP)
    rail(24, 21.04, 27, 21.04, TOP)
    rail(21, 26.96, 24, 26.96, TOP)
    rail(25.4, 26.96, 27, 26.96, TOP)
    rail(21.04, 21, 21.04, 27, TOP)
    rail(26.96, 21, 26.96, 27, TOP)
    pickup(SNIPER, 24, 24, TOP, 0)
    pickup(SNIPERAMMO, 22.4, 24, TOP, 0)
    pickup(SNIPERAMMO, 22.4, 24, TOP, 2)
    pickup(HEALTH, 24, 24, 0, 0)
    pickup(SNIPERAMMO, 24, 19.2, UP, 2)
    lamp(24, 24, CEIL - .12, 12, 3600, 1.6, gel=(.75, .35, 1), shadows=1)
    lamp(24, 24, UP - .36, 7, 4000, 1.2, gel=(.75, .35, 1))
    lamp(24, 24, TOP - .3, 5, 4000, .9)

    names = ('Red Quarter', 'Blue Quarter', 'Green Quarter', 'Orange Quarter')
    lines = ['--- CUSTOM_CAMPAIGN_DATA_START ---', '# Generated by tools/campaign/make_proto_arena.py: edit the script, not this file.',
             'FORMAT|2', 'CAMPAIGN|Prototype Arena|0',
             'MULTIPLAYER|deathmatch=1|coop=0|dmmap=-1|maxplayers=8|fraglimit=25|timelimit=10|friendlyfire=0']
    for m in range(4):
        col, row = m % 2, m // 2
        lines.append('MAP|%d|%s|%d|%d|12|12|0|0|%s|0.5|industrial_night|%d|%d|%d|%d|0|-1|0|0|0.785|0|0|0.09|0.1|0.13|0.006|0|' % (
            m, names[m], col * 24, row * 24, g(CEIL), row > 0, row < 1, col > 0, col < 1))
        lines.append('LAYER|%d|0|Ground floor|0|0' % m)
        for r in range(24):
            lines.append('ROW|%d|0|%d|%s' % (m, r, '.' * 24))
        lines.append('ZONE|%d|0|0|24|24|%s Lower|-1|%s' % (m, names[m], g(UP - .4)))
        lines.append('ZONE|%d|0|0|24|24|%s Upper|%s|%s' % (m, names[m], g(UP - .4), g(CEIL)))
        lines.extend(rec[m])
    # Map 0's own start is the single player's: the courtyard, looking in.
    lines.extend(spawns)
    lines.append('--- CUSTOM_CAMPAIGN_DATA_END ---')
    with open(OUT, 'w', newline='\n') as fh:
        fh.write('\n'.join(lines) + '\n')
    count = {}
    for line in lines:
        count[line.split('|')[0]] = count.get(line.split('|')[0], 0) + 1
    print('wrote', os.path.normpath(OUT), {k: v for k, v in count.items() if k not in ('ROW',)})


if __name__ == '__main__':
    main()
