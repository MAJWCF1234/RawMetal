"""The campaign's curtains, bottles and jars, brought up to what the engine can do.

They were built before CLOTH and p.liquid existed: a curtain was a slab with fabric on it, and got people shut in behind a
bed; a jar was a jar. Run it again and it changes nothing.

    python tools/campaign/loose_things.py
"""
import glob
import os
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = os.path.join(HERE, '..', '..', 'src', 'assets', 'campaigns', 'maps')
CURTAIN = '39'
JAR, PILLS = '230', '227'
# What a room keeps in its jars, by map. Anywhere else: water, mostly.
KINDS = {47: ('oil', 'water'), 78: ('oil', 'chemical'), 80: ('water', 'oil', 'water', 'oil', 'water', 'chemical'), 81: ('water', 'oil', 'water', 'water', 'oil', 'chemical'),
         82: ('chemical', 'water'), 83: ('chemical',), 85: ('chemical',), 99: ('chemical',), 104: ('chemical', 'oil')}


def num(v):
    return ('%.4f' % v).rstrip('0').rstrip('.')


def hung(p):
    """A STRUCT that is a hanging curtain, as (axis, lo, hi, across, bottom, top, gathered), or None.
    The ward's 10 cm ones are the padding on the cell walls. Those can stay where they are."""
    if p[0] != 'STRUCT' or len(p) < 10 or p[9] != CURTAIN:
        return None
    x1, y1, x2, y2, b, t = map(float, p[2:8])
    w, d = x2 - x1, y2 - y1
    if t - b < 1.2:
        return None
    if min(w, d) <= .07 and max(w, d) >= .4:
        return ('x', x1, x2, (y1 + y2) / 2, b, t, False) if w > d else ('y', y1, y2, (x1 + x2) / 2, b, t, False)
    if max(w, d) <= .17:
        return ('b', x1, x2, (y1 + y2) / 2, b, t, True)
    return None


def curtains(lines):
    sheets, bunches, keep = [], [], []
    for line in lines:
        c = hung(line.split('|'))
        if not c:
            keep.append(line)
        elif c[6]:
            bunches.append(c)
        else:
            sheets.append(list(c))
    if not sheets and not bunches:
        return lines, 0
    out = []
    # A gathered end is two little posts, one in front of the other. One bunch, and if it is on the end of a drawn curtain
    # it is the end of that curtain.
    groups = []
    for b in bunches:
        x, y = (b[1] + b[2]) / 2, b[3]
        for g in groups:
            if abs(g['x'] - x) < .16 and abs(g['y'] - y) < .16 and abs(g['t'] - b[5]) < .1:
                g['n'].append((x, y))
                g['b'] = min(g['b'], b[4])
                g['t'] = max(g['t'], b[5])
                break
        else:
            groups.append({'x': x, 'y': y, 'b': b[4], 't': b[5], 'n': [(x, y)]})
    for g in groups:
        for s in sheets:
            along, across = (g['x'], g['y']) if s[0] == 'x' else (g['y'], g['x'])
            if abs(across - s[3]) < .12 and s[1] - .2 < along < s[2] + .2 and abs(g['t'] - s[5]) < .1:
                s[1], s[2] = min(s[1], along - .08), max(s[2], along + .08)
                break
        else:
            # Pushed back on its rail: which way that runs is whichever drawn curtain is nearest, or across the room.
            near = min(sheets, key=lambda s: abs((s[3] if s[0] == 'y' else (s[1] + s[2]) / 2) - g['x']) + abs((s[3] if s[0] == 'x' else (s[1] + s[2]) / 2) - g['y']), default=None)
            axis = near[0] if near else 'x'
            x, y = g['n'][0]
            a, b = ((x - .12, y), (x + .12, y)) if axis == 'x' else ((x, y - .12), (x, y + .12))
            out.append(cloth(a, b, g['b'], g['t'], .055))
    for s in sheets:
        a, b = ((s[1], s[3]), (s[2], s[3])) if s[0] == 'x' else ((s[3], s[1]), (s[3], s[2]))
        out.append(cloth(a, b, s[4], s[5], None))
    # Before the line that says the map is over. After it, nobody reads them, and it takes an afternoon to find out why.
    end = next((i for i, l in enumerate(keep) if 'CUSTOM_CAMPAIGN_DATA_END' in l), len(keep))
    return keep[:end] + out + keep[end:], len(out)


def cloth(a, b, bottom, top, folds):
    row = ['CLOTH', '0', 'curtain', num(a[0]), num(a[1]), num(top), num(b[0]), num(b[1]), num(top), 'drop=' + num(top - bottom - .03)]
    return '|'.join(row + (['folds=' + num(folds)] if folds else []))


def bottles(lines, chunk):
    kinds, n = KINDS.get(chunk, ('water', 'water', 'oil')), 0
    for i, line in enumerate(lines):
        p = line.split('|')
        if p[0] != 'CLUTTER' or len(p) < 11 or p[7] not in (JAR, PILLS) or 'p.liquid=' in line:
            continue
        h = zlib.crc32('|'.join(p[:7]).encode())
        # Two jars in three have something in them. A pill bottle is mostly for pills.
        if h % 12 >= (8 if p[7] == JAR else 3):
            continue
        fill = .35 + .55 * ((h >> 8) % 100) / 100
        lines[i] = line + '|p.liquid=%s|p.fill=%s' % (kinds[(h >> 16) % len(kinds)], num(round(fill, 2)))
        n += 1
    return lines, n


def main():
    for path in sorted(glob.glob(os.path.join(MAPS, '*.rmc'))):
        with open(path, encoding='utf-8', newline='') as f:
            text = f.read()
        nl = '\r\n' if '\r\n' in text else '\n'
        body = text.split(nl)
        tail = []
        while body and not body[-1]:
            tail.append(body.pop())
        chunk = int(os.path.basename(path)[:3])
        body, hung_now = curtains(body)
        body, filled = bottles(body, chunk)
        new = nl.join(body + tail)
        if new != text:
            with open(path, 'w', encoding='utf-8', newline='') as f:
                f.write(new)
            print('%03d  %d curtains  %d filled' % (chunk, hung_now, filled))


if __name__ == '__main__':
    main()
