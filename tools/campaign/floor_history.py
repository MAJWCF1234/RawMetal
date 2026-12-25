"""Give campaign maps floors that somebody has walked on.

    python tools/campaign/floor_history.py 0-67 68-109 180-204 [--dry-run] [--plot out.png]

Reads each map file (src/assets/campaigns/maps/NNN NAME.rmc) and works out what has happened to its floor:
  polish  the routes feet take between the map's ways in, its doors, stairs, lifts and screens;
  oil     beside the machines that would drip it, on the side there is room to stand;
  dust    the parts of the floor no route comes near;
  paper   a sheet or two on the floor by desks and filing cabinets, where there are any;
  air     a MAP haze for the kind of place it is, if the map has none of its own.
It writes them as ordinary WEAR and FIXTURE records between two FLOORS comments, which the Campaign Builder shows,
drags and deletes like any others. Run it again and it replaces only what is between its own comments.

A map with WEAR records outside that block was done by hand. By hand wins: the tool leaves it alone.
"""
import argparse, glob, heapq, math, os, random, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAPS = os.path.join(ROOT, 'src', 'assets', 'campaigns', 'maps')
BEGIN, STOP = '# FLOORS begin (tools/campaign/floor_history.py)', '# FLOORS end'
DATA_END = '--- CUSTOM_CAMPAIGN_DATA_END ---'
N, C = 48, .5  # cells a side, and how wide

# Things with bearings, seals or a sump. The number is how much of it gets out.
DRIPS = [(r'diesel|generator|genset', 1.0), (r'forklift|service_van', 1.0), (r'compressor|converter', .85), (r'pump(?!kin)|lift_station', .8),
         (r'turbine|test_machine', .8), (r'gate_valve|valve_wheel', .45), (r'ore_cart|metro_car|mine_lift', .7), (r'jerrycan|petrol', .5),
         (r'^drum$|barrel|scrap_drum', .5), (r'tool_chest|toolbox', .4), (r'transformer', .55)]
DESKS = r'^desk$|desk_corner|exec_desk|nurse_desk|desk_worn|file_cabinet|records_cabinet|bookcase|photocopier|boardroom'
# Not on the floor, whatever their base says.
HUNG = r'lamp|light|wall_clock|painting|notice_board|fire_cabinet|wall_box|vent_grille|ammeter|stalactite|hung'

# What the air is like, by the name on the door. First match wins; density .008 is the engine's own.
AIR = [(r'MEDICAL|TRIAGE|PHARMACY|SURGERY|MORGUE|WARD|AID STATION', (.12, .145, .15, .007)),
       (r'OFFICE|ADMINISTRAT|PERSONNEL|SECURITY|CHECKPOINT|OPERATIONS|INTAKE|LOAD CONTROL|ACCESS CONTROL', (.13, .135, .13, .0085)),
       (r'WAREHOUSE|RECEIVING|STORES|FREIGHT|TRANSFER|DEPOT|CARGO|PLATFORM|MANIFEST|ARCHIVE|STORAGE', (.15, .14, .115, .0115)),
       (r'COOL|WATER|DRAIN|SUMP|PUMP|HEAT|VENTILATION|AIR HANDLING|HYDRAULIC|FLOOD', (.1, .135, .145, .0125)),
       (r'FOUNDRY|TURBINE|MACHINE|GENERATION|FABRICATION|PRESSURE|LIFT MACHINERY|MAINTENANCE|ENGINEERING|CRUSHER|WORKS', (.125, .12, .11, .0125)),
       (r'POWER|SUBSTATION|SWITCH|CABLE|DISTRIBUTION|UTILIT', (.105, .13, .15, .0105)),
       (r'CONTAINMENT|BREACH|ISOLATION|QUARANTINE|SPECIMEN|DEEP|BORE|EXTRACTION|CORE', (.1, .13, .13, .0105)),
       (r'LAB|CHEMISTRY|INSTRUMENT|DIAGNOSTIC|MEASUREMENT|OBSERVATION|RESEARCH|TEST', (.115, .14, .155, .0075))]


def model_names():
    names = {}
    for line in open(os.path.join(ROOT, 'src', 'world', 'ModelIds.h'), encoding='utf-8'):
        m = re.search(r'(\w+)\s*=\s*(\d+)', line)
        if m:
            names[int(m[2])] = m[1]
    return names


def num(p, i, default=0.0):
    try:
        return float(p[i])
    except (IndexError, ValueError):
        return default


def fmt(v):
    return '%g' % round(v, 2)


class Floor:
    """One map's ground floor on half-metre cells: where a person fits, and how much room there is."""

    def __init__(self, lines, names):
        self.recs = [l.split('|') for l in lines if '|' in l and not l.startswith('#')]
        self.names = names
        rows = {int(p[3]): p[4] for p in self.recs if p[0] == 'ROW' and p[2] == '0'}
        layers = [p for p in self.recs if p[0] == 'LAYER' and p[2] == '0']
        self.ground = num(layers[0], 4) if layers else 0.0
        self.open = [[rows.get(int(y * C), '#' * 24)[int(x * C)] != '#' for x in range(N)] for y in range(N)]
        self.map = next(p for p in self.recs if p[0] == 'MAP')
        self.carpet = [p for p in self.recs if p[0] == 'STRUCT' and p[-1] and num(p, 9, -1) == 23]
        g = self.ground
        for p in self.recs:
            if p[0] == 'STRUCT' and num(p, 6) < g + 1.2 and num(p, 7) > g + .35 and num(p, 9, -1) not in (53, 1):
                self.block(num(p, 2), num(p, 3), num(p, 4), num(p, 5))
            if p[0] == 'WATER':
                self.block(num(p, 2), num(p, 3), num(p, 4), num(p, 5))
            if p[0] == 'STAIR':
                self.block(num(p, 2), num(p, 3), num(p, 4), num(p, 5))
        self.things = []
        for p in self.recs:
            if p[0] == 'FIXTURE':
                name = names.get(int(num(p, 2)), '')
                x, y, base, w, d, h, yaw = (num(p, i) for i in (3, 4, 5, 6, 7, 8, 9))
                c, s = abs(math.cos(yaw)), abs(math.sin(yaw))
                hw, hd = (w * c + d * s) / 2, (w * s + d * c) / 2
                if base > .6 or re.search(HUNG, name):
                    continue
                self.things.append((name, x, y, hw, hd, base))
                if num(p, 10) and h > .25:
                    self.block(x - hw, y - hd, x + hw, y + hd)
        # A page under a chair leg tips the chair, and then it is the chair that looks broken.
        self.loose = [(num(p, 3), num(p, 4)) for p in self.recs if p[0] == 'CLUTTER']
        # Metres to the nearest thing in the way.
        self.room = [[0.0] * N for _ in range(N)]
        heap = [(0.0, x, y) for y in range(N) for x in range(N) if not self.open[y][x]]
        dist = {(x, y): 0.0 for _, x, y in heap}
        heapq.heapify(heap)
        while heap:
            d, x, y = heapq.heappop(heap)
            if d > dist[(x, y)]:
                continue
            for dx, dy, l in STEPS:
                a, b = x + dx, y + dy
                if 0 <= a < N and 0 <= b < N and d + l * C < dist.get((a, b), 1e9):
                    dist[(a, b)] = d + l * C
                    heapq.heappush(heap, (d + l * C, a, b))
        for y in range(N):
            for x in range(N):
                self.room[y][x] = dist.get((x, y), 9.0)

    def block(self, x1, y1, x2, y2):
        x1, x2, y1, y2 = min(x1, x2), max(x1, x2), min(y1, y2), max(y1, y2)
        for y in range(max(0, int(y1 / C)), min(N, int(math.ceil(y2 / C)))):
            for x in range(max(0, int(x1 / C)), min(N, int(math.ceil(x2 / C)))):
                cx, cy = (x + .5) * C, (y + .5) * C
                if x1 - .15 < cx < x2 + .15 and y1 - .15 < cy < y2 + .15:
                    self.open[y][x] = False

    def nearest(self, x, y, reach=2.0):
        """The open cell a person would stand in to use something at x, y."""
        best = None
        for j in range(N):
            for i in range(N):
                if self.open[j][i]:
                    d = math.hypot((i + .5) * C - x, (j + .5) * C - y)
                    if d < reach and (best is None or d - min(self.room[j][i], .6) * .5 < best[0]):
                        best = (d - min(self.room[j][i], .6) * .5, i, j)
        return best and (best[1], best[2])

    def ways_in(self):
        """Every reason to cross the floor: (cell, how many feet use it)."""
        out = []
        for side in range(4):  # gaps in the map's edge
            run, gaps = [], []
            for k in range(N + 1):
                i, j = [(k, 0), (k, N - 1), (0, k), (N - 1, k)][side] if k < N else (0, 0)
                if k < N and self.open[j][i]:
                    run.append((i, j))
                elif run:
                    # A whole open side is a hall that goes on next door: one way through it, where there is most room.
                    i, j = run[len(run) // 2] if len(run) < 14 else max(run, key=lambda c: (round(self.room[c[1]][c[0]]), -abs(c[0] + c[1] - N)))
                    gaps.append((len(run), (i, j)))
                    run = []
            # A colonnade is one way through with posts in it, not nine doors.
            took = []
            for _, (i, j) in sorted(gaps, reverse=True):
                if len(took) < 2 and all(abs(i - a) + abs(j - b) > 10 for a, b in took):
                    took.append((i, j))
            out += [(c, 1.0) for c in took]
        for p in self.recs:
            if p[0] == 'DOOR' and abs(num(p, 5)) < .5:
                mid = (num(p, 2) + num(p, 3)) / 2
                at = (num(p, 4), mid) if num(p, 21) == 1 and len(p) > 21 else (mid, num(p, 4))
                for off in (-.8, .8):
                    c = self.nearest(at[0] + (off if at[0] != mid else 0), at[1] + (off if at[0] == mid else 0), 1.2)
                    if c:
                        out.append((c, 1.0))
            if p[0] == 'STAIR':
                x1, y1, x2, y2, low = (num(p, i) for i in (2, 3, 4, 5, 6))
                if low < self.ground + .4:
                    along, up = num(p, 9) == 1, num(p, 10) == 1
                    c = self.nearest(*(((x1 + x2) / 2, (y1 - .6 if up else y2 + .6)) if along else ((x1 - .6 if up else x2 + .6), (y1 + y2) / 2)), reach=1.6)
                    if c:
                        out.append((c, .9))
            if p[0] == 'TERMINAL' and num(p, 4) < self.ground + 1.6 and num(p, 4) >= self.ground - .1 and (len(p) < 16 or num(p, 14) == 0):
                c = self.nearest(num(p, 2), num(p, 3), 1.5)
                if c:
                    out.append((c, .55))
        uniq = []
        for c, w in out:
            if all(math.hypot(c[0] - d[0][0], c[1] - d[0][1]) > 3 for d in uniq):
                uniq.append((c, w))
        return uniq


STEPS = [(1, 0, 1), (-1, 0, 1), (0, 1, 1), (0, -1, 1), (1, 1, 1.4142), (1, -1, 1.4142), (-1, 1, 1.4142), (-1, -1, 1.4142)]


def spread(f, start, worn):
    """Dijkstra over the floor. People cut corners but not shins, and they follow the line already worn."""
    dist, back, heap = {start: 0.0}, {}, [(0.0, start)]
    while heap:
        d, (x, y) = heapq.heappop(heap)
        if d > dist[(x, y)]:
            continue
        for dx, dy, l in STEPS:
            a, b = x + dx, y + dy
            if not (0 <= a < N and 0 <= b < N and f.open[b][a]) or (dx and dy and not (f.open[y][a] and f.open[b][x])):
                continue
            n = d + l * (1 + 1.6 * max(0, .9 - f.room[b][a])) * (.55 if (a, b) in worn else 1)
            if n < dist.get((a, b), 1e9):
                dist[(a, b)] = n
                back[(a, b)] = (x, y)
                heapq.heappush(heap, (n, (a, b)))
    return dist, back


def simplify(pts, slack):
    if len(pts) < 3:
        return pts
    (x1, y1), (x2, y2) = pts[0], pts[-1]
    l = math.hypot(x2 - x1, y2 - y1) or 1e-6
    far, at = max((abs((x2 - x1) * (y1 - y) - (x1 - x) * (y2 - y1)) / l, i) for i, (x, y) in enumerate(pts))
    return [pts[0], pts[-1]] if far < slack else simplify(pts[:at + 1], slack)[:-1] + simplify(pts[at:], slack)


def on_carpet(f, x, y):
    return any(num(p, 2) <= x <= num(p, 4) and num(p, 3) <= y <= num(p, 5) and num(p, 7) < f.ground + .1 for p in f.carpet)


def history(f, chunk):
    rnd = random.Random(chunk * 7919 + 3)  # the same floor every time it is run
    wear, papers = [], []
    ways = f.ways_in()
    worn, walked = {}, {}
    # ---- Feet ----
    left = list(ways)
    if not left:
        c = f.nearest(num(f.map, 5), num(f.map, 6), 4)
        left = [(c, 1.0)] if c else []
    while left:
        # One connected piece of floor at a time: a fence down the middle makes two.
        root, strong = max(left, key=lambda w: (w[1], f.room[w[0][1]][w[0][0]]))
        dist, _ = spread(f, root, {})
        rest = [w for w in left if w[0] != root and w[0] in dist]
        left = [w for w in left if w[0] not in dist]
        if not rest and len(dist) > 40:
            # One way in, so whoever came through it came for something: the far end, where there is room to stand.
            end = max(dist, key=lambda c: dist[c] * .5 + min(f.room[c[1]][c[0]], 2) * 4)
            rest = [(end, .7)]
        mine = {root: 1.0}
        while rest:
            # Each way in joins the nearest line already worn, so they run together as real ones do.
            options = []
            for cell, weight in rest:
                far, back = spread(f, cell, mine)
                reach = [(far[c], c) for c in mine if c in far]
                if reach:
                    d, c = min(reach)
                    options.append((d, cell, weight, c, back))
            if not options:
                break
            d, cell, weight, c, back = min(options, key=lambda o: o[0])
            path = [c]
            while path[-1] != cell:
                path.append(back[path[-1]])
            for q in path:
                mine[q] = max(mine.get(q, 0), weight)
            rest = [r for r in rest if r[0] != cell]
            pts = simplify([((x + .5) * C, (y + .5) * C) for x, y in path], .45)
            for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
                if math.hypot(x2 - x1, y2 - y1) < .3:
                    continue
                cells = [f.room[min(N - 1, int((y1 + (y2 - y1) * t / 8) / C))][min(N - 1, int((x1 + (x2 - x1) * t / 8) / C))] for t in range(9)]
                width = max(.7, min(1.7, 2 * (sum(cells) / 9) * .55)) * (.8 if weight < .6 else 1)
                amount = (.85 if weight >= 1 else .7 if weight > .6 else .5) * (.75 if on_carpet(f, (x1 + x2) / 2, (y1 + y2) / 2) else 1)
                wear.append((1, x1, y1, x2, y2, width, amount))
        worn.update(mine)
        walked.update(dist)
    wear.sort(key=lambda w: -w[6] * math.hypot(w[3] - w[1], w[4] - w[2]))
    wear = wear[:36]
    # ---- Machines ----
    drips = []
    for name, x, y, hw, hd, base in f.things:
        amount = next((a for r, a in DRIPS if re.search(r, name)), 0)
        if not amount or base > .4 or on_carpet(f, x, y):
            continue
        side = [(x + dx * (hw + .3), y + dy * (hd + .3), dx, dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))]
        side = [(f.room[int(b / C)][int(a / C)], a, b, dx, dy) for a, b, dx, dy in side if 0 < a < 24 and 0 < b < 24 and f.open[int(b / C)][int(a / C)]]
        if side:
            r, a, b, dx, dy = max(side)
            drips.append((amount, a, b, dx, dy, min(hw if dy else hd, 1.2)))
    drips.sort(key=lambda d: -d[0])
    kept = []
    for d in drips:
        if len(kept) < 7 and all(math.hypot(d[1] - k[1], d[2] - k[2]) > 1.6 for k in kept):
            kept.append(d)
    for amount, a, b, dx, dy, half in kept:
        slide, run = rnd.uniform(-.5, .5) * half, rnd.uniform(.2, .7) * half
        x1, y1 = a + (slide if dy else 0), b + (slide if dx else 0)
        wear.append((2, x1, y1, x1 + (run if dy else dx * rnd.uniform(0, .25)), y1 + (run if dx else dy * rnd.uniform(0, .25)),
                     .5 + .8 * amount * rnd.uniform(.8, 1.15), min(.95, .55 + .4 * amount)))
    # ---- Nobody ----
    reach = walked
    for _ in range(5):
        best = None
        for (x, y) in reach:
            px, py = (x + .5) * C, (y + .5) * C
            away = min([math.hypot(x - a, y - b) * C for a, b in worn] or [9])
            away = min([away] + [math.hypot(px - w[1], py - w[2]) - w[5] * .3 for w in wear if w[0] == 0])
            if away > 2.4 and f.room[y][x] > .4 and (best is None or away + f.room[y][x] * .5 > best[0]):
                best = (away + f.room[y][x] * .5, px, py, away)
        if not best:
            break
        _, px, py, away = best
        wear.append((0, px, py, px, py, min(5.5, away * 1.5), min(.7, .4 + away * .05)))
    # ---- Paperwork ----
    desks = [t for t in f.things if re.search(DESKS, t[0])]
    lying = sum(1 for t in f.things if t[0] == 'office_paper_sheet' and t[5] < .1)
    for name, x, y, hw, hd, base in rnd.sample(desks, len(desks)):
        if len(papers) + lying >= min(3, 1 + len(desks) // 3):
            break
        for _ in range(12):
            turn = rnd.uniform(0, 2 * math.pi)
            a, b = x + math.cos(turn) * (hw + rnd.uniform(.35, .9)), y + math.sin(turn) * (hd + rnd.uniform(.35, .9))
            i, j = int(a / C), int(b / C)
            if 0 <= i < N and 0 <= j < N and (i, j) in reach and f.room[j][i] > .3 and all(math.hypot(a - q[0], b - q[1]) > .6 for q in f.loose) and all(math.hypot(a - q[0], b - q[1]) > 2 for q in papers):
                papers.append((a, b, rnd.uniform(0, 3.1)))
                break
    return ways, wear, papers


def cover(f, papers):
    """A slab of flooring laid on the ground (carpet, tile) lifts what lies on it."""
    out = []
    for x, y, yaw in papers:
        top = max([num(p, 7) - f.ground for p in f.recs if p[0] == 'STRUCT' and num(p, 2) <= x <= num(p, 4) and num(p, 3) <= y <= num(p, 5)
                   and 0 < num(p, 7) - f.ground < .3] or [0])
        out.append((x, y, yaw, top))
    return out


def plot(sheets, path):
    from PIL import Image, ImageDraw
    S = 12
    cols = 8
    im = Image.new('RGB', (cols * (24 * S + 8), ((len(sheets) + cols - 1) // cols) * (24 * S + 22)), (20, 20, 24))
    d = ImageDraw.Draw(im)
    for k, (name, f, ways, wear, papers) in enumerate(sheets):
        ox, oy = (k % cols) * (24 * S + 8), (k // cols) * (24 * S + 22) + 14
        d.text((ox, oy - 13), name[:44], fill=(220, 220, 220))
        for y in range(N):
            for x in range(N):
                if f.open[y][x]:
                    d.rectangle((ox + x * S // 2, oy + y * S // 2, ox + x * S // 2 + S // 2 - 1, oy + y * S // 2 + S // 2 - 1), fill=(70, 70, 76))
        for kind, x1, y1, x2, y2, w, a in sorted(wear):
            col = [(150, 130, 90), (110, 170, 220), (200, 60, 40)][kind]
            d.line((ox + x1 * S, oy + y1 * S, ox + x2 * S, oy + y2 * S), fill=col, width=max(1, int(w * S * .5)))
            if x1 == x2 and y1 == y2:
                r = w * S * .4
                d.ellipse((ox + x1 * S - r, oy + y1 * S - r, ox + x1 * S + r, oy + y1 * S + r), outline=col)
        for (i, j), w in ways:
            d.rectangle((ox + i * S // 2, oy + j * S // 2, ox + i * S // 2 + 5, oy + j * S // 2 + 5), fill=(90, 220, 120))
        for x, y, *_ in papers:
            d.rectangle((ox + x * S - 2, oy + y * S - 2, ox + x * S + 2, oy + y * S + 2), fill=(240, 240, 200))
    im.save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('ranges', nargs='+')
    ap.add_argument('--dry-run', action='store_true')
    ap.add_argument('--plot')
    o = ap.parse_args()
    want = set()
    for r in o.ranges:
        a, _, b = r.partition('-')
        want |= set(range(int(a), int(b or a) + 1))
    names = model_names()
    paper = next(k for k, v in names.items() if v == 'office_paper_sheet')
    sheets, total = [], [0, 0, 0, 0]
    for path in sorted(glob.glob(os.path.join(MAPS, '*.rmc'))):
        chunk = int(os.path.basename(path)[:3])
        if chunk not in want:
            continue
        text = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        lines = text.replace('\r\n', '\n').split('\n')
        if BEGIN in lines:
            i, j = lines.index(BEGIN), lines.index(STOP)
            lines = lines[:i] + lines[j + 1:]
        if any(l.startswith('WEAR|') for l in lines):
            print('%03d done by hand, left alone' % chunk)
            continue
        f = Floor(lines, names)
        ways, wear, papers = history(f, chunk)
        block = ['WEAR|0|%d|%s' % (w[0], '|'.join(fmt(v) for v in w[1:])) for w in wear]
        block += ['FIXTURE|0|%d|%s|%s|%s|0.297|0.21|0.026|%s|0' % (paper, fmt(x), fmt(y), '%g' % round(top + .003, 3), fmt(yaw)) for x, y, yaw, top in cover(f, papers)]
        for k in range(3):
            total[k] += sum(1 for w in wear if w[0] == k)
        total[3] += len(papers)
        at = next(i for i, l in enumerate(lines) if l.startswith('MAP|'))
        p = lines[at].split('|')
        title = p[2].upper()
        outdoors = any(q[0] in ('TERRAIN', 'SKY') for q in f.recs) or (len(p) > 11 and p[11].startswith('brutal'))
        if len(p) < 27 or not p[26]:
            air = next((a for r, a in AIR if re.search(r, title)), None)
            if air and not outdoors:
                p += [''] * (27 - len(p))
                p[23:27] = ['%g' % v for v in air]
                lines[at] = '|'.join(p)
        if block:
            end = lines.index(DATA_END)
            lines = lines[:end] + [BEGIN] + block + [STOP] + lines[end:]
        sheets.append(('%03d %s' % (chunk, p[2]), f, ways, wear, papers))
        if not o.dry_run:
            open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
        if not wear:
            print('%03d %s: nothing to mark (%d ways in)' % (chunk, p[2], len(ways)))
    print('%d maps: %d dust, %d polish, %d oil, %d papers%s' % (len(sheets), *total, ' (dry run)' if o.dry_run else ''))
    if o.plot:
        plot(sheets, o.plot)


if __name__ == '__main__':
    main()
