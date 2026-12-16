"""The last three scenes the Engineering pacing plan asked for (docs/Design/chapter2-engineering-pacing-20261208.md):

  180  the skin stealer crosses the far end of the service spine, stops to look at you, and goes
  203  seen through the vent trunk's cage: it is taking a suit down, hears you, the lamps die, it goes up into the trunk
  201  the tunnel's shutter is down until the crusher has run, so the way out of the crusher is not the way in

  python tools/campaign/engineering_scenes.py        write them (safe to run twice: a block is replaced, never doubled)

They are ordinary ANIM, LIGHT, DOOR and SCRIPT records between the two marker lines, so the Builder's Animator and AI manager
open them like anything else. Delete the block to take a scene out. Once an artist has edited one, stop running this.
"""
import glob, os, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAPS = os.path.join(ROOT, 'src', 'assets', 'campaigns', 'maps')
BEGIN, END = '# ---- scene (engineering_scenes.py) ----', '# ---- end scene ----'
JOINT, MOTOR, SURGE, SCRAPE, CREAK = 150, 151, 153, 154, 105


def key(anim, channel, time, *values, ease=0):
    return 'ANIM_KEY|0|%s|%s|%g|%d|%s' % (anim, channel, time, ease, '|'.join('%g' % round(v, 3) for v in values))


def walk(anim, path, stride=.3, lift=.42):
    """root and planted feet for a body going forward along path, [(seconds, metres forward)].

    A limb key's right and forward are measured from where that blade hangs on the body (its height is from the floor), so a foot that stays put has to slide backwards at
    exactly the speed the body goes forwards. Keys run straight between times, so one is written at every corner of either.
    It is not a gait anyone would publish. It is dark and it is nineteen metres away.
    """
    out = [key(anim, 'root', t, 0, f, 0, 0, 0, 0) for t, f in path]
    end = path[-1][0]

    def at(t):
        for (t0, f0), (t1, f1) in zip(path, path[1:]):
            if t <= t1:
                return f0 + (f1 - f0) * (t - t0) / (t1 - t0)
        return path[-1][1]
    steps = int(end / (stride / 2) + .999)
    times = sorted({round(min(end, i * stride / 2), 3) for i in range(steps + 1)} | {t for t, _ in path})
    for leg, late in (('legL', 0.), ('legR', stride)):
        def foot(t):
            """Where this foot is on the ground line, and how high."""
            n = int((t + 1e-6 - late) // (2 * stride))
            start = late + n * 2 * stride
            down = lambda k: at(min(end, max(0., late + k * 2 * stride + stride * 2))) if k >= 0 else at(0)
            was, goal = down(n - 1), down(n)
            u = min(1., max(0., (t - start) / stride))
            return was + (goal - was) * u, lift * (4 * u * (1 - u)) if goal - was > .05 else 0.
        for t in times:
            f, up = foot(t)
            out.append(key(anim, leg, t, 0, max(-1.1, min(1.1, f - at(t))), up))
    return out


def crossing():
    """180. East doorway to the far wall is the longest straight look in Engineering. Partitions hide both ends of its run."""
    a = 'spine_crossing'
    out = ['ANIM|0|%s|skinbot|4.6|0' % a]
    out += walk(a, [(0, 0), (1.5, 5.9), (2.5, 5.9), (4.4, 12.4)])
    # South is ahead of it, so you are over its left shoulder. It knows.
    out += [key(a, 'head', 0, 0, 0, 0), key(a, 'head', 1.5, 0, 0, 0), key(a, 'head', 1.75, -90, 0, 0, ease=1),
            key(a, 'head', 2.05, -90, 4, 24), key(a, 'head', 2.45, -90, 0, 0), key(a, 'head', 2.75, 0, 0, 0)]
    out += [key(a, 'sound', t, n, g) for t, n, g in ((.15, SCRAPE, .5), (1.72, JOINT, .9), (2.5, MOTOR, .7), (2.9, SCRAPE, .5))]
    out += ['ANIM_SPAWN|0|%s|%s|2.3|8|-15|90|eng_crossing|1|0|0|4.5|1|0|1' % (a, a),
            # The doorway itself, a step before the lockdown's own box: look up, see it, then the doors go.
            'SCRIPT_EVENT|0|eng_crossing_seen|20.6|13|23.9|16|-100|100||1|0|editorlabel=Distant crossing',
            'SCRIPT_REQUIRE|0|eng_crossing_seen|eng_lockdown|=|0',
            # Once the real one walks the chapter there must not be two of them.
            'SCRIPT_REQUIRE|0|eng_crossing_seen|eng_substation_1|=|0',
            'SCRIPT_ACTION|0|eng_crossing_seen|STATE|eng_crossing|1|editortarget=Skin stealer crosses']
    return out


def attack():
    """180. What was in the bay used to be a creature in a costume. This is the real one: it is not there until the bay's lamp
    has died, it hates a healthy person's torch on its own account, it goes looking where the Director says you were last
    heard, and once the power is back it is gone the next time you look."""
    return ['FIXTURE|0|622|17.95|20.9|0|2.363|3.099|2.4|3.1415927|0|editorlabel=Skin-suit robot|skinbot.wake=eng_stalker_here|'
            'skinbot.hunt=eng_stalker_awake|skinbot.route=17.95,20.9;17.95,15;12,14.5;5,14.5|skinbot.damage=45',
            'SCRIPT_ACTION|0|engineering_rule_stalker|LATER|eng_stalker_here|1|3.2|editortarget=Skin-suit robot',
            'SCRIPT_ACTION|0|engineering_rule_breakers|STATE|eng_stalker_here|0|editortarget=Skin-suit robot']


def real_one(text):
    # The stand-in and the switch that taught it to fear a torch both go.
    text = re.sub(r'^CREATURE\|0\|3\|17\.8\|21\.5\|-15\|\|\|eng_stalker_awake\|eng_skinbot\|.*\n', '', text, flags=re.M)
    text = re.sub(r'^SCRIPT_ACTION\|0\|engineering_rule_stalker\|STATE\|#1079147442\|.*\n', '', text, flags=re.M)
    return text.replace('|LATER|eng_stalker_awake|1|3.2|editortarget=Skin-suit robot', '|LATER|eng_stalker_awake|1|3.2|editortarget=Bay lights')


def trunk():
    """203. Two panes of cage between you and it."""
    a = 'trunk_dressing'
    out = ['ANIM|0|%s|skinbot|8.2|0' % a]
    out += [key(a, 'root', t, 0, f, u, w, p, 0, ease=1) for t, f, u, w, p in
            ((0, 0, 0, 0, 0), (1.2, .1, 0, -4, 6), (2.4, 0, .05, 5, 2), (3.6, .12, 0, -5, 7), (4.6, 0, 0, 0, 0), (6.5, 0, 0, 0, 0),
             (6.75, 0, -.3, 0, 0), (7.5, 0, 4.6, 0, -20))]
    for arm, s in (('armL', -1), ('armR', 1)):
        out += [key(a, arm, t, s * -r, f, u, ease=1) for t, r, f, u in
                ((0, .1, .2, 1.1), (1.2, .2, .4, 1.75), (2.4, .15, .3, 1.1), (3.6, .2, .4, 1.7), (4.6, .1, .2, 1.2), (6.5, .1, .2, 1.2),
                 (6.75, 0, .1, 1.5), (7.5, 0, .1, 6.2))]
    for leg in ('legL', 'legR'):
        out += [key(a, leg, t, 0, 0, u) for t, u in ((0, 0), (6.75, 0), (7.5, 4.3))]
    # It faces south at the suit; you come in from the north-east, behind its left shoulder.
    out += [key(a, 'head', 0, 0, 5, 0), key(a, 'head', 2, 0, 14, 10, ease=1), key(a, 'head', 4.4, 0, 8, -8), key(a, 'head', 4.7, -120, 0, 0),
            key(a, 'head', 5.4, -120, 0, 28, ease=1), key(a, 'head', 6.6, -120, 0, 28)]
    out += [key(a, 'sound', t, n, g) for t, n, g in ((.6, CREAK, .5), (2.2, SCRAPE, .5), (4.65, JOINT, .9), (6.7, SURGE, .9), (7.4, SCRAPE, .8))]
    out += ['ANIM_KEY|0|%s|state|%g|0|%d|%s' % (a, t, v, 'eng_trunk_dark') for t, v in ((5.9, 1), (6.0, 0), (6.15, 1), (6.25, 0), (6.4, 1))]
    out += ['ANIM_SPAWN|0|%s|%s|14.4|17|-15|90|eng_trunk_scene|1|0|0|7.6|1|0|1' % (a, a),
            'CHAIN|0|14.4|18.6|-11.2|1.35|0.014',
            'HUNG_SUIT|0|14.4|18.6|-12.6|1.6',
            'SCRIPT_EVENT|0|eng_trunk_seen|18|8.8|23.9|17.2|-100|100||1|0|editorlabel=Caught dressing',
            # 190 is map 189 plus one. If it is busy with you next door it cannot also be in here.
            'SCRIPT_REQUIRE|0|eng_trunk_seen|skinroam_room|!=|190',
            'SCRIPT_ACTION|0|eng_trunk_seen|STATE|eng_trunk_scene|1|editortarget=Skin stealer dresses',
            'SCRIPT_ACTION|0|eng_trunk_seen|STATE|skinroam_grace|25000|editortarget=Roaming one stays away',
            # The lamps answer to themselves, not to the clip. Walk out or load a save halfway and they still come back.
            'SCRIPT_EVENT|0|eng_trunk_lamps|0|0|24|24|-100|100||1|0|editorlabel=Trunk lamps come back',
            'SCRIPT_REQUIRE|0|eng_trunk_lamps|eng_trunk_dark|=|1',
            'SCRIPT_TRIGGER|0|eng_trunk_lamps|map|all|1',
            'SCRIPT_ACTION|0|eng_trunk_lamps|LATER|eng_trunk_dark|0|4.5']
    return out


def shutter():
    return ['DOOR|0|10|14|0.5|0|1|0|0|0|-1|eng_breaker_part|1|||||||SHUTTER|CRUSHER INTERLOCK. GO ROUND BY THE WEST.|||||1|editorlabel=Crusher shutter']


def crusher():
    return ['SCRIPT_ACTION|0|eng_crusher_runs|LATER|eng_shutter_told|1|6',
            'SCRIPT_EVENT|0|eng_shutter_up|0|0|24|24|-100|100||1|0|editorlabel=Shutter lets go',
            'SCRIPT_REQUIRE|0|eng_shutter_up|eng_shutter_told|=|1',
            'SCRIPT_TRIGGER|0|eng_shutter_up|map|all|0',
            'SCRIPT_ACTION|0|eng_shutter_up|NOISE|metal_creak|0.9|ahead|0',
            'SCRIPT_ACTION|0|eng_shutter_up|MESSAGE|EAST OF HERE, A SHUTTER LETS GO.|4']


def put(number, lines, edit=lambda text: text):
    path = glob.glob(os.path.join(MAPS, '%03d *.rmc' % number))[0]
    raw = open(path, encoding='utf-8', newline='').read()
    nl = '\r\n' if '\r\n' in raw else '\n'
    text = raw.replace('\r\n', '\n')
    text = re.sub(re.escape(BEGIN) + r'.*?' + re.escape(END) + r'\n', '', text, flags=re.S)
    last = '--- CUSTOM_CAMPAIGN_DATA_END ---'
    text = edit(text).replace(last, '\n'.join([BEGIN] + lines + [END, last]))
    first = '--- CUSTOM_CAMPAIGN_DATA_START ---\n'
    if '\nFORMAT|' not in text:   # named fields (editorlabel=, lure=) are only read from format 2 on
        assert text.count(first) == 1
        text = text.replace(first, first + 'FORMAT|2\n')
    open(path, 'w', encoding='utf-8', newline='').write(text.replace('\n', nl))
    print(number, len(lines), 'records')


def trunk_lamps(text):
    # The two lamps over the spot go out with it: blank state fields filled in, nothing else touched.
    for lamp in ('LIGHT|0|9|17.5|-11.5|0|0|0.8|8|4200|0', 'LIGHT|0|14|17.5|-11.5|0|0|0.8|8|4200|0'):
        text = re.sub('^' + re.escape(lamp) + '$', lamp + '|eng_trunk_dark|1|1', text, flags=re.M)
    assert len(re.findall(r'^LIGHT.*eng_trunk_dark', text, flags=re.M)) == 2, 'the lamps in 203 have moved'
    return text


if __name__ == '__main__':
    put(180, crossing() + attack(), real_one)
    put(203, trunk(), trunk_lamps)
    put(201, shutter())
    put(199, crusher())
