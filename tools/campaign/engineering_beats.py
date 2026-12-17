"""Engineering story beats from docs/Design/chapter2-engineering-pacing-20261208.md ("Environment story beats"):
a clawed door in 182, Claire's flagged badge in 183, a bent restraint in 192 and an ore seam in 199.

  python tools/campaign/engineering_beats.py        add them (safe to run twice: a block is written once)

Each is a few ordinary records appended to its room's .rmc, between the two marker lines, so the Builder shows and edits them
like any others and nothing the team has placed is touched. Delete the block to take a beat out.
"""
import os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_starter_map as st

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAPS = os.path.join(ROOT, 'src', 'assets', 'campaigns', 'maps')
M = {n: (slot, w, d, h, fr) for slot, n, w, d, h, fr in st.models()}
BEGIN, END = '# ---- story beat (engineering_beats.py) ----', '# ---- end story beat ----'
PI, HALF = 3.1415927, 1.5707964


def fixture(name, x, y, z, scale=1.0, yaw=None, solid=0):
    slot, w, d, h, fr = M[name]
    return 'FIXTURE|0|%d|%g|%g|%g|%g|%g|%g|%.4f|%d' % (slot, x, y, z, w * scale, max(d * scale, .01), h * scale, fr if yaw is None else yaw, solid)


def prop(name, x, y, z, yaw, pitch, roll, scale=1.0, pinned=False):
    slot, w, d, h, fr = M[name]
    return 'CLUTTER|0|7|%g|%g|%g|%.4f|%d|%g|%g|%g|%.4f|%.4f|#0%s' % (x, y, z, yaw, slot, min(3, w * scale), min(3, d * scale), min(3, h * scale), pitch, roll, '|frozen=1' if pinned else '')


def note(x, y, z, title, line1, line2, yaw, kind=2):
    # TERMINAL|map|x|y|z|control|title|line1|line2|state|toggle|require|yaw|readable|taped
    return 'TERMINAL|0|%g|%g|%g|0|%s|%s|%s||0||%.4f|%d|1' % (x, y, z, title, line1, line2, yaw, kind)


def light(x, y, z, power, reach, kelvin, gel):
    return 'LIGHT|0|%g|%g|%g|2|0|%g|%g|%d|0|%s|%g|%g|%g' % (x, y, z, power, reach, kelvin, '|' * 10, *gel)


BEATS = {
    # 182: the lock-in door, on its inside face (the control room is on the walkway, 7 m above the room's base)
    '182 ENGINEERING - CONTROL ROOM.rmc': [
        fixture('decal_claws', 17.3, 23.3, 8.3, 2.1, PI),
        fixture('decal_claws', 18.7, 23.3, 8.0, 1.5, PI),
    ],
    # 183: her badge on the foreman's notice board, flagged
    '183 ENGINEERING - FOREMAN OFFICE.rmc': [
        # her badge on the foreman's desk, where he left it; the sticky on the board says why
        fixture('item_id_card', 19.75, 2.75, 0.892, 2.2, 3.9),
        note(22.86, 5.72, 1.95, 'CLAIRE / SECURITY BADGE', 'FLAGGED 03:12. NOT ON ANY ROSTER.', 'DO NOT ADMIT. DO NOT ISSUE A KEY.', HALF),
    ],
    # 192: a cage panel torn out of D4's cage and leaning where he stood
    '192 ENGINEERING - ROBOTICS HALL.rmc': [
        prop('mine_mesh_fence', 16.7, 8.5, -14.4, 0.0, -0.95, 0.0, 0.85),
    ],
    # 199: a seam of the dark ore in the east wall, glowing, with the assayer's tag
    '199 ENGINEERING - SCRAP CRUSHER.rmc': [
        fixture('res_rock_crag', 22.6, 5.0, 0.0, 1.0, PI + HALF),
        fixture('res_rock_crag', 22.6, 7.9, 0.0, 1.0, PI + HALF),
        fixture('res_rock_low', 22.3, 6.45, 0.0, 1.0, PI + HALF),
        fixture('res_crystal_l', 22.2, 6.4, 0.55, 1.0),
        fixture('res_crystal_m', 22.3, 5.4, 0.7, 0.9),
        fixture('res_crystal_m', 22.3, 7.4, 0.6, 0.8),
        fixture('res_crystal_wall', 22.75, 6.4, 1.9, 1.0, PI + HALF),
        fixture('res_crystal_s', 21.5, 5.6, 0.0, 0.9),
        fixture('res_crystal_s', 21.4, 7.3, 0.0, 0.7),
        light(21.3, 6.4, 1.4, 1.6, 6, 9000, (.25, .85, 1)),
        note(22.8, 8.9, 1.5, 'ASSAY TAG / FACE 4', 'NOT ON THE SURVEY. RESONANCE READS HIGH.', 'DO NOT FEED THE CRUSHER. -SHIFT LEAD', HALF),
    ],
}


def main():
    for name, records in BEATS.items():
        path = os.path.join(MAPS, name)
        raw = open(path, 'rb').read().decode('utf-8')
        nl = '\r\n' if '\r\n' in raw else '\n'
        text = raw.replace('\r\n', '\n')
        text = re.sub(re.escape(BEGIN) + r'.*?' + re.escape(END) + r'\n', '', text, flags=re.S)   # again: replace, never repeat
        marker = '--- CUSTOM_CAMPAIGN_DATA_END ---'
        assert text.count(marker) == 1, name
        text = text.replace(marker, BEGIN + '\n' + '\n'.join(records) + '\n' + END + '\n' + marker)
        open(path, 'wb').write(text.replace('\n', nl).encode('utf-8'))
        print(name, '+%d' % len(records))


main()
