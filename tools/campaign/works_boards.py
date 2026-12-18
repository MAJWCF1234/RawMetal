"""Take the hospital notice board off the walls of works rooms.

    python tools/campaign/works_boards.py [--dry-run]

The only notice board the packs have is printed with clinic posters (VAXINATE, MEDICAL CENTER, SURGERY). Fine on a
ward, believable in an office, absurd over a pallet of cement. set_dressing.py now gives a works room a shift clock
instead; this does the same to what it already wrote, without running it again (that would put back the lamp colours
board_lights.py has since changed inside its blocks). In a works map each board set_dressing.py hung becomes a clock
in the board's own patch of wall, or goes if the map has a clock already. Nothing else in the map is touched, and a
board an artist moved out of the block stays where they put it.
"""
import glob, math, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from floor_history import MAPS, model_names
from set_dressing import BEGIN, STOP, KINDS, LEAVE, SIZE

BOARD, CLOCK = 'lab_notice_board', 'lab_wall_clock'


def main():
    dry = '--dry-run' in sys.argv
    ids = {v: k for k, v in model_names().items()}
    board, clock = ids[BOARD], ids[CLOCK]
    changed = 0
    for path in sorted(glob.glob(os.path.join(MAPS, '*.rmc'))):
        chunk = int(re.match(r'(\d+)', os.path.basename(path)).group(1))
        raw = open(path, 'rb').read()
        nl = b'\r\n' if b'\r\n' in raw else b'\n'
        lines = raw.decode('utf-8').split(nl.decode())
        head = next((l for l in lines if l.startswith('MAP|')), None)
        if head is None or chunk in LEAVE:
            continue
        kind = next((k for p, k in KINDS if re.search(p, head.split('|')[2].upper())), 'works')
        if kind != 'works' or BEGIN not in lines:
            continue
        a, b = lines.index(BEGIN), lines.index(STOP)
        clocks = sum(1 for l in lines if l.startswith('FIXTURE|') and l.split('|')[2] == str(clock))
        out, swapped = [], []
        for i, l in enumerate(lines):
            f = l.split('|')
            if a < i < b and f[0] == 'FIXTURE' and f[2] == str(board):
                if clocks:
                    swapped.append('dropped')
                    continue
                # FIXTURE|map|model|x|y|z|w|d|h|yaw|solid. Back the clock against the same wall and hang it so its top
                # meets the board's: the space it takes was the board's, which the tool already found clear.
                x, y, z, yaw = float(f[3]), float(f[4]), float(f[5]), float(f[9])
                w, d, h = SIZE[CLOCK]
                back = (SIZE[BOARD][1] - d) / 2
                x, y = x - math.sin(yaw) * back, y - math.cos(yaw) * back
                top = z + SIZE[BOARD][2]
                f[2], f[3], f[4], f[5] = str(clock), '%g' % round(x, 3), '%g' % round(y, 3), '%g' % round(top - h - .1, 3)
                f[6], f[7], f[8] = '%g' % w, '%g' % d, '%g' % h
                out.append('|'.join(f))
                clocks += 1
                swapped.append('clock')
                continue
            out.append(l)
        if swapped:
            changed += 1
            print('%s: %s' % (os.path.basename(path), ', '.join(swapped)))
            if not dry:
                open(path, 'wb').write(nl.join(o.encode('utf-8') for o in out))
    print('%d works maps %s' % (changed, 'would change' if dry else 'changed'))


if __name__ == '__main__':
    main()
