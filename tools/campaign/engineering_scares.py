"""One scare a room for Engineering, out of the pacing plan's 'one thing' column (docs/Design/chapter2-engineering-pacing-20261208.md).

  python tools/campaign/engineering_scares.py        write them (safe to run again: a block is replaced, never doubled)

Fourteen of the twenty-two rooms had a nice paragraph about what happens in them and nothing happening in them. The rules:
one beat a room, once a save, never the same trick twice, nothing jumps at your face, and each one leaves by itself. None of
them runs in a room the skin stealer is really in: the real thing doesn't need an opening act. 200 and 201 get nothing. The
plan says nothing, and you need somewhere to hear how loud you are breathing.

All ANIM, LIGHT, AMBIENT and SCRIPT records, so the Animator and the AI manager open them. Owns '# SCARE begin/end' and the
state fields it puts on lamps and beds that were already there.
"""
import glob, os, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAPS = os.path.join(ROOT, 'src/assets/campaigns/maps/')
STEPS = (2, 3, 4, 5)  # boots on grating
LATCH, CREAK_DOOR, SHUT, BANG_DOOR, KNOCK = 70, 71, 72, 73, 75
SPLASH, JOINT, MOTOR, SURGE, SCRAPE = 141, 150, 151, 153, 154
CREAK, MOAN, BANG, DRAG, FALL, GLASS, BREATH = 105, 106, 107, 108, 109, 110, 116


class Beat:
    """Sounds that walk about, states they flip on the way, and what sets it all off."""

    def __init__(self, level, name, at, box, needs=()):
        self.level, self.name, self.at = level, 'eng_' + name, at
        self.keys, self.end, self.extra, self.edits = [], .1, [], []
        x1, y1, x2, y2 = box
        ev = self.name + '_go'
        self.head = [f'SCRIPT_EVENT|0|{ev}|{x1}|{y1}|{x2}|{y2}|-100|100||1|0',
                     f'SCRIPT_REQUIRE|0|{ev}|skinroam_room|!=|{level + 1}',
                     *[f'SCRIPT_REQUIRE|0|{ev}|{a}|=|{b}' for a, b in needs],
                     f'SCRIPT_ACTION|0|{ev}|STATE|{self.name}|1']

    def key(self, channel, t, *v):
        self.end = max(self.end, t + .1)
        self.keys.append(f'ANIM_KEY|0|{self.name}|{channel}|{round(t, 2)}|0|' + '|'.join(str(round(x, 3)) if not isinstance(x, str) else x for x in v))
        return self

    def go(self, t, x, y, up=0):  # facing east, forward is x and right is y
        return self.key('root', t, y - self.at[1], x - self.at[0], up, 0, 0, 0)

    def sound(self, t, which, gain=.8):
        return self.key('sound', t, which, gain)

    def state(self, t, value, name):
        return self.key('state', t, value, name)

    def shake(self, t, much):
        return self.key('shake', t, much)

    def walk(self, t, path, gait=.62, gain=.75):
        """Boots along path, one key a corner and one sound a step."""
        n = 0
        self.go(t, *path[0])
        for (ax, ay), (bx, by) in zip(path, path[1:]):
            far = ((bx - ax) ** 2 + (by - ay) ** 2) ** .5
            steps = max(1, round(far / .78))
            for i in range(steps):
                self.sound(t + gait * (i + .5), STEPS[n % 4], gain); n += 1
            t += gait * steps
            self.go(t, bx, by)
        return t

    def lines(self):
        x, y, z = self.at
        return [f'ANIM|0|{self.name}|none|{round(self.end, 2)}|0', *self.keys,
                f'ANIM_SPAWN|0|{self.name}|{self.name}|{x}|{y}|{z}|0|{self.name}|1|0|0|0|1', *self.head, *self.extra]


def lamp(x, y, z, state, inten, reach, kelvin, gel='', flicker='', on=1, mount=0):
    return f'LIGHT|0|{x}|{y}|{z}|{mount}|0|{inten}|{reach}|{kelvin}||{state}|{on}|0||||{flicker}||||' + (f'|{gel}' if gel else '')


def beats():
    out = []

    # 183: you take the card, and somebody walks up to the other side of the wall and stands there.
    b = Beat(183, 'scare_outside', (23.6, 3, -8), (0, 0, 24, 24), [('eng_keycard', 1)])
    t = b.walk(2.5, [(23.6, 1.5), (23.6, 8.6)])
    b.sound(t + 2.2, GLASS, .35); out.append(b)

    # 184: boots on the far side of the ring, keeping up with you. They stop. Then one more.
    b = Beat(184, 'scare_steps', (21.6, 22.6, -8), (4, 9.5, 14, 14.5))
    t = b.walk(1.2, [(21.6, 22.6), (21.6, 15.6)])  # behind the block. Nobody is there, so nobody gets to check.
    b.sound(t + 2.6, STEPS[1], .9); out.append(b)

    # 185: the frame on the hoist has been dead six hundred days. It tries anyway.
    b = Beat(185, 'scare_hoist', (2.2, 3, -6), (1, 1, 9, 9))
    b.sound(.6, CREAK, .6).sound(1.3, MOTOR, .55).state(1.4, 1, 'eng_scare_eye').sound(1.9, JOINT, .7).sound(2.5, JOINT, .7)
    b.state(3.1, 0, 'eng_scare_eye').state(3.4, 1, 'eng_scare_eye').sound(3.5, SURGE, .5).state(4.4, 0, 'eng_scare_eye').sound(4.5, FALL, .35)
    b.extra = [lamp(2.55, 3, -6.5, 'eng_scare_eye', 1.1, 2.6, 1800, '1|0.1|0.05', .5, mount=2)]   # an eye, not a ceiling panel
    out.append(b)

    # 186: the fans cover your steps, and other things. They stop for ten seconds.
    b = Beat(186, 'scare_fans', (16.5, 23.4, -7.6), (4, 6.8, 20, 14.5))
    b.state(.1, 1, 'eng_fans_quiet').sound(.1, MOAN, .8).go(0, 16.5, 23.4).go(3.6, 16.5, 23.4).go(8, 16.5, 13.2)
    for t, s, g in ((3.6, SCRAPE, .7), (4.7, SCRAPE, .7), (5.9, SCRAPE, .8), (7, SCRAPE, .8), (8, BANG, .5)):
        b.sound(t, s, g)
    b.state(11, 0, 'eng_fans_quiet').sound(11, MOTOR, .4)
    b.edits = [(r'^AMBIENT\|0\|fan_large\|12\|3\|.*', 'AMBIENT|0|fan_large|12|3|-6.5|0.7|14|0|8|8|eng_fans_quiet|0'),
               (r'^AMBIENT\|0\|fan_large\|6\|7\|.*', 'AMBIENT|0|fan_large|6|7|-5.6|0.5|16|0|8|8|eng_fans_quiet|0')]
    out.append(b)

    # 188: the intercom line somebody cut, cleanly, with side cutters. It is live.
    b = Beat(188, 'scare_line', (5.2, 15.4, -7), (2, 9.4, 10, 15.7))
    b.state(1.2, 1, 'eng_line_live').sound(3.2, BREATH, .7).sound(5.4, KNOCK, .5).sound(5.8, KNOCK, .5).state(7.6, 0, 'eng_line_live')
    b.extra = ['AMBIENT|0|radio_static|5.2|15.4|-6.6|0.8|11|0|8|8|eng_line_live|1',
               lamp(5.2, 14.9, -6.4, 'eng_line_live', .9, 3, 1900, '1|0.12|0.06', .6)]
    out.append(b)

    # 190: the speaker plays the same call twice and a bank of lamps goes with each. The third time it is not the speaker.
    b = Beat(190, 'scare_voice', (12, 12, -14), (9.6, 9, 14.4, 15))
    ev = 'eng_scare_voice'
    for n, t in ((1, .8), (2, 7.8)):
        b.state(t, 1, f'eng_scare_call{n}').state(t + 4.2, 1, f'eng_lamps_out{n}').sound(t + 4.2, LATCH, .9)
        b.extra += [f'SCRIPT_EVENT|0|{ev}_{n}|0|0|24|24|-100|100||1|0', f'SCRIPT_REQUIRE|0|{ev}_{n}|eng_scare_call{n}|=|1',
                    f'SCRIPT_TRIGGER|0|{ev}_{n}|map|all|0',
                    f'SCRIPT_ACTION|0|{ev}_{n}|MESSAGE|SPEAKER: HEY, YOU THERE? ... I\'M ON THE CATWALK. HEY.|4|voice=eng_loop_hey']
    b.state(14.5, 1, 'eng_scare_call3').state(20, 0, 'eng_lamps_out1').state(20.6, 0, 'eng_lamps_out2').sound(20, LATCH, .9)
    b.extra += [f'SCRIPT_EVENT|0|{ev}_3|0|0|24|24|-100|100||1|0', f'SCRIPT_REQUIRE|0|{ev}_3|eng_scare_call3|=|1',
                f'SCRIPT_TRIGGER|0|{ev}_3|map|all|0', f'SCRIPT_ACTION|0|{ev}_3|NOISE|monster_breath|0.9|behind|0']
    for x, n in ((3, 1), (7, 1), (17, 2), (21, 2)):
        for y in (4, 19):
            b.edits.append((rf'^LIGHT\|0\|{x}\|{y}\|-13\|2\|0\|0\.75\|5\|3300\|0\|.*', f'LIGHT|0|{x}|{y}|-13|2|0|0.75|5|3300|0|eng_lamps_out{n}|0|0|||||||||1|0.85|0.6|0'))
    out.append(b)

    # 191: something in the last locker knocks. Walk up to it and it knocks from the one behind you.
    b = Beat(191, 'scare_locker', (21.8, 1.6, -14.4), (14, 2, 23, 11))
    b.go(0, 21.8, 1.6).go(4.6, 21.8, 1.6).go(4.7, 15.2, 6.4)
    for t in (.4, .8, 1.2):
        b.sound(t, KNOCK, .8)
    b.sound(5.2, KNOCK, .9).sound(7.4, LATCH, .7).sound(7.8, CREAK_DOOR, .6)
    out.append(b)

    # 193: the thump. Slow, then not so slow, then it hears itself and stops.
    b = Beat(193, 'scare_thump', (3.1, 18.4, -18), (1, 9, 23, 23))
    t = 1
    for i, gap in enumerate((1.7, 1.6, 1.4, 1.1, .8, .6, .5, 0)):
        b.sound(t, BANG, .45 + i * .06).shake(t, .05 + i * .012); t += gap
    b.sound(t + 3.5, MOAN, .6); out.append(b)

    # 194: an arm goes off the back shelf, and something small leaves in a hurry.
    b = Beat(194, 'scare_shelf', (18, 19.4, -12.8), (6, 9.8, 18, 13.9))
    b.go(0, 18, 19.4).go(1.1, 18, 19.4).go(1.5, 18, 21.2)
    b.sound(1, SCRAPE, .5).sound(1.5, FALL, .9)
    for i in range(9):
        b.go(3 + i * .17, 18 - i * .6, 21.6).sound(3 + i * .17, STEPS[i % 4], .4)
    out.append(b)

    # 195: the camera points at an empty square. The lamp over it comes on, and it takes a picture of that.
    b = Beat(195, 'scare_square', (10.5, 15.8, -14.9), (4, 8.5, 16, 19))
    b.sound(.8, LATCH, .9).state(.8, 1, 'eng_square_lit').go(0, 10.5, 13.1).sound(2.4, MOTOR, .45).sound(3.6, JOINT, .4).sound(5.2, LATCH, .7)
    b.sound(8, LATCH, .9).state(8, 0, 'eng_square_lit').sound(9.2, BREATH, .6)
    b.extra = [lamp(10.5, 15.8, -11.7, 'eng_square_lit', 2.2, 5, 5600)]
    out.append(b)

    # 196: the pumps catch their breath, and you hear who has been wading about under the noise.
    b = Beat(196, 'scare_wade', (21, 21, -20.8), (3, 5, 21, 19))
    b.state(.1, 1, 'eng_pumps_quiet').sound(.1, MOAN, .7).go(0, 21, 21).go(3, 21, 21).go(8.6, 21.4, 14.6)
    for i in range(7):
        b.sound(3 + i * .8, SPLASH, .35 + i * .04)
    b.state(13, 0, 'eng_pumps_quiet').sound(13, MOTOR, .4)
    b.edits = [(r'^AMBIENT\|0\|mechanical\|18\|17\|.*', 'AMBIENT|0|mechanical|18|17|-20.6|0.45|14|0|8|8|eng_pumps_quiet|0')]
    out.append(b)

    # 197: something goes down the row of hooks, touching each one.
    b = Beat(197, 'scare_hooks', (20, 4, -18.6), (4, 9, 20, 15))
    b.go(0, 20, 4).go(1, 20, 4).go(9, 3, 4)
    for i in range(7):
        b.sound(1 + i * 1.3, CREAK, .55)
    b.sound(10.4, BREATH, .9); out.append(b)

    # 198: somebody is crying in here until you come in.
    b = Beat(198, 'scare_crying', (22.6, 17.5, -20), (6, 6, 20, 17))
    b.state(.1, 1, 'eng_crying_heard').sound(3.6, SHUT, .7).sound(5, LATCH, .7)
    b.edits = [(r'^AMBIENT\|0\|crying\|18\|17\|.*', 'AMBIENT|0|crying|18|17|-20.6|0.45|14|0|8|8|eng_crying_heard|0')]
    out.append(b)
    return out


if __name__ == '__main__':
    for b in beats():
        path = glob.glob(MAPS + f'{b.level} *.rmc')[0]
        text = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        text = re.sub(r'# SCARE begin.*?# SCARE end\r?\n', '', text, flags=re.S)
        for old, new in b.edits:
            text, n = re.subn(old.replace('.*', '[^\\r\\n]*'), new, text, flags=re.M)
            assert n == 1, (b.level, old, n)
        lines = text.split(nl)
        at = next(i for i, l in enumerate(lines) if 'CUSTOM_CAMPAIGN_DATA_END' in l)
        lines[at:at] = ['# SCARE begin (tools/campaign/engineering_scares.py)', *b.lines(), '# SCARE end']
        open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
        print(b.level, b.name, f'{b.end:.1f} s', len(b.keys), 'keys')
