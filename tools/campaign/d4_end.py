"""How D4 ends (MJ): the thing in the walls takes him apart in front of you at the blast door, and you keep his drive.
It says nothing. He is built again from scrap later, and it goes in that body by itself (CREATURE keeps=).

Run from the repository's root after chapter2_close.py and before no_meta_signs.py: python tools/campaign/d4_end.py
Safe to run again. It says what it could not find.
"""
import sys
sys.path.insert(0, 'tools/campaign')
from chapter2_close import Map, missing  # noqa: E402

DOOR = 12.4          # how far along the door it happens
STAND = 2.6          # where he stands, and 2.1 m further on is the gap
HUNTER = 'tint=0.62,0.3,0.2|eyeshine=FF3A12'


def key(clip, channel, time, *values, ease=0):
    return f'ANIM_KEY|0|{clip}|{channel}|{time:g}|{ease}|' + '|'.join(f'{v:g}' if not isinstance(v, str) else v for v in values)


def scene():
    out = ['# He goes and stands at the door as soon as there is power to it. He is also your arrow.',
           f'SCRIPT_ACTION|0|blast_lift|SEND|D4|{DOOR}|{STAND}|-15|-1.5708|eng_d4_at_door',
           f'SCRIPT_ACTION|0|blast_jam|SEND|D4|{DOOR}|{STAND}|-15|-1.5708|eng_d4_at_door',
           'SCRIPT_ACTION|0|blast_jam|LATER|eng_d4_warn|1|6.9',
           'SCRIPT_REQUIRE|0|d4_warning|eng_d4_drive|=|1',
           'SCRIPT_ACTION|0|blast_jam|LATER|eng_d4_taken|1|12.4',
           '# Whatever happens to the scene (a save in the middle of it, him stuck on a crate), it still ends.',
           'SCRIPT_ACTION|0|blast_jam|LATER|eng_d4_gone|1|45',
           'SCRIPT_ACTION|0|blast_jam|LATER|eng_blast_told|1|46']
    c = 'd4_taken'
    out.append(f'ANIM|0|{c}|creature:9|9.6|0')
    #         time  right fwd  up   turn pitch roll
    for k in ((0,    0,   0,   0,    0,   0,    0),
              (.95,  0,   0,   0,    0,   0,    0),
              (1.08, 0,  .45,  .1,   0,   24,   0),
              (1.3,  0,  .8,   .2,   0,   88,   0),     # down on his knees, his feet already going
              (1.62, 0,  .85,  .2,   0,   86,   6),
              (1.94, .05, 1.75, .2,  4,   88,  -8),     # and into the door. The leg stays outside
              (2.35, .1,  1.35, .22, 10,  84,   14),
              (2.62, .1,  1.3, .22,  12,  84,   14),
              (2.88, 0,   1.95, .22, -6,  88,  -16),    # again. The arm
              (3.35, -.1, 1.3,  .22, 40,  80,  -6),
              (3.95, -.1, 1.1,  .22, 172, 64,   0),     # it lets go, and he turns round and looks at you
              (5.0, -.1,  1.05, .22, 184, 58,   0),
              (5.16, 0,   1.6,  .02, 180, 6,    0),     # it had not let go
              (5.5,  0,   2.1,  .0,  174, 4,    4),
              (6.0,  .05, 2.2,  .0,  186, 4,   -4),     # holding on to the floor with what he has
              (6.12, 0,   2.75, .0,  180, 2,    0),     # his head does not go under the door
              (6.35, 0,   2.8,  .0,  178, 2,    0),
              (6.6,  0,   3.5,  .0,  180, 0,    0),
              (6.95, 0,   5.2,  .0,  180, 0,    0)):
        out.append(key(c, 'root', *k))
    out.append(key(c, 'clip', 0, 0, 0))
    out.append(key(c, 'clip', 1.08, 0, .5))
    for t, a, b in ((1.1, 0, .5), (1.62, .5, .9), (2.4, .1, .75), (3.4, .2, .3), (4.0, .3, .36), (4.95, .36, .5), (5.5, 0, .9), (6.05, .1, .9)):
        out.append(key(c, 'clip', t, 5, a))
        out.append(key(c, 'clip', t + .5, 5, b))
    for t, sound, loud in ((.8, 154, .8), (1.0, 149, 1), (1.3, 109, 1), (1.6, 108, .9), (1.94, 107, 1), (1.97, 152, 1), (2.6, 108, .8), (2.88, 107, 1),
                           (2.92, 90, .9), (3.5, 151, .5), (4.3, 151, .35), (5.02, 108, 1), (5.16, 109, 1), (5.55, 154, 1), (5.8, 154, .8),
                           (6.12, 107, 1), (6.14, 152, 1), (6.16, 90, 1), (6.6, 108, 1), (6.9, 108, .7), (7.6, 107, .55), (8.3, 154, .4), (8.9, 107, .3)):
        out.append(key(c, 'sound', t, sound, loud))
    for t, hard in ((1.3, .35), (1.94, .6), (2.88, .6), (5.16, .3), (6.12, .7)):
        out.append(key(c, 'shake', t, hard))
    for t, value, name in ((.7, 1, 'eng_blast_lamp'), (1.95, 0, 'eng_d4_leg'), (1.96, 1, 'eng_d4_arc'), (2.1, 0, 'eng_d4_arc'), (2.89, 0, 'eng_d4_arm'),
                           (2.9, 1, 'eng_d4_arc'), (3.02, 0, 'eng_d4_arc'), (3.1, 1, 'eng_d4_arc'), (3.16, 0, 'eng_d4_arc'), (6.13, 0, 'eng_d4_head'),
                           (6.14, 1, 'eng_d4_arc'), (6.4, 0, 'eng_d4_arc'), (7, 1, 'eng_d4_gone'), (7.2, 0, 'eng_blast_lamp'), (8.4, 1, 'eng_d4_drive_out'),
                           (9.5, 1, 'eng_blast_told')):
        out.append(key(c, 'state', t, str(value), name))
    out.append(f'ANIM_SPAWN|0|d4_taken|{c}|{DOOR}|{STAND}|-15|270|eng_d4_taken|1|0|0|0|1|0|1|by=D4|editorlabel=D4 is taken')
    c = 'blast_reach'   # its arm. It has him by the ankle the whole time
    out.append(f'ANIM|0|{c}|creature:9|7.4|0')
    for k in ((0, 0, -3.4, -.5, 0, 0, 0), (.75, 0, -1.7, -.55, 0, 0, 0), (.95, 0, -.35, -.55, 0, 0, 0), (1.3, 0, -.75, -.55, 0, 0, 0), (1.62, 0, -.75, -.55, 0, 0, 0),
              (1.94, 0, -1.6, -.55, 0, 0, 0), (2.62, .1, -1.15, -.55, 0, 0, 0), (2.88, 0, -1.8, -.55, 0, 0, 0), (3.4, -.1, -1.3, -.55, 0, 0, 0), (4.95, -.1, -1.25, -.55, 0, 0, 0),
              (5.16, 0, -1.9, -.55, 0, 0, 0), (6, 0, -2.3, -.55, 0, 0, 0), (6.12, 0, -3, -.55, 0, 0, 0), (7, 0, -5.4, -.55, 0, 0, 0)):
        out.append(key(c, 'root', *k))
    for t, phase in ((0, 0), (.95, .55), (5, .6), (7.4, .99)):
        out.append(key(c, 'clip', t, 6, phase))
    out.append(f'ANIM_SPAWN|0|d4_reach|{c}|{DOOR}|0.5|-15|90|eng_d4_taken|1|0|0|0|1|0|1.6|{HUNTER}|editorlabel=What has hold of him')
    c = 'd4_drive_out'
    out += [f'ANIM|0|{c}|model:358|1.3|0', key(c, 'root', 0, 0, -.8, .02, 0, 0, 0), key(c, 'root', .75, .1, 1.5, .02, 250, 0, 0), key(c, 'root', 1.2, .12, 1.8, .02, 300, 0, 0),
            key(c, 'sound', .1, 109, .5), key(c, 'sound', .5, 154, .25),
            f'ANIM_SPAWN|0|d4_drive_out|{c}|{DOOR}|0.5|-15|90|eng_d4_drive_out|1|0|0|3600|0|0|1|while=1|editorlabel=His drive comes back out',
            f'LIGHT|0|{DOOR}|1.5|-14.1|2|0|2.2|6|9500|0|eng_d4_arc|1|0||||0.02|casts=1',
            f'LIGHT|0|{DOOR + .1:g}|2.4|-14.6|2|0|0.7|2.2|5200|0|eng_d4_drive_out|1|0||||0.4',
            'SCRIPT_EVENT|0|d4_drive_kept|10.4|0.6|14.4|4.4|-15.5|-12.5||1|0|editorlabel=You pick his drive up',
            'SCRIPT_REQUIRE|0|d4_drive_kept|eng_d4_drive_out|=|1',
            'SCRIPT_ACTION|0|d4_drive_kept|STATE|eng_d4_drive_out|0',
            'SCRIPT_ACTION|0|d4_drive_kept|NOISE|metal_bang|0.4|ahead|0',
            "SCRIPT_ACTION|0|d4_drive_kept|TIP|D4's drive. It is still warm. It does not say anything.|7"]
    return out


def hall():
    m = Map(189)
    for old in ('SCRIPT_ACTION|0|blast_jam|LATER|eng_blast_told', 'SCRIPT_ACTION|0|blast_jam|LATER|eng_d4_warn', 'SCRIPT_REQUIRE|0|d4_warning|eng_d4_drive'):
        m.drop(old)
    m.block('D4_END', scene())
    return m


def robotics():
    m = Map(192)
    at = m.find('CREATURE|0|9|16.7|7|')
    if not at:
        missing.append('192: D4')
    for i in at:
        m.lines[i] = m.lines[i].replace('|mutter=d4_drive', '')
        if 'scrapped=' not in m.lines[i]:
            m.lines[i] += '|scrapped=eng_d4_gone'
    m.drop('DIALOGUE|0|d4_drive')
    return m


def elsewhere():
    """He used to say he would wait at the vent, and to be safe if he got to the end. Neither, now."""
    out = []
    for number, event in ((203, 'd4_stays'), (202, 'd4_safe')):
        m = Map(number)
        for kind in ('EVENT', 'REQUIRE', 'TRIGGER', 'ACTION'):
            m.drop(f'SCRIPT_{kind}|0|{event}|')
        out.append(m)
    return out


if __name__ == '__main__':
    for m in [hall(), robotics(), *elsewhere()]:
        m.save()
        print(m.number, 'written')
    print('\n'.join('not found: ' + x for x in missing))
