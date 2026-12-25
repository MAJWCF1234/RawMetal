"""What the rooms do instead of telling you (MJ: no signs that give the answer; light, sound and events, and keep it hard).

Run from the repository's root, before no_meta_signs.py: python tools/campaign/clues.py
Safe to run again.
"""
import sys
sys.path.insert(0, 'tools/campaign')
from chapter2_close import Map  # noqa: E402


def amb(sound, x, y, z, gain, radius, state='', value=1, every=0, spread=8):
    return f'AMBIENT|0|{sound}|{x}|{y}|{z}|{gain}|{radius}|{1 if every else 0}|{every or 8}|{spread}' + (f'|{state}|{value}' if state else '')


def lamp(x, y, z, power, reach, kelvin, state, value=1, flicker=.0, casts=''):
    return f'LIGHT|0|{x}|{y}|{z}|2|0|{power}|{reach}|{kelvin}|0|{state}|{value}|0||||{flicker}' + casts


ROOMS = {
    # The gate reader speaks when you walk up to it. It is the only polite thing on the floor.
    69: ['SCRIPT_ACTION|0|rf_proc_locked|NOISE|pa_access_denied|0.9|ahead|0', 'SCRIPT_ACTION|0|rf_proc_unlocked|NOISE|pa_access_granted|0.9|ahead|0'],
    # Two boards with nothing on them hiss in the dark, and each has its own small blue spit. You go to the noise. So does he.
    72: [amb('static_electrical', 10.55, 1.3, -10.5, .6, 13, 'md_triage_dark'), amb('static_electrical', 19.05, 15.9, -10.4, .6, 13, 'md_triage_dark'),
         lamp(10.55, 1.25, -10.4, .7, 2.6, 9000, 'md_triage_dark', flicker=.9), lamp(19.05, 15.95, -10.4, .7, 2.6, 9000, 'md_triage_dark', flicker=.9)],
    # The isolator's conduit, orange, up its wall, over the room and down to the pump set. Nobody has to say which feeds which.
    103: ['PIPE|0|22.9|7.15|22.9|7.15|-13.4|0.035|-10.45|5', 'PIPE|0|22.9|7.15|1.2|7.15|-10.45|0.035|-10.45|5', 'PIPE|0|1.2|7.15|1.2|18.55|-10.45|0.035|-10.45|5',
          'PIPE|0|1.2|18.55|1.2|18.55|-13.4|0.035|-10.45|5'],
    # Breaker 3 has a hole in it that spits. What came out of it dripped all the way to the stair.
    187: [amb('static_electrical', 1.9, 9, -6.7, .6, 9, 'eng_breaker_part', 0), lamp(2.35, 9, -6.6, .8, 2.8, 9000, 'eng_breaker_part', 0, .9)]
         + [f'DECAL|0|{5 if i else 0}|3|0|{x}|{y}|-8|{s}|{t}' for i, (x, y, s, t) in enumerate(((2.75, 9.05, .34, .4), (3.1, 9.5, .2, 1.9), (3.45, 10.0, .17, 3.3), (3.8, 10.45, .19, 5.1),
                                                                                                 (4.15, 10.9, .15, .8), (4.5, 11.35, .18, 2.6), (4.95, 11.8, .16, 4.2)))]
         + [amb('light_buzz', 1.9, y, -6.7, .5, 7, f'eng_substation_{n}') for n, y in ((1, 3), (2, 6), (3, 9))],
    # The crusher is still trying. Something in it is not having it.
    199: [amb('metal_bang', 12.6, 9, -20.2, .8, 26, 'eng_breaker_part', 0, every=6, spread=4), amb('metal_creak', 12.6, 9, -20.2, .6, 20, 'eng_breaker_part', 0, every=9, spread=6)],
    # Power gets here before you do: a lamp over the starting board, and the big thing ticking as it warms.
    189: [lamp(12, 16.4, -12.4, 1.5, 7, 3000, 'eng_substation_on', flicker=.12), amb('light_buzz', 12, 15.5, -13.2, .6, 12, 'eng_substation_on'),
          amb('metal_tapping', 12, 12, -13.4, .6, 14, 'eng_substation_on')],
}

if __name__ == '__main__':
    for number, records in ROOMS.items():
        m = Map(number)
        m.block('CLUES', records)
        # The tanks along the east wall stood on Starter 3's toes: you could see it over them and not get at it.
        if number == 189:
            m.lines = [l.replace('|53|21|16.4|', '|53|21|16.05|').replace('|53|21|20.5|', '|53|21|19.2|') for l in m.lines]
        m.save()
    print('written:', *ROOMS)
