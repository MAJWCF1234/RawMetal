"""The loose sheet of paper (office_paper_sheet), a curled, creased page that has been walked on, and the pile (office_paper_stack).

The pack's was a white box four millimetres thick, and a white box on a dark floor reads as a hole in the picture.
Same name, same footprint, so every sheet already lying in a map becomes this one. A FIXTURE gives its height: 0.004
presses the sheet flat (on a desk), 0.03 lets it curl (on a floor).

    python tools/library/make_paper.py
"""
import json, math, random
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

LIB = Path(__file__).resolve().parents[2] / "src/assets/library"
W, D, H = .436, .319, .03
NX, NY = 8, 6
NAME = "office_paper_sheet"


def height(u, v):
    """0-1 over the sheet: two corners lift, one fold runs across, the middle lies down."""
    a = max(0, u + v - 1.35) / .65
    b = max(0, (1 - u) * 1.1 + v * .5 - 1.15) / .45
    fold = max(0, 1 - abs(u * .9 + v * .25 - .62) / .12) * .3
    return min(1, a * a + .55 * b * b + fold + .05 * math.sin(u * 9 + v * 5) + .05)


def model():
    out = ["# tools/library/make_paper.py", f"mtllib {NAME}.mtl", f"o {NAME}"]
    point = lambda i, j: (i / NX, j / NY)
    for j in range(NY + 1):
        for i in range(NX + 1):
            u, v = point(i, j)
            ragged = .012 if (i in (0, NX)) != (j in (0, NY)) else 0
            x = (u - .5) * W + ragged * .3 * math.sin(j * 2.7 + i)
            z = (v - .5) * D + ragged * .3 * math.sin(i * 1.9 + j)
            out.append(f"v {x:.5f} {height(u, v) * H:.5f} {z:.5f}")
    for j in range(NY + 1):
        for i in range(NX + 1):
            u, v = point(i, j)
            out.append(f"vt {u:.4f} {1 - v:.4f}")
    for j in range(NY + 1):
        for i in range(NX + 1):
            u, v = point(i, j)
            e = .02
            dx = (height(u + e, v) - height(u - e, v)) * H / (2 * e * W)
            dz = (height(u, v + e) - height(u, v - e)) * H / (2 * e * D)
            n = math.sqrt(dx * dx + dz * dz + 1)
            out.append(f"vn {-dx / n:.4f} {1 / n:.4f} {-dz / n:.4f}")
    out += ["s 1", f"usemtl {NAME}_material"]
    at = lambda i, j: j * (NX + 1) + i + 1
    for j in range(NY):
        for i in range(NX):
            q = [at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i + 1, j)]
            out.append("f " + " ".join(f"{k}/{k}/{k}" for k in q))
    (LIB / f"{NAME}.obj").write_text("\n".join(out) + "\n", encoding="ascii")
    return NX * NY * 2


def texture():
    rng = random.Random(185)
    w, h = 176, 128
    base = Image.new("RGB", (w, h), (166, 160, 143))
    blot = Image.effect_noise((w // 8, h // 8), 60).resize((w, h), Image.BICUBIC)
    fine = Image.effect_noise((w, h), 22)
    px, bp, fp = base.load(), blot.load(), fine.load()
    for y in range(h):
        for x in range(w):
            edge = min(x, y, w - 1 - x, h - 1 - y)
            k = 1 + (bp[x, y] - 128) / 1100 + (fp[x, y] - 128) / 900 - .16 * max(0, 1 - edge / 9)
            px[x, y] = tuple(int(max(0, min(255, c * k))) for c in px[x, y])
    d = ImageDraw.Draw(base, "RGBA")
    for row in range(14):  # typing, across the short way, as a page lies
        x = 18 + row * 10
        y = h - 14
        while y > 14:
            step = rng.randint(4, 13)
            if rng.random() < .86:
                d.line((x, y, x, max(13, y - step + 2)), fill=(52, 49, 46, 105), width=2)
            y -= step
        if row in (4, 9):
            continue
    for a, b in (((108, 0), (84, h)), ((0, 74), (w, 52)), ((140, 0), (w, 36))):  # folds: a lit side and a dark side
        d.line((*a, *b), fill=(108, 101, 88, 120), width=1)
        d.line((a[0] + 1, a[1] + 1, b[0] + 1, b[1] + 1), fill=(188, 182, 164, 110), width=1)
    boot = Image.new("RGBA", (w, h))  # somebody's heel
    bd = ImageDraw.Draw(boot)
    for k in range(6):
        bd.rectangle((38 + k * 7, 30 + k, 41 + k * 7, 66 + k), fill=(70, 63, 53, 70))
    base.paste(boot.filter(ImageFilter.GaussianBlur(.8)), (0, 0), boot.filter(ImageFilter.GaussianBlur(.8)))
    base.save(LIB / f"{NAME}_material.jpg", quality=90)


# ---- The pile (office_paper_stack) ----
# The pack's was one white card an inch thick. This is four wads knocked out of square, with a page coming off the top.
PW, PD, PH = .329, .443, .03
PILE = "office_paper_stack"
WADS = [(0, .011, 3, .000, .000), (.011, .016, -4, .004, -.003), (.016, .0215, 7, -.005, .004), (.0215, .0245, -2, .003, .002)]


def pile():
    out = ["# tools/library/make_paper.py", f"mtllib {PILE}.mtl", f"o {PILE}"]
    v, t, n, f = [], [], [], []

    def quad(points, uvs, normal):
        base = len(v)
        v.extend(points); t.extend(uvs); n.append(normal)
        f.append("f " + " ".join(f"{base + k + 1}/{base + k + 1}/{len(n)}" for k in range(4)))

    hw, hd = .275 / 2, .39 / 2
    for low, high, turn, dx, dz in WADS:
        c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
        at = lambda x, z, y: (dx + x * c - z * s, y, dz + x * s + z * c)
        ring = [(-hw, -hd), (-hw, hd), (hw, hd), (hw, -hd)]
        quad([at(*r, high) for r in ring], [(0, 1), (0, 0), (.84, 0), (.84, 1)], (0, 1, 0))
        for k in range(4):
            (x1, z1), (x2, z2) = ring[k], ring[(k + 1) % 4]
            nx, nz = [(-1, 0), (0, 1), (1, 0), (0, -1)][k]
            quad([at(x1, z1, high), at(x1, z1, low), at(x2, z2, low), at(x2, z2, high)],
                 [(.88, high / PH), (.88, low / PH), (.99, low / PH), (.99, high / PH)], (nx * c - nz * s, 0, nx * s + nz * c))
    # The top page: one corner up.
    c, s = math.cos(math.radians(12)), math.sin(math.radians(12))
    lift = lambda u, w: .0248 + .0052 * max(0, u + w - 1.2) / .8
    place = lambda u, w: (-.004 + (u - .5) * .27 * c - (w - .5) * .375 * s, lift(u, w), .003 + (u - .5) * .27 * s + (w - .5) * .375 * c)
    G = 4
    for j in range(G):
        for i in range(G):
            q = [(i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)]
            quad([place(a / G, b / G) for a, b in q], [(a / G * .84, 1 - b / G) for a, b in q], (-.03, .999, -.03))
    out += [f"v {a:.5f} {b:.5f} {c:.5f}" for a, b, c in v] + [f"vt {a:.4f} {b:.4f}" for a, b in t] + [f"vn {a:.4f} {b:.4f} {c:.4f}" for a, b, c in n]
    out += ["s off", f"usemtl {PILE}_material"] + f
    (LIB / f"{PILE}.obj").write_text("\n".join(out) + "\n", encoding="ascii")
    return len(f) * 2


def pile_texture():
    rng = random.Random(339)
    w, h = 128, 160
    base = Image.new("RGB", (w, h), (163, 157, 140))
    blot = Image.effect_noise((w // 8, h // 8), 60).resize((w, h), Image.BICUBIC)
    fine = Image.effect_noise((w, h), 20)
    px, bp, fp = base.load(), blot.load(), fine.load()
    page = int(w * .84)
    for y in range(h):
        line = rng.uniform(.62, .95)
        for x in range(w):
            if x < page:
                edge = min(x, y, page - 1 - x, h - 1 - y)
                k = 1 + (bp[x, y] - 128) / 1100 + (fp[x, y] - 128) / 900 - .15 * max(0, 1 - edge / 8)
            else:
                k = line  # the edges of the sheets
            px[x, y] = tuple(int(max(0, min(255, c * k))) for c in px[x, y])
    d = ImageDraw.Draw(base, "RGBA")
    d.rectangle((14, 13, 52, 18), fill=(48, 46, 44, 130))
    for row in range(17):
        y, x = 28 + row * 7, 14
        if row in (5, 12):
            continue
        stop = page - 14 if row not in (4, 11, 16) else page // 2
        while x < stop:
            step = rng.randint(4, 12)
            if rng.random() < .88:
                d.line((x, y, min(stop, x + step - 2), y), fill=(52, 49, 46, 100), width=2)
            x += step
    d.ellipse((62, 106, 92, 136), outline=(104, 82, 55, 90), width=2)  # a mug stood here
    base.save(LIB / f"{PILE}_material.jpg", quality=90)


def record(triangles, name=NAME, w=W, d=D, h=H):
    size = {"width": w, "depth": d, "height": h, "triangles": triangles}
    own = LIB / f"{name}.json"
    data = json.loads(own.read_text(encoding="utf-8"))
    data.update(size, source="tools/library/make_paper.py")
    own.write_text(json.dumps(data, indent=1), encoding="utf-8")
    path = LIB / "catalog.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    data[name].update(size)
    path.write_text(json.dumps(data, indent=1), encoding="utf-8")


if __name__ == "__main__":
    random.seed(185)
    texture()
    record(model())
    pile_texture()
    record(pile(), PILE, PW, PD, PH)
