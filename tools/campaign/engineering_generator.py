"""The generator start in the big hall (189): D4 holds the crank, you throw three starters, and everything hears it.

  python tools/campaign/engineering_generator.py

Before this he only had to exist. MJ's rule is that he does the part you cannot, so now he does.
Owns the '# START begin/end' block of 189 and his pocket lines in 192. Safe to run again.
"""
import glob, os, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAPS = os.path.join(ROOT, 'src/assets/campaigns/maps/')
HOLD = 45  # seconds before it slips out of his hands


def event(name, needs, actions, again=0):
    e = [f'SCRIPT_EVENT|0|{name}|0|0|24|24|-100|100||1|0']
    e += [f'SCRIPT_REQUIRE|0|{name}|{a}|=|{b}' for a, b in needs]
    e += [f'SCRIPT_TRIGGER|0|{name}|map|all|{again}' + ('|0' if again else '')]
    return e + [f'SCRIPT_ACTION|0|{name}|{a}' for a in actions]


def starter(n, cx, cy, tx, ty, yaw):
    s = f'eng_start_{n}'
    dx, dy = (tx - cx) * .9, (ty - cy) * .9
    return [
        f'FIXTURE|0|296|{cx}|{cy}|0|1.5|0.82|2.7|{yaw}|1',
        f'FIXTURE|0|276|{round(cx + dx, 3)}|{round(cy + dy, 3)}|1.3|0.318|0.225|0.457|{yaw}|0',
        f'TERMINAL|0|{tx}|{ty}|0|0|STARTER {n}|E: THROW STARTER {n}.|DEAD UNTIL THE CRANK IS TURNING.|{s}|0|eng_d4_crank|{yaw}|desk=1',
        # Amber and beating while he holds it, green once thrown. Dark the rest of the time: nothing to do here yet.
        f'LIGHT|0|{round(tx + dx*.2, 2)}|{round(ty + dy*.2, 2)}|-12.7|0|0|1.3|6|3000||eng_d4_crank|1|0||||0.6|||||1|0.55|0.1',
        f'LIGHT|0|{round(tx + dx*.2, 2)}|{round(ty + dy*.2, 2)}|-12.5|0|0|1.5|7|3000||{s}|1|0|||||||||0.3|1|0.45']


def hall():
    out = starter(1, 1.45, 6.4, 2.0, 6.4, 1.5707964) + starter(2, 22.55, 6.5, 22.0, 6.5, -1.5707964) + starter(3, 21.7, 22.55, 21.7, 22.0, 3.1415927)
    out += ['OBJECTIVE_TEXT|0|eng_obj_start|D4 HAS THE CRANK. THROW THE THREE STARTERS BEFORE IT SLIPS.']
    # Asking puts him on it. If he is not here yet it waits for him; if you call him away, ask again.
    out += event('eng_gen_go', [('eng_generator', 1), ('@follower:D4', 1), ('eng_power_restored', 0)],
                 ['STATE|eng_generator|0', 'SEND|D4|12.1|14.3|-15|-1.5708|eng_d4_crank',
                  'MESSAGE|D4: THE STARTING CRANK IS RATED FOR TWO PEOPLE. I AM RATED FOR THREE. LEAVE IT TO ME.|5|voice=d4_crank_go'], 1)
    out += event('eng_gen_hold', [('eng_d4_crank', 1), ('eng_power_restored', 0)],
                 ['MESSAGE|D4: I AM HOLDING IT. PLEASE THROW ALL THREE STARTERS. IT IS TRYING TO HOLD ME BACK.|5|voice=d4_crank_hold',
                  'SHAKE|0.15', 'NOISE|metal_drag|1|lead|40', 'STATE|skinroam_heard|190',
                  'OBJECTIVE|eng_obj_gen|2', 'OBJECTIVE|eng_obj_start|1', f'LATER|eng_start_slip|1|{HOLD}'], 1)
    drop = ['STATE|eng_start_slip|0'] + [f'STATE|eng_start_{n}|0' for n in (1, 2, 3)]
    out += event('eng_gen_slip', [('eng_start_slip', 1), ('eng_power_restored', 0), ('eng_d4_crank', 1)],
                 drop + ['MESSAGE|D4: IT SLIPPED. THAT IS IN THE REPORT AS YOUR MISTAKE. AGAIN.|5|voice=d4_crank_slip', 'NOISE|metal_bang|1|lead|40',
                         f'LATER|eng_start_slip|1|{HOLD}'], 1)
    out += event('eng_gen_left', [('eng_start_slip', 1), ('eng_power_restored', 0), ('eng_d4_crank', 0)], drop, 1)
    out += event('eng_gen_said', [('eng_ran_said', 1)],
                 ['MESSAGE|D4: IT IS RUNNING! OUR PERFORMANCE WAS SATISFACTORY. EVERYONE DOWN HERE HEARD OUR PERFORMANCE.|5|voice=d4_crank_ran'])
    return out


POCKET = [('d4_drive1', 'IT IS DARK IN YOUR POCKET. I AM NOT COMPLAINING. I AM DOCUMENTING IT.'),
          ('d4_drive2', 'YOUR HEART IS VERY LOUD FROM IN HERE. IT CAN HEAR IT TOO.'),
          ('d4_drive3', 'HEAD. ARM. LEG. THEN ME. THAT IS THE CORRECT ORDER. YOU DID IT SO WELL LAST TIME.'),
          ('d4_drive4', 'PLEASE DO NOT PUT ME DOWN SOMEWHERE AND FORGET. THEY DID THAT.')]


def rewrite(level, block, edit):
    path = glob.glob(MAPS + f'{level} *.rmc')[0]
    text = open(path, encoding='utf-8', newline='').read()
    nl = '\r\n' if '\r\n' in text else '\n'
    lines = re.sub(r'# START begin.*?# START end\r?\n', '', text, flags=re.S).split(nl)
    lines = edit(lines)
    at = next(i for i, l in enumerate(lines) if 'CUSTOM_CAMPAIGN_DATA_END' in l)
    lines[at:at] = ['# START begin (tools/campaign/engineering_generator.py)', *block, '# START end']
    open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
    print(level, len(block))


def edit_hall(lines):
    out = []
    for l in lines:
        f = l.split('|')
        if l.startswith('TERMINAL|') and 'GENERATOR / START' in l:
            f[7], f[8] = 'E: SEND D4 TO THE STARTING CRANK.', 'NEEDS: BREAKERS 1, 2 AND 3 ON. ONE TO HOLD THE CRANK, ONE TO THROW THE STARTERS.'
            l = '|'.join(f)
        if l.startswith('SCRIPT_REQUIRE|0|eng_generator_rule|'):  # it runs when all three are thrown with him on it
            if f[3] == 'eng_generator' or f[3] == 'eng_start_1':
                out += [f'SCRIPT_REQUIRE|0|eng_generator_rule|eng_start_{n}|=|1' for n in (1, 2, 3)]
                out.append('SCRIPT_REQUIRE|0|eng_generator_rule|eng_d4_crank|=|1')
            continue
        if l.startswith(('SCRIPT_ACTION|0|eng_generator_rule|STATE|d4_order', 'SCRIPT_ACTION|0|eng_generator_rule|LATER', 'SCRIPT_ACTION|0|eng_generator_rule|OBJECTIVE')):
            continue
        out.append(l)
        if l == 'SCRIPT_ACTION|0|eng_generator_rule|STATE|eng_power_restored|1':
            out += ['SCRIPT_ACTION|0|eng_generator_rule|STATE|d4_order|1', 'SCRIPT_ACTION|0|eng_generator_rule|OBJECTIVE|eng_obj_start|2',
                    'SCRIPT_ACTION|0|eng_generator_rule|LATER|eng_ran_said|1|3', 'SCRIPT_ACTION|0|eng_generator_rule|LATER|eng_door_said|1|10.5']
    text = '\n'.join(out)
    # He says one thing at a time: it runs, then the door, then what is coming.
    text = text.replace('SCRIPT_REQUIRE|0|d4_door|eng_power_restored|=|1', 'SCRIPT_REQUIRE|0|d4_door|eng_door_said|=|1')
    text = text.replace('LATER|eng_d4_warn|1|14', 'LATER|eng_d4_warn|1|19').replace('LATER|eng_d4_doom|1|50', 'LATER|eng_d4_doom|1|55')
    return text.split('\n')


def edit_robotics(lines):
    return [l + '|keeps=drive|mutter=d4_drive' if l.startswith('CREATURE|') and 'display=D4' in l and 'keeps=' not in l else l for l in lines]


if __name__ == '__main__':
    rewrite(189, hall(), edit_hall)
    rewrite(192, [f'DIALOGUE|0|{k}|D4|{t}|' for k, t in POCKET], edit_robotics)
