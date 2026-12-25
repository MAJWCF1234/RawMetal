"""The first four rooms of Chapter 2 after the same three people read them (2026-12-25): 68, 69, 70 and 71.

What they said, in short: too much paper, nobody told the player what they wanted until the third room, the man the whole
chapter is about could be interrupted by his own doorman, and nothing in Processing could hurt you.

Run once from the repository's root: python tools/campaign/chapter2_open.py
Safe to run again. It says what it could not find.
"""
from chapter2_close import Map, missing

# A map that closes a goal another map gave needs its words too: the reader checks every file by itself.
THROUGH = 'THEY SHOOT ANYONE WITHOUT A BAND. GET THROUGH TO THE LABS.'
RACE = 'HE IS LOOKING FOR YOU. GET TO LAB 4 BEFORE HE DOES.'


def goal(m, name, words, event, when, value=1, done=None):
    """An objective that comes with a state, and goes with another."""
    out = [f'OBJECTIVE_TEXT|0|{name}|{words}',
           f'SCRIPT_EVENT|0|{event}|0|0|24|24|-100|100|{when}|{value}|0',
           f'SCRIPT_TRIGGER|0|{event}|map|all|0',
           f'SCRIPT_ACTION|0|{event}|OBJECTIVE|{name}|1']
    if done:
        out += [f'SCRIPT_EVENT|0|{event}_done|0|0|24|24|-100|100|{done}|1|0',
                f'SCRIPT_TRIGGER|0|{event}_done|map|all|0',
                f'SCRIPT_ACTION|0|{event}_done|OBJECTIVE|{name}|2']
    return out


def intake():
    m = Map('068')
    # Five of ten papers said who had come and what he took. The visitor log says it best, so it says it.
    m.drop('TERMINAL|0|14.2|5.7099996|0.75|0|LANE CLOSED')
    m.fields('TERMINAL|0|8.15|4.08', f8='03:30 ASKED UPSTAIRS WHEN WE CAN LET THEM OUT. NOBODY ANSWERED.')
    # The radio has just said what happens to anybody without a band. Of course they come here for one.
    m.fields('TERMINAL|0|21.99|3|', f7='BANDS: 120 IN STOCK. ISSUED SINCE 01:58: 0.', f8='DRAWER LOCKED. KEY SIGNED OUT 03:41. NOT RETURNED.')
    m.fields('LIGHT|0|22.5|9.8|-10.2', f7=1.6)
    m.block('OPEN', goal(m, 'rf_obj_through', THROUGH, 'rf_intake_goal',
                         'rf_intake_sweep'))
    m.save()


def processing():
    m = Map('069')
    # West is lit, east waits its turn.
    m.fields('LIGHT|0|17.6|11.5', f7=0.35)
    m.fields('LIGHT|0|21|11.5', f7=0.3)
    m.fields('LIGHT|0|10|22.6', f7=0.5)
    m.fields('LIGHT|0|14|22.6', f7=0.5)
    # He crawled in here with a hole in his leg. The floor remembers, and there is one warm lamp over him.
    m.fields('LIGHT|0|3|6.3', f7=0.5)
    out = ['LIGHT|0|1|6.9|-9.85|1|0|1.1|5.5|2100|0.05']
    for x, y, w, d in ((12.2, 8.7, .55, .7), (11.5, 8.0, .9, .5), (10.55, 7.35, .5, .42), (9.75, 6.75, .8, .55), (8.5, 6.05, .45, .4),
                       (7.35, 6.65, .95, .5), (5.9, 6.8, .4, .36), (4.75, 6.85, .85, .42), (3.3, 6.85, .7, .6)):
        out.append(f'STRUCT|0|{x - w / 2:.3f}|{y - d / 2:.3f}|{x + w / 2:.3f}|{y + d / 2:.3f}|-11.996|-11.99|0|16')
    # One man on the door to the laboratories. Not of the private's squad: the ones who would finish him.
    out += ['ACTOR|0|rf_proc_clock|4|1.6|0|0|1',
            'ACTOR_AI|0|1|3||1.2|2|6',
            'ACTOR_FACTION|0|1|4|rf_proc_gate',
            'ACTOR_GUARD|0|1|13|0.6|700|7000|',
            'ACTOR_WEAPON|0|1|1|650|1000|9|18',
            'ACTOR_ROLE|0|1|1',
            'ACTOR_PATROL|0|1|12|20.6|-12|6000|3.1415927',
            'ACTOR_PATROL|0|1|12|15.6|-12|4000|0',
            'ACTOR_PATROL|0|1|17.6|16.4|-12|6000|1.5707964',
            'ACTOR_PATROL|0|1|7.6|16.2|-12|6000|-1.5707964',
            'ACTOR_HEALTH|0|1|90|rf_proc_gate_damage|rf_proc_gate_dead',
            'ACTOR_KEY|0|1|0|12|20.6|-12|3.1415927|0|0|-1',
            'ACTOR_KEY|0|1|60000|12|20.6|-12|3.1415927|0|1|-1']
    out += ['OBJECTIVE_TEXT|0|rf_obj_locked|THE LABORATORIES ARE LOCKED. CLEARANCE COMES FROM ADMINISTRATION, WEST.',
            'OBJECTIVE_TEXT|0|rf_obj_through|' + THROUGH,
            'SCRIPT_EVENT|0|rf_proc_locked|9.6|18.5|14.4|23.5|-100|100||1|0',
            'SCRIPT_REQUIRE|0|rf_proc_locked|proc_clearance|=|0',
            'SCRIPT_ACTION|0|rf_proc_locked|OBJECTIVE|rf_obj_locked|1',
            'SCRIPT_EVENT|0|rf_proc_unlocked|0|0|24|24|-100|100|proc_clearance|1|0',
            'SCRIPT_TRIGGER|0|rf_proc_unlocked|map|all|0',
            'SCRIPT_ACTION|0|rf_proc_unlocked|OBJECTIVE|rf_obj_locked|2',
            'SCRIPT_ACTION|0|rf_proc_unlocked|OBJECTIVE|rf_obj_through|2']
    m.block('OPEN', out)
    m.save()


def administration():
    m = Map('070')
    # While he is in there the doorman looks at him, like everybody else does. They notice you once he has gone, or once you
    # give them a reason: come up to the door, or hurt somebody.
    m.fields('ACTOR_AI|0|0|', f4='rf_admin_awake')
    m.fields('ACTOR_AI|0|1|', f4='rf_admin_awake')
    m.fields('ACTOR_KEY|0|0|0|', f7=-0.81)
    m.fields('ACTOR_KEY|0|0|60000|', f7=-0.81)
    out = []
    for name, box, gate in (('gone', '0|0|24|24', 'rf_admin_gone|1'), ('near', '9|7.4|15.6|15', '|1')):
        out += [f'SCRIPT_EVENT|0|rf_admin_wake_{name}|{box}|-100|100|{gate}|0', f'SCRIPT_ACTION|0|rf_admin_wake_{name}|STATE|rf_admin_awake|1']
    for who in ('door', 'walk'):
        out += [f'SCRIPT_EVENT|0|rf_admin_wake_{who}|0|0|24|24|-100|100||1|0',
                f'SCRIPT_REQUIRE|0|rf_admin_wake_{who}|rf_admin_{who}_damage|>=|1',
                f'SCRIPT_ACTION|0|rf_admin_wake_{who}|STATE|rf_admin_awake|1']
    # The man the chapter is about was a grey smudge behind bars, twelve metres off, with his back to us. Now he works at the end of
    # the desk under the lamp, comes up to the clear glass with the card in his hand, and goes out the back way.
    m.drop('ACTOR_KEY|0|2|')
    for cue in m.find('SEQUENCE_CUE|0|rf_admin_scene|'):
        m.lines[cue] = m.lines[cue].replace('|26|7.6|11.9|', '|26|10|12.1|').replace('|26|9.15|14.6|', '|26|11.05|14.3|')
    # Every other bar of the grille: enough to say no, few enough to see him through.
    bars = sorted((float(m.lines[i].split('|')[3]), m.lines[i]) for i in m.find('STRUCT|0|11.89|'))
    if len(bars) > 12:
        for _, line in bars[1::2]:
            m.lines.remove(line)
    for at, power, kelvin in (('7.6|12|', 1.1, 6200), ('7.6|16.8|', 1.0, 6200), ('9.3|12.1|', 1.6, 4300), ('10|13.2|', 3.2, 4300), ('10.7|14.6|', 3.0, 4300)):
        m.fields(f'LIGHT|0|{at}', f7=power, f9=kelvin)
    # He took the card. What is left in the drawer is the copy under it.
    m.fields('TERMINAL|0|3.15|10.5', f6='PERSONNEL CARD INDEX / CARBON COPY', f9='rf_card_copy_read', f12='0')
    out += ['FIXTURE|0|191|10.2|13.35|0.78|0.18|0.398|0.521|-0.4|0', 'LIGHT|0|10.1|13.05|-10.75|2|0|0.9|3|2700|0.1']
    walk, phase, last = 0.55, 0.0, None
    for ms, x, y, yaw, clip, step in ((0, 10, 12.1, 0, 7, 0), (8800, 10, 12.1, 0, 7, 4.9), (9000, 10, 12.1, 0.9, 8, 0), (10500, 10, 12.1, 0.9, 8, 1),
                                      (12200, 10, 12.1, 0.9, 8, 1), (12400, 10, 12.1, 0.87, 1, None), (13200, 11, 13, 0.87, 1, None),
                                      (14000, 11.05, 14.3, 0.04, 1, None), (14200, 11.05, 14.3, 1.5708, 7, 0), (17600, 11.05, 14.3, 1.5708, 7, 2.9),
                                      (17800, 11.05, 14.3, 3.1416, 1, None), (18900, 11, 12.1, 3.1416, 1, None), (19900, 9, 12, -1.5708, 1, None),
                                      (21200, 9.15, 14.6, 0.06, 1, None), (22600, 7.5, 17, -0.6, 1, None), (23500, 6.8, 18.6, -0.41, 1, None),
                                      (25000, 6.8, 21.7, 0, 1, None), (25300, 6.8, 21.7, 0, 0, 0), (30000, 6.8, 21.7, 0, 0, 1)):
        if step is None:
            phase = phase + walk * ((x - last[0]) ** 2 + (y - last[1]) ** 2) ** .5 if last else 0
            last, step = (x, y), round(phase, 3)
        else:
            phase, last = 0.0, None
        out.append(f'ACTOR_KEY|0|2|{ms}|{x}|{y}|-12|{yaw}|{clip}|{step}|-1')
    out += goal(m, 'rf_obj_race', RACE, 'rf_admin_race', 'rf_card_copy_read')
    m.block('OPEN', out)
    m.save()


def screening():
    m = Map('071')
    m.fields('LIGHT|0|20|3.4|-10.65', f7=0.75)
    # Four papers named her. The board and the burnt sheet are the two worth finding; this one now only has the times.
    m.fields('TERMINAL|0|3.2|14.62', f7='02:41 CUBICLE 2. 02:44 CUBICLE 2: RECOUNT.')
    # He had nineteen seconds to be talked to before he was ordered to stop listening.
    m.fields('TIMED_SEQUENCE|0|md_screen_radio|', f10=32000, f11=30000)
    out = goal(m, 'medf_obj_wardc', 'LAB 4 IS IN WARD C. ITS DOOR TAKES AN OVERRIDE FROM THE LABORATORIES.', 'medf_wardc_goal',
               'medf_board_knocked', done='med_override')
    out += ['OBJECTIVE_TEXT|0|rf_obj_race|' + RACE, 'SCRIPT_ACTION|0|medf_wardc_goal|OBJECTIVE|rf_obj_race|2']
    # Thirty-one were held. "We've already been through the booths."
    for i, (kind, x, y, yaw) in enumerate(((12, 8.75, 8.7, 0.7), (13, 13.25, 9.2, 2.6)), 5):
        out += [f'ACTOR|0|md_screen_clock|{kind}|1.7|0|0|{i}',
                f'ACTOR_KEY|0|{i}|0|{x}|{y}|-12|{yaw}|4|1|-1', f'ACTOR_KEY|0|{i}|1000|{x}|{y}|-12|{yaw}|4|1|-1',
                f'STRUCT|0|{x - .45:.2f}|{y - .4:.2f}|{x + .4:.2f}|{y + .35:.2f}|-11.996|-11.99|0|16']
    m.block('OPEN', out)
    m.save()


if __name__ == '__main__':
    intake()
    processing()
    administration()
    screening()
    print('68, 69, 70 and 71 written' if not missing else '\n'.join(missing))
