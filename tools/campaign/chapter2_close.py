"""The last four rooms of Chapter 2 after three people sent them back (2026-12-24): 189, 203, 204 and 202.

What they said, in short: the hall's door opened for an empty spot, the trunk room never pointed at its own way out, the duct
looked like plywood, and the ending showed you a cupboard and then explained it.

Run once from the repository's root: python tools/campaign/chapter2_close.py
Safe to run again. It says what it could not find.
"""
import glob
import re
import sys

MAPS = 'src/assets/campaigns/maps/'
missing = []


class Map:
    def __init__(self, number):
        self.path = glob.glob(f'{MAPS}{number:03d}*.rmc')[0]
        text = open(self.path, encoding='utf8', newline='').read()
        self.nl = '\r\n' if '\r\n' in text else '\n'
        self.lines = text.split(self.nl)
        self.number = number

    def find(self, prefix):
        return [i for i, l in enumerate(self.lines) if l.startswith(prefix)]

    def fields(self, prefix, **changes):
        """Set fields by index (f11='state') on the one line that starts like this."""
        at = self.find(prefix)
        if len(at) != 1:
            missing.append(f'{self.number}: {len(at)} lines start with {prefix}')
            return
        f = self.lines[at[0]].split('|')
        for k, v in changes.items():
            k = int(k[1:])
            f += [''] * (k + 1 - len(f))
            f[k] = str(v)
        self.lines[at[0]] = '|'.join(f)

    def drop(self, prefix):
        self.lines = [l for l in self.lines if not l.startswith(prefix)]

    def block(self, name, records):
        begin, end = f'# {name} begin', f'# {name} end'
        if begin in self.lines:
            del self.lines[self.lines.index(begin):self.lines.index(end) + 1]
        at = next(i for i, l in enumerate(self.lines) if l.startswith('--- CUSTOM_CAMPAIGN_DATA_END'))
        self.lines[at:at] = [begin] + records + [end]

    def save(self):
        open(self.path, 'w', encoding='utf8', newline='').write(self.nl.join(self.lines))


# The line that tells you where to go was too long for the place it is shown, and what fell off the end was the place.
OBJECTIVE = 'OBJECTIVE_TEXT|0|eng_obj_vent|DOOR JAMMED. FOLLOW THE MOVING AIR.'
JAM = 'eng_blast_jam'
HUNTER = 'tint=0.62,0.3,0.2|eyeshine=FF3A12'   # its paint and its eye, here and under the door


def hall():
    m = Map(189)
    m.fields('ZONE|0|0|0|24|24|', f6='GENERATOR HALL')
    # The door tries when somebody is there to see it. If nobody comes, it gives up waiting.
    m.drop('SCRIPT_ACTION|0|blast_lift|LATER|eng_blast_lift')
    # D4 said something was coming nineteen seconds after the power, whatever the door was doing. He says it now while it is there.
    for old in ('eng_d4_warn', 'eng_d4_doom'):
        m.drop(f'SCRIPT_ACTION|0|d4_doom|LATER|{old}')
    at = m.find('ANIM_SPAWN|0|blast_hands|')[0]
    if 'tint=' not in m.lines[at]:
        m.lines[at] = m.lines[at].replace('|editorlabel=', f'|{HUNTER}|editorlabel=')
    m.block('CLOSE', [
        'SCRIPT_ACTION|0|blast_jam|LATER|eng_d4_warn|1|7.5',   # after the face has gone: his best line was talking over it
        'SCRIPT_REQUIRE|0|d4_warning|eng_d4_drive|=|1',
        'SCRIPT_ACTION|0|blast_lift|LATER|eng_blast_ready|1|15.5',
        'SCRIPT_ACTION|0|blast_lift|LATER|eng_blast_lift|1|240',
        'SCRIPT_EVENT|0|blast_watched|8|0.5|16|5|-15.5|-11||1|0|editorlabel=Somebody is looking at the door',
        'SCRIPT_REQUIRE|0|blast_watched|eng_blast_ready|=|1',
        'SCRIPT_REQUIRE|0|blast_watched|eng_blast_lift|=|0',
        'SCRIPT_ACTION|0|blast_watched|LATER|eng_blast_lift|1|0.6',
        # The light on the far side comes up as the face goes. It used to sit exactly where the face was and win.
        'SCRIPT_ACTION|0|blast_told|STATE|eng_door_lamp|1',
    ])
    # Five lamps the same is a car park. The one over the machine stays.
    for lamp in ('6|6', '18|18'):
        m.fields(f'LIGHT|0|{lamp}|-11.8|', f7=.25)
    for lamp in ('18|6', '6|18'):
        m.fields(f'LIGHT|0|{lamp}|-11.8|', f7=.6)
    # He used to be written off thirty-eight seconds after you had left the room. How he ends is d4_end.py's.
    m.drop('SCRIPT_EVENT|0|d4_wrecked_beat|')
    for kind in ('REQUIRE', 'TRIGGER', 'ACTION'):
        m.drop(f'SCRIPT_{kind}|0|d4_wrecked_beat|')
    return m


def trunk():
    m = Map(203)
    m.fields('ZONE|0|0|0|24|24|', f6='VENT TRUNK')
    # When the door jams the room goes dark, except for the hole in the wall.
    for lamp in ('9|8.5', '14|8.5', '13|13', '5.65|1.03', '14.05|1.03', '22.45|1.03', '19|8'):
        m.fields(f'LIGHT|0|{lamp}|', f11=JAM, f12=0)
    m.block('CLOSE', [
        # Cold, low and inside the mouth, so the grille that hangs off one hinge throws its bars across the floor.
        f'LIGHT|0|11.25|0.45|-13.7|2|0|1|11|6800|0|{JAM}|1|0||||0.08|casts=1',
    ])
    return m


def duct():
    m = Map(204)
    m.fields('ZONE|0|0|0|24|24|', f6='AIR HANDLING')
    # Sheet metal under a warm lamp is plywood. Cold now, all the way: the only warm light in here is the thing's own.
    for lamp, kelvin, strength in (('11.65|20.6', 5200, .6), ('19.05|16.9', 5600, .42), ('9.95|10.9', 5600, .5),
                                   ('13.1|13.6', 5200, .46), ('6.1|17.5', 5600, .52), ('3.45|8.9', 5200, .5)):
        m.fields(f'LIGHT|0|{lamp}|', f7=strength, f9=kelvin)
    m.fields('LIGHT|0|11.25|23|-13.75|', f9=1850)
    # Fourteen years in the dark, and none of them near a tin of company yellow. It is the same model as D4 and it must never be
    # taken for him, not for one frame.
    at = m.find('CREATURE|0|9|2.1|2.1|')[0]
    if 'eyeshine=' not in m.lines[at]:
        m.lines[at] = re.sub(r'\|tint=[^|]*', '', m.lines[at]).replace('|name=vent_hunter', '|name=vent_hunter|' + HUNTER)
    # The hung suits. Somebody has to be able to see that they are only suits.
    # They hung a storey above the louvre, so from inside, where the player is, they were nothing at all. Down to its height,
    # one of them near enough to touch, and the lamp low behind them.
    i = (m.find('LIGHT|0|7.6|11.9|') or m.find('LIGHT|0|7.4|11.2|'))[0]
    f = m.lines[i].split('|')
    f[2:8] = ['7.6', '11.9', '-15.5', '2', '0', '2.4']   # straight through the louvre. From the side its light never got in.
    m.lines[i] = '|'.join(f)
    moved = {(6.1, 12.9): (5.45, 12.2), (8.3, 12.6): (5.55, 13.35)}
    # The blade comes out of the wall, not out of the player's own forehead.
    m.fields('ANIM_SPAWN|0|vent_stab|', f5=15.7)
    # It dies where it dies. It used to do it four metres in front of you, wherever you happened to be looking.
    m.drop('SCRIPT_ACTION|0|vent_done|NOISE|')
    m.block('CLOSE', [
        'SCRIPT_ACTION|0|vent_done|RAW|7||0|0|0|16.45|10.35|-16.35|1|109|',
        'SCRIPT_ACTION|0|vent_done|RAW|7||0|0|0|16.45|10.35|-16.35|1|107|',
    ])
    for i in m.find('ANIM_SPAWN|0|vent_scrap_'):
        if 'tint=' not in m.lines[i]:
            m.lines[i] += '|' + HUNTER.split('|')[0]
    for x, y, top, facing in ((6.1, 12.9, -15.6, 3.1), (7.3, 13.4, -15.3, 1.3), (8.3, 12.6, -15.5, 2), (6.5, 10.1, -15.5, 1.5), (8, 10.6, -15.2, 1.9)):
        nx, ny = moved.get((x, y), (x, y))
        old = [i for i in m.find('HUNG_SUIT|0|') if m.lines[i].split('|')[2:4] in ([str(x), str(y)], [str(nx), str(ny)])][0]
        m.lines[old] = f'HUNG_SUIT|0|{nx}|{ny}|{top}|{facing}'
        old = [i for i in m.find('CHAIN|0|') if m.lines[i].split('|')[2:4] in ([str(x), str(y)], [str(nx), str(ny)])][0]
        m.lines[old] = f'CHAIN|0|{nx}|{ny}|-11.2|{round(-11.2 - top - .05, 2)}|0.014'
    return m


def tunnel():
    m = Map(202)
    m.fields('ZONE|0|0|0|24|24|', f6='OLD TUNNEL')
    # The boards come forward and the tunnel goes on behind them, rails and all. There has to be a behind.
    m.fields('FIXTURE|0|244|12|', f4=6.15)
    m.drop('FIXTURE|0|246|')
    m.drop('LIGHT|0|11|2.5|')
    m.drop('LIGHT|0|12.45|1|')
    # Where the tunnel stops being ours it is bare rock with a lifetime of lamp smoke on it, and it keeps the light.
    for i in m.find('STRUCT|0|'):
        f = m.lines[i].split('|')
        if float(f[5]) <= 2 and float(f[3]) < 1 and f[9] == '3':
            f[9] = '200'
            m.lines[i] = '|'.join(f)
    # It used to stay lit through the blackout, round the corner, like a man holding the door at a power cut.
    m.fields('LIGHT|0|4.6|10.6|', f11='eng_end_dark_2', f12=0)
    # Knock, knock. Wait. Knock. Then the lamps, and not on a metronome either. Then nothing at all for three seconds.
    knocks, lamps, lit = (500, 1700, 4600), (7000, 7900, 9900), 13200
    m.fields('TIMED_SEQUENCE|0|eng_end_beat|', f4=10.2, f5=6.6, f6=13.8, f7=8.6, f10=lit + 600, f11=lit)
    m.drop('SEQUENCE_CUE|0|eng_end_beat|')
    for n, at in enumerate(lamps, 1):
        m.fields(f'SCRIPT_REQUIRE|0|eng_end_lamp_{n}|', f5=at)
    m.drop('SCRIPT_ACTION|0|eng_end_card|MESSAGE')
    m.block('CLOSE', [
        *(f'SEQUENCE_CUE|0|eng_end_beat|{at}|75|12|5.6|{v}|0.72||-13.5' for at, v in zip(knocks, (.95, .95, 1))),
        *(f'SEQUENCE_CUE|0|eng_end_beat|{at}|107|12|{y}|{v}|0.75||-12.5' for at, y, v in zip(lamps, (20, 14, 8), (.35, .45, .6))),
        'MATERIAL|0|200|Smoked rock|3|13|12|12|1|0.35|1|0|0|0|1|1',
        'STRUCT|0|10.25|0.9|13.75|1.12|-15|-11.9|0|200',
        'FIXTURE|0|260|12|2|0|1.8|2.2|0.13|0|0',
        # A lamp on a crate, a few metres in. Small. It lights the boards and the rails and gives the rest up.
        'FIXTURE|0|540|11.72|4.4|0|0.72|0.5|0.36|0.2|0',
        'LIGHT|0|11.72|4.4|-14.74|0|0|0.9|1.1|2300|0|eng_chapter_end|1|0||||0.12|246|0.206|0.201|0.362',
        'LIGHT|0|11.72|4.4|-14.4|2|0|0.85|8|2200|0|eng_chapter_end|1|0||||0.12|casts=1',
        # The card, when you have had the light to yourself for a while. It used to describe the picture.
        'SCRIPT_ACTION|0|eng_end_card|LATER|eng_end_said|1|3.5',
        'SCRIPT_EVENT|0|eng_end_words|0|0|24|24|-100|100|eng_end_said|1|0',
        'SCRIPT_ACTION|0|eng_end_words|MESSAGE|END OF CHAPTER 2|9',
        # You have come out on the far side of the door that would not open. What stood here left through the wall it bent.
        # It went along beside the rails, on the bare floor, and out where you came in.
        'WEAR|0|2|12.1|23.6|10.9|19.6|0.9|1',
        'WEAR|0|2|10.9|19.6|10.8|12.6|0.8|1',
        'WEAR|0|4|12.6|23.4|11.2|19.4|0.5|0.9',
        'WEAR|0|4|10.7|19.4|10.6|13|0.4|0.9',
        'LIGHT|0|10.03|23|-13|1|0|0.45|6|1800|0|eng_door_lamp|1|0|1.5|0.8|||555|0.36|0.12|0.18|1|0.13|0.06',
        'SCRIPT_ACTION|0|eng_end_lamp_1|STATE|eng_door_lamp|0',
    ])
    return m


if __name__ == '__main__':
    done = [hall(), trunk(), duct(), tunnel()]
    for m in done:
        for i in m.find('OBJECTIVE_TEXT|0|eng_obj_vent|'):
            m.lines[i] = OBJECTIVE
    if missing:
        sys.exit('nothing written:\n' + '\n'.join(missing))
    for m in done:
        m.save()
    print('189, 202, 203 and 204 written')
