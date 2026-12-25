"""Chapter 1 gets the info lines Chapter 2 has: what she has just walked into, once, and it stays on the pause page until it
is dealt with. What is in the way, never what to do about it.

Run from the repository's root: python tools/campaign/chapter1_info.py   (safe to run again)
"""
import sys
sys.path.insert(0, 'tools/campaign')
from chapter2_close import Map  # noqa: E402

# key: text, (map, x1, y1, x2, y2 where it is noticed), (map, state that settles it)
LINES = {
    'c1_obj_lift': ('The main lifts are dead. Something smaller still has power.', (11, 1, 1, 23, 23), (12, 'freight_release')),
    'c1_obj_grid': ('The whole level is dark. The way on has no power.', (35, 8.5, 17, 15.5, 23.5), (40, 'pwr_feeder9')),
    'c1_obj_damper': ('A fire damper is down across the vent works.', (44, 13, 18, 19, 23.5), (42, 'mh_vent_supply')),
    'c1_obj_water': ('The water is live. It hums.', (47, 1, 1, 23, 23), (49, 'water_isolated')),
    'c1_obj_shutter': ('Operations is behind a shutter with a broken drive.', (55, 8.5, 18, 15.5, 23.5), (55, 'maint_shutter_pin')),
    'c1_obj_yard': ('They have locked the yard down. Somebody in there works the gate.', (58, 8.5, 18, 15.5, 23.5), (59, 'perim_gate')),
    'c1_obj_delta': ('Delta opens for the security chief and nobody else.', (60, 8.5, 18, 15.5, 23.5), (61, 'delta_override')),
    'c1_obj_air': ('The lock will not open against the pressure. The labs have no air.', (63, 7, 10, 14, 21), (63, 'ere_util_supply')),
}

rooms = {}
for key, (text, (seen, x1, y1, x2, y2), (settled, state)) in LINES.items():
    for room in {seen, settled}:
        rooms.setdefault(room, []).append(f'OBJECTIVE_TEXT|0|{key}|{text}')
    rooms[seen] += [f'SCRIPT_EVENT|0|{key}_seen|{x1}|{y1}|{x2}|{y2}|-100|100||1|0', f'SCRIPT_REQUIRE|0|{key}_seen|{state}|=|0',
                    f'SCRIPT_ACTION|0|{key}_seen|OBJECTIVE|{key}|1']
    rooms[settled] += [f'SCRIPT_EVENT|0|{key}_settled|0|0|24|24|-100|100|{state}|1|0', f'SCRIPT_TRIGGER|0|{key}_settled|map|all|0',
                       f'SCRIPT_ACTION|0|{key}_settled|OBJECTIVE|{key}|2']
for number, records in sorted(rooms.items()):
    m = Map(number)
    m.block('INFO_LINES', records)
    m.save()
print('written:', *sorted(rooms))
