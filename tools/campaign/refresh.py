"""What the engine learned after a room was built, brought into the room.

    python tools/campaign/refresh.py --heights DIR [0-67 68-109 180-204] [--dry-run]

The campaign is older than half the engine. This goes through it and, wherever a room already has the reason for it:
  loose     boxes, cans, cones, bins and toolboxes that were scenery become things you can take, throw, float and trip over;
  lamps     a pendant lamp on a stem is a cage lamp on a flex instead, and swings when something goes off under it;
  cables    one or two have come off their tray;
  sound     Chapter 1's machines, switchgear, fans and drains are heard (Chapter 2's already were);
  weather   rust under the valves, damp round the drains and the water, cracks where the trucks go;
  water     colour, clearness and a current where it is going somewhere;
  suits     somebody hung up the ones by the hot end;
  doors     the ones near whatever lives there have been hit;
  attached  clocks, first aid boxes and paintings come off the wall when taken or hit.
--heights is where the lab's fixture-heights tube wrote (RM_WARD=k/n folders under it are fine).

Loose things and lamps are changed where they stand in the file. The rest is one block between two REFRESH comments, and
running it again replaces only that. Run it after set_dressing.py, which puts its boxes back as scenery.
"""
import argparse, glob, json, math, os, random, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from floor_history import MAPS, DATA_END, model_names, num, fmt
from set_dressing import Room

BEGIN, STOP = '# REFRESH begin (tools/campaign/refresh.py)', '# REFRESH end'
LOOSE = {'prop_cardboard_box', 'prop_cardboard_box_open', 'store_jerrycan', 'store_toolbox', 'urb_cone', 'dress_bucket', 'trash_can', 'home_trash_can',
         'dress_garbage_bag', 'lab_potted_plant', 'coffee_machine', 'med_crash_cart', 'med_wheelchair', 'crt_monitor', 'keyboard', 'mug', 'binder',
         'mine_hard_hat', 'item_dosimeter', 'item_walkie', 'lab_scope_monitor', 'lab_field_meter', 'desk_phone', 'med_vitals_monitor', 'pc_tower',
         'lab_desk_lamp', 'packing_crate', 'office_paper_stack', 'store_wooden_crate'}
DENTS = {'store_jerrycan', 'store_toolbox', 'home_trash_can', 'trash_can', 'dress_bucket'}
MOST = 170  # loose things in a map. Chapter 2 has had 157 in one since the summer and nobody noticed
WATER = {5: ('0.5', '0', '1.6', '#2F6F6A', '', ''), 6: ('', '', '0.8', '#2C3326', '', ''), 9: ('', '', '0.3', '#3A3A1C', '', '0.3'),
         30: ('', '', '1.2', '#31443F', '', ''), 33: ('', '', '3', '#2B6F78', '0.4', ''), 38: ('', '', '0.7', '#2A3028', '', ''),
         47: ('0.3', '0', '4', '#2F6A72', '', ''), 48: ('1.1', '0', '0.9', '#37402E', '', '0.5'), 49: ('', '', '0.5', '#2D2F1F', '', ''),
         50: ('', '', '2.2', '#35564F', '0.8', '0.2'), 51: ('', '', '2.2', '#35564F', '0.8', '0.2')}
WET_ROOMS = {48, 49, 50, 51}
SUITS = {3: 2, 32: 2, 64: 2, 65: 4}
# What is heard, by what stands there: sound, gain, how far, how many a map, whether it needs the power.
HEARD = [({'transformer', 'pwr_switchgear_cabinet', 'pwr_tall_switch_cabinet', 'pwr_control_cabinet'}, 'static_electrical', .24, 6, 2, True),
         ({'pwr_air_handler', 'extraction_fan', 'pwr_duct_fan_unit'}, 'fan_large', .42, 12, 2, True),
         ({'pwr_vent_grille', 'vent'}, 'vent_airflow', .34, 8, 2, True),
         ({'compressor', 'pwr_circulation_pump', 'mine_dewatering_pump', 'pwr_diesel_genset', 'converter'}, 'mechanical', .32, 9, 2, True),
         ({'med_floor_drain', 'pipe_riser'}, 'water_drip', .4, 7, 1, False),
         ({'lab_sample_fridge', 'metro_vending', 'vending_machine', 'water_cooler'}, 'air_conditioner', .2, 4.5, 1, True),
         ({'med_fluoro_light', 'ceiling_lamp'}, 'fluorescent', .2, 5, 1, True),
         ({'electrical_cabinet', 'pwr_breaker_panel'}, 'static_electrical', .16, 4, 1, True)]
OFFICE = r'OFFICE|ADMINISTRAT|PERSONNEL|SECURITY|MANIFEST|LOAD CONTROL|ACCESS CONTROL|OPERATIONS|AID STATION|CHECKPOINT|DECONTAM'
HEAVY = r'FREIGHT|WAREHOUSE|RECEIVING|TRANSFER|DEPOT|CARGO|YARD|STORES|FABRICATION|FOUNDRY|LIFT'


def heights(folder):
    out = {}
    for f in glob.glob(os.path.join(folder, '**', 'fixture-heights.txt'), recursive=True):
        m = None
        for line in open(f):
            w = line.split()
            if w[0] == 'MAP':
                m = out[int(w[1])] = {'z': []}
            elif w[0] == 'CEIL':
                m['cells'] = [tuple(int(v) / 100 for v in c.split(',')) for c in w[2:]]
            elif len(w) == 3:
                m['z'].append((int(w[1]), float(w[2])))
    return out


SETTLED = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'refresh_settled.json')
KEY = lambda p: '%s,%s,%s' % (p[2], fmt(num(p, 3)), fmt(num(p, 4)))


def learn(folder, made):
    """The lab woke every prop and waited (its props-settle tube). What was knocked aside by its own neighbours lies where it
    ended up; what fell off something, or left at speed, was never a loose thing and goes back to being scenery."""
    rows, m = {}, None
    for f in glob.glob(os.path.join(folder, '**', 'props-settle.txt'), recursive=True):
        for line in open(f):
            w = line.split()
            if w[0] == 'MAP': m = rows[int(w[1])] = []
            elif len(w) == 12: m.append([float(v) for v in w])
    out = {}
    for chunk, things in made.items():
        for at, key, lamp in things:
            v = rows[chunk][at]
            d, dz = math.hypot(v[5] - v[2], v[6] - v[3]), abs(v[7] - v[4])
            if lamp is None:   # it was loose already: a dish that floated over its trolley since the summer
                if (d > .02 or dz > .02) and d < .25 and dz < .3 and v[11] < .4 and abs(v[9]) + abs(v[10]) < .4: out.setdefault(str(chunk), {})[key] = [round(q, 4) for q in v[5:11]]
                continue
            if d > .3 or dz > .15 or v[11] > .5 or (not lamp and abs(v[9]) + abs(v[10]) > .4): out.setdefault(str(chunk), {})[key] = 'stay'
            elif not lamp and (d > .01 or dz > .01): out.setdefault(str(chunk), {})[key] = [round(q, 4) for q in v[5:11]]
    return out


def over(p, z, recs, tops):
    """Something that stays put stands on this. Take it away and that hangs in the air, so it stays put too."""
    x, y, w, d, h = (num(p, i) for i in (3, 4, 6, 7, 8))
    c, s = abs(math.cos(num(p, 9))), abs(math.sin(num(p, 9)))
    hw, hd = (w * c + d * s) / 2, (w * s + d * c) / 2
    return any(abs(b[4] - (z + h)) < .06 and b[0] < x + hw - .02 and b[2] > x - hw + .02 and b[1] < y + hd - .02 and b[3] > y - hd + .02 for b in tops)


CRACKED = {96, 97, 98, 102}
HUNG_UP = {'lab_wall_clock', 'med_wall_clock', 'med_first_aid_box', 'art_painting_1', 'art_painting_2', 'art_painting_3', 'art_painting_4', 'art_painting_5', 'art_painting_6'}   # on a nail, so they come off it


def refresh(chunk, lines, names, high, settled, made):
    log = {}
    recs = [l.split('|') for l in lines]
    fixture = [i for i, p in enumerate(recs) if p[0] == 'FIXTURE']
    if len(fixture) != len(high['z']):
        raise SystemExit('map %d has %d fixtures, the lab saw %d. Run the tube again.' % (chunk, len(fixture), len(high['z'])))
    z_of = {i: high['z'][k][1] for k, i in enumerate(fixture)}
    name = lambda p: names.get(int(num(p, 2)), '')
    plain = lambda p: len(p) >= 11 and not any('=' in v for v in p[11:]) and (len(p) < 13 or p[12] in ('', '1')) and (len(p) < 14 or p[13] in ('', '0')) and len(p) < 15
    loose_now = sum(p[0] == 'CLUTTER' for p in recs)
    want = [i for i in fixture if name(recs[i]) in LOOSE and plain(recs[i]) and num(recs[i], 5) > -.05]
    # Something plugged into it, or a pane of glass that belongs to it: it is an instrument, not a box.
    wired = {int(p[18]) for p in recs if p[0] == 'LEAD' and len(p) > 18 and p[18].isdigit()} | {int(p[13]) for p in recs if p[0] == 'BREAKABLE' and len(p) >= 15 and p[13].isdigit()}
    want = [i for i in want if fixture.index(i) not in wired and settled.get(KEY(recs[i])) != 'stay']
    want = [i for i in want if name(recs[i]) != 'packing_crate' or max(num(recs[i], 6), num(recs[i], 7)) <= .75]
    # What stays: anything with something fixed on it.
    while True:
        tops = []
        for i in fixture:
            if i in want: continue
            p = recs[i]
            c, s = abs(math.cos(num(p, 9))), abs(math.sin(num(p, 9)))
            hw, hd = (num(p, 6) * c + num(p, 7) * s) / 2, (num(p, 6) * s + num(p, 7) * c) / 2
            tops.append((num(p, 3) - hw, num(p, 4) - hd, num(p, 3) + hw, num(p, 4) + hd, z_of[i]))
        for p in recs:
            if p[0] == 'PICKUP': tops.append((num(p, 3) - .1, num(p, 4) - .1, num(p, 3) + .1, num(p, 4) + .1, num(p, 5)))
            if p[0] == 'STRUCT': tops.append((num(p, 2), num(p, 3), num(p, 4), num(p, 5), num(p, 6)))
        kept = [i for i in want if not over(recs[i], z_of[i], recs, tops)]
        if len(kept) == len(want): break
        want = kept
    want = set(sorted(want, key=lambda i: num(recs[i], 5))[:max(0, MOST - loose_now)])   # what is at hand first
    log['loose'] = len(want)
    # Lamps on stems.
    lamps, stems = {}, set()
    cage = names.index('mine_cage_lamp') if isinstance(names, list) else next(k for k, v in names.items() if v == 'mine_cage_lamp')
    for i in fixture:
        p = recs[i]
        if name(p) != 'pendant_lamp' or not plain(p): continue
        x, y, z = num(p, 3), num(p, 4), z_of[i]
        lit = [j for j, q in enumerate(recs) if q[0] == 'LIGHT' and math.hypot(num(q, 2) - x, num(q, 3) - y) < .35 and abs(num(q, 4) - z) < .9 and (len(q) <= 26 or q[26] in ('', '-1')) and (len(q) < 19 or q[18] in ('', '-1'))]
        stem = [j for j, q in enumerate(recs) if q[0] == 'PIPE' and math.hypot(num(q, 2) - x, num(q, 3) - y) < .1 and math.hypot(num(q, 4) - x, num(q, 5) - y) < .1 and num(q, 7) < .06 and min(num(q, 6), num(q, 8)) < z + num(p, 8) + .15 and max(num(q, 6), num(q, 8)) > z + num(p, 8) + .03]
        if len(stem) != 1: continue
        top = max(num(recs[stem[0]], 6), num(recs[stem[0]], 8))
        # Two bulbs in one shade, or a drop too long to be a flex: the stem stays, and gets a lamp that was made to hang from one.
        if settled.get(KEY(p)) == 'stay' or len(lit) > 1 or not .4 < top - z - num(p, 8) < 6 or (lit and lit[0] in [v[0] for v in lamps.values()]):
            p[2], p[6:9] = str(cage), ['0.2', '0.2', '0.36']
            log['stems'] = log.get('stems', 0) + 1
            continue
        lamps[i] = (lit[0] if lit else None, top)   # (dead ones swing as well)
        stems.add(stem[0])
    log['lamps'] = len(lamps)
    # Everything in its own place in the file, and everybody who counts props or fixtures counts them again.
    r = random.Random(chunk * 7919)
    clutter, fixed, order, where, out = {}, {}, 0, 0, []
    old_c = old_f = 0
    for i, p in enumerate(recs):
        if p[0] == 'CLUTTER':
            if len(p) >= 14 and p[2] == '7': made.append((order, 'c' + p[7] + ',' + ','.join(p[3:6]), None))
            clutter[old_c] = order; old_c += 1; order += 1
        elif p[0] == 'FIXTURE':
            if i in want or i in lamps:
                where_new = order; order += 1
                made.append((where_new, KEY(p), i in lamps))
                fixed[old_f] = -1
                if i in lamps: lamps[i] += (where_new,)
            else:
                fixed[old_f] = where; where += 1
            old_f += 1
    prop_of = {v[0]: v[2] for v in lamps.values() if v[0] is not None}
    added = []
    beasts = [(num(p, 3), num(p, 4)) for p in recs if p[0] == 'CREATURE']
    for i, p in enumerate(recs):
        if i in stems: continue
        if p[0] == 'DOOR' and not any(v.startswith('battered=') for v in p):
            across, along = (num(p, 2) + num(p, 3)) / 2, num(p, 4)
            x, y = (along, across) if num(p, 21) == 1 else (across, along)
            hit = r.random()
            if hit < .5 and any(math.hypot(x - a, y - b) < 9 for a, b in beasts):
                p = p + ['battered=%d' % (2 if hit < .08 else 1)]
                log['doors'] = log.get('doors', 0) + 1
        if p[0] == 'FIXTURE' and i not in want and i not in lamps and (name(p) in HUNG_UP or (chunk == 80 and name(p) == 'med_extinguisher')) and fixture.index(i) not in wired and not any(v.startswith('attached=') for v in p):
            p = p + ['attached=yes']
            log['attached'] = log.get('attached', 0) + 1
        if i in want or i in lamps:
            z = z_of[i] + (.004 if i in want else 0)
            q = ['CLUTTER', p[1], '7', p[3], p[4], fmt4(z), fmt4(-num(p, 9)), p[2], p[6], p[7], p[8], '0', '0', '#0']
            if i in want and KEY(p) in settled: q[3:7], q[11:13] = [fmt4(v) for v in settled[KEY(p)][:4]], [fmt4(v) for v in settled[KEY(p)][4:]]
            if i in want and name(p) in DENTS and r.random() < .3: q.append('battered=%d' % (2 if r.random() < .2 else 1))
            if i in lamps:
                # pendant_lamp is a wall lamp, bent arm and all; on a flex it hung from thin air. The cage lamp has an eye on top.
                q[7:11] = [str(cage), '0.2', '0.2', '0.36']
                q.append('mass=2.5')
                top = z_of[i] + .355
                added.append('JOINT|0|rope|%d|-1|%s|%s|%s|%s|%s|%s|radius=0.009' % (lamps[i][2], p[3], p[4], fmt4(top), p[3], p[4], fmt4(lamps[i][1])))
            out.append('|'.join(q)); continue
        if p[0] == 'CLUTTER' and len(p) >= 14 and p[2] == '7' and 'c' + p[7] + ',' + ','.join(p[3:6]) in settled:
            v = settled['c' + p[7] + ',' + ','.join(p[3:6])]
            p[3:7], p[11:13] = [fmt4(q) for q in v[:4]], [fmt4(q) for q in v[4:]]
            log['settled'] = log.get('settled', 0) + 1
        if p[0] == 'JOINT':
            for k in (3, 4):
                if int(p[k]) >= 0: p[k] = str(clutter[int(p[k])])
        elif p[0] == 'LIGHT':
            if i in prop_of:
                named = [v for v in p if '=' in v]
                p = [v for v in p if '=' not in v] + [''] * 27
                p = p[:26] + [str(prop_of[i])] + named
            elif len(p) > 26 and re.fullmatch(r'\d+', p[26]): p[26] = str(clutter[int(p[26])])
        elif p[0] == 'LEAD':
            if len(p) > 13 and re.fullmatch(r'\d+', p[13]): p[13] = str(clutter[int(p[13])])
            if len(p) > 18 and re.fullmatch(r'\d+', p[18]):
                if fixed[int(p[18])] < 0: raise SystemExit('map %d: a test lead is plugged into something that is loose now' % chunk)
                p[18] = str(fixed[int(p[18])])
        elif p[0] == 'BREAKABLE' and len(p) >= 15 and p[13] != '-1':
            if fixed[int(p[13])] < 0: raise SystemExit('map %d: a pane belongs to something that is loose now' % chunk)
            p[13] = str(fixed[int(p[13])])
        out.append('|'.join(p))
    if chunk in WATER:
        for i, l in enumerate(out):
            if l.startswith('WATER|') and '=' not in l:
                out[i] = l + ''.join('|%s=%s' % (k, v) for k, v in zip(('current', 'heading', 'clarity', 'colour', 'waves', 'foam'), WATER[chunk]) if v)
    # The cracks round the crystals were half a metre wide. A tall wall keeps its weather in twelve heights a metre and a
    # half apart, so all that came through was the knot in the pattern, every 1.6 m, like birds on a wire.
    if chunk in CRACKED:
        kept = []
        for i, line in enumerate(out):
            q = line.split('|')
            if q[:3] != ['WEAR', '0', '4'] or len(q) < 11: continue
            c = [(float(q[3 + k]) + float(q[5 + k])) / 2 for k in (0, 1)] + [(float(q[9]) + float(q[10])) / 2]
            dot = math.dist((float(q[3]), float(q[4]), float(q[9])), (float(q[5]), float(q[6]), float(q[10]))) < .3
            if dot and any(math.dist(c, k) < 1.6 for k in kept): out[i] = None; continue
            kept.append(c)
            q[7], q[8] = fmt(max(2., num(q, 7))), '0.9'
            out[i] = '|'.join(q)
        out[:] = [line for line in out if line is not None]
        log['cracks'] = len(kept)
    return out, added, log


# Suppressors, beside what somebody already thought worth leaving there. Few: it changes a room.
QUIET = {4: (3.35, 21.6, None), 8: (8.4, 2., -4), 14: (3.25, 20.6, -25), 33: (21.35, 8., -6), 68: (5.48, 15.37, -11.25), 90: (19.4, 19.09, -11.25)}
# Clinic doors with a pane in them: you may look before you walk in. So may they.
GLAZED = {(71, '7.9', '9.9'), (71, '10.400001', '9.9'), (71, '12.8', '9.9'), (71, '15.2', '9.9'), (72, '3.8', '8.9'), (72, '3.8', '14.1')}


def glazed(chunk, line):
    p = line.split('|')
    if p[0] != 'DOOR' or (chunk, p[2], p[4]) not in GLAZED: return line
    p[1:] = p[1:] + [''] * (19 - len(p))
    p[18] = '4'
    return '|'.join(p)


def fmt4(v):
    return ('%.4f' % v).rstrip('0').rstrip('.')


def extras(chunk, lines, names, high, title, has_sound):
    """The block: what is heard, what hangs, what has stained."""
    r, rnd, out, log = Room(lines, names), random.Random(chunk * 104729), [], {}
    cells = high['cells']
    at = lambda x, y: cells[min(95, max(0, int(y * 4))) * 96 + min(95, max(0, int(x * 4)))]
    things = [(names.get(int(num(p, 2)), ''), num(p, 3), num(p, 4), num(p, 5), num(p, 8), p) for p in r.recs if p[0] == 'FIXTURE' and (len(p) < 13 or p[12] != '0')]
    lights = [p for p in r.recs if p[0] == 'LIGHT']
    if chunk < 68 and not has_sound:
        spots = []
        def power(x, y):
            near = min(lights, key=lambda p: math.hypot(num(p, 2) - x, num(p, 3) - y), default=None)
            if near and len(near) > 11 and near[11] and math.hypot(num(near, 2) - x, num(near, 3) - y) < 7 and (len(near) < 14 or near[13] in ('', '0')):
                return '|0|8|8|%s|%s' % (near[11], near[12] if len(near) > 12 and near[12] else '1')
            return ''
        for kinds, sound, gain, reach, most, powered in HEARD:
            n = 0
            for t, x, y, b, h, p in things:
                if t not in kinds or n >= most or len(spots) >= 9 or not (0 < x < 24 and 0 < y < 24): continue
                if any(math.hypot(x - a, y - c) < (4 if s != sound else 8) for a, c, s in spots): continue
                z = at(x, y)[0] + b + min(1.5, h / 2)
                out.append('AMBIENT|0|%s|%s|%s|%s|%s|%s%s' % (sound, fmt(x), fmt(y), fmt(z), fmt(gain), fmt(reach), power(x, y) if powered else ''))
                spots.append((x, y, sound)); n += 1
        for p in lights:
            if num(p, 17) >= .2 and sum(s == 'light_buzz' for _, _, s in spots) < 2 and not any(math.hypot(num(p, 2) - a, num(p, 3) - c) < 4 for a, c, _ in spots):
                out.append('AMBIENT|0|light_buzz|%s|%s|%s|0.22|4.5%s' % (fmt(num(p, 2)), fmt(num(p, 3)), fmt(num(p, 4)), power(num(p, 2), num(p, 3))))
                spots.append((num(p, 2), num(p, 3), 'light_buzz'))
        for p in r.recs:
            if p[0] == 'WATER' and sum(s == 'water_drip' for _, _, s in spots) < 2:
                x, y = (num(p, 2) + num(p, 4)) / 2, (num(p, 3) + num(p, 5)) / 2
                out.append('AMBIENT|0|water_drip|%s|%s|%s|0.45|9' % (fmt(x), fmt(y), fmt(num(p, 7) + .3))); spots.append((x, y, 'water_drip'))
        # The building itself, now and then. Not in an office: that is people, and they have gone home.
        open_cells = [(x, y) for y in range(3, 22, 3) for x in range(3, 22, 3) if at(x, y)[1] - at(x, y)[0] > 2.2 and r.tile(x, y) != '#']
        if open_cells and not re.search(OFFICE, title):
            x, y = rnd.choice(open_cells)
            out.append('AMBIENT|0|metal_creak|%d|%d|%s|0.36|16|1|%d|%d' % (x, y, fmt(at(x, y)[1] - .3), rnd.randint(45, 80), rnd.randint(40, 70)))
            if re.search(HEAVY, title):
                x, y = rnd.choice(open_cells)
                out.append('AMBIENT|0|metal_bang|%d|%d|%s|0.26|18|1|%d|%d' % (x, y, fmt(at(x, y)[0] + 2), rnd.randint(90, 150), rnd.randint(60, 120)))
        elif open_cells and len(out) < 2:
            x, y = rnd.choice(open_cells)
            out.append('AMBIENT|0|air_conditioner|%d|%d|%s|0.22|9%s' % (x, y, fmt(at(x, y)[1] - .3), power(x, y)))
        log['sound'] = len(out)
    n = len(out)
    # A cable off its tray, where there is a tray to come off and nobody walks into it every day.
    if chunk < 180 and not re.search(OFFICE + '|MEDICAL|WARD|OBSERVATION|FORECOURT', title):
        runs = [p for p in r.recs if p[0] == 'PIPE' and num(p, 7) <= .1 and abs(num(p, 6) - num(p, 8)) < .05 and math.hypot(num(p, 4) - num(p, 2), num(p, 5) - num(p, 3)) > 3]
        rnd.shuffle(runs)
        got = []
        for p in runs:
            if len(got) >= 2: break
            for _ in range(6):
                k = rnd.uniform(.15, .85)
                x, y, z = num(p, 2) + (num(p, 4) - num(p, 2)) * k, num(p, 3) + (num(p, 5) - num(p, 3)) * k, num(p, 6)
                floor, top = at(x, y)
                if not (.8 < x < 23.2 and .8 < y < 23.2) or not 2.1 < z - floor < 7 or z > top + .05 or any(math.hypot(x - a, y - b) < 6 for a, b in got): continue
                if not r.off_path(x - .1, y - .1, x + .1, y + .1) or not r.clear(x - .1, y - .1, x + .1, y + .1, floor + .3, z - .3): continue
                ends = [(x + .5 * dx, y + .5 * dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)) if at(x + .5 * dx, y + .5 * dy)[1] - at(x + .5 * dx, y + .5 * dy)[0] > 2 and r.clear(x + .5 * dx - .1, y + .5 * dy - .1, x + .5 * dx + .1, y + .5 * dy + .1, floor + .1, z - .3)]
                if not ends: continue
                e = rnd.choice(ends)
                long = z - floor + (.5 if rnd.random() < .45 else -rnd.uniform(.5, 1.3))
                out.append('CLOTH|0|cable|%s|%s|%s|%s|%s|%s|length=%s|radius=0.014|loose=1' % (fmt(x), fmt(y), fmt4(z - num(p, 7)), fmt(e[0]), fmt(e[1]), fmt4(max(floor + .05, z - long)), fmt(long)))
                got.append((x, y)); break
        log['cables'] = len(got)
    # Weather. Only where a room has none: Engineering was done by hand, and better.
    if not any(p[0] == 'WEAR' and num(p, 2) >= 3 for p in r.recs):
        marks = []
        g = r.ground
        def mark(kind, x, y, w, amount, z=None, x2=None, y2=None):
            if len(marks) >= 26 or not (.3 < x < 23.7 and .3 < y < 23.7) or any(m[0] == kind and math.hypot(m[1] - x, m[2] - y) < 1.5 for m in marks): return
            marks.append((kind, x, y))
            out.append('WEAR|0|%d|%s|%s|%s|%s|%s|%s' % (kind, fmt(x), fmt(y), fmt(x2 if x2 is not None else x), fmt(y2 if y2 is not None else y), fmt(w), fmt(amount)) + ('' if z is None else '|%s|%s' % (fmt(z), fmt(z))))
        for t, x, y, b, h, p in things:
            yaw, z = num(p, 9), at(x, y)[0] + b
            if t == 'med_floor_drain': mark(7, x, y, 1.5 + rnd.random() * .9, .85)
            elif t in ('valve_wheel', 'pipe_riser', 'storage_tank', 'tank_system', 'pwr_circulation_pump', 'mine_dewatering_pump', 'med_scrub_sink'): mark(6, x, y, 1.2 + rnd.random() * .8, .85, z + min(h * .5, .8))
            elif t in ('generator', 'compressor', 'pwr_diesel_genset', 'turbine_casing', 'pwr_turbine_housing', 'mine_portable_generator'): mark(5, x, y, max(num(p, 6), num(p, 7)) + 1., .5)
            elif t in ('dumpster', 'dress_garbage_bag', 'home_trash_can'): mark(5, x, y, 1.6, .45)
        for p in r.recs:
            if p[0] == 'WATER' and num(p, 7) - num(p, 6) > .2:
                x1, y1, x2, y2 = (num(p, i) for i in range(2, 6))
                for a, b, c, d in ((x1 - .5, y1, x1 - .5, y2), (x2 + .5, y1, x2 + .5, y2), (x1, y1 - .5, x2, y1 - .5), (x1, y2 + .5, x2, y2 + .5)):
                    if min(a, b, c, d) > .8 and max(a, b, c, d) < 23.2: mark(7, a, b, 1.4, .85, None, c, d)
                if chunk in WET_ROOMS:
                    for _ in range(4):
                        side = rnd.choice(((rnd.uniform(x1, x2), y1 - .4), (rnd.uniform(x1, x2), y2 + .4), (x1 - .4, rnd.uniform(y1, y2)), (x2 + .4, rnd.uniform(y1, y2))))
                        if .9 < side[0] < 23.1 and .9 < side[1] < 23.1 and r.tile(*side) != '#': mark(3, side[0], side[1], .9 + rnd.random() * .6, .45)
        if re.search(HEAVY, title):
            for p in r.recs:
                if p[0] == 'DOOR' and rnd.random() < .7:
                    a, b, y = num(p, 2), num(p, 3), num(p, 4)
                    x, y = (y, (a + b) / 2) if num(p, 21) == 1 else ((a + b) / 2, y)
                    mark(4, x, y, 1.8 + rnd.random(), .45)
        log['weather'] = len(marks)
    for p in range(SUITS.get(chunk, 0)):
        for _ in range(200):
            side, k = rnd.randrange(4), rnd.uniform(2, 22)
            solid = lambda x, y: r.tile(x, y) == '#' or not r.clear(x - .02, y - .02, x + .02, y + .02, at(x, y)[0] + 1, at(x, y)[0] + 2)
            dx, dy = ((1, 0), (-1, 0), (0, 1), (0, -1))[side]
            # In from the open until there is a wall behind it.
            x, y = (rnd.uniform(3, 21), k)
            for _s in range(60):
                if r.tile(x - dx * .1, y - dy * .1) == '#' or not (1 < x < 23 and 1 < y < 23): break
                x -= dx * .1; y -= dy * .1
            else: continue
            x += dx * .2; y += dy * .2
            f, c = at(x, y)
            if c - f < 2.3 or not r.clear(x - .5, y - .5, x + .5, y + .5, f + .05, f + 2.1) or not r.off_path(x - .3, y - .3, x + .3, y + .3, .1) or r.tile(x - dx * .5, y - dy * .5) != '#': continue
            if any(l.startswith('HUNG_SUIT') and math.hypot(num(l.split('|'), 2) - x, num(l.split('|'), 3) - y) < .9 for l in out): continue
            out.append('HUNG_SUIT|0|%s|%s|%s|%s' % (fmt(x), fmt(y), fmt(f + 1.85), fmt4(math.atan2(dy, dx)))); log['suits'] = log.get('suits', 0) + 1; break
    return out, log


def main():
    a = argparse.ArgumentParser()
    a.add_argument('maps', nargs='*', default=['0-109', '179-204'])
    a.add_argument('--heights', required=True)
    a.add_argument('--dry-run', action='store_true')
    a.add_argument('--settled', help='where props-settle wrote, run on what this made: writes refresh_settled.json from it and changes no map')
    o = a.parse_args()
    chunks = [n for m in o.maps for n in range(int(m.split('-')[0]), int(m.split('-')[-1]) + 1)]
    names, high, total, made = model_names(), heights(o.heights), {}, {}
    known = json.load(open(SETTLED)) if os.path.exists(SETTLED) else {}   # (--settled again, on the maps made with it, settles them further)
    for path in sorted(glob.glob(os.path.join(MAPS, '*.rmc'))):
        chunk = int(os.path.basename(path)[:3])
        if chunk not in chunks: continue
        raw = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in raw else '\n'
        lines, keep, inside, ropes = raw.split(nl), [], False, []
        for l in lines:
            if l == BEGIN: inside = True; continue
            if inside:
                if l == STOP: inside = False
                elif l.startswith('JOINT|'): ropes.append(l)   # the lamps' flexes are made once
                continue
            keep.append(l)
        title = os.path.basename(path)[4:-4]
        if chunk not in high: raise SystemExit('no heights for map %d' % chunk)
        body, added, log = refresh(chunk, keep, names, high[chunk], known.get(str(chunk), {}), made.setdefault(chunk, []))
        more, log2 = extras(chunk, body, names, high[chunk], title, any(l.startswith('AMBIENT|') for l in body))
        body = [glazed(chunk, l) for l in body]
        if chunk in QUIET:
            x, y, z = QUIET[chunk]
            more.append('PICKUP|0|10|%s|%s%s|item=suppressor' % (fmt(x), fmt(y), '' if z is None else '|' + fmt4(z + .03)))
        block = ropes + added + more
        end = next(i for i, l in enumerate(body) if DATA_END in l)
        if block: body = body[:end] + [BEGIN] + block + [STOP] + body[end:]
        # Named fields are format 2, and a file has to say so before it uses one.
        start = next(i for i, l in enumerate(body) if 'DATA_START' in l)
        if not any(l.startswith('FORMAT|') for l in body): body.insert(start + 1, 'FORMAT|2')
        new = nl.join(body)
        log.update(log2)
        for k, v in log.items(): total[k] = total.get(k, 0) + v
        if new != raw and not o.dry_run and not o.settled:
            with open(path, 'w', encoding='utf-8', newline='') as f: f.write(new)
        print('%03d %s' % (chunk, ' '.join('%s %d' % kv for kv in log.items() if kv[1])))
    print(total)
    if o.settled:
        got = dict(known)
        for m, v in learn(o.settled, made).items(): got[m] = {**got.get(m, {}), **v}
        with open(SETTLED, 'w', encoding='utf-8', newline='\n') as f: json.dump(got, f, indent=1, sort_keys=True); f.write('\n')
        print('settled: %d moved, %d stay put' % (sum(v != 'stay' for m in got.values() for v in m.values()), sum(v == 'stay' for m in got.values() for v in m.values())))


if __name__ == '__main__':
    main()
