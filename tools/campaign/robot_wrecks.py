"""Puts the broken robots into Engineering: out with the upright clean ones, in with wrecks (tools/library/make_wrecks.py).

  python tools/campaign/robot_wrecks.py

Owns the '# WRECKS begin/end' block of each map below and the old bot parts it names. Safe to run again.
"""
import glob, json, os, random, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAPS = os.path.join(ROOT, 'src/assets/campaigns/maps/')
CAT = json.load(open(os.path.join(ROOT, 'src/assets/library/catalog.json')))
BOTS = {'623', '624', '625', '626', '627', '628', '629', '630'}


def put(name, x, y, z=0.0, yaw=0.0, scale=1.0, solid=0):
    m = CAT[name]
    return f"FIXTURE|0|{m['slot']}|{x}|{y}|{z}|{round(m['width']*scale,3)}|{round(m['depth']*scale,3)}|{round(m['height']*scale,3)}|{round(yaw,3)}|{solid}"


def inside(f, box):
    return box[0] <= float(f[3]) <= box[2] and box[1] <= float(f[4]) <= box[3]


def shelf(rng, y0, y1, zs):
    """Parts a storeman put down one at a time: gaps, odd ones out, none quite square."""
    out = []
    for row, z in enumerate(zs):
        y = y0 + rng.uniform(0, .3)
        while y < y1:
            what = 'bot_head' if (row % 2 == 0) == (rng.random() < .8) else 'bot_hand'
            if rng.random() < .68:
                out.append(put(what, round(22.5 + rng.uniform(-.05, .05), 3), round(y, 3), z, rng.uniform(0, 6.28) if what == 'bot_hand' else 4.71 + rng.uniform(-.5, .5), rng.uniform(.68, .8)))
            y += rng.uniform(.42, .95)
    return out


rng = random.Random(194)
# map -> (boxes to clear of old bot parts, what goes in)
WORK = {
    185: ([(1.5, 1.5, 3.6, 5)], [
        put('wreck_torso', 2.2, 3.0, .01, 2.2), put('wreck_limbs', 2.75, 4.35, .01, .7, .8)]),
    188: ([(14, 12, 17.5, 16)], [
        put('wreck_heap', 15.6, 14.0, .02, .5, .78), put('wreck_torso', 15.7, 13.7, .62, 1.1), put('wreck_limbs', 15.4, 14.5, .55, 2.6, .85),
        put('wreck_slump', 15.8, 14.1, 1.25, 3.9, .9), put('wreck_torso', 15.5, 13.6, 1.75, 4.4, .95), put('wreck_side', 16.2, 12.75, .02, 3.3, .95),
        put('bot_head', 15.9, 13.9, 2.35, 4.6, .9), put('bot_hand', 15.3, 13.2, 1.5, 2.4)]),
    194: ([(20.5, 16, 23, 21)], shelf(rng, 16.3, 20.8, (.55, 1.15, 1.75, 2.35)) + [
        put('wreck_limbs', 21.2, 19.6, .01, 1.2, .8), put('wreck_torso', 21.35, 17.1, .01, 5.2, .95)]),
    199: ([(.9, 1.8, 3.4, 5.8)], [
        put('wreck_heap', 2.05, 3.7, .01, 1.57, .82), put('wreck_heap', 1.95, 3.45, .38, 4.5, .66), put('wreck_dog', 2.0, 4.1, .62, 1.9, .72),
        put('wreck_prone', 1.8, 3.0, .72, .9, .9), put('wreck_small', 2.75, 5.2, .01, 2.2, .9), put('wreck_flat', 3.35, 2.3, .01, 2.7)]),
}

if __name__ == '__main__':
    for level, (boxes, lines) in WORK.items():
        path = glob.glob(MAPS + f'{level:03d} *.rmc')[0]
        text = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        text = re.sub(r'# WRECKS begin.*?# WRECKS end\r?\n', '', text, flags=re.S)
        keep, gone = [], 0
        for l in text.split(nl):
            f = l.split('|')
            if f[0] == 'FIXTURE' and f[2] in BOTS and any(inside(f, b) for b in boxes):
                gone += 1
                continue
            keep.append(l)
        at = next(i for i, l in enumerate(keep) if 'CUSTOM_CAMPAIGN_DATA_END' in l)
        keep[at:at] = ['# WRECKS begin (tools/campaign/robot_wrecks.py)', *lines, '# WRECKS end']
        open(path, 'w', encoding='utf-8', newline='').write(nl.join(keep))
        print(level, 'out', gone, 'in', len(lines))
