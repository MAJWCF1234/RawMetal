"""Chapter 2 stops explaining itself (2026-12-25).

It is a factory. A plate says what the machine is and what it feeds, for people who already work there. It does not say which
key to press or where the missing piece went. The prompt says what your hand does (prompt=), an info line says what you would
notice (TIP, info=, objectives), and working it out is the game.

Run last, after every other script that touches these rooms: python tools/campaign/no_meta_signs.py
Safe to run again. It says what it could not find.
"""
import glob
import re
from urllib.parse import unquote

MAPS = 'src/assets/campaigns/maps/'
missing = []

# Objectives: what she wants. None = the room can say it.
GOALS = {
    'rf_obj_through': 'They shoot anyone without a band. Get to the laboratories.',
    'rf_obj_locked': 'The laboratories are locked. Somebody has to clear you.',
    'rf_obj_card': 'The desk wants the director. He never signed out.',
    'rf_obj_issue': None,
    'rf_obj_race': 'He is looking for you. Get to LAB 4 before he does.',
    'medf_obj_wardc': 'LAB 4 is in Ward C. Get to them.',
    'md_obj_lights': None,
    'medd_obj_transfer': 'Ward C has no power.',
    'medd_obj_key': None,
    'anl_obj_reader': 'The reader kept Hale\'s disk. It has no power.',
    'anl_obj_eject': None,
    'et_obj_blast': 'Somebody shut the blast door on purpose.',
    'et_obj_feeder': 'Containment has no power. The feeder is open, and its handle is gone.',
    'et_obj_bank': None,
    'et_obj_route': None,
    'conb_iso_obj_four': '4 is locked, and the panel is dead.',
    'conb_ec_obj_bar': 'The way south is barricaded.',
    'conb_ec_obj_pump': None, 'conb_ec_obj_supply': None, 'conb_ec_obj_raise': None,
    'dr_arc_obj_dark': 'The archive has gone dark.',
    'dr_arc_obj_fault': None,
    'dr_obj_engineering': 'The mine gate is down. There has to be another way.',
    'eng_obj_card': 'Sealed in. Get out of Engineering.',
    'eng_obj_breakers': None, 'eng_obj_part': None, 'eng_obj_fit': None, 'eng_obj_gen': None, 'eng_obj_start': None,
    'eng_obj_out': 'The power is back. Get through the blast door.',
    'eng_obj_vent': 'The door is jammed. It is still trying to get in.',
}
# A goal that used to hand over to the next one now lasts until the whole thing is done.
KEEP_ACTIVE = {('conb_ec_obj_console', 'conb_ec_obj_bar'), ('conb_ec_obj_dead', 'conb_ec_obj_bar'),
               ('dr_arc_obj_panel', 'dr_arc_obj_dark'), ('medd_office_tried', 'medd_obj_transfer'),
               ('et_conv_obj_handle', 'et_obj_feeder'), ('et_conv_obj_feed', 'et_obj_feeder'), ('eng_obj_b', 'eng_obj_card')}

# Captions that were narration or an answer. None = gone, the room makes the noise already.
SAID = {
    "DIRECTOR'S CARD / COUNTERSIGNS THE CLEARANCE DESK": "The director's card.",
    'LABORATORY CLEARANCE ISSUED / PROCESSING SOUTH DOOR': 'Cleared for the laboratories.',
    'BOARD A / BREAKERS UP': None, 'BOARD B / BREAKERS UP': None, 'MAIN CLOSED / WARD LIGHTING ON': None,
    'THE MAIN TRIPS / BOARD A IS DOWN': 'The main will not hold.',
    'THE MAIN TRIPS / BOARD B IS DOWN: THE PLANT ROOM': 'The main will not hold. Something else is still down.',
    "LOCKED / THE DIRECTOR'S KEY. THE SPARE: THE SCRUB NURSE": 'Locked. The key is not in it.',
    "THE DIRECTOR'S SPARE KEY / HIS OFFICE": 'A key, with the director\'s name on it.',
    'WING MAINTENANCE SUPPLY ON': None,
    '4 RELEASED': 'Something down the wing lets go.',
    'PUMP SET ISOLATOR CLOSED / SUPPLY ON': None,
    'ROW 4 ISOLATED / RESET THE NIGHT CIRCUIT AT THE DOOR': 'The arcing stops.',
    "THE DETAIL'S ROOM / UNLOCKED": 'Something unlocked.',
    'LOAD ON THE DUMP BANK / 50 SECONDS': 'The dump bank has the load. It will not have it for long.',
    'DUMP BANK TRIPPED / CORE BACK UNDER LOAD': 'The bank trips. The core is back under load.',
    'THE MINE HEAD IS SEALED / THERE IS ANOTHER WAY DOWN, THROUGH ENGINEERING': 'The mine head is sealed.',
    'THE HEAD SEATS. THE EYE STAYS DARK.': 'The head seats. The eye stays dark.',
    'THE ARM LOCKS INTO ITS SHOULDER.': 'The arm locks into its shoulder.',
    'THE LEG CLICKS HOME. HE CAN STAND.': 'The leg clicks home. He can stand.',
    'THE CRUSHER CATCHES. EVERYTHING DOWN HERE HEARD IT.': 'Everything down here heard that.',
    'EAST OF HERE, A SHUTTER LETS GO.': 'Somewhere, a shutter lets go.',
}

# (room, title): (line 1, line 2, prompt, info). None leaves that part alone.
PLATES = {
    (69, 'PROCESSING / DIRECTIONS'): (None, 'TIER 2 AND ABOVE: SCREENING FIRST.', None, None),
    (72, 'WARD LIGHTING / NIGHT CIRCUIT'): ('TWO BOARDS, ONE MAIN. THE MAIN IS OLDER THAN THE WARD AND FUSSIER.', 'DO NOT LEAVE THE WARD DARK. NOT EVEN FOR A MINUTE.', None, None),
    (72, 'BOARD A / BAYS 1-4'): ('FEEDS: BAYS 1 TO 4.', '', 'LIFT THE BREAKERS', 'The breakers are all up.'),
    (72, 'WARD LIGHTING / MAIN'): ('FEEDS: WARD LIGHTING.', '', 'CLOSE THE MAIN', None),
    (72, 'BOARD B / BAYS 5-8, AISLE'): ('FEEDS: BAYS 5 TO 8, AISLE.', '', 'LIFT THE BREAKERS', 'The breakers are all up.'),
    (74, 'CD CAGE / TIME LOCK'): ('TIME DELAY 20 SECONDS. THE GATE IS LOUD. SO IS THE ALARM.', None, 'KEY THE DELAY', None),
    (77, 'WARD C / SUPPLY TRANSFER'): ('WARD C, TO THE THEATRE GENERATOR.', None, 'THROW THE TRANSFER', 'It will not move. The ward is still live.'),
    (77, 'WARD C / IF THE MAINS DROPS'): ('WARD C RUNS ON THE THEATRE GENERATOR. LIGHTS IN SECONDS.', None, None, None),
    (77, 'MEDICAL DIRECTOR'): ('LOCKED 05:40, BY THE DIRECTOR.', 'NOBODY GOES IN BUT HIM. NOT THE NIGHT STAFF, WHATEVER THEY SAY THEY WERE LENT.', None, None),
    (82, 'FUME PURGE / ANALYTICAL CHEMISTRY'): (None, 'THE SOUTH DOOR DOES NOT LET GO ON FOUL AIR.', 'RUN THE PURGE', None),
    (83, 'LAB 4 / DIRECT LINE: SECURITY DESK 2'): (None, '', 'OPEN THE DRAFTS', None),
    (83, 'BENCH RIG / WALKING LAMPS'): (None, 'IT WALKS. NOBODY KNOWS WHY THEY WANTED IT TO.', 'WALK THE LAMPS', None),
    (83, 'SERVICE DOOR / READER PANEL'): (None, 'MAINS ISOLATED 02:27.', 'EJECT THE DISK', None),
    (83, 'ARRAY POWER / LAB 4 BOARD'): (None, 'TAGGED OUT. THE HALL HEARS IT WHEN THE ARRAYS COME UP.', 'CLOSE THE BOARD', None),
    (84, 'FIELD RECORDER / TAPE 46-11'): (None, '', 'PLAY IT', None),
    (84, 'FIELD LAMPS / WEST WALK'): (None, '', 'RUN THE LAMPS', None),
    (84, 'FIELD LAMP BUS / CHAMBER 3 PANEL'): (None, 'CARRIES: ENERGY DIAGNOSTICS, LAB 4 BENCH RIG.', 'CLOSE THE BUS', None),
    (85, 'PASSAGE SEAL / ENERGY DIAGNOSTICS'): (None, '', 'RELEASE THE SEAL', None),
    (87, 'PIT FLOODS / RING LIGHTING'): (None, 'KEEP OFF THE RAIL WHILE THEY ARE LIT.', 'FLOODS', None),
    (91, 'POST / BLAST DOOR BOARD'): (None, '', 'RELEASE THE BLAST DOOR', None),
    (93, 'OUTPUT ROUTING / CONVERSION'): (None, '', 'ROUTE IT TO CONTAINMENT', None),
    (93, 'BANK / CONTAINMENT FEEDER'): (None, '', 'FIT THE HANDLE', None),
    (93, 'FEEDER HANDLE / BANK 4 / SPARE'): (None, '', 'TAKE THE HANDLE', None),
    (100, 'WING PANEL / DOOR LOCKS'): ('NO SUPPLY SINCE THE MOVE, 04:10.', '4: HELD FROM INSIDE. 2 AND 5-8: BARRED. NO RELEASE.', 'RELEASE 4', None),
    (100, 'WING MAINTENANCE / SUPPLY'): (None, '', 'CLOSE THE BREAKER', None),
    (103, 'EMERGENCY BARRICADE / SOUTH'): ('LOWERED 03:20 ON SECTOR LOSS. ACCUMULATOR BLED DOWN 03:41 BY ORDER. 0 OF 180 BAR.', 'RAISE ON ORDER OF THE INVESTIGATOR ONLY. HE HAS NOT ORDERED IT.', 'RAISE THE BARRICADE', None),
    (103, 'BARRICADE HYDRAULICS / PUMP SET'): ('ACCUMULATOR 0 BAR. BLED 03:41, ORDER OF THE INVESTIGATOR. NO SUPPLY.', '(PEN) IF YOU ARE NOT HIM, CHARGE IT.', 'CHARGE IT', None),
    (103, 'PUMP SET ISOLATOR / BREAKER ROW'): (None, 'NOT TO BE CLOSED.', 'CLOSE THE ISOLATOR', None),
    (105, 'ARCHIVE LIGHTING / NIGHT CIRCUIT'): (None, 'IT WILL NOT RESET ON A FAULT. IT SMELLS OF HOT DUST AND RAIN.', 'RESET IT', None),
    (105, 'RACK ROW 4 / JUNCTION ISOLATOR'): (None, 'MIND THE BOX WHILE IT ARCS.', 'ISOLATE THE ROW', None),
    (107, 'CORE FEED / ISOLATION'): (None, 'INTERLOCK: WILL NOT ISOLATE UNDER LOAD.', 'ISOLATE THE FEED', None),
    (107, 'CORE / LOAD CONTROL'): ('LOAD 104%25. FEED OPEN. DUMP BANK RATED FIFTY SECONDS.', 'NOBODY HAS TIMED THE STAIRS.', 'SHED THE LOAD', None),
    (180, 'Breaker 1'): ('ROOM LIGHTING', '', 'RESET THE BREAKER', None),
    (180, 'Breaker 2'): ('ROOM LIGHTING', '', 'RESET THE BREAKER', None),
    (180, 'Breaker 3'): ('ROOM LIGHTING', '', 'RESET THE BREAKER', None),
    (183, 'KEY HOOK / SUBSTATION'): ('AUTHORISED PERSONNEL ONLY.', '', 'TAKE THE KEYCARD', None),
    (187, 'BREAKER 1'): ('FEEDS: PUMPS, LIGHTING.', '', 'THROW THE BREAKER', None),
    (187, 'BREAKER 2'): ('FEEDS: HALL, DOORS.', '', 'THROW THE BREAKER', None),
    (187, 'BREAKER 3'): ('FEEDS: GENERATOR FIELD.', '', 'THROW THE BREAKER', 'It swings loose. There is a piece missing out of it.'),
    (189, 'GENERATOR / START'): ('TWO-PERSON START. NEVER ATTEMPT IT ALONE.', '', 'START THE GENERATOR', 'It is dead. Nothing is feeding it.'),
    (189, 'STARTER 1'): ('STARTING AIR, BOTTLE 1.', '', 'THROW THE STARTER', 'It clicks. The crank is not turning.'),
    (189, 'STARTER 2'): ('STARTING AIR, BOTTLE 2.', '', 'THROW THE STARTER', 'It clicks. The crank is not turning.'),
    (189, 'STARTER 3'): ('STARTING AIR, BOTTLE 3.', '', 'THROW THE STARTER', 'It clicks. The crank is not turning.'),
    (199, 'CRUSHER / JAM'): ('CLEAR JAMS WITH THE DRIVE ISOLATED.', '', 'PULL IT OUT', None),
}


def encode(text):
    return text if '%25' in text else text.replace('%', '%25').replace('|', '%7C')


def named(fields, key, value):
    fields = [f for f in fields if not f.startswith(key + '=')]
    return fields + [f'{key}={encode(value)}']


seen = set()
for path in sorted(glob.glob(MAPS + '*.rmc')):
    room = int(re.search(r'(\d{3}) ', path).group(1))
    if not (68 <= room <= 109 or 180 <= room <= 204):
        continue
    text = open(path, encoding='utf8', newline='').read()
    nl = '\r\n' if '\r\n' in text else '\n'
    out = []
    dropped = set()   # events that lost an action; if it was their only one they go too
    for line in text.split(nl):
        f = line.split('|')
        if f[0] == 'OBJECTIVE_TEXT':
            key = f[2] if f[2] in GOALS else None
            if key:
                seen.add(key)
                if GOALS[key] is None:
                    continue
                f[3] = GOALS[key]
        elif f[0] == 'SCRIPT_ACTION' and f[3] == 'OBJECTIVE' and f[4] in GOALS:
            if room == 189 and f[2] == 'eng_obj_f' and f[4] in ('eng_obj_gen', 'eng_obj_card') and f[5] == '2':
                f[4] = 'eng_obj_card'
            elif GOALS[f[4]] is None or f[5] != '1' and (f[2], f[4]) in KEEP_ACTIVE:
                dropped.add(f[2])
                continue
        elif f[0] == 'SCRIPT_ACTION' and f[3] == 'MESSAGE' and f[4] in SAID:
            seen.add(f[4])
            if SAID[f[4]] is None:
                dropped.add(f[2])
                continue
            f = f[:3] + ['TIP', SAID[f[4]], '6']
        elif f[0] == 'TERMINAL' and (room, unquote(f[6])) in PLATES:
            key = (room, unquote(f[6]))
            seen.add(key)
            one, two, prompt, info = PLATES[key]
            if one is not None:
                f[7] = encode(one)
            if two is not None:
                f[8] = encode(two)
            f += [''] * (13 - len(f))
            if prompt:
                f = named(f, 'prompt', prompt)
            if info:
                f = named(f, 'info', info)
        out.append('|'.join(f))
    for event in dropped:
        if not any(l.startswith(f'SCRIPT_ACTION|0|{event}|') for l in out):
            out = [l for l in out if not re.match(rf'SCRIPT_(EVENT|REQUIRE|TRIGGER)\|0\|{event}(\||$)', l)]
    new = nl.join(out)
    if new != text:
        open(path, 'w', encoding='utf8', newline='').write(new)
        print(room, 'rewritten')
for key in list(GOALS) + list(PLATES):
    if key not in seen and GOALS.get(key, '') is not None:
        print('not found:', key)
