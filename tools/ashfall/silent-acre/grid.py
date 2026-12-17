"""24-metre section clipping and record writers from RawMetal tools/campaign/make_brutalist_city.py."""
N=10
CAGE_LAMP=476
# Structure materials (the guide's surface table).
STEEL, FINISH, RUST, CONCRETE, GRATE, DARK, BRICK, TREAD, TIMBER, HAZARD, YELLOW = 2, 3, 4, 5, 7, 8, 10, 11, 12, 13, 14
RUBBER, COPPER, PALE, GLOW, ROCK, TILE, LAB, RIDGED, GROWTH = 18, 19, 20, 25, 26, 27, 28, 29, 34
FORM, BOARD, CAST, WEATHER, STAIN, RIBBED, RUSTED, ASPHALT, FLOORTILE, MESH = 40, 41, 42, 43, 44, 45, 47, 49, 50, 52

# Models (the guide's model list and src/assets/library/catalog.json: slot, width, depth, height).
CABINET, FAN_BOX = 13, 20
BENCH, CAGE_LAMP, STRIP, BULKHEAD, RAIL, TRAIN = 587, 476, 531, 555, 260, 329
PIPE_ARCH, RISER, AIR_UNIT, VENT_UNIT, VENT_GRILLE = 100, 452, 474, 475, 300
CABLES, TANK, SHADE, STOOL, TABLE, COUNTER, WIN_WALL = 467, 462, 323, 510, 509, 516, 432


def g(v):
    return ('%.3f' % v).rstrip('0').rstrip('.') or '0'


class City:
    def __init__(self):
        self.rec = [[] for _ in range(N * N)]

    def at(self, x, y):
        col, row = min(N - 1, max(0, int(x // 24))), min(N - 1, max(0, int(y // 24)))
        return row * N + col, x - col * 24, y - row * 24

    def box(self, x1, y1, x2, y2, b, t, mat=CONCRETE, solid=1, shape=None, facing=0):
        """A STRUCT in world metres, cut at map edges."""
        x1, x2, y1, y2 = max(0, x1), min(N * 24, x2), max(0, y1), min(N * 24, y2)
        if x2 - x1 < .03 or y2 - y1 < .03 or t - b < .02:
            return
        for row in range(int(y1 // 24), int((y2 - 1e-4) // 24) + 1):
            for col in range(int(x1 // 24), int((x2 - 1e-4) // 24) + 1):
                ax1, ax2 = max(x1, col * 24) - col * 24, min(x2, col * 24 + 24) - col * 24
                ay1, ay2 = max(y1, row * 24) - row * 24, min(y2, row * 24 + 24) - row * 24
                if ax2 - ax1 < .03 or ay2 - ay1 < .03:
                    continue
                m = row * N + col
                tail = '' if shape is None else '|%d|%d' % (shape, facing)
                self.rec[m].append('STRUCT|%d|%s|%s|%s|%s|%s|%s|0|%d|%d%s' % (
                    m, g(ax1), g(ay1), g(ax2), g(ay2), g(b), g(t), mat, solid, tail))

    def prim(self, kind, x, y, z, w, d, h, facing, mat, solid=1, extra=''):
        m, lx, ly = self.at(x, y)
        self.rec[m].append('PRIM|%d|%s|%s|%s|%s|%s|%s|%s|%d|%d|%d%s' % (m, kind, g(lx), g(ly), g(z), g(w), g(d), g(h), facing, mat, solid, extra))

    def pipe(self, a, b, radius, mat=2):
        """A pipe from a=(x,y,z) to b, cut at map edges."""
        cuts = {0.0, 1.0}
        for axis in (0, 1):
            lo, hi = sorted((a[axis], b[axis]))
            for k in range(int(lo // 24) + 1, int(hi // 24) + 1):
                if lo < k * 24 < hi:
                    cuts.add((k * 24 - a[axis]) / (b[axis] - a[axis]))
        cuts = sorted(cuts)
        for s, e in zip(cuts, cuts[1:]):
            p = [a[i] + (b[i] - a[i]) * s for i in range(3)]
            q = [a[i] + (b[i] - a[i]) * e for i in range(3)]
            m, _, _ = self.at((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
            ox, oy = (m % N) * 24, (m // N) * 24
            self.rec[m].append('PIPE|%d|%s|%s|%s|%s|%s|%s|%s|%d' % (m, g(p[0] - ox), g(p[1] - oy), g(q[0] - ox), g(q[1] - oy), g(p[2]), g(radius), g(q[2]), mat))

    def model(self, slot, x, y, z, w, d, h, yaw=0.0, solid=0, **named):
        m, lx, ly = self.at(x, y)
        tail = ''.join('|%s=%s' % kv for kv in named.items())
        self.rec[m].append('FIXTURE|%d|%d|%s|%s|%s|%s|%s|%s|%s|%d%s' % (m, slot, g(lx), g(ly), g(z), g(w), g(d), g(h), g(yaw), solid, tail))

    def lamp(self, x, y, z, rng, kelvin=3400, power=1.0, mount=0, yaw=0.0, gel=None, shadows=0, flicker=0):
        m, lx, ly = self.at(x, y)
        rng = min(rng, 24)
        f = ['LIGHT', str(m), g(lx), g(ly), g(z), str(mount), g(yaw), g(power), g(rng), str(kelvin), '', '', '', '', '', '', '', g(flicker) if flicker else '']
        # A lamp in the air or behind its own drawn fitting: the engine's ceiling panel is shrunk away.
        f += [str(CAGE_LAMP), '.002', '.002', '.002']
        f += [g(c) for c in gel] if gel else ['', '', '']
        f.append(str(shadows))
        self.rec[m].append('|'.join(f))

    def beacon(self, x, y, z, glow=True):
        """A red warning lamp: a hot little body and the red it throws on what is near."""
        self.model(CAGE_LAMP, x, y, z, .38, .46, .42, 0, 0, tint='1,0.06,0.03', emissive=8)
        if glow:
            self.lamp(x, y, z - .15, 5, 1800, 1.1, gel=(1, .05, .03))

    def window(self, x1, y1, x2, y2, z, h, warm):
        """A lit slit: a glowing sliver just proud of a face."""
        self.box(x1, y1, x2, y2, z, z + h, GLOW if warm else 66, 0)




