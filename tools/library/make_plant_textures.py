"""Paint the growth textures and the blossom trees' crowns, from packs we actually have a licence for.

  python tools/library/make_plant_textures.py [OUT]

The first moss, vine sheet and hanging vine were cut out of a texture pack made for somebody else's block game. That
does not ship. Moss is the diner's dry moss (Environments/DINER) watered back to life; the vines are the ivy the Growth
brush already hangs (low-poly-ivy). They keep the names and sizes the old ones had, so no map notices.
Blossom is the nature pack's own tree06, which flowers orange in spring; pink and white are the same flowers, graded.
OUT (default .build/plants/pack) gets tree06_pink/_white/_flame.png for import_model.py --root OUT --tex-suffix _pink.
"""
import os, sys
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LIB = os.path.join(ROOT, 'src', 'assets', 'library')
PACKS = 'O:/retro official/'
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, '.build', 'plants', 'pack')


def lum(c):
    return c[..., 0] * .299 + c[..., 1] * .587 + c[..., 2] * .114


def ramp(t, stops):
    t = np.clip(t, 0, 1)
    xs = [s[0] for s in stops]
    return np.stack([np.interp(t, xs, [s[1][k] / 255 for s in stops]) for k in range(3)], -1)


def soft_noise(rng, n, cells):
    """Smooth noise that wraps."""
    g = rng.random((cells, cells)); g = np.tile(g, (3, 3))
    im = Image.fromarray((g * 255).astype(np.uint8)).resize((n * 3, n * 3), Image.BICUBIC)
    return np.asarray(im, np.float32)[n:2 * n, n:2 * n] / 255


def moss(seed):
    src = Image.open(PACKS + 'Environments/DINER/Textures/Moss.png').convert('RGBA')
    w, h = src.size
    c = np.asarray(src.crop((int(w * .24), int(h * .26), int(w * .72), int(h * .74))).convert('RGB').resize((128, 128), Image.LANCZOS), np.float32) / 255
    y = lum(c); y = (y - y.mean()) / (y.std() + 1e-4)
    rng = np.random.default_rng(seed)
    damp = soft_noise(rng, 128, 4) * .6 + soft_noise(rng, 128, 11) * .4
    damp = (damp - damp.min()) / (damp.max() - damp.min())
    t = .5 + y * .2
    green = ramp(t, [(0, (22, 27, 13)), (.35, (48, 58, 25)), (.65, (82, 94, 41)), (1, (134, 142, 74))])
    dry = ramp(t, [(0, (30, 25, 15)), (.4, (68, 60, 33)), (.7, (104, 96, 55)), (1, (150, 142, 92))])
    k = np.clip((damp - .56) * 3.2, 0, 1)[..., None] * .8
    return Image.fromarray((np.clip(green * (1 - k) + dry * k, 0, 1) * 255).astype(np.uint8))


def strand():
    """The ivy atlas's one long strand, leaves dulled from mint to ivy."""
    a = Image.open(os.path.join(LIB, 'growth_ivy_single_ivy.png')).convert('RGBA')
    w, h = a.size
    a = a.crop((int(w * .655), 0, int(w * .945), h))
    box = a.getchannel('A').point(lambda v: 255 if v > 100 else 0).getbbox(); a = a.crop(box)
    c = np.asarray(a, np.float32) / 255
    y = lum(c[..., :3]); m = c[..., 3] > .4; y = (y - y[m].min()) / (y[m].max() - y[m].min())
    rgb = ramp(y, [(0, (18, 24, 14)), (.4, (52, 70, 34)), (.75, (96, 116, 60)), (1, (152, 164, 104))])
    return Image.fromarray((np.dstack([rgb, (c[..., 3] > .4)]) * 255).astype(np.uint8), 'RGBA')


def vines():
    s = strand(); rng = np.random.default_rng(11)
    sheet = Image.new('RGBA', (128, 128))
    # Six strands of it, side by side and out of step, wrapped top to bottom and side to side.
    for k in range(7):
        t = s.resize((int(rng.integers(26, 38)), int(rng.integers(126, 176))), Image.LANCZOS)
        if rng.random() < .5: t = t.transpose(Image.FLIP_LEFT_RIGHT)
        if k % 2: t = t.transpose(Image.FLIP_TOP_BOTTOM)
        x, y = int(k * 128 / 7 + rng.integers(-5, 6)), int(rng.integers(-128, 0))
        for dx in (-128, 0, 128):
            for dy in (0, 128, 256):
                sheet.alpha_composite(t, (max(0, x + dx), max(0, y + dy)), (max(0, -(x + dx)), max(0, -(y + dy)))) if x + dx < 128 and y + dy < 128 and x + dx + t.width > 0 and y + dy + t.height > 0 else None
    stem = Image.new('RGBA', (128, 128)); body = s.crop((0, int(s.height * .15), s.width, int(s.height * .8))).resize((96, 128), Image.LANCZOS)
    stem.alpha_composite(body, (16, 0)); stem.alpha_composite(body.transpose(Image.FLIP_TOP_BOTTOM).transpose(Image.FLIP_LEFT_RIGHT), (14, 0))
    tip = Image.new('RGBA', (128, 128)); tip.alpha_composite(s.crop((0, int(s.height * .6), s.width, s.height)).resize((96, 118), Image.LANCZOS), (16, 0))
    for im in (sheet, stem, tip): im.putalpha(im.getchannel('A').point(lambda v: 255 if v > 110 else 0))
    return sheet, stem, tip


def blossom(stops, green):
    im = Image.open(PACKS + 'Nature/retro_nature_pack/textures/trees/tree06_spring.png').convert('RGBA')
    hsv = np.asarray(im.convert('RGB').convert('HSV'), np.float32) / 255; c = np.asarray(im, np.float32) / 255
    h, sat, v = hsv[..., 0], hsv[..., 1], hsv[..., 2]
    H, W = v.shape
    crown = np.zeros((H, W), bool); crown[:int(H * .8), int(W * .19):] = True
    flower = crown & ((h < .16) | (h > .93)) & (sat > .45) & (v > .3)
    out = c[..., :3].copy()
    out[flower] = ramp(np.clip((v[flower] - .3) / .7, 0, 1), stops)
    leaf = crown & ~flower
    out[leaf] = out[leaf] * np.array(green)
    return Image.fromarray((np.dstack([np.clip(out, 0, 1), c[..., 3]]) * 255).astype(np.uint8), 'RGBA')


def main():
    os.makedirs(OUT, exist_ok=True)
    moss(3).save(os.path.join(LIB, 'growth_moss_floor_moss.png')); moss(8).save(os.path.join(LIB, 'growth_moss_wall_moss.png'))
    sheet, stem, tip = vines()
    sheet.save(os.path.join(LIB, 'growth_vine_sheet_vine.png')); stem.save(os.path.join(LIB, 'growth_hanging_vine_stem.png')); tip.save(os.path.join(LIB, 'growth_hanging_vine_tip.png'))
    pink = [(0, (120, 52, 74)), (.4, (196, 112, 138)), (.75, (232, 170, 186)), (1, (250, 220, 226))]
    white = [(0, (118, 112, 104)), (.4, (190, 184, 172)), (.75, (228, 224, 214)), (1, (250, 248, 240))]
    blossom(pink, (.85, .8, .7)).save(os.path.join(OUT, 'tree06_pink.png'))
    blossom(white, (.9, .95, .8)).save(os.path.join(OUT, 'tree06_white.png'))
    Image.open(PACKS + 'Nature/retro_nature_pack/textures/trees/tree06_spring.png').save(os.path.join(OUT, 'tree06_flame.png'))


if __name__ == '__main__':
    main()
