"""The Works: the room behind Cage Repair where the machines are. A bottle line that runs by itself once somebody throws the
switch, a mine cart that is thrown along and stopped, a pipe, boxes that know how full they are, a gate, a platform, and
walls at angles nobody could build before.

works(text) takes a whole Starter Map and gives it back, with the room in it once however often it is run.
python tools/campaign/museum_works.py does it to the file.
"""
import base64, math, os
from museum_repair import MAPFILE, PI, HALF, N, S, E, W, STEEL, DARK, RUST, Room

BEGIN, END = '# the works: begin (tools/campaign/museum_works.py)', '# the works: end'
FROM, AT = '89', (360, 72)                  # the room it opens off, and where it stands
BOTTLE, TIN, BOX = 384, 574, 17
IRON, CONCRETE, PLATE, GLASS = 11, 15, 20, 17
OWN = 230


def tiles():
    """A picture of somebody's own, 64 by 64: glazed diamonds, a shade different from one to the next."""
    px = bytearray()
    for y in range(64):
        for x in range(64):
            d = abs(x % 32 - 15.5) + abs(y % 32 - 15.5)
            c = (44, 84, 96) if d < 11 else (202, 190, 158) if d < 14 else (104, 46, 36)
            n = ((x * 37 + y * 91 + x * y % 13) % 9 - 4) * 2 + (x // 32 + y // 32) % 2 * 8
            px += bytes(max(0, min(255, v + n)) for v in c) + b'\xff'
    return base64.b64encode(bytes(px)).decode()


def shell(r, top):
    """The same walls as the rest of the wing: a black foot, a brass line, a warm cornice."""
    r.out.append('MATERIAL|%s|201|Polished basalt|33|38|40|48|0.8|0.8|1.3|0.8|0.15|0|0.6|1.5' % r.i)
    r.out.append('MATERIAL|%s|200|Polished brass|2|214|168|76|0.92|1.15|1.2|0.85|1|0|1|1' % r.i)
    r.out.append('MATERIAL|%s|212|Warm render|41|178|170|156|0.55|1.12|1.1|0|0|0|1.3|1' % r.i)
    runs = [(1, 1, 11, 1), (13, 1, 23, 1), (1, 23, 23, 23), (1, 1, 1, 23), (23, 1, 23, 23)]
    for deep, z0, z1, m in ((.05, 0, .28, 201), (.03, 1.02, 1.07, 200), (.12, top - .32, top - .14, 212)):
        for x1, y1, x2, y2 in runs:
            if y1 == y2:
                a, b = (y1, y1 + deep) if y1 < 12 else (y1 - deep, y1)
                r.st(x1, a, x2, b, z0, z1, m, 0)
            else:
                a, b = (x1, x1 + deep) if x1 < 12 else (x1 - deep, x1)
                r.st(a, y1, b, y2, z0, z1, m, 0)


def button(r, kind, x, y, wall, out, **named):
    r.rec('SIGNAL', kind, x, y, 1.15, wall + PI, *['out=' + out] + ['%s=%s' % ('in' if k == 'hears' else k, v) for k, v in named.items()])


def fill(r):
    shell(r, r.top)
    for x in (4, 12, 20):
        for y in (4, 12, 20):
            r.rec('LIGHT', x, y, r.top - .15, 0, 0, 1.0, 13)
    r.rec('ZONE', 9, 0, 15, 3, '', '', '', 'THE WORKS')
    r.rec('MATERIAL', OWN, 'Our own tiles', 41, 255, 255, 255, 0, 1, 1, .45, 0, 0, .5, 1.2, 'art=works_tiles')

    # ---- The bottle line. Two dispensers over one belt; the second belt puts the tins in a crate and lets the bottles by, and
    # the maker at the end packs them three to a box.
    for x, y in ((11.9, 8), (9.1, 9.25)):
        r.st(x - .6, y - .6, x + .6, y + .6, 0, .75, DARK)
    r.rec('MACHINE', 'dispenser', 11.9, 8, .75, -HALF, 'gives=%d' % BOTTLE, 'every=4', 'when=works_run', 'count=9', 'group=glass', 'name=works_glass')
    r.rec('MACHINE', 'dispenser', 9.1, 9.25, .75, PI, 'gives=%d' % TIN, 'every=9', 'when=works_run', 'count=4', 'group=tins', 'name=works_tins')
    r.rec('CONVEYOR', 9.0, 8, 1.35, 5, .8, -HALF, 'speed=0.9', 'when=works_run')
    r.rec('CONVEYOR', 4.75, 8, 1.35, 3.5, .8, -HALF, 'speed=0.9', 'when=works_run', 'takes=tins', 'side=left', 'sets=works_sorted')
    r.rec('STORAGE', 'crate', 4.75, 9.2, 0, PI, 'start=open', 'full=works_crate', 'name=works_crate_a')
    r.rec('MACHINE', 'maker', 1.95, 8, 0, PI, 'gives=%d' % BOX, 'wants=glass*3', 'seconds=3', 'count=6', 'sets=works_boxes', 'name=works_packer')
    button(r, 'switch', 9.6, 1.1, N, 'works_run', start=1)

    # ---- The line: off a trestle, thrown along while the button says so, held where the brake is, and back again.
    a = [(21.5, 3, 1.5), (21.5, 8, 0), (21.5, 13, 0), (20.6, 15.6, 0), (18.4, 17, 0), (14.4, 17, 0), (7, 17, .9)]
    kinds = ['plain', 'powered', 'plain', 'plain', 'brake', 'plain']
    more = {'powered': ['speed=4', 'when=works_throw'], 'brake': ['when=works_hold', 'sets=works_held']}
    for (p, q), kind in zip(zip(a, a[1:]), kinds):
        r.rec('TRACK', *p, *q, kind, *more.get(kind, []))
    r.rec('CART', 21.5, 3.4, 'name=works_tub')
    button(r, 'button', 22.9, 10.5, E, 'works_throw', seconds=4)
    r.st(16.35, 15.25, 16.45, 15.35, 0, 1.45, DARK)
    r.rec('SIGNAL', 'switch', 16.4, 15.2, 1.15, PI, 'out=works_hold')
    r.rec('LIGHT', 16.4, 15.3, 1.75, 2, 0, .9, 3, 2300, 0, *[''] * 10, 1, .4, .15, 0, 'dims=works_held')

    # ---- A pipe between two crates, and the boxes that know how full they are: the lamp over the chest is as bright as it is full.
    r.rec('STORAGE', 'crate', 3.2, 12, 0, 0, 'start=open', 'holds=%d*4' % TIN, 'name=works_crate_b')
    r.rec('STORAGE', 'crate', 9.4, 12, 0, 0, 'start=open', 'name=works_crate_c')
    r.rec('CHUTE', 3.2, 12, 1.1, 9.4, 12, 1.4, 'over=1.9', 'speed=4', 'sets=works_piped')
    r.rec('STORAGE', 'chest', 2.4, 22.5, 0, PI, 'start=open', 'holds=%d*3' % BOTTLE, 'full=works_full', 'room=8', 'name=works_chest')
    r.rec('LIGHT', 2.4, 22.9, 2.0, 1, PI, 1.4, 3, 3000, 0, *[''] * 10, 1, .8, .4, 0, 'dims=works_full')
    r.rec('STORAGE', 'locker', 3.9, 22.6, 0, PI, 'name=works_lock_a', 'holds=%d*2' % TIN)
    r.rec('STORAGE', 'locker', 4.85, 22.6, 0, PI, 'name=works_lock_b', 'start=open')
    r.rec('STORAGE', 'shelf', 6.6, 22.65, 0, PI, 'holds=%d*4,%d*3' % (BOTTLE, TIN), 'name=works_shelf')

    # ---- Things that move: a gate of bars, a platform up to a landing, and a beacon that never stops.
    r.st(14.9, 3.9, 15.1, 4.1, 0, 2.5, DARK)
    r.st(17.3, 3.9, 17.5, 4.1, 0, 2.5, DARK)
    r.rec('MOVER', 15.1, 4, 'name=works_gate', 'turn=-95', 'seconds=1.6', 'when=works_open')
    r.rec('PRIM', 'bars', 16.2, 4, .05, 2.2, .05, 2.3, 0, IRON, 1, 'gap=0.13', 'mover=works_gate')
    r.rec('PRIM', 'mesh', 18.9, 4, 0, 2.8, .05, 2.4, 0, IRON, 1)
    r.rec('PRIM', 'mesh', 14.0, 4, 0, 1.8, .05, 2.4, 0, IRON, 1)
    button(r, 'button', 14.0, 1.1, N, 'works_open', seconds=5)
    r.st(1.05, 14.2, 3.2, 18.6, 1.85, 2.05, PLATE)
    for y in (14.4, 18.4):
        r.st(2.95, y - .07, 3.1, y + .07, 0, 1.85, DARK)
    r.rec('PRIM', 'mesh', 2.1, 18.57, 2.05, 2.1, .05, 1.0, 0, IRON, 1)
    r.rec('MOVER', 4.2, 15.6, 'name=works_deck', 'dz=1.85', 'seconds=4', 'wait=3', 'loop=yes')
    r.rec('STRUCT', 3.25, 14.7, 5.05, 16.4, .04, .2, 0, PLATE, 1, '', '', 'mover=works_deck')
    r.rec('MOVER', 12, 12.5, 'name=works_beacon', 'spin=70')
    r.rec('PRIM', 'column', 12, 12.5, 3.4, .16, .16, 1.5, 0, DARK, 0, 'mover=works_beacon')
    for x1, x2 in ((11.2, 11.9), (12.1, 12.8)):
        r.rec('STRUCT', x1, 12.45, x2, 12.55, 3.45, 3.55, 0, IRON, 0, '', '', 'mover=works_beacon')
        r.rec('LIGHT', (x1 + x2) / 2 + (.35 if x1 > 12 else -.35), 12.5, 3.35, 2, 0, .8, 4.5, 2100, 0, *[''] * 10, 1, .5, .2, 0, 'mover=works_beacon')

    # ---- Walls at angles, coloured glass with a lamp behind it, somebody's own tiles, and ten posts that were typed once.
    # The window in the middle is one GLAZING, a pane of every kind there is, and every pane of it breaks. The two beside it are walls.
    r.rec('GLAZING', 10.2, 20.5, 17.4, 20.7, 0, 3.0, 'cols=6', 'rows=2', 'sill=0.3', 'head=2.7', 'cut=0', 'look=dark-steel', 'panes=bbllssoohhls',
          'glasses=-,3c8f4a,c03020,-,-,-,d88a20,-,2f6fb5,-,7a4fa0,2f6fb5')
    r.st(10.2, 20.5, 17.4, 20.7, 0, .24, 201)
    for x, c, kind in ((8.0, 'd88a20', 'honeycomb'), (17.8, 'c03020', 'roundel')):
        r.rec('STRUCT', x, 20.6, x + 1.2, 20.66, .3, 2.7, 0, GLASS, 1, '', '', 'glass=' + c, 'glaze=' + kind, 'angle=22')
        r.rec('STRUCT', x, 20.55, x + 1.2, 20.71, 0, .3, 0, 201, 1, '', '', 'angle=22')
    # What comes through is coloured, so the lamps behind stand high enough to put it on the floor on your side.
    for x in (11.4, 13.8, 16.2):
        r.rec('LIGHT', x, 22.4, 2.9, 2, 0, 3.6, 9, 4600, *['casts=1'] * (x == 13.8))
    # A lab partition: four plain panes in the colours a lab has reasons for, and the bench lamp behind them.
    r.rec('GLAZING', 6.4, 4.9, 10.8, 5.02, 0, 2.7, 'cols=4', 'rows=1', 'sill=0.5', 'head=2.6', 'cut=0', 'look=steel', 'pane=c', 'glasses=d88a20,c03020,3c8f4a,2f6fb5')
    r.st(6.4, 4.9, 10.8, 5.02, 0, .46, 212)
    r.rec('LIGHT', 8.6, 6.3, 3.2, 2, 0, 4.4, 8, 5200, 'casts=1')
    r.rec('STRUCT', 2.0, 3.6, 6.4, 3.85, 0, 2.6, 0, OWN, 1, '', '', 'angle=-24')
    r.rec('PRIM', 'column', 19.2, 19.3, 0, .34, .34, 2.6, 0, 212, 1, 'repeat=3x3', 'step=1.3,1.3,0')


def works(text):
    lines, skip = [], False
    for l in text.split('\n'):
        skip |= l == BEGIN
        if not skip:
            lines.append(l)
        if l == END:
            skip = False
    index = str(sum(l.startswith('MAP|') for l in lines))
    for n, l in enumerate(lines):
        f = l.split('|')
        if f[0] == 'MAP' and f[1] == FROM:
            f[13] = '1'                       # there is a way through to the south of it now
            lines[n] = '|'.join(f)
        if f[:4] == ['ROW', FROM, '0', '23']:
            lines[n] = '|'.join(f[:4] + ['#' * 11 + '..' + '#' * 11])
    r = Room(index)
    r.top = 5.0
    r.out = ['MAP|%s|Starter Map / The Works|%d|%d|12|1.6|0|0|5|0.34|industrial_night|1|0|0|0|0|-1|0|0|1.5708|0|0' % (index, *AT), 'LAYER|%s|0|Hall floor|0|0' % index]
    for y in range(24):
        r.rec('ROW', 0, y, '#' * 11 + '..' + '#' * 11 if y == 0 else '#' * 24 if y == 23 else '#' + '.' * 22 + '#')
    fill(r)
    r.out.insert(0, 'SIGN_ART|works_tiles|64|64|' + tiles())
    last = max(n for n, l in enumerate(lines) if l.startswith('--- CUSTOM_CAMPAIGN_DATA_END'))
    lines[last:last] = [BEGIN] + r.out + [END]
    return '\n'.join(lines), index, len(r.out)


if __name__ == '__main__':
    text = open(MAPFILE, encoding='utf-8', newline='').read()
    new, index, n = works(text)
    open(MAPFILE, 'w', encoding='utf-8', newline='').write(new)
    print('the works is map %s: %d records' % (index, n))
