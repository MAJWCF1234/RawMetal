"""Relight the campaign to the board: cold overhead grids, isolated amber practicals.

    python tools/campaign/board_lights.py 0-109 180-203 [--maps DIR] [--dry-run]

The reference board (docs/Design/visual-direction.md) lights a room from the ceiling in cold fluorescent and
leaves the warmth to the odd lamp on a wall. The maps were lit the other way: nearly everything a neutral
3400-4800 K, which grades to olive. This changes only the colour of the ordinary lamps:

  a ceiling lamp (mount 0) between 2900 and 5200 K becomes 6200 K;
  a wall lamp (mount 1) between 2900 and 5200 K becomes 2100 K, sodium.

It leaves alone every lamp somebody chose on purpose: one on a switch or a state, one that pulses, one with a
gel, one already colder or warmer than that band (alarms, furnaces, the emergency reds), and all floor and
fitting-mounted lamps. Brightness and reach are not touched. Run it twice and nothing more happens.
"""
import argparse, glob, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from floor_history import MAPS

NEUTRAL = (2900, 5200)
COLD, SODIUM = 6200, 2100


def field(p, i):
    return p[i] if i < len(p) else ''


def relight(p):
    """The new kelvin for a LIGHT record, or None to leave it."""
    if any(field(p, i) for i in (11, 14, 22, 23, 24)):
        return None  # switched, pulsing or gelled: somebody meant it
    try:
        mount, kelvin = int(float(p[5])), float(p[9])
    except (ValueError, IndexError):
        return None
    if not NEUTRAL[0] <= kelvin <= NEUTRAL[1]:
        return None
    return {0: COLD, 1: SODIUM}.get(mount)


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
    total = {COLD: 0, SODIUM: 0}
    for path in sorted(glob.glob(os.path.join(o.maps, '*.rmc'))):
        if int(os.path.basename(path)[:3]) not in want:
            continue
        text = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        lines, changed = text.split(nl), {COLD: 0, SODIUM: 0}
        for i, line in enumerate(lines):
            if not line.startswith('LIGHT|'):
                continue
            p = line.split('|')
            k = relight(p)
            if k is not None:
                p[9] = str(k)
                lines[i] = '|'.join(p)
                changed[k] += 1
        if any(changed.values()):
            print('%-40s %3d overhead cold, %3d wall amber' % (os.path.basename(path)[:40], changed[COLD], changed[SODIUM]))
            if not o.dry_run:
                spare = path + '.new'
                open(spare, 'w', encoding='utf-8', newline='').write(nl.join(lines))
                os.replace(spare, path)
        for k in total:
            total[k] += changed[k]
    print('%d overhead lamps cold, %d wall lamps amber%s' % (total[COLD], total[SODIUM], ' (dry run)' if o.dry_run else ''))


if __name__ == '__main__':
    main()
