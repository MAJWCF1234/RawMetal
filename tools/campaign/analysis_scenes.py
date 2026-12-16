"""The Pointers in the Analysis Laboratories (docs/Design/lab4-field-measurement-plan-20261104.md):

  84  R-46 is down on Dunne in the pan. His tape plays, and what he describes happens on the other side of the glass
  83  R-47 stands over Hale in Lab 4, beside the last light anyone left burning. The lamp on the desk can fetch it away

  python tools/campaign/analysis_scenes.py        write them (safe to run twice, like engineering_scenes.py)

The creature does the acting. All these records do is switch lamps on and off at the right second and hope.
"""
import re
from engineering_scenes import put

POINTER = 10


def lures(text, states):
    """Every lamp on one of these states is one the creature goes to (LIGHT lure=1). Not their pools on the floor, nor the
    bench and the array that blink along with the rig: {state: period}."""
    out = []
    for line in text.split('\n'):
        line = line.replace('|lure=1', '')
        f = line.split('|')
        if f[0] == 'LIGHT' and len(f) > 14 and states.get(f[11]) == f[14] and float(f[4]) > -11.5:
            line += '|lure=1'
        out.append(line)
    return '\n'.join(out)


def speak(text, timer, length, finish, lines):
    """Voices for a sequence that only had captions, and times the takes fit in: {caption starts with: (ms, voice, gain)}."""
    out = []
    for line in text.split('\n'):
        f = line.split('|')
        if f[0] == 'TIMED_SEQUENCE' and f[2] == timer:
            f[8 + 2], f[9 + 2] = str(length), str(finish)
        if f[0] == 'SEQUENCE_CUE' and f[2] == timer and len(f) > 9 and f[9]:
            for start, (ms, voice, gain) in lines.items():
                if f[9].split(': ', 1)[-1].startswith(start) or f[9].startswith(start):
                    f[3] = str(ms)
                    if voice:
                        f[4], f[7] = '26', gain
                        f = f[:11] + [voice]
                    break
            else:
                raise SystemExit('no take for: ' + f[9])
        out.append('|'.join(f))
    return '\n'.join(out)


def moved(text, timer, sound, was, now):
    """One wordless cue of a sequence to another second (or already there)."""
    a = 'SEQUENCE_CUE|0|%s|%d|%d|' % (timer, was, sound)
    b = 'SEQUENCE_CUE|0|%s|%d|%d|' % (timer, now, sound)
    assert a in text or b in text, a
    return text.replace(a, b, 1) if b not in text else text


def tape(text):
    text = speak(text, 'anl_fm_tape', 37500, 18800, {
        'TAPE 46-11. 02:02': (400, '', ''), 'West lamps': (5800, 'anl_tape_1', '0.9'), "It's up": (8600, 'anl_tape_2', '0.9'),
        'Lamps off': (13200, 'anl_tape_3', '0.9'), 'Hand lamp on': (18200, 'anl_tape_4', '0.9'), 'Off. Off': (21400, 'anl_tape_5', '0.9'),
        'It came to the glass': (24600, 'anl_tape_6', '0.9'), 'Note for Lab 4': (29400, 'anl_tape_7', '0.9'), 'TAPE 46-11: END': (36400, '', '')})
    text = moved(text, 'anl_fm_tape', 110, 21700, 23800)
    if 'SEQUENCE_CUE|0|anl_fm_tape|30300|96|' not in text:   # ten more seconds of hiss under the last two lines
        text = re.sub(r'^(SEQUENCE_CUE\|0\|anl_fm_tape\|)20300(\|96\|.*)$', r'\g<0>\n\g<1>30300\g<2>', text, count=1, flags=re.M)
    return lures(text, {'anl_fm_west': '4', 'anl_fm_desk': '0.16'})


def pan():
    return ['CREATURE|0|%d|4.5|20.2|-11.38|||anl_fm_wake|editorlabel=R-46' % POINTER,
            # The tape. Lamps at six seconds, off at thirteen; his hand lamp for three, whatever he says (the tape's own finish lights it).
            'SCRIPT_EVENT|0|anl_fm_tape_runs|0|0|24|24|-100|100||1|0|editorlabel=The tape happens again',
            'SCRIPT_REQUIRE|0|anl_fm_tape_runs|anl_fm_tape|>|0',
            'SCRIPT_TRIGGER|0|anl_fm_tape_runs|map|all|0',
            'SCRIPT_ACTION|0|anl_fm_tape_runs|LATER|anl_fm_wake|1|5.6|editortarget=R-46',
            'SCRIPT_ACTION|0|anl_fm_tape_runs|LATER|anl_fm_west|1|6|editortarget=West walk lamps',
            'SCRIPT_ACTION|0|anl_fm_tape_runs|LATER|anl_fm_west|0|13|editortarget=West walk lamps',
            'SCRIPT_ACTION|0|anl_fm_tape_runs|LATER|anl_fm_desk|0|21.7|editortarget=Hand lamp',
            # Or you just walked in on it.
            'SCRIPT_EVENT|0|anl_fm_walked_in|1|9.2|17.6|22.9|-100|100||1|0|editorlabel=Into the pan',
            'SCRIPT_ACTION|0|anl_fm_walked_in|STATE|anl_fm_wake|1|editortarget=R-46']


def lab4():
    return ['CREATURE|0|%d|18.4|12.4|-12|||editorlabel=R-47' % POINTER,
            # Her desk lamp gutters for as long as it takes to fetch the dog over to the desk. You are standing at the desk.
            'SCRIPT_EVENT|0|anl_l4_gutter_dies|0|0|24|24|-100|100||1|0|editorlabel=Desk lamp gutters out',
            'SCRIPT_REQUIRE|0|anl_l4_gutter_dies|anl_l4_gutter|=|1',
            'SCRIPT_TRIGGER|0|anl_l4_gutter_dies|map|all|0',
            'SCRIPT_ACTION|0|anl_l4_gutter_dies|LATER|anl_l4_gutter|0|2.4|editortarget=Desk lamp']


def lab4_lines(text):
    # With nothing in the room the radio had to be vague. There is something in the room.
    text = text.replace("RADIO: Hale's on the floor in Lab 4 by the service door. Nobody's going in after it.",
                        "RADIO: Hale's on the floor in Lab 4, by the service door. So's what put him there. It's standing over him, sir.")
    text = speak(text, 'anl_diag_radio', 25500, 24600, {
        'Diagnostics detail': (800, 'anl_diag_1', '0.8'), 'Her drives': (3500, 'anl_diag_2', '0.8'), "And the orderly's": (8500, 'anl_diag_3', '0.8'),
        "Hale's on the floor": (11100, 'anl_diag_4', '0.8'), 'Then the disk': (19200, 'anl_diag_5', '0.8'), '...Copy': (22400, 'anl_diag_6', '0.8')})
    text = moved(text, 'anl_diag_radio', 97, 11000, 10800)
    text = speak(text, 'anl_l4_door_radio', 20500, 19600, {
        'Lab 4 service door': (1300, 'anl_l4_door_1', '0.8'), 'Detail four': (6700, 'anl_l4_door_2', '0.8'), 'Diagnostics detail': (13900, 'anl_l4_door_3', '0.8')})
    text = moved(text, 'anl_l4_door_radio', 78, 13600, 19000)
    return lures(text, {'anl_l4_rig': '4.8', 'anl_l4_gutter': '0.16'})


if __name__ == '__main__':
    put(84, pan(), tape)
    put(83, lab4(), lab4_lines)
