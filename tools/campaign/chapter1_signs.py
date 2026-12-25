"""Chapter 1 stops explaining itself too (2026-12-25). The same rule as no_meta_signs.py: it is a factory, a plate names the
machine and what it feeds, the prompt says what your hand does, and an info line says what you would notice.

What people wrote down for each other stays. Nobody on shift ever wrote PRESS E.

Run from the repository's root: python tools/campaign/chapter1_signs.py   (safe to run again; it says what it could not find)
"""
import glob
from urllib.parse import unquote

MAPS = 'src/assets/campaigns/maps/'

# (map, title): line 1, line 2, what your hand does, what you notice when it does nothing. None leaves a line as it is.
PLATES = {
    (3, 'CONTAINMENT / INCIDENT LOG'): (None, 'AUTH DISK KEPT UPSTAIRS. RETURN LOOP TRIPS WITH NO FEED.', '', ''),
    (6, 'FEEDER 7A / REMOTE TRIP'): ('11 KV. FEEDS: EAST TUNNEL TRENCH.', '', 'THROW THE DISCONNECT', ''),
    (7, 'DUTY PUMPS / LOCAL START'): ('P-21 TO P-24. FEEDS: SERVICE WATER, ANNEX DOORS.', '', 'START THE PUMPS', ''),
    (8, 'JUNCTION / WASTE DISPATCH'): ('INTERLOCK: SOUTH BULKHEAD, WASTE HANDLING.', '', 'RELEASE THE INTERLOCK', ''),
    (8, 'FREIGHT SERVICES / INCIDENT OVERRIDE'): ('INTERLOCK: FREIGHT ROUTE. HELD SINCE 02:13.', '', 'CLEAR THE INCIDENT', ''),
    (8, 'PRIMARY UTILITIES / PERMIT DESK'): ('LOCAL PERMIT: WEST SERVICE GATE.', '', 'STAMP THE PERMIT', ''),
    (9, 'HYDRAULIC PRESS / LOCAL ISOLATOR'): (None, 'FEEDS: PRESS BAY RAM.', 'THROW THE ISOLATOR', ''),
    (9, 'SORTING / SHIFT SAFETY'): ('PRESS BAY: NOBODY IN WHILE THE LAMP IS AMBER.', 'DAYS SINCE LAST INCIDENT: 0.', '', ''),
    (11, 'AUXILIARY / BRAKE RELEASE'): (None, 'FEEDS: AUXILIARY PLATFORM BRAKE.', 'RELEASE THE BRAKE', ''),
    (12, 'AUXILIARY / LOCAL CONTROL'): ('AUXILIARY PLATFORM. LOCAL / REMOTE.', '', 'SWITCH TO LOCAL', 'The brake is still on.'),
    (12, 'AUXILIARY / CALL PLATFORM'): ('AUXILIARY PLATFORM. BOARDING LEVEL.', '', 'CALL THE PLATFORM', 'Nothing. It is still set to remote.'),
    (12, 'AUXILIARY / MANUAL DOOR RELEASE'): ('CAGE DOOR. LATCHED WITH NO PLATFORM BEHIND IT.', '', 'RELEASE THE CAGE DOOR', 'There is no platform behind the door.'),
    (14, 'INSPECTION / FIELD CACHE'): ('INSPECTOR\'S KIT. ONE LAMP, SIGNED FOR.', None, 'TAKE THE FLASHLIGHT', ''),
    (14, 'INSPECTION / CHAIN TEST'): ('CHAIN HOIST, NORTH AISLE. PROOF LOADED 09/14.', 'NOISE COMPLAINTS TO THE FOREMAN.', 'RATTLE THE CHAIN', ''),
    (21, 'MANIFEST / ROUTING SHUTTERS'): (None, 'FEEDS: DOWNSTREAM SHUTTERS.', 'RELEASE THE SHUTTERS', ''),
    (15, 'WAREHOUSE / TRACK DAMAGE'): (None, 'REPORTED 11/02. REPORTED AGAIN 12/02.', '', ''),
    (22, 'TRANSFER / CONVEYOR ROUTE'): ('SORTING FLOOR BELOW.', None, '', ''),
    (23, 'SORTING / CARGO GATE'): ('HYDRAULIC PUSHER.', 'FEEDS: LANE GATE.', 'THROW THE ISOLATOR', ''),
    (31, 'DEEP JUNCTION / SUBSTATION'): (None, '', 'OPEN THE BLAST DOOR', ''),
    (33, 'COOLANT LOOP / LOCAL LOG'): ('RETURN VALVE: NORTH GANTRY. TRIPPED TWICE.', 'NO FEED PRESSURE EITHER TIME.', '', ''),
    (36, 'SUBSTATION A / BREAKER DESK'): ('INCOMERS AND BUS SECTION. FEEDS: LOAD CONTROL.', 'BLACK START SUPPLY: EMERGENCY GENERATION, EAST.', 'CLOSE THE INCOMERS', 'The bus is dead. There is nothing to close onto.'),
    (38, 'CABLE TRENCH / PULL PIT 4'): (None, 'EMERGENCY GENERATION: SOUTH LEG. THE DRAIN HUMS.', '', ''),
    (39, 'DAY TANKS / FUEL TRANSFER'): (None, 'FEEDS: SETS 1 AND 2.', 'RUN THE TRANSFER PUMP', ''),
    (39, 'SET 2 / LOCAL PANEL'): ('DIESEL SET 2. 2 MW. BATTERY 24.6 V.', 'FEEDS: EMERGENCY BUS.', 'CRANK THE ENGINE', 'It turns over on air. The fuel rail is dry.'),
    (39, 'EMERGENCY GENERATION / CONTROL'): ('EMERGENCY BUS. FEEDS: SUBSTATION A.', '', 'CLOSE ONTO THE BUS', 'It refuses. Nothing is running on speed.'),
    (40, 'LOAD CONTROL / 1 SHED'): ('PLANT DEMAND 36 MW. SET 2 CARRIES 2.', 'FEEDS: EVERYTHING BUT LIFE SAFETY.', 'SHED THE LOAD', 'The desk is dead. Substation A is still open.'),
    (40, 'LOAD CONTROL / 2 TRANSFER'): ('PLANT / GRID / EMERGENCY.', 'SET 2 TRIPPED ON OVERLOAD IN THE LAST TEST.', 'TRANSFER THE PLANT', 'It will not take the whole plant.'),
    (40, 'LOAD CONTROL / 3 FEEDER 9'): (None, '', 'CLOSE FEEDER 9', 'The board is still on the dead grid.'),
    (41, 'MACHINE HALL / LIGHTING L-9'): (None, 'GALLERY SPAN DOWN 02:06.', '', ''),
    (42, 'SWITCHBOARD 9 / BOARD 9-14'): (None, 'FEEDS: FIRE DAMPER FD-9, FAN CONTROL.', 'CLOSE THE BREAKER', ''),
    (44, 'FIRE DAMPER FD-9'): (None, 'SUPPLY: SWITCHBOARD 9 / UNIT CONTROL ROOM.', '', ''),
    (47, 'TREATMENT / BASIN STATUS'): (None, 'SUPPLY: MCC-2, SUMP WORKS.', '', ''),
    (48, 'DRAINAGE / P-4 LOCAL'): (None, 'SUPPLY: MCC-2, SUMP WORKS. CULVERT 2 IS LIVE.', '', ''),
    (48, 'SLUICE JUNCTION / SUMP ACCESS'): ('MCC-2 FEEDER ISOLATOR: SUMP WORKS.', 'FEEDS: P-4, P-7, TOWER 2 RECIRC, THE SUMP.', '', ''),
    (49, 'MCC-2 / FEEDER ISOLATOR'): ('FEEDS: P-4, P-7, TOWER 2 RECIRC, THE SUMP.', '', 'OPEN THE FEEDER', ''),
    (54, 'PARTS HOIST / COUNTER PENDANT'): (None, 'NOT TO BE RUN DURING STOCKTAKE.', 'RUN THE HOIST', ''),
    (54, 'RACK B / BAR ISSUE'): (None, 'NOT COLLECTED.', 'TAKE THE BAR', ''),
    (54, 'SLING TEST BAY'): ('CAGE RELEASES AT RATED LOAD. YOUR FOOT IS NOT A LOAD.', None, '', ''),
    (54, 'TEST BAY / WINCH PENDANT'): (None, '', 'WINCH IT BACK', ''),
    (55, 'LATHE 2 / SHEAR PIN'): ('WO 7714. 40 MM EN24.', 'DRAWING ON THE BED.', 'TURN THE PIN', 'The chuck is empty.'),
    (55, 'OPERATIONS SHUTTER / DRIVE'): ('SHEAR PIN SHEARED 02:16. WO 7714.', 'FEEDS: OPERATIONS SHUTTER 3.', 'FIT THE PIN', 'The drive spins free. There is no pin in it.'),
    (57, 'PERIMETER OPS / CCTV PATCH'): ('PLANT CAMERA NETWORK, ALL LEVELS.', None, 'PATCH CAMERAS TO HANDSET', ''),
    (58, 'CHECK 1 / INTERCOM'): (None, 'LAST ENTRY 03:10: 14 IN TIES. ARM UP.', 'RING IT', ''),
    (59, 'PERIMETER GATE / RELEASE'): ('FEEDS: YARD SOUTH GATE, CHECKPOINT DELTA.', '', 'RELEASE THE GATE', ''),
    (61, 'SECURITY CHIEF / OVERRIDE'): ('CHECKPOINT DELTA, SOUTH DOOR.', None, 'AUTHORISE IT', ''),
    (63, 'DAMPER OA-2 / HAND CRANK'): (None, 'FEEDS: SF-2 INTAKE.', 'CRANK IT OPEN', ''),
    (63, 'SUPPLY FAN SF-2 / RESTART'): ('INTERLOCK: OUTSIDE AIR, OA-2.', 'FEEDS: LAB SUPPLY, PRESSURE LOCK PL-3.', 'START THE FAN', 'It trips at once. There is no air to pull.'),
    (63, 'PRESSURE LOCK PL-3 / RECEIVING'): (None, 'SUPPLY: CASCADE CONTROL.', '', ''),
    (64, 'STAFF LANE / CLEAN-SIDE RELEASE'): ('STAFF LANE DOOR.', None, 'RELEASE THE DOOR', ''),
    (65, 'DECON 1 / CYCLE CONTROL'): (None, 'NEXT CYCLE 0413.', 'START THE CYCLE', ''),
    (67, 'GREAT DOOR / LOCAL CONTROL'): ('ENERGY RESEARCH.', None, 'OPEN THE GREAT DOOR', 'The desk is locked out. Somebody still holds the podium.'),
}
# (map, title, small print): the new small print
SIGNS = {
    (11, 'AUX BRAKE', 'RELEASE BEFORE LOCAL CONTROL'): 'SERVES THE AUX FREIGHT LIFT',
    (36, 'SUBSTATION A / 11 KV BREAKERS', 'CLOSE ONLY WITH EMERGENCY GENERATION SYNCHRONISED'): 'FED FROM EMERGENCY GENERATION',
    (39, 'BLACK START PROCEDURE', '1 FUEL / 2 CRANK SET 2 / 3 SYNCHRONISE / 4 SUB A'): 'DIESEL SETS 1 AND 2 / SUB A',
    (45, 'DANGER / SUPPLY MAIN', 'LOCK OUT FAN 2 BEFORE ENTRY'): 'FAN 2 / AIR HANDLING',
    (49, 'MCC-2 / FEEDER ISOLATOR', 'PIT FLOOR / EAST STAIR'): 'SCREENINGS PRESS / PUMPS P-4 TO P-7',
    (9, 'DANGER', 'PRESS BAY / CYCLING / ISOLATE AT PULPIT'): 'PRESS BAY / CYCLING',
    (50, 'BASIN CROSSING', 'ISOLATE AT MCC-2 (SUMP WORKS) BEFORE CROSSING'): 'TOWER 2 / NOT IN USE',
    (54, "THEY'RE STILL IN THERE", 'STAY LOW. THEY HEAR BOOTS, NOT KNEES.'): 'THEY HEAR BOOTS.',
}


def encode(text):
    return text.replace('%', '%25').replace('|', '%7C')


def main():
    seen, changed = set(), 0
    for path in sorted(glob.glob(MAPS + '0[0-6]?*.rmc')):
        room = int(path.replace('\\', '/').rsplit('/', 1)[1][:3])
        text = open(path, encoding='utf8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        out = text.split(nl)
        for i, line in enumerate(out):
            f = line.split('|')
            if f[0] == 'TERMINAL' and (room, unquote(f[6])) in PLATES:
                key = (room, unquote(f[6]))
                seen.add(key)
                one, two, prompt, info = PLATES[key]
                f[7] = f[7] if one is None else encode(one)
                f[8] = f[8] if two is None else encode(two)
                f = [x for x in f if not x.startswith(('prompt=', 'info='))]
                f += [f'prompt={encode(prompt)}'] * bool(prompt) + [f'info={encode(info)}'] * bool(info)
                out[i] = '|'.join(f)
            elif f[0] == 'SIGN' and len(f) > 9:
                for (r, title, small), new in SIGNS.items():
                    if r == room and unquote(f[8]) == title and unquote(f[9]) in (small, new):
                        seen.add((r, title, small))
                        f[9] = encode(new)
                        out[i] = '|'.join(f)
        if (new := nl.join(out)) != text:
            open(path, 'w', encoding='utf8', newline='').write(new)
            changed += 1
    for key in [*PLATES, *SIGNS]:
        if key not in seen:
            print('not found:', key)
    print(changed, 'rooms changed')


if __name__ == '__main__':
    main()
