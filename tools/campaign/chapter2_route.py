"""The order Chapter 2 happens in, where the rooms alone do not enforce it.

Engineering seals behind you, its vent is one way, and the passage at the far end is as far as the chapter goes. Walk in
there before you have been down to the mine gate and the gate scene is gone for good. So: the staff door in Deep Access is
interlocked with the mine gate (one way down at a time), the gate coming down lets it go, and the passage gets the last word.

    python tools/campaign/chapter2_route.py        edits the .rmc files in place, safe to run twice
"""
import glob

BEGIN, END = '# ROUTE begin (tools/campaign/chapter2_route.py)', '# ROUTE end'
OBJ = "OBJECTIVE_TEXT|0|dr_obj_engineering|The mine gate is down. There has to be another way."

ADD = {
    108: [
        # 9 m over the pit's floor is the gallery. The leaf stands in the one-metre gap with the sign beside it.
        'DOOR|0|14|15|0.5|9|0|0|0|0|-1|dr_fin_sealed|1|||||||DOOR|LOCKED WHILE THE MINE GATE IS OPEN|1||||1',
        OBJ,
        # On the gate being down, not on dr_fin_done: that is the radio, and the radio waits for all three of them to be dead.
        # Run from them instead, which is what this game teaches, and the lock never let go. Two robots starved out here.
        # Heard, not announced: the bolts draw when you are back in the room to hear them.
        'SCRIPT_EVENT|0|dr_eng_unbolt|0|0|24|24|-100|100|dr_fin_sealed|1|0',
        'SCRIPT_ACTION|0|dr_eng_unbolt|OBJECTIVE|dr_obj_engineering|1',
        'SCRIPT_ACTION|0|dr_eng_unbolt|RAW|7||0|0|0|1.2|14.5|-13.8|0.95|108|',
        'SCRIPT_ACTION|0|dr_eng_unbolt|SHAKE|0.12',
        'SCRIPT_ACTION|0|dr_eng_unbolt|CHECKPOINT',
        'SCRIPT_EVENT|0|dr_eng_through|0|13.9|2.2|15.1|-100|100|dr_fin_sealed|1|0',
        'SCRIPT_ACTION|0|dr_eng_through|OBJECTIVE|dr_obj_engineering|2',
    ],
    109: [
        OBJ,
        'SCRIPT_EVENT|0|dr_fin_way_on|0|0|24|24|-100|100|dr_fin_done|1|0',
        'SCRIPT_REQUIRE|0|dr_fin_way_on|dr_obj_engineering|=|0',
        'SCRIPT_ACTION|0|dr_fin_way_on|OBJECTIVE|dr_obj_engineering|1',
    ],
    189: [
        # The door comes down on its own rails and the whole trunk jumps. Next door, something lets go of the wall.
        'SCRIPT_EVENT|0|vent_grille_goes|0|0|24|24|-100|100|eng_blast_told|1|0',
        'SCRIPT_ACTION|0|vent_grille_goes|RAW|7||0|0|0|1.2|11.9|-13.6|0.95|107|',
        'SCRIPT_ACTION|0|vent_grille_goes|SHAKE|0.1',
    ],
    202: [
        # The old tunnel, boarded up. Something on the far side knocks, the lamps go out behind you one at a time, and then
        # there is a light where there should not be one: she lit them all the way down, he said so on the radio.
        'TIMED_SEQUENCE|0|eng_end_beat|eng_chapter_end|10.2|2.4|13.8|6.6|-100|100|10400|9800|0|0|2|0.5|0.65|0',
        'SEQUENCE_CUE|0|eng_end_beat|500|75|12|1.6|0.95|0.72||-13.5',
        'SEQUENCE_CUE|0|eng_end_beat|1700|75|12|1.6|0.95|0.72||-13.5',
        'SEQUENCE_CUE|0|eng_end_beat|2900|75|12|1.6|1|0.7||-13.5',
        'SEQUENCE_CUE|0|eng_end_beat|3900|107|12|20|0.35|0.7||-12.5',
        'SEQUENCE_CUE|0|eng_end_beat|5100|107|12|14|0.45|0.75||-12.5',
        'SEQUENCE_CUE|0|eng_end_beat|6300|107|12|8|0.6|0.8||-12.5',
        *[l for i, ms in enumerate((3900, 5100, 6300), 1) for l in (
            f'SCRIPT_EVENT|0|eng_end_lamp_{i}|0|0|24|24|-100|100||1|0',
            f'SCRIPT_REQUIRE|0|eng_end_lamp_{i}|eng_end_beat|>=|{ms}',
            f'SCRIPT_ACTION|0|eng_end_lamp_{i}|STATE|eng_end_dark_{i}|1')],
        'SCRIPT_EVENT|0|eng_end_card|0|0|24|24|-100|100|eng_chapter_end|1|0',
        'SCRIPT_ACTION|0|eng_end_card|OBJECTIVE|eng_obj_vent|2',
        'SCRIPT_ACTION|0|eng_end_card|RAW|7||0|0|0|0|0|-999|0.7|119|',
        'SCRIPT_ACTION|0|eng_end_card|MESSAGE|END OF CHAPTER 2 / SOMEBODY HAS LIT A LAMP BEHIND THE BOARDS|9',
        'SCRIPT_ACTION|0|eng_end_card|CHECKPOINT',
        # Low, behind the slats, with shadows: it comes through the gaps and across the floor to where you are standing.
        'LIGHT|0|12.45|1|-14.3|2|0|3|14|2300|0|eng_chapter_end|1||||0.12||||||||1', 'FIXTURE|0|246|12.45|1|0|0.206|0.201|0.362|0|0',   # the tunnel plug has a hollow in it (STRUCT, by hand) or there is no behind to light
       
    ],
}
SWAP = {
    109: [('SCRIPT_ACTION|0|dr_fin_end|MESSAGE|END OF CHAPTER 2 / THE MINE HEAD IS SEALED|9',
           'SCRIPT_ACTION|0|dr_fin_end|MESSAGE|THE MINE HEAD IS SEALED / THERE IS ANOTHER WAY DOWN, THROUGH ENGINEERING|9')],
    202: [(f'LIGHT|0|{x}|{y}|-12.5|2|0|0.45|6.5|3400|0', f'LIGHT|0|{x}|{y}|-12.5|2|0|0.45|6.5|3400|0|eng_end_dark_{i}|0')
          for i, (x, y) in enumerate((('10.320001', '20'), ('13.679999', '14'), ('10.320001', '8')), 1)]
         + [('LIGHT|0|11|2.5|-13|2|0|0.4|4|3000|0||||||||||||1|0.8|0.55|0', 'LIGHT|0|11|2.5|-13|2|0|0.4|4|3000|0|eng_chapter_end|0||||||||||1|0.8|0.55|0')],
}

for room, add in ADD.items():
    path = glob.glob(f'src/assets/campaigns/maps/{room:03d} *.rmc')[0]
    raw = open(path, encoding='utf8', newline='').read()
    eol = '\r\n' if '\r\n' in raw else '\n'
    text = raw.replace('\r\n', '\n')
    if BEGIN in text:
        a, b = text.index(BEGIN), text.index(END) + len(END) + 1
        text = text[:a] + text[b:]
    for old, new in SWAP.get(room, []):
        if new + '\n' in text: continue
        if old + '\n' not in text: print(room, 'edited by hand since, left alone:', old[:60]); continue
        text = text.replace(old + '\n', new + '\n')
    tail = '--- CUSTOM_CAMPAIGN_DATA_END ---'
    assert text.count(tail) == 1, room
    text = text.replace(tail, '\n'.join([BEGIN, *add, END, tail]))
    text = text.replace('\n', eol)
    if text != raw: open(path, 'w', encoding='utf8', newline='').write(text)
    print(room, 'changed' if text != raw else 'as it was')
