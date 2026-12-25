"""Make the board's overhead lamps bite: double the cold ceiling lamps, once.

    python tools/campaign/board_contrast.py 0-109 180-204 [--maps DIR] [--dry-run]

The board (docs/Design/visual-direction.md) has its highlights about twice as high as ours. Raising the grade's
contrast crushed the dark maps to black, and lowering a map's flat fill does nothing worth having: auto exposure
just opens up to meet it. What moves the bright end without touching the dark one is the overhead lamps themselves.
On the fifteen pilot views, doubling them took the brightest twentieth of the picture from .335 to .40 (the board
is .55) and the average to the board's, with the dark story maps (28, 88) as dark as before, because they are not
lit by plain overhead lamps.

So: every ceiling lamp (mount 0) at board_lights.py's cold 6200 K, on no switch, not pulsing and with no gel, gets
twice its intensity. Run board_lights.py first; lamps it did not make cold are not touched. A map that has had this
carries a comment saying so before its data end, and is skipped the next time, so it is safe to run twice. An artist
who wants a lamp dimmer again just turns it down in the Builder.
"""
import argparse, glob, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from floor_history import MAPS, DATA_END
from board_lights import COLD, field

MARK = '# BOARD CONTRAST: cold overhead lamps doubled (tools/campaign/board_contrast.py)'
GAIN = 2.0


def boost(p):
    if any(field(p, i) for i in (11, 14, 22, 23, 24)):
        return False  # switched, pulsing or gelled: somebody meant it
    try:
        if int(float(p[5])) != 0 or float(p[9]) != COLD:
            return False
        p[7] = '%g' % round(float(p[7] or 1) * GAIN, 3)
    except (ValueError, IndexError):
        return False
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('ranges', nargs='+')
    ap.add_argument('--maps', default=MAPS, help='a folder of .rmc maps (default: the campaign\'s own)')
    ap.add_argument('--dry-run', action='store_true')
    o = ap.parse_args()
    want = set()
    for q in o.ranges:
        a, _, b = q.partition('-')
        want |= set(range(int(a), int(b or a) + 1))
    total = maps = 0
    for path in sorted(glob.glob(os.path.join(o.maps, '*.rmc'))):
        if int(os.path.basename(path)[:3]) not in want:
            continue
        text = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        lines = text.split(nl)
        if MARK in lines or DATA_END not in lines:
            continue
        n = 0
        for i, line in enumerate(lines):
            if line.startswith('LIGHT|'):
                p = line.split('|')
                if boost(p):
                    lines[i] = '|'.join(p)
                    n += 1
        if not n:
            continue
        lines.insert(lines.index(DATA_END), MARK)
        total += n
        maps += 1
        print('%-40s %3d lamps' % (os.path.basename(path)[:40], n))
        if not o.dry_run:
            spare = path + '.new'
            open(spare, 'w', encoding='utf-8', newline='').write(nl.join(lines))
            os.replace(spare, path)
    print('%d overhead lamps doubled in %d maps%s' % (total, maps, ' (dry run)' if o.dry_run else ''))


if __name__ == '__main__':
    main()
