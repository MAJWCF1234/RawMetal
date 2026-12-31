"""Write custom maps/GUIDE.html: how to make a custom map, with diagrams and the Starter Map (old) tour.

  python tools/campaign/make_custom_map_guide.py [--shots]

--shots renders the guide's screenshots first (RawMetal.exe --zone-pack on the Starter
Map) into custom maps/guide/. Without it the existing images are reused. The diagrams
are inline SVG and the tables come from the same data as tools/campaign/make_starter_map.py,
so regenerate both together whenever models are added.
"""
import html, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_starter_map as starter  # noqa: E402

ROOT = starter.ROOT
MAPS = os.path.join(ROOT, 'custom maps')
IMAGES = os.path.join(MAPS, 'guide')
PACK = os.path.join(MAPS, 'Starter Map (old).rmc')

# name, map name, x, y, yaw degrees, pitch, lift: map-local views of the Starter Map (old).
SHOTS = [
    ('welcome', 'Welcome', 12, 2.2, 90, -.05, .3, 'Spawn: the welcome room. Material pillars, stairs, doors, water and pickups.'),
    ('lights', 'Lights', 12, 15, -90, 0, 0, 'Lights: one booth per kind of lamp. Walk in to see each one alone.'),
    ('hazards', 'Hazards', 1.5, 12, 0, -.12, 1.0, 'Hazards: the eight hazard kinds fenced off, with a compactor, smoke, glass and cables.'),
    ('life', 'Life', 12, 8.6, 90, -.1, 0, 'Life: every creature asleep in a pen (they wake if hurt) and every actor body behind.'),
    ('actors', 'Life', 12, 15.2, 90, 0, 0, 'Actor bodies stand in a row, each labelled with its ACTOR visual number.'),
    ('levels', 'Levels', 2.5, 17, -15, .02, .4, 'Levels: a deck (layer 1, 3.5 m) over the ground floor (layer 0), the stair between them.'),
    ('props', 'Props', 12, 1.2, 90, -.25, 1.2, 'Props: every loose object you can pick up and throw, on plinths.'),
    ('medical', 'Medical', 12, 1.2, 90, -.2, 1.0, 'A model row (Medical). The HUD top-left names the model you stand at.'),
    ('industrial', 'Industrial', 12, 1.2, 90, -.1, 2.0, 'Industrial: whole buildings, shown at reduced scale (the sign says by how much).'),
    ('ground', 'Ground paint', 12, 1.5, 90, -.5, 4.0, 'Outdoors: the nine GROUND paints on a TERRAIN_FLAT pad, under the zone sky.'),
    ('terrain', 'Terrain', 2.5, 21, -40, -.06, 1.2, 'Terrain: rolling TERRAIN noise, a plateau and a road levelled with TERRAIN_FLAT.'),
    ('grove', 'Grove', 12, 1.0, 90, -.05, .5, 'Grove: trees and undergrowth as FIXTURE records with base 0, standing on the ground.'),
    ('seams', 'Seams', 12, 7, -90, -.3, 2.5, 'A north-south seam: the dirt strip is the edge between two maps, open on both.'),
    ('seam-ew', 'Seams', 15, 12, 0, -.2, 2.0, 'An east-west seam (dirt strip), and a closed edge (mud) at the far end of the next map.'),
    ('doorway', 'Ground paint', 1.5, 6, -90, .05, .3, 'Indoors to outdoors: the model row keeps its wall, with # tiles, except a doorway.'),
    ('scripts', 'Scripts', 8, 12.5, -90, -.22, 1.0, 'Scripts: three pads ADD to a counter and a MESSAGE shows it; the lamp lights at 3.'),
    ('scripts-vault', 'Scripts', 18.5, 13.5, -90, -.08, .4, 'The vault door opens on the lever AND three crystals: SCRIPT_REQUIRE.'),
    ('scripts-south', 'Scripts', 12, 10.2, 92, -.38, .6, 'Match any (two switches), a repeat doormat, a Huntsman pen (@kills, @remaining) and a gas strip (@health).'),
]

# The Showcase, south of the rooms: the same kind of view, in its own part of the tour.
SHOWCASE_SHOTS = [
    ('show-doors', 'Showcase Doors', 6, 13.6, -90, -6, 0, 'Doors: sliding, grille, hinged left and right, ajar; along Y in the closet walls behind.'),
    ('show-locks', 'Showcase Doors', 17, 9.6, 90, -6, 0, 'The locks (keycard, key, power) and the barred pen a Brute beats down.'),
    ('show-fx', 'Showcase Particles', 7, 11, -90, -4, 0, 'Particles: one plinth per EMITTER preset, each with its own switch.'),
    ('show-light', 'Showcase Light', 4, 10.5, -90, -8, 0, 'Light: a red gel lamp bleeding onto white walls; metals and glass beyond.'),
    ('show-crystals', 'Showcase Light', 19.4, 14.2, 90, -8, 0, 'Resonance crystals glowing cyan on their rock.'),
    ('show-dead', 'Showcase Dead and Blood', 6.5, 11, -90, -8, 0, 'The dead: bodies over a table edge and down a stair settle where they fall.'),
    ('show-blood', 'Showcase Dead and Blood', 6.5, 12.5, 90, -8, 0, 'A creature of each fluid asleep in a pen: blood, goo, ichor.'),
    ('show-predator', 'Showcase Predator', 12.5, 12.5, -90, -6, 0, 'Predator: a Chimera hunter and the man it comes for, behind glass.'),
    ('show-shapes', 'Showcase Shapes', 12, 1.8, 90, -10, 0, 'Shapes: the ten newest PRIM kinds at full size: roof wedge, pyramid, spire, buttresses, pillars, bevelled blocks, spiral stair, culvert, curved wall, catwalk.'),
    ('show-building', 'Showcase Shapes', 11.5, 14.0, 30, -6, 0, 'A building of overlapping prims in four materials, its buried faces culled: clean seams.'),
]
SHOWCASE = [  # room, what stands in it, what to do
    ('Doors', 'Sliding, grille (leaf 1), hinged left and right, painted panel (leaf 2), one ajar (open 0.4); three along Y (axis 1) in the closet walls; '
     'locks 1-3; a barred door with strength 90.',
     'Take the keycard at the desk and the key off the board; flip DOOR POWER. WAKE THE BRUTE and stand back: it beats the pen door down.'),
    ('Particles', 'Every EMITTER preset (CampaignKit.h): steam leak and jet, smoke, sparks, dust in a lamp shaft, drips, spray, fire, toxic pool, '
     'ceiling grit, arc glow, the old plume, and a steam jet on a timed window.',
     "Each plinth's terminal switches its emitter off and on (state sc_fx_NAME, inverted). Shoot the ROW \"B\" barrel for blast smoke."),
    ('Light', 'Lamps only where placed: a red gel in a white booth (colour bleed), steel and copper, two glass panes, clear and murky WATER, '
     'a white corner no lamp reaches (bounce only), resonance crystals on rock.', 'Walk round it; the floor is wet (MAP wetness 0.35).'),
    ('The Dead and Blood', 'Bodies (ACTOR clip 4, phase 1) over a table edge, on a stair, across a step and on the floor: they settle as ragdolls. '
     'Pens with a creature of each fluid: blood, goo, ichor.', 'Shoot them (health 60): tinted squibs, mist and pools. Ammo in the aisle.'),
    ('Machine', 'The cursed equipment (CREATURE kind 8), dormant; a live electrode band (HAZARD 0) between it and the aisle.',
     'MACHINE POWER wakes it; it comes for you and shorts out on the band. ELECTRODES cuts the band. Rounds spark off it; it bleeds oil.'),
    ('Predator', 'A Chimera with a hunter name (sc_beast) and a prey (ACTOR 0) in a glass pen, a run behind it.',
     'RELEASE: it takes the man and feeds. Shoot it (the glass breaks first): badly hurt, it runs for the run and is gone; sc_beast counts it.'),
    ('Shapes', 'The ten newest PRIM kinds at full size, every kind in miniature in the Builder\'s palette order behind a full-size arch, and a building of '
     'overlapping prims: a stone base, brick walls and buttresses, a concrete arch, bands and roof slab, a copper dome.',
     'Climb the spiral stair, walk the catwalk and through the culvert. Look at the building\'s seams: where prims overlap only what shows is drawn.'),
    ('Sound and the Dead Room', 'AMBIENT beds (mode 0), now-and-then sounds (mode 1) and a PA line on a state (mode 2) in a hall with REVERB 0.6 / 4.5 s and '
     'music cue 6; south of it a curtained room with REVERB 0.04 / 0.2 s and music cue 11 (silence).',
     'PA TEST plays the line; walk between the two rooms to hear the reverb and the score change.'),
]

SECTION_ROWS = [('WELCOME, LIGHTS, HAZARDS, LIFE', 0)]

CSS = """
body{background:#15171a;color:#d8dade;font:15px/1.55 'Segoe UI',Arial,sans-serif;margin:0}
main{max-width:1060px;margin:0 auto;padding:28px 34px 80px}
h1{font-size:34px;margin:0 0 4px;letter-spacing:.04em}h2{margin-top:46px;border-bottom:2px solid #3c8cd8;padding-bottom:4px}
h3{margin-top:28px;color:#9fc8f0}a{color:#7fb8f0}code,pre{font-family:Consolas,monospace;background:#22262b;border-radius:4px}
code{padding:1px 5px}pre{padding:12px 14px;overflow-x:auto;line-height:1.4;border-left:3px solid #3c8cd8}
table{border-collapse:collapse;margin:10px 0 18px;width:100%}td,th{border:1px solid #33383f;padding:4px 8px;text-align:left;vertical-align:top}
th{background:#22262b}tr:nth-child(even) td{background:#1a1d21}.lede{color:#a9adb5;font-size:17px}
figure{margin:18px 0}figcaption{color:#9aa0a8;font-size:13px;margin-top:4px}img{max-width:100%;border-radius:4px}
.shots{display:grid;grid-template-columns:1fr 1fr;gap:14px}.note{background:#1f2a36;border-left:3px solid #3c8cd8;padding:8px 14px;margin:12px 0}
.warn{background:#362222;border-left:3px solid #d84030;padding:8px 14px;margin:12px 0}nav a{margin-right:14px}
svg text{font-family:Consolas,monospace}
"""


def esc(s):
    return html.escape(str(s))


# ---- diagrams -----------------------------------------------------------------------------------
def svg(w, h, body):
    return '<svg viewBox="0 0 %d %d" width="100%%" style="max-width:%dpx;background:#1b1e22;border-radius:6px">%s</svg>' % (w, h, w, body)


def text(x, y, s, size=13, fill='#d8dade', anchor='start', weight='normal'):
    return '<text x="%g" y="%g" font-size="%g" fill="%s" text-anchor="%s" font-weight="%s">%s</text>' % (x, y, size, fill, anchor, weight, esc(s))


def rect(x, y, w, h, fill, stroke='none', rx=3):
    return '<rect x="%g" y="%g" width="%g" height="%g" fill="%s" stroke="%s" rx="%g"/>' % (x, y, w, h, fill, stroke, rx)


def arrow(x1, y1, x2, y2, color='#e0b030', width=2):
    return ('<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="%s" stroke-width="%g" marker-end="url(#ah)"/>' % (x1, y1, x2, y2, color, width))


DEFS = '<defs><marker id="ah" markerWidth="10" markerHeight="8" refX="9" refY="4" orient="auto"><path d="M0,0 L10,4 L0,8 z" fill="#e0b030"/></marker></defs>'


def folder_diagram():
    b = DEFS
    rows = [(0, 'DepthWorks/', 'the folder you unzipped', '#3c8cd8'),
            (1, 'DepthWorks.exe', 'the game', '#d8dade'),
            (1, 'RawMetal-custom-maps.txt', 'written by the game: OK or ERROR per map file', '#e0b030'),
            (1, 'custom maps/', 'PUT MAP FILES HERE', '#50b060'),
            (2, 'Starter Map (old).rmc', 'the debug world: every part, lined up', '#d8dade'),
            (2, 'GUIDE.html', 'this guide', '#d8dade'),
            (2, 'guide/', 'pictures for this guide (ignored by the game)', '#8a9099'),
            (2, 'My Map.rmc', 'yours: any name ending in .rmc', '#50b060')]
    y = 34
    for depth, name, note, color in rows:
        x = 24 + depth * 34
        if depth: b += '<path d="M%g %g V%g H%g" stroke="#4a5058" fill="none"/>' % (x - 20, y - 22, y - 5, x - 6)
        icon = '#c8a050' if name.endswith('/') else '#7a8088'
        b += rect(x, y - 15, 16, 13, icon, rx=2) + text(x + 24, y - 4, name, 14, color, weight='bold') + text(430, y - 4, note, 13, '#9aa0a8')
        y += 30
    return svg(900, y, b)


def script_diagram():
    """An event left to right: when it is checked, what must hold, what it does."""
    b = DEFS
    cols = [(14, 'WHEN', '#3c8cd8', ['SCRIPT_TRIGGER where', 'box: you stand in it', 'map: anywhere on its map', 'campaign: on any map']),
            (250, 'IF', '#e0b030', ['SCRIPT_EVENT requireState', '+ SCRIPT_REQUIRE x 8', 'state = != < <= > >=', '@kills @remaining', '@health @map',
                                    'match all (AND) / any (OR)']),
            (486, 'THEN', '#50b060', ['SCRIPT_ACTION x 16', 'STATE   ADD  (counters)', 'ITEM    TAKE (keys)', 'MESSAGE "{state} left"',
                                      'OBJECTIVE CHECKPOINT', 'SHAKE COMPLETE']),
            (722, 'AGAIN?', '#d860a0', ['repeat 0: once ever', 'repeat 1: each time the', 'gates turn true again', '(re-arms when they fail)'])]
    for x, title, color, lines in cols:
        b += rect(x, 14, 220, 186, color + '26', color, 6) + text(x + 110, 38, title, 17, color, 'middle', 'bold')
        for k, line in enumerate(lines):
            b += text(x + 12, 64 + k * 22, line, 12.5)
        if x < 722: b += arrow(x + 221, 107, x + 235, 107)
    b += text(14, 226, 'Every frame, for every armed event: WHEN you are in its scope and IF its gates pass, THEN its actions run in order.', 13, '#9aa0a8')
    return svg(956, 240, b)


def anatomy_diagram():
    b = ''
    blocks = [('META_LEVEL_NAME: My Map ...', 'header: free text, ignored', '#30343a', 1),
              ('--- CUSTOM_CAMPAIGN_DATA_START ---', 'start marker (exact)', '#3c8cd8', 1),
              ('CAMPAIGN|My Map|0', 'name shown in CUSTOM MAPS, start map', '#50b060', 1),
              ('MAP|0|First room|0|0|12|12|0|0|3.5|...', 'map 0: origin, spawn, ceiling, open edges', '#c8a050', 1),
              ('LAYER|0|0|Floor|0|0', 'a floor level', '#c8a050', 1),
              ('ROW|0|0|0|########################', '24 rows of 24 tiles', '#c8a050', 3),
              ('STRUCT|... FIXTURE|... LIGHT|... ZONE|...', 'everything in map 0', '#9070d0', 3),
              ('MAP|1|Second room|24|0|...', 'map 1 sits beside it (origin 24,0)', '#c8a050', 1),
              ('...', '', '#30343a', 1),
              ('--- CUSTOM_CAMPAIGN_DATA_END ---', 'end marker (exact)', '#3c8cd8', 1)]
    y = 12
    for line, note, color, h in blocks:
        hh = 22 * h
        b += rect(14, y, 470, hh - 4, color + '40', color) + text(24, y + 15, line, 13)
        if note: b += text(500, y + 15, '< ' + note, 13, '#9aa0a8')
        y += hh
    return svg(900, y + 8, b)


def coordinate_diagram():
    s, ox, oy = 15, 60, 40
    b = DEFS
    for i in range(25):
        c = '#3a4048' if i % 6 else '#56606c'
        b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="%s"/>' % (ox + i * s, oy, ox + i * s, oy + 24 * s, c)
        b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="%s"/>' % (ox, oy + i * s, ox + 24 * s, oy + i * s, c)
    for i in (0, 6, 12, 18, 24):
        b += text(ox + i * s, oy - 6, i, 11, '#9aa0a8', 'middle') + text(ox - 8, oy + i * s + 4, i, 11, '#9aa0a8', 'end')
    b += arrow(ox, oy + 24 * s + 22, ox + 90, oy + 24 * s + 22) + text(ox + 96, oy + 24 * s + 26, '+x (east)', 13, '#e0b030')
    b += arrow(ox - 34, oy, ox - 34, oy + 90) + text(ox - 46, oy + 110, '+y', 13, '#e0b030')
    b += text(ox + 12 * s, oy - 22, 'north edge (y = 0)', 12, '#9aa0a8', 'middle')
    b += text(ox + 12 * s, oy + 24 * s + 48, 'south edge (y = 24)', 12, '#9aa0a8', 'middle')
    # a STRUCT box, a FIXTURE and a spawn
    b += rect(ox + 3 * s, oy + 4 * s, 5 * s, 2 * s, '#9070d080', '#9070d0', 0) + text(ox + 3 * s, oy + 4 * s - 4, 'STRUCT 3 4 8 6', 11, '#c0a8f0')
    b += '<circle cx="%g" cy="%g" r="6" fill="#50b060"/>' % (ox + 12 * s, oy + 18 * s) + text(ox + 12 * s + 10, oy + 18 * s + 4, 'spawn 12 18', 11, '#90d0a0')
    b += rect(ox + 16 * s, oy + 9 * s, 2 * s, 1.2 * s, '#c8a05080', '#c8a050', 0) + text(ox + 16 * s, oy + 9 * s - 4, 'FIXTURE at 17 9.6', 11, '#e0c080')
    # yaw compasses
    def compass(cx, cy, title, labels):
        out = text(cx, cy - 78, title, 13, '#d8dade', 'middle', 'bold') + '<circle cx="%g" cy="%g" r="52" fill="none" stroke="#4a5058"/>' % (cx, cy)
        for dx, dy, lab in labels:
            out += arrow(cx, cy, cx + dx * 46, cy + dy * 46) + text(cx + dx * 66, cy + dy * 66 + 4, lab, 12, '#e0b030', 'middle')
        return out
    b += compass(560, 140, 'spawn, LIGHT, ACTOR yaw', [(1, 0, '0'), (0, 1, '1.571'), (-1, 0, '3.142'), (0, -1, '-1.571')])
    b += compass(560, 330, 'SIGN, TERMINAL yaw', [(0, 1, '0'), (0, -1, '3.142'), (-1, 0, '-1.571'), (1, 0, '1.571')])
    b += text(450, 420, 'Yaw is in radians. Arrows show the way', 12, '#9aa0a8') + text(450, 436, 'the thing faces on this top-down plan.', 12, '#9aa0a8')
    return svg(720, oy + 24 * s + 64, b)


def tiles_diagram():
    rows = ['##########', '#........#', '#..C..B..#', '#........#', '#..T.....#', '##########']
    colors = {'#': '#6a6f78', '.': '#2c3036', 'C': '#c8a050', 'B': '#d84030', 'T': '#3c8cd8', '=': '#9070d0'}
    s, ox, oy = 30, 20, 20
    b = ''
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            b += rect(ox + x * s, oy + y * s, s - 2, s - 2, colors[ch], rx=2) + text(ox + x * s + s / 2 - 1, oy + y * s + 19, ch, 13, '#111' if ch != '.' else '#6a707a', 'middle', 'bold')
    legend = [('#', 'wall: solid from the floor to the ceiling'), ('.', 'floor (or nothing, on an upper layer)'),
              ('C', 'crate block, 0.6 m high'), ('B', 'explosive barrel, 1.1 m'), ('T', 'tank block, 2.6 m'),
              ('=', 'walkable deck: upper layers with thickness > 0')]
    for k, (ch, note) in enumerate(legend):
        y = oy + k * 30
        b += rect(360, y, 26, 26, colors[ch], rx=2) + text(373, y + 18, ch, 13, '#111', 'middle', 'bold') + text(396, y + 18, note, 13)
    b += text(ox, oy + 6 * s + 22, 'ROW|0|0|2|#..C..B..#  ... each real row is exactly 24 characters', 12, '#9aa0a8')
    return svg(900, oy + 6 * s + 34, b)


def heights_diagram():
    b = DEFS
    gx, gy, k = 70, 270, 52       # ground line, metres to pixels
    b += '<line x1="40" y1="%d" x2="860" y2="%d" stroke="#8a9099" stroke-width="2"/>' % (gy, gy)
    b += '<line x1="40" y1="%d" x2="860" y2="%d" stroke="#56606c" stroke-dasharray="6 4"/>' % (gy - 4.5 * k, gy - 4.5 * k)
    b += text(46, gy - 4.5 * k - 6, 'ceiling (the MAP ceiling field, e.g. 4.5)', 12, '#9aa0a8') + text(46, gy + 18, 'floor = layer elevation (0)', 12, '#9aa0a8')
    for m in range(5):
        b += text(30, gy - m * k + 4, '%d m' % m, 11, '#6a707a', 'end')
    # STRUCT
    b += rect(120, gy - 1.4 * k, 70, 1.4 * k, '#9070d080', '#9070d0', 0) + text(155, gy - 1.4 * k - 8, 'STRUCT', 12, '#c0a8f0', 'middle')
    b += text(200, gy - 1.4 * k + 4, 'top 1.4', 11, '#c0a8f0') + text(200, gy - 4, 'bottom 0', 11, '#c0a8f0')
    # plinth + FIXTURE
    b += rect(330, gy - .75 * k, 90, .75 * k, '#56606c', '#8a9099', 0) + rect(345, gy - 1.3 * k, 60, .55 * k, '#c8a05090', '#c8a050', 0)
    b += text(375, gy - 1.3 * k - 8, 'FIXTURE', 12, '#e0c080', 'middle') + text(430, gy - .75 * k + 4, 'base 0.75 (stands on the plinth)', 11, '#e0c080')
    b += text(430, gy - 1.3 * k + 10, 'height 0.55: top at 1.3', 11, '#e0c080')
    # light
    b += '<circle cx="680" cy="%g" r="9" fill="#e0b030"/>' % (gy - 4.3 * k) + text(664, gy - 4.3 * k + 4, 'LIGHT z 4.3 (just under the ceiling)', 11, '#e0b030', 'end')
    # sign
    b += rect(620, gy - 1.9 * k, 90, .5 * k, '#3c8cd8', '#7fb8f0', 2) + text(665, gy - 1.6 * k, 'SIGN z 1.65', 11, '#fff', 'middle')
    b += text(560, gy - 2.4 * k, 'z is the centre of the sign', 11, '#7fb8f0')
    b += text(46, gy + 40, 'Heights are metres above the BOTTOM layer of the map. One-layer maps: above the floor.', 13)
    return svg(900, gy + 54, b)


def record_diagram(record, labels):
    parts = record.split('|')
    b, x, y = '', 14, 30
    for k, p in enumerate(parts):
        w = 9 * max(len(p), 1) + 12
        color = ['#3c8cd8', '#50b060', '#c8a050', '#d84030', '#9070d0', '#e0b030'][k % 6]
        b += rect(x, y, w, 26, color + '50', color) + text(x + w / 2, y + 18, p, 13, '#fff', 'middle', 'bold')
        if k < len(labels) and labels[k]:
            ly = y + 46 + (k % 3) * 18
            b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="%s"/>' % (x + w / 2, y + 26, x + w / 2, ly - 12, color)
            b += text(x + w / 2, ly, labels[k], 11, color, 'middle')
        x += w + 4
    return svg(max(900, x + 20), 130, b)


def grid_diagram(index):
    maps = index['maps']
    cols = max(m['col'] for m in maps) + 1; rows = max(m['row'] for m in maps) + 1
    s, ox, oy = 128, 20, 20
    b = ''
    colors = {'Welcome': '#3c8cd8', 'Lights': '#e0b030', 'Hazards': '#d84030', 'Life': '#50b060', 'Levels': '#40b8c0', 'Props': '#9070d0',
              'Ground paint': '#8aa040', 'Terrain': '#8aa040', 'Grove': '#8aa040', 'Seams': '#8aa040'}
    for i, m in enumerate(maps):
        x, y = ox + m['col'] * s, oy + m['row'] * 46
        base = m['name'].rstrip('0123456789 ')
        show = base.startswith('Showcase ')
        color = '#e07838' if show else colors.get(base, '#56606c')
        b += rect(x, y, s - 4, 42, color + '60', color) + text(x + 6, y + 16, (m['name'][9:] if show else m['name'])[:19], 11, '#fff', weight='bold')
        b += text(x + 6, y + 33, 'map %d  %d,%d' % (i, 24 * m['col'], 24 * m['row']), 10, '#c8ccd2')
    tx = ox + cols * s + 10
    b += '<circle cx="%g" cy="%g" r="5" fill="#50b060"/>' % (ox + 12 / 24 * (s - 4), oy + 6) + text(tx, oy + 26, '< you spawn in Welcome. Rooms run east.', 12, '#9aa0a8')
    b += text(tx, oy + 46 + 26, '< each set of models is one row; walk south', 12, '#9aa0a8')
    b += text(tx, oy + 92 + 26, '< Props, and the SHOWCASE (orange) east of it', 12, '#e07838')
    b += text(tx, oy + 138 + 26, '  models: the corridor along their west side', 12, '#9aa0a8')
    last = max(m['row'] for m in maps if m['name'] in ('Ground paint', 'Seams')) if any(m['name'] == 'Seams' for m in maps) else None
    if last is not None:
        b += text(tx, oy + (last - 1) * 46 + 26, '< outdoors: ground paint, terrain, a grove', 12, '#9aa0a8')
        b += text(tx, oy + last * 46 + 26, '< seams: one of each kind, signed', 12, '#9aa0a8')
    return svg(max(900, tx + 330), oy + rows * 46 + 10, b)


def levels_diagram():
    """Side view of one map with two layers: what the Levels room builds."""
    b = DEFS
    gy, k, ox, kx = 300, 34, 60, 30          # ground line, metres to pixels (up), metres to pixels (across)
    X = lambda m: ox + m * kx
    Y = lambda z: gy - z * k
    b += rect(X(0), Y(7.5), 24 * kx, 7.5 * k, '#1f2329', '#3a4048', 0)
    b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="#8a9099" stroke-width="3"/>' % (X(0), gy, X(24), gy)
    b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="#56606c" stroke-dasharray="6 4"/>' % (X(0), Y(7.5), X(24), Y(7.5))
    b += text(X(.3), Y(7.5) - 6, 'MAP ceiling 7.5', 12, '#9aa0a8')
    b += rect(X(23), Y(7.5), kx, 7.5 * k, '#6a6f78', rx=0) + text(X(23.5), Y(3.9), '#', 14, '#111', 'middle', 'bold')
    for x1, x2 in ((12, 16), (18, 23)):
        b += rect(X(x1), Y(3.5), (x2 - x1) * kx, .25 * k, '#9070d0', '#c0a8f0', 0)
    b += text(X(16.5) + 15, Y(3.5) - 8, "hole: '.'", 11, '#c0a8f0', 'middle')
    b += text(X(19), Y(3.5) - 8, "'=' tiles", 12, '#c0a8f0', 'middle')
    for i in range(18):                     # the stair, rising east from x 6 to the deck edge at x 12
        z = 3.5 * (i + 1) / 18
        b += rect(X(6 + i / 3), Y(z), kx / 3 + .5, z * k, '#c8a05070', rx=0)
    b += text(X(7.5), Y(1.2), 'STAIR', 12, '#e0c080', 'middle', 'bold') + text(X(7.5), Y(.6), '0 to 3.5', 11, '#e0c080', 'middle')
    b += rect(X(19.3), Y(3.5 + .75), 1.4 * kx, .75 * k, '#c8a05090', '#c8a050', 0) + text(X(20), Y(4.6), 'base 3.5', 11, '#e0c080', 'middle')
    b += rect(X(19.3), Y(.75), 1.4 * kx, .75 * k, '#c8a05090', '#c8a050', 0) + text(X(20), Y(1.1), 'base 0', 11, '#e0c080', 'middle')
    b += text(X(24) + 12, Y(3.5) + 4, 'LAYER 1: elevation 3.5, thickness 0.25', 12, '#c0a8f0')
    b += text(X(24) + 12, Y(3.5) + 22, '(the walking surface is at 3.5;', 11, '#9aa0a8') + text(X(24) + 12, Y(3.5) + 36, ' the slab hangs 0.25 below it)', 11, '#9aa0a8')
    b += text(X(24) + 12, gy + 4, 'LAYER 0: elevation 0, thickness 0', 12, '#d8dade')
    b += text(X(24) + 12, Y(7.5) + 4, "'#' walls on layer 0 run up to the ceiling", 11, '#9aa0a8')
    b += text(X(0), gy + 26, 'x = 0 (west)', 11, '#6a707a') + text(X(24), gy + 26, 'x = 24 (east)', 11, '#6a707a', 'end')
    return svg(1100, gy + 40, b)


def stitch_diagram():
    """Four maps from above, joined edge to edge: what the open flags mean."""
    b = DEFS
    s, ox, oy = 9, 110, 50                 # pixels per metre
    maps = [(0, 0, 'map 0', '0 0', (0, 1, 0, 1)), (1, 0, 'map 1', '24 0', (0, 1, 1, 0)),
            (0, 1, 'map 2', '0 24', (1, 0, 0, 1)), (1, 1, 'map 3', '24 24', (1, 0, 1, 0))]
    for c, r, name, origin, (n, so, w, e) in maps:
        x, y = ox + c * 24 * s, oy + r * 24 * s
        b += rect(x, y, 24 * s, 24 * s, '#2c3036', '#56606c', 0)
        b += text(x + 12 * s, y + 12 * s - 6, name, 15, '#fff', 'middle', 'bold') + text(x + 12 * s, y + 12 * s + 14, 'origin ' + origin, 12, '#9aa0a8', 'middle')
        for flag, on, (tx, ty, anchor) in (('openN', n, (x + 12 * s, y + 16, 'middle')), ('openS', so, (x + 12 * s, y + 24 * s - 8, 'middle')),
                                           ('openW', w, (x + 6, y + 12 * s + 40, 'start')), ('openE', e, (x + 24 * s - 6, y + 12 * s + 40, 'end'))):
            b += text(tx, ty, '%s=%d' % (flag, on), 11, '#50b060' if on else '#d84030', anchor)
        for side, on in (('n', n), ('s', so), ('w', w), ('e', e)):
            if on: continue
            x1, y1, x2, y2 = {'n': (x, y, x + 24 * s, y), 's': (x, y + 24 * s, x + 24 * s, y + 24 * s),
                              'w': (x, y, x, y + 24 * s), 'e': (x + 24 * s, y, x + 24 * s, y + 24 * s)}[side]
            b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="#d84030" stroke-width="4"/>' % (x1, y1, x2, y2)
    mid = ox + 24 * s
    b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="#50b060" stroke-width="4" stroke-dasharray="10 6"/>' % (mid, oy, mid, oy + 48 * s)
    b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="#50b060" stroke-width="4" stroke-dasharray="10 6"/>' % (ox, oy + 24 * s, ox + 48 * s, oy + 24 * s)
    b += text(mid, oy - 12, 'east-west seam (x = 24)', 13, '#50b060', 'middle', 'bold')
    b += text(ox - 8, oy + 24 * s + 4, 'north-south seam', 13, '#50b060', 'end', 'bold') + text(ox - 8, oy + 24 * s + 20, '(y = 24)', 12, '#50b060', 'end')
    b += arrow(ox - 60, oy + 40, ox - 60, oy + 110) + text(ox - 60, oy + 128, 'south', 11, '#e0b030', 'middle')
    tx = ox + 48 * s + 40
    for k, line in enumerate(['A seam is walkable when BOTH maps open it:', '  map 0 openE=1  and  map 1 openW=1', '  map 0 openS=1  and  map 2 openN=1',
                              '', 'The edge tiles on both sides must be floor (.).', 'A wall (#) in that row or column closes', 'that part of the seam, like a wall.',
                              '', 'Red edges are closed: openX=0, or no map', 'there. Indoors draw them as # walls;', 'outdoors the flag alone stops you.',
                              '', 'Origins are multiples of 24 so maps touch', 'exactly; overlapping maps fail to load.']):
        b += text(tx, oy + 14 + k * 20, line, 13, '#d8dade' if line and not line.startswith('  ') else '#9fc8f0')
    return svg(tx + 380, oy + 48 * s + 20, b)


def terrain_diagram():
    """Side profile of the outdoor ground: noise, a flat pad with its blend, and an indoor seam."""
    import math
    b = DEFS
    gy, k, ox, kx = 210, 22, 40, 11
    X = lambda m: ox + m * kx
    Y = lambda z: gy - z * k
    def height(m):
        noise = 1 + 2.5 * (.6 * math.sin(m / 9.5) + .4 * math.sin(m / 3.7 + 1))
        for a, c, h, blend in ((0, 6, 0, 8), (40, 52, 3.5, 5)):
            d = max(a - m, 0, m - c)
            t = max(0.0, 1 - d / blend)
            t = t * t * (3 - 2 * t)
            noise = noise * (1 - t) + h * t
        return noise
    pts = ' '.join('%g,%g' % (X(m / 2), Y(height(m / 2))) for m in range(0, 145))
    b += '<polygon points="%g,%g %s %g,%g" fill="#4a5a3a" stroke="#8aa040" stroke-width="2"/>' % (X(0), gy + 60, pts, X(72), gy + 60)
    for z, label in ((1, 'base 1'), (3.5, 'base + amplitude'), (-1.5, 'base - amplitude')):
        b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="#56606c" stroke-dasharray="5 4"/>' % (X(0), Y(z), X(72), Y(z)) + text(X(72) + 6, Y(z) + 4, label, 11, '#9aa0a8')
    b += rect(X(-3.5), Y(3), 3.5 * kx, 3 * k, '#3a4048', '#8a9099', 0) + text(X(-1.75), Y(3) - 6, 'indoor map', 11, '#9aa0a8', 'middle')
    b += text(X(3), Y(0) - 8, 'TERRAIN_FLAT 0', 11, '#e0b030', 'middle') + text(X(3), Y(0) + 16, '(meets the floor)', 10, '#e0b030', 'middle')
    b += text(X(46), Y(3.5) - 26, 'TERRAIN_FLAT 3.5, blend 5', 11, '#e0b030', 'middle')
    b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="#e0b030" stroke-width="3"/>' % (X(40), Y(3.5), X(52), Y(3.5))
    b += arrow(X(35), Y(5.3), X(38), Y(3.9)) + text(X(30), Y(5.6), 'blend: the slope back to the noise', 10, '#e0b030', 'middle')
    tree = X(62)
    hz = Y(height(62))
    b += '<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="#6a5030" stroke-width="5"/>' % (tree, hz, tree, hz - 46)
    b += '<circle cx="%g" cy="%g" r="18" fill="#3c6a30"/>' % (tree, hz - 54) + text(tree, hz - 80, 'FIXTURE base 0', 11, '#90d0a0', 'middle')
    b += text(tree, hz + 18, 'stands on the ground here', 10, '#90d0a0', 'middle')
    b += text(X(0), gy + 82, 'Outdoor maps: every height (base, z, bottom, top) is measured from the ground under the thing, not from 0.', 13)
    return svg(X(72) + 140, gy + 96, b)


# ---- record reference ---------------------------------------------------------------------------
RECORDS = [
    ('Campaign and maps', [
        ('FORMAT|version', 'The map format, as the first record of the file: <code>FORMAT|2</code> turns on named fields, names, custom properties and prefabs (section 9). '
         'A file without it is version 1 and loads exactly as it always did. A build refuses a file whose version is newer than it reads.'),
        ('CAMPAIGN|name|startMap', 'Once per file. The name appears in the CUSTOM MAPS menu; startMap is the map you spawn in.'),
        ('MAP|index|name|originX|originY|spawnX|spawnY|spawnZ|environment|ceiling|ambient|skybox|openN|openS|openW|openE|lift[|residency|floorMaterial|music|spawnYaw|spawnPitch|startUnarmed|hazeR|hazeG|hazeB|hazeDensity|wetness|view]',
         'One per map, numbered 0, 1, 2... with no gaps. origin places the 24 x 24 m map in the world: maps touch at multiples of 24. '
         'spawn is in map metres. environment 0 indoor, 1 outdoor. ceiling is the absolute ceiling height (indoors). ambient 0-1 is the base light (0.3 is a good start). '
         'skybox: industrial_night indoors; outdoors zone_overcast, brutal_wasteland or any sky in the Outdoors section\'s list, which also switches on the campaign TERRAIN. '
         'openN/S/W/E 1 lets you walk across that edge into the neighbouring map. lift 0. '
         'Optional tail: residency -1, floorMaterial 0 concrete / 1 carpet, music 0 (the original track; 1-10 the area scores; 11 Silence, no score at all), spawnYaw radians, spawnPitch, startUnarmed 0/1. '
         'haze R G B (0-1) and density (0-0.1) give the map its own air: 0.01 is enough for lamps to hang cones of light in it. '
         'wetness 0-1 is how damp the floors are: a sheen and puddles that reflect the lamps (0.5 in the Lights hall); leave the haze fields empty to set only wetness. view is how far the map is seen, 20-1500 metres (empty: the engine default, 70 m; 110 m under the open sky): a megastructure across a gulf sets it long, and its haze is the darkness the distance fades into (see Brutalist City).'),
        ('SURFACE|map|wall|floor|ceiling', 'Wall, floor and ceiling finish for the whole map; -1 keeps the default. See the surface table.'),
        ('MATERIAL|map|slot|name|base|red|green|blue|tint|brightness|contrast|shine|metal|glow|bumps|size[|weather|dirt|wet|red2|green2|blue2|two|world|seamless|stretch]',
         'A material of your own for this map: a built-in finish (base, a STRUCT material number) repainted. slot 200-247 is the number you then use as a STRUCT, PRIM, STAIR or LAYER material. red, green and blue 0-255 are the dye and tint 0-1 how much of it takes. brightness and contrast 0-3 (1 leaves them alone), shine, metal and glow 0-1, bumps 0-3 and size 0.1-8, how big the pattern is. Optional tail, all together: weather, dirt and wet 0-1; red2, green2, blue2 a second dye for the dark parts and two 0-1 how much of it takes; world 1 lines the pattern up with the world so neighbouring blocks continue it; seamless 1 hides the tile edges; stretch 1 measures the pattern along slopes and curves so it does not smear. The Campaign Builder\'s Material maker writes it.'),
        ('LAYER|map|layer|name|elevation|thickness', 'A floor level. Layer 0 is the ground (elevation 0, thickness 0). Upper layers use thickness > 0 and = tiles for walkable deck. Upper # cells form walls from that layer to the map ceiling; upper . and _ cells stay empty.'),
        ('ROW|map|layer|row|24 characters', 'One line of the tile grid, row 0 (north) to 23 (south). Exactly 24 characters: see the tile diagram.')]),
    ('Outdoors (campaign-wide, world metres)', [
        ('TERRAIN|seed|base|amplitude|scale|roughness', 'The ground of every outdoor map. seed picks the pattern; base is the mean height (-28 to 26); amplitude how far hills rise and dip from it (0-28), and the two together stay between -29 and 28; '
         'scale the metres between hills (6-400); roughness 0 smooth to 0.9 craggy. One per file. With FORMAT|2, <code>fine=1</code> keeps every height as it comes out; without it each metre of ground is rounded to a whole metre, as it always was.'),
        ('TERRAIN_FLAT|x1|y1|x2|y2|height|blend', 'Levels the ground inside the box to height, sloping back to the noise over blend metres. Use for roads, building pads, and wherever an outdoor map meets an indoor one (height 0). World metres: map origin + map x, y.'),
        ('TERRAIN_SCULPT|x|y|cols|rows|offsets', 'Raised and lowered ground, as the Campaign Builder\'s Terrain brushes write it: a grid of cols x rows one-metre cells from world metre x, y (whole numbers; the Builder writes one 24 x 24 grid per map, at its origin). '
         'offsets lists each cell\'s height change row by row in decimetres (whole numbers, -300 to 300), comma separated; N*v repeats v N times (<code>24*0,5,8,22*0</code>). '
         'The change holds at each cell\'s centre and blends between centres; it is added after the TERRAIN noise and the TERRAIN_FLAT pads, and without <code>fine=1</code> on the TERRAIN the ground still rounds to whole metres. At most 4096 cells a record.'),
        ('TERRAIN_CUT|x1|y1|x2|y2|bottom[|top]', 'A hole with straight sides in the land: a cellar, a lift shaft, a dock. World metres; bottom is the height of its floor. Without a top it is open to the sky; with one, the ground over that height stays, as a roof. '
         '1 to 96 m a side and at least 1 m deep, up to 256 of them. The sides are bare earth: line them with STRUCT (fixed=1).'),
        ('CAVE|op|x1|y1|z1|x2|y2|z2|radius|rough|strength', 'The underground, as the Campaign Builder Cave tool writes it: tunnels and caverns carved into the TERRAIN (world metres; heights absolute, -12 to 20). op <b>carve</b> digs a rough-walled tunnel radius metres round the line from x1,y1,z1 to x2,y2,z2 (both ends the same: a cavern), its floor flat 0.6 radius under the line; <b>fill</b> puts rock back in the same shape; <b>move</b> pulls the rock and air round x1,y1,z1 to x2,y2,z2, falling off over radius; <b>smooth</b> evens the walls round x1,y1,z1; <b>flatten</b> levels a floor at z1 round x1,y1. rough 0-1 (0.35 if left out) roughens the walls; strength 0-1 (1) is how far a move, smooth or flatten goes. Strokes apply in the order written; where one breaks the surface the hillside opens in a cave mouth. The rock is drawn with the stone of the mine pack, the player walks it, and under its roof the light of the sky does not reach. Give a FIXTURE, CLUTTER, CREATURE, PICKUP, LIGHT, EMITTER, SIGN, HUNG_SUIT or TERMINAL <code>cave=1</code> to stand it on the cave floor under it. At most 4096; radius 0.5-8 m, a stroke at most 64 m.'),
        ('GROUND|x1|y1|x2|y2|kind|edge', 'Paints the ground: 0 short grass, 1 leafy grass, 2 clover, 3 wild, 4 dry dirt, 5 forest litter, 6 gravel, 7 mud, 8 meadow. edge 0-8 metres of soft border.'),
        ('HORIZON|depth|spacing|rise|model,model,...', 'What can be seen past the edge and never reached: a strip depth metres deep (0 to 1500), one model every spacing metres (2 to 200), climbing rise metres on the way out (below 0 it falls away). Alone it is grass and woods round every outdoor map on the land. With set=NAME it is for the maps that say horizon=NAME, indoors or out, and its named fields make it a cavern with a roof, a city of lit towers, or the ground of another world. Trees and plants are drawn as their far pictures, anything else as itself; past 150,000 triangles a map, some solid models are left out. Set the map\'s View distance (MAP view) as far as you want it seen. The Builder\'s Map menu writes one for you under Past the edge.'),
        ('STORM|calmMs|warningMs|stormMs|damage|ash', 'An ash storm cycle for the whole campaign: calm, a warning, then a storm doing damage per second to anyone outside a SHELTER. ash 0-1 is the haze between storms.'),
        ('SHELTER|map|x1|y1|x2|y2|bottom|top', 'Map metres. Under this box the storm does no harm. Heights are from the ground at its centre.'),
        ('MULTIPLAYER|deathmatch=1|coop=1|dmmap=-1|maxplayers=8|fraglimit=20|timelimit=10|friendlyfire=0', 'Multiplayer for the whole campaign, in named fields only (needs <code>FORMAT|2</code>; one per file). '
         'deathmatch and coop turn each mode on (1) or off (0); dmmap is the map a deathmatch plays on (-1 the start map); maxplayers 2-16; fraglimit 0-999 frags wins (0 none); '
         'timelimit 0-120 minutes (0 none); friendlyfire 1 lets co-op players hurt each other. Leave a field out and its default (shown) stands. '
         'downed=bleed changes what no health means in co-op (and alone): you bleed for bleed=60 seconds, a teammate\'s medkit stops it, and after that you lie where you fell until somebody drags you to a med bay (STATION). respawn, the default, brings a dead player back in a moment. '
         'stamina=SECONDS is how long anybody can run flat out before they have to walk (0, the default, for ever). bots=0 to 15 puts that many computer players in a deathmatch and botskill=0 to 2 says how well they aim (the host can change both before starting). '
         'With no MULTIPLAYER record every mode is on. The Campaign Builder\'s Multiplayer page writes it.'),
        ('SHIFT|start=shift_start|seconds=600|quota=100|counts=ore_in|warnings=3|lost=shift_lost|chase=150|called=ORE', 'A working day for the campaign, in named fields only (one per file). When the state start is set the clock runs for seconds; what the drop-offs added to the state counts is held against quota. A miss is a warning; at that many warnings the state lost is set, which wakes anything that sleeps on it (a CREATURE\'s wakeState). '
         'called is what the counter calls it. Scripts can read shift_on, shift_left (seconds), shift_number, shift_warned and shift_made (1: the last quota was met). While lost is set nobody bleeds, med bays are off, and it ends when one person is left standing or after chase seconds (0: no limit). Then it is GAME OVER on every screen and the campaign starts again from the first day. Leave lost out and the last warning goes straight to GAME OVER. jobs is how many of the TASK records are handed out in one shift (0 to 10; 2). If the whole crew is down during a shift, collection units (the four-legged robots) drag everybody to the nearest med bay: healed, shift over, one warning. Whoever is still down when a shift ends is fetched the same way for nothing. Somebody who joins a shift with a person already down waits for the next one. In co-op the host\'s game saves the run after every shift, and offers to go on with it the next time they host this file.'),
        ('DECISION|map|id|x|y|z', 'A place where somebody makes up their mind. Whoever comes within radius picks one of the CHOICEs with the same id and does it. who is everybody, players (the computer ones), guards or creatures; again is how long before the same one thinks here again. z is the height of the floor. Guards think on their round and creatures when nothing is wrong; computer players also in the middle of a hunt.'),
        ('CHOICE|map|id|do|x|y|z|yaw', 'One thing to do from the DECISION with this id. do is walk, run, wait (go there and stand), hide (go there and crouch), look (stay put and turn that way) or leave (carry on). chance is how likely it is beside the others (1; 3 is three times as likely), only is always, hurt, fit, hunting or calm, when is a switch it needs, sets a switch it throws on arriving. yaw is the way they face there, in radians.'),
        ('CHASE|map|name|creature|state', 'Something that comes along behind you, down a duct, a crawlspace or a corridor. While state is set, the CREATURE whose name= is creature leaves whatever it was doing and comes along the line its CHASE_POINTs draw, on all fours, reaching for whoever is hindmost on it. It cannot be killed there; a shot makes it flinch, less each time. slow and fast are its speeds in metres a second (a person crawls at 1.65), near and far the gaps between which it goes from one to the other, so it is always close and seldom there. hurts is what a grab costs. When done is set, or it reaches the end, it is over: ends=breaks leaves it dead there, ends=stops lets it go. At most 16 on a map.'),
        ('CHASE_POINT|map|name|x|y|z', 'The next bend in the CHASE called name, walked in the order they are written (at most 64). z is the height of what it crawls on, absolute, so the line can go down a shaft. The Campaign Builder\'s Chase tool writes these a click at a time.'),
        ('SHIFT_SAY|when=start|words=SUPERVISOR: GOOD MORNING|voice=shift_start_1', 'What whoever runs the place says at one moment of a shift, in named fields only (at most 64 in a file). when is '
         'start, quota (it has just been reached), minute (one left), met, missed, down (somebody is), fetch (everybody is), lost (the last warning), outlast (somebody lived) or over. About the store, between shifts: spend (there is credit and nobody has been near it for 45 seconds), store (somebody comes to a shelf), bought (sells=ITEM: only when it is that), short (they cannot afford it); and closed (they try it while a shift is on). About the TASKs: done and late. '
         'words, up to 112 characters, go up on every screen; voice is a recorded take and is heard by everybody, guests too. Several lines for one moment take turns, a shift each. '
         'The game\'s own notices (the quota, the warnings) come first, and store talk comes last, each kind once between two shifts. The Campaign Builder\'s Multiplayer page writes these.'),
        ('TASK|goal=THREE CRATES ON THE PAD|words=SUPERVISOR: THREE CRATES ON THE PAD, PLEASE|does=pad_loaded|pays=20|seconds=70', 'A job on the side, handed out during a shift one at a time, in named fields only (at most 32 in a file). goal is what the screen says under the clock, words what is said over the speakers and voice its recorded take. '
         'It is done when the state does reaches count (1), and pays that much credit on the spot; it is taken back after seconds (75). when is a state that has to be on for it to be asked at all, again=1 lets it come up on another day even if it has been done (the state is put back to 0). The first comes about a quarter of a minute into a shift. The Campaign Builder\'s Multiplayer page writes these.'),
        ('SPAWN|map=0|x=12|y=12|z=0|yaw=90|team=0', 'Where a match player starts, in named fields only: map, then x, y in that map\'s metres (0-24), z the floor they stand on (as the MAP spawn height), '
         'yaw in degrees (0 east, 90 south) and team (0 any, 1-4). map, x and y are needed. At most 64. A deathmatch map with fewer than 4 finds more spots on open floor itself. '
         'The Campaign Builder\'s Spawn tool places them.')]),
    ('Building', [
        ('STRUCT|map|x1|y1|x2|y2|bottom|top|rail|material[|solid|shape|facing]', 'A box: walls, floors, platforms, plinths. x1<x2, y1<y2 in map metres; bottom/top are heights. rail 1 draws it as a thin railing. solid 0 lets you walk through it. shape 0-7 draws a ramp, column, arch, vault, dome, strut or roundel in the box, 12-20 a roof wedge, spire, pyramid, spiral stair, culvert, buttress, bevelled block, eight-sided pillar or curved wall (usually written by PRIM), facing 0-3 its quarter turn. Material 53 is a light shaft: god rays falling on the slant through the box, from its top on the side away from facing down to the floor on the facing side, drawn as soft glowing cards; it is never solid and stops no light, sight or round (pick it in the Block tool, R turns it).'),
        ('PRIM|map|kind|x|y|z|w|d|h|facing|material[|solid]', 'A ready-made building part, centred at x,y and standing on z. w runs across it, d along its facing, h up; '
         'facing 0 +y (south), 1 +x (east), 2 -y (north), 3 -x (west) is the way it rises or opens. Give 0 for a size and it takes the default, sized for the 1.6 m player. '
         'Ramps, columns, arches, vaults, domes, struts, roundels and the new roof wedges, spires, pyramids, spiral stairs, culverts, buttresses, bevelled blocks, eight-sided pillars and curved walls are true curved or sloped shapes with invisible collision boxes inside; the rest are built from STRUCT boxes. '
         'Where prims and boxes overlap, the faces buried inside another solid are not drawn and faces lying flush are drawn once, so a building made of overlapping prims in several materials reads as one piece with clean seams. '
         'With FORMAT|2: hand= (spiral), rails= (catwalk, ladder), thick= (curved wall, culvert, tapered round wall), tilt= and lean= (tilted slab), top=, waist=, foot= and arc= (tapered round wall). '
         'Outdoors z is measured from the ground, unless fixed=1 says it is a height of its own. Kinds and defaults are in the value tables; see them all in the Architecture rooms and the Showcase Shapes room.'),
        ('STAIR|map|x1|y1|x2|y2|bottom|top|steps|alongY|ascending[|openUnderside|tread|rails]', 'A flight of steps inside the box. alongY 1 climbs along y, ascending 1 rises toward the larger coordinate. Optional open underside, tread thickness (0.12) and side rails.'),
        ('DOOR|map|left|right|y|z|entry|transfer|swinging|needClear|sign[|state|value|control|swing|maxOpen|open|opening|leaf|label|locked|axis|hinge|strength|lock|follow]', 'A door across x left..right at y (use a tile line + 0.5, between # tiles); with axis 1 it stands in a wall that runs north-south instead, across y left..right at x = the y field. swinging 0 slides, 1 swings. needClear 1 keeps it shut until the map\'s creatures are dead; state/value lock it until a state is set. transfer 1 makes it the exit to the next chapter, entry 1 the door you arrive through: leave both 0. sign 0. Optional: control 1 waits for the plant\'s control release; swing 1 or -1 is the side a swinging leaf opens to; maxOpen 0-1 how far it opens; open 0-1 how open it starts and opening 1 if it starts opening. leaf 0 the standard leaf, 1 a steel grille you can see and hear through (sliding doors), 2 a clean painted panel, 3 a panelled wooden door (swinging doors): fire takes it, and in a minute or so it is a doorway, 4 the standard leaf with a pane in its upper half (swinging doors): everybody sees through it, and a shot, a fist or a thrown thing breaks it. With the pane out, sound and rounds go through, and anybody can reach in and open it if its lock is 0 or 2 (a keycard reader or a dead power release keeps it shut). label names it in the prompt (GATE gives E / OPEN GATE). locked is what the prompt says while it is locked (TIME LOCK / 20 S). axis 0 (or blank) along x, 1 along y; for an axis 1 door swing 1 opens toward +x. hinge 1 hangs a swinging leaf from right instead of left. Entry and transfer doors stay axis 0. strength (swinging doors) is how much battering the leaf takes before a Brute, Chimera or Machine breaks it down (blank: it never gives, and they do not try). lock is what the door shows of its lock: 0 nothing, 1 a keycard reader, 2 a key cylinder, 3 a power release; the reader lamp shows red while the door is locked and green once it is not. follow 1 makes the door open exactly while its state holds its value (it needs a state), waiting until every other following door on that state has shut: two hatches on one state, flipped by a TERMINAL (toggle 1), are an airlock that never has both open (the Airlock kit).'),
        ('PIPE|map|x1|y1|x2|y2|z|radius|endZ|material', 'A pipe from (x1,y1) at height z to (x2,y2) at endZ. Same x,y and different heights make a riser. material 0-6.'),
        ('WATER|map|x1|y1|x2|y2|bed|surface[|murk][|clarity=|colour=|waves=|foam=|current=|heading=|tank=]', 'A volume of water from bed up to surface height. Build a basin around it with STRUCT. murk 0 is clear coolant; up to 1 makes it still, dark standing water (a flooded store, a pool nobody drains).'),
        ('WET|map|x|y|radius|amount[|puddle]  +  WET|map|x1|y1|x2|y2|amount|puddle', 'Makes the floor wet here: a round patch or a box, amount 0 (dry) to 1 (soaked); puddle 1 lets puddles gather in its low spots. Floors are dry unless something wets them: WATER edges, drips, spray and steam EMITTERs, steam hazards, floor drains and the open sky in rain wet them on their own; WET adds a spill, a leak or a flooded corner the map knows about. The MAP wetness field scales all of it (bigger, wetter patches, and seeps along the walls of a damp map).'),
        ('WEAR|map|kind|x1|y1|x2|y2|width[|amount[|z1[|z2]]]', 'What the floor remembers: a stroke width metres wide from x1,y1 to x2,y2 (both ends the same: a round patch). kind 0 dust, pale and dull; 1 polish, where feet go every day, which catches the light; 2 oil, dark and slick; 3 decay, damp and moss growing in the finish; 4 cracks; 5 dirt; 6 rust; 7 damp. amount 0 to 1; 0 wipes what is under it. z1 and z2, the heights of the two ends in metres, put it on a wall, a ceiling or a floor upstairs instead: keep it 0.15 m off the face. Dust (0) and moss (3) lie on whatever faces up at that height, and moss climbs walls too. A stroke 0.3 m wide stays 0.3 m tall. Indoors, floors gather dust along their walls and a polish at their doors by themselves: use this for the path people really took and the spot where the machine leaked. Up to 512 a map.'),
        ('BREAKABLE|map|x1|y1|x2|y2|bottom|top|material|health|holds|brokenState|triggerState[|fixture|part]', 'A box that shatters when shot (glass is material 17). brokenState is set when it breaks. '
         'A glass pane is a thin box (2-3 cm through) standing in the middle of a wall or an opening: it breaks a piece at a time where it is hit, and a save keeps its holes. '
         'holds 1 is laminated glass that webs and sags but stays up. With FORMAT|2, <code>glaze=</code> clear, dirty, tinted, frosted, wired, block, diamond, roundel, honeycomb or stained changes how it looks, and <code>cracked=</code> 1-8 starts it with that many star cracks.'),
        ('GLAZING|map|x1|y1|x2|y2|bottom|top', 'A window wall or a storefront: the box of wall it opens (along its longer side; across, the wall\'s thickness), from the floor at bottom to top, the height of the wall it fills. '
         'It cuts the wall there (# tiles and wall STRUCT boxes) from the sill to the head, builds the wall back below the sill and above the head where it cut tiles, and stands a frame in the middle of the wall: '
         'a mullion between bays, a transom between rows, and a pane in every gap. Every glass pane is a BREAKABLE pane of its own, so a round breaks only the pane it hits; the frame is solid. '
         'Delete the record and the wall is whole again. With FORMAT|2 its named fields set it up (all optional): <code>cols=</code> bays (or <code>spacing=</code> metres between mullions, 1.2), <code>rows=</code> 1-8, '
         '<code>sill=</code> 0.45 and <code>head=</code> 2.6 above bottom, <code>frame=</code> 0.06 and <code>depth=</code> 0.12 (the members\' face and depth), <code>look=</code> aluminium, metal, steel, dark-steel, wood or a STRUCT material, '
         '<code>door=</code> a bay (from 0) left open to the floor as a doorway, with a transom pane over <code>door_head=</code> 2.1, <code>pane=</code> the kind of every pane and <code>panes=</code> one letter a pane, '
         'bay by bay along the wall and bottom to top in each: c clear, d dirty, t tinted, f frosted, w wired (holds), m chain-link mesh (stops a body, never breaks; light and rounds go through), e empty, x pre-cracked. '
         '<code>infill=0</code> leaves the cut tiles open above and below, <code>cut=0</code> stands it in an opening without cutting, <code>wall=</code> the STRUCT material of the infill (3, the wall finish), <code>health=</code> each pane\'s health. '
         'The Campaign Builder\'s Window wall tool writes it: drag along a wall or into an opening; click a bay of one to give its panes the kind picked (Shift: the bottom pane only).'),
        ('BREACH|map|x1|y1|x2|y2|bottom|top', 'A hole broken through a wall: the box of wall it goes through (along its longer side; across, the wall\'s thickness), from the floor at bottom; top is how high the wall it builds back goes. '
         'It cuts the wall there (# tiles and wall STRUCT boxes) to the hole\'s outline and builds the rest of the cut tiles back round it, chips the broken edge proud of the hole on either face, hangs rebar from the lip and stands bars out of the jambs, and drops rubble on the floor either side. '
         'You walk, see and shoot through it, light comes through it, and the creatures\' walk and their paths go through it. Delete the record and the wall is whole again. '
         'With FORMAT|2 its named fields set it up (all optional): <code>shape=</code> ragged (knocked through: tall in the middle, falling away to the sides), arch or rect, <code>edge=</code> concrete (with rebar), brick or clean, '
         '<code>sill=</code> 0 and <code>head=</code> 2.3 above bottom (the hole\'s foot and top), <code>rebar=0</code> leaves the bars out, <code>rubble=</code> 0-60 pieces (10), <code>seed=</code> another ragged outline and rubble, '
         '<code>toward=-1</code> throws most of the rubble to the other side, <code>infill=0</code> leaves the cut tiles open round the hole, <code>wall=</code> the STRUCT material of what is built back (3). '
         'The Campaign Builder\'s Breach tool writes it: drag along a wall.'),
        ('JOINT|map|kind|propA|propB|x|y|z[|x2|y2|z2]', 'Joins a loose prop (propA, a CLUTTER record of this map counted from 0) to another (propB) or to the room (propB -1: a wall, the ceiling or the floor), where they meet at x,y,z (absolute). '
         'kind is <code>hinge</code> (turns about one pin: a hatch, a gate, a seesaw), <code>ball</code> (turns every way, within a cone: a lamp on a bracket), <code>slider</code> (runs along a rail), <code>weld</code> (held fast until it breaks), '
         '<code>rope</code> or <code>chain</code> (at most its length: slack when nearer, drawn as hemp or as links), <code>spring</code> (pulled back to its length), <code>rod</code> (always its length), <code>pulley</code> (a rope over two wheels between two props: as one goes down the other comes up) '
         'or <code>winch</code> (a chain that reels itself in). A rope, chain, spring, rod, pulley or winch needs its other end x2|y2|z2 (on propB, or the point in the room it hangs from; a pulley\'s end on propB). '
         'The pose the props are laid out in is the joint\'s rest. With FORMAT|2 its named fields set it up (all optional): <code>axis=</code> the pin or rail (x, y, z or a,b,c), <code>length=</code>, <code>min=</code> and <code>max=</code> (degrees for a hinge, metres for a slider, a winch\'s shortest and longest), '
         '<code>cone=</code>, <code>cone2=</code> and <code>twist=</code> (a ball\'s, in degrees), <code>stiffness=</code> (Hz) and <code>damping=</code> (a spring, or a hinge or slider springing back to its rest), '
         '<code>motor=</code> speed or servo with <code>speed=</code>, <code>force=</code> and <code>target=</code> (degrees or metres), <code>switch=</code> a state the motor runs on, <code>breaks=</code> the pull (N) that snaps it, <code>state=</code> a state set when it snaps, '
         '<code>over=</code> and <code>over2=</code> (a pulley\'s wheels, a,b,c), <code>ratio=</code> and <code>radius=</code> (how thick it is drawn). A rope or chain is cut by a round through it. '
         '<code>friction=</code> holds a hinge (N m about its pin), a slider (N along its rail) or a ball (N m) still until it is pushed harder than that, so a cabinet door nudged stops where it is left and a drawer stays half open; '
         '<code>detent=</code> is where a hinge or slider catches (degrees or metres from where it was laid out; up to four, a,b), within <code>catch=</code> of it (8 degrees or 2.5 cm if left out), held there with at most <code>latch=</code> (N m or N): a drawer pushed nearly shut clicks shut, a door latches, a gentle pull leaves it and a firm one opens it. '
         'A board nailed across a doorway or a sign on a wall is a <code>weld</code> (or a <code>ball</code> for a single nail) with <code>breaks=</code>: a heavy shove or blow tears it off. '
         'A LIGHT riding a hung prop (its prop field) swings with it. The Campaign Builder\'s Connect tool writes it: drag from a prop to another, a wall or the ceiling (Drawer: from a drawer the way it pulls out; Nailed: from a board to the wall).')]),
    ('Things in the map', [
        ('FIXTURE|map|model|x|y|base|width|depth|height|yaw|solid[|core|visible|anchored|slopeX|slopeY]', 'A model from the model list, centred at x,y, its base this high, stretched to width x depth x height (use the listed size to keep it in proportion). solid 1 blocks you. A chair (office, wooden or boardroom) standing on the floor is loose in play: it slides and goes over when something heavy hits it. anchored 1 keeps it fixed where it was put (give core and visible too, 1 and 1 as usual). '
         'slopeX and slopeY (give both, with core, visible and anchored before them) lay the model along a hillside: the ground\'s rise per metre east and south under it, -2 to 2. Every point of the model rises with the slope beneath it, so grass, bushes and rocks hug the ground while trunks stay upright; the Campaign Builder\'s Nature brush writes them when Align to slope is on. At yaw 0 the imported models (63 and up) face south (+y) and yaw 3.142 turns them to face north; the engine\'s own models (0-62) face the other way. Check in game. '
         'Growth (the Campaign Builder\'s Growth brush) is FIXTUREs too, solid 0: ivy (ivy_wall_a, ivy_wall_b, growth_vine_sheet) and moss (growth_moss_wall) stand flat on a wall\'s face, a centimetre off it, turned out from it (yaw 0 faces south); '
         'drapes of ivy (growth_ivy_curtain, growth_ivy_single) hang down a wall from the ceiling\'s edge or over a ledge\'s lip, their base their length below it; grass tufts and growth_moss_floor lie on a floor or a ledge\'s top. '
         'Creepers, grass, ferns, bushes and trees are plants: they bend in the wind outdoors, a creeper drifts indoors, and each parts round whoever walks through it and flinches when shot.'),
        ('CLOTH|map|kind|x|y|z[|x2|y2|z2]', 'A curtain, a strap or a cable that hangs and moves: a cloth of beads joined by soft ropes (absolute heights). '
         '<code>curtain</code> hangs from a rail from x,y,z to x2,y2,z2 (along its top edge) down its drop; <code>strap</code> hangs from x,y,z down its length (x2,y2,z2, if given, is the way its face turns across); '
         '<code>cable</code> hangs from x,y,z to x2,y2,z2, sagging by its spare length (with <code>loose=1</code> its far end lies free toward x2,y2,z2). '
         'It sways when walked through, parts round people and props, drapes over what is under it, swings when shot and, out under the sky, ripples in the wind; then it settles and sleeps. '
         'With FORMAT|2 its named fields set it up (all optional): <code>drop=</code> how far a curtain hangs (1.6 m), <code>length=</code> a strap\'s (1 m) or a cable\'s (1.15 times the span between its ends), '
         '<code>width=</code> a strap\'s (5 cm), <code>radius=</code> a cable\'s thickness (1.2 cm), <code>mass=</code> its weight in all (kg), <code>stiffness=</code> how firmly its links hold (30 Hz), <code>loose=1</code> a cable\'s far end free. '
         'The Campaign Builder\'s Hang cloth tool (Decor) writes it: pick a curtain, a strap or a cable, and drag where it hangs from.'),
        ('CLUTTER|map|kind|x|y|z|yaw', 'A loose object that can be knocked about: kinds 0-6. z -999 drops it to the floor.'),
        ('CLUTTER|map|7|x|y|z|yaw|model|width|depth|height|pitch|roll|breakState', 'A loose model you can pick up and throw (see the Props room). breakState may be empty.'),
        ('PICKUP|map|kind|x|y[|z]', 'Health (0), shotgun ammo (1), handgun ammo (2), MAC-11 .380 ammo (3), the MAC-11 itself (4), the handgun itself (5), the shotgun itself (6, a full box of shells) the sniper rifle (7, five rounds of .308) or a box of .308 rifle rounds (8, ten rounds) or a medkit (9: for a teammate), or anything from the store (10, with item=volt_mine, field_meal, bandage, detta_beer, suppressor or your own ITEM_TEXT). z is the height it rests at (empty: on the floor under it); the Campaign Builder writes it for a pickup placed on an upper floor.'),
        ('CREATURE|map|kind|x|y|z[|scale|health|wakeState|hunter|prey]', 'A creature: kind 0-10 (Huntsman, Wasp, Brute, Warden, Mutant, Snatcher, Chimera, Transformed, Machine, Mining robot, Pointer; see the table below). scale 0.5-2, health 0 for the default. With a wakeState it sleeps (blind and deaf) until that state is set or it is hurt. With a hunter name it is a recurring animal: it cannot be killed, it runs when badly hurt and, out of sight and away, it is gone and the hunter state counts one more escape; every creature with the same hunter name is that animal, and when one wakes any other still about leaves. prey is an actor on this map (its ACTOR number) it comes out for first; a creature that bites (the Chimera) takes the head of a man its strike kills and stays down feeding on him a while.'),
        ('TERMINAL|map|x|y|z|control|title|line1|line2[|activateState|toggle|requireState|yaw|readable|taped|surface|reactor]', 'A computer you read with E. control 1 sets activateState (toggle 1 flips it on and off) and can switch lights, doors and events. readable 0 a screen, 1 a letter, 2 a note, 3 a sticky note; taped 1 tapes the paper to its wall; surface is the desk top paper lies on (-1 its own bench); reactor is a reactor console action.'),
        ('SIGN|map|x|y|z|width|height|yaw|title|subtitle|colour[|style|icon|ink|art]', 'A wall sign, its bottom edge at z, facing (sin yaw, cos yaw). colour is a 24-bit number (0x3c8cd8 = 3968216). Put it 0.05 m in front of a wall. style: 0 enamel plate, 1 hazard, 2 notice, 3 stencil painted on the wall, 4 route, 5 chalkboard, 6 picture. icon: 0 none, 1 warning, 2 electric, 3-6 arrow left/right/up/down, 7 no entry, 8 radiation, 9 fire, 10 exit. ink is the lettering colour (0 = the style\'s own). art names a SIGN_ART picture. The Campaign Builder\'s Sign designer writes all of these.'),
        ('AMBIENT|map|sound|x|y|z|gain|radius[|mode|every|spread|state|value]', 'A sound from the engine\'s sound bank, heard within radius metres of x,y (z -999 is 1.5 m over the floor there). sound is a bank name. Beds that loop: vent_airflow, air_conditioner, fan_large, light_buzz, fluorescent, static_electrical, radio_static, water_drip, gas_leak, drone, haunting, crying, mechanical, metal_tapping. Single sounds: metal_creak, metal_moan, metal_bang, metal_drag, metal_fall, glass_bang, distant_yell, distant_yell_2, house_creak, debris, monster_groan, monster_breath, monster_growl, sting, sting_piano, sting_scratch. The announcement voice: pa_access_denied, pa_access_granted, pa_doors_locked, pa_doors_unlocked, pa_containment_breach, pa_evacuate, pa_caution_hazard, pa_ventilation_offline, pa_unauthorized, pa_system_lockdown, pa_backup_generators, pa_hostile_detected. mode 0 loops it (beds only), 1 plays it now and then, every to every+spread seconds apart, 2 plays it once each time state takes value. With a state, modes 0 and 1 run only while state = value. Creatures and guards never hear these. The Campaign Builder\'s Sound tool places them.'),
        ('REVERB|map|wet|seconds', 'This map\'s room reverb: how much of it (0 to 1) and how long it rings (0.1 to 6 seconds). Without this record the game measures the space the player stands in, so a closet and a hall already sound different.'),
        ('SIGN_ART|name|width|height|pixels', 'A picture for signs: RGBA bytes in base64, at most 256 on a side and 65536 pixels. Signs name it in their art field. The Sign designer imports PNG and JPEG pictures and writes this for you.')]),
    ('Light and air', [
        ('LIGHT|map|x|y|z[|mount|yaw|intensity|range|kelvin|tint|state|value|invert|period|onTime|phase|flicker|fitting|w|d|h|gelR|gelG|gelB|shadows|prop]',
         'A lamp. Only x, y, z are required. mount 0 ceiling, 1 wall (x,y on the wall face, yaw pointing out), 2 floor. intensity ~1, range in metres, kelvin 1000-12000 (3400 default), tint -1 magenta..1 green, '
         'state/value switch it with a state, period/onTime blink it, flicker 0-1. gel R G B (0-1 each) colours it: 1 0.1 0.06 is emergency red. '
         'A ceiling lamp throws its light down: full within about 30 degrees of straight down, fading to a fifth by 65, so it pools on the floor and scallops the walls; '
         'space a row about its height apart. A wall lamp lights the room in front of it; a floor lamp shines every way. The fitting glows in the lamp\'s own colour.'),
        ('DARK|map|x1|y1|x2|y2[|bottom|top|state|value|invert|jam]', 'True darkness inside the box; jam 1 (default) also kills the flashlight.'),
        ('ZONE|map|x1|y1|x2|y2|name[|bottom|top|title|hazeR|hazeG|hazeB|density]', 'A named place: the HUD shows name while you are inside. A title shows a big title card on entry. A haze gives the box its own fog colour.'),
        ('EMITTER|map|x|y|z|driftX|driftY|rise|rate|radius|growth|count[|kind|strength|state|value|invert|period|onTime|phase]',
         'The air\'s own stuff at a point: count puffs in the air at once, each living 1/rate seconds, leaving at radius metres and swelling by growth, '
         'carried driftX, driftY and rise metres over its life (rate 0-5, count 1-64). kind: 0 the old plume (steam indoors, smoke under an open sky; the default), '
         '1 smoke (thick and rolling, slow), 2 steam (white: a long reach is a jet, a short one a slow leak), 3 sparks (a shower of count sparks about every 1/rate seconds, '
         'thrown along the drift; they bounce off the room and light it), 4 dust (motes turning in a box: driftX and driftY its half width and depth, rise its height), '
         '5 debris (grit pouring from a crack in the ceiling, now and then a chip, dust where it lands), 6 drips (count drops every 1/rate seconds, each splashing where it lands), '
         '7 spray (water thrown out as mist and drops), 8 fire (radius its half width, growth how tall its flames stand; it brings its own embers and smoke), '
         '9 toxic gas (a green pool lying on the floor: driftX and driftY its half sizes, rise how deep it lies), 10 the glow and ozone round live current, '
         '11 moving air: the drift and rise are which way it blows and how far, radius half its width at the mouth, growth how much wider it gets, strength its speed (1 is 2.5 metres a second). '
         'It pushes smoke about, lays flames over and carries fire downwind. Give it a growth under 0 and it is an extractor: stand it at the vent, point the drift INTO the vent, and it swallows the smoke that reaches it. '
         'strength 0-4 is how thick or bright (1 default). state/value/invert/period/onTime/phase switch it exactly like a HAZARD, so a vent can breathe in time with its scald. '
         'Smoke, steam and dust take the room\'s light and glow in a lamp\'s shaft; nothing is drawn through a wall or floor. Keep it atmosphere: a few to a room, '
         'and leave the sight lines open. Real fires fill a room with real smoke, from the ceiling down: nobody, guard, creature or bot, sees through enough of it. '
         'The Campaign Builder\'s Smoke tool places them.')]),
    ('Signals, machines and storage', [
        ('SIGNAL|map|kind|x|y|z|yaw', 'A small box on a wall that reads some states (in=) and writes one (out=). Anything that waits on a state can be run by one, and one can listen to another. Worked by hand: <b>button</b> (on for seconds), <b>switch</b>, <b>dial</b> (0 to 100, in notches). They work themselves: <b>sound</b> (on for seconds after a noise within radius), <b>light</b> (on while the light on it, 0 to 100, is at least level; a torch counts). They listen: <b>and</b> (all of in), <b>or</b> (any), <b>not</b>, <b>delay</b> (seconds later), <b>latch</b> (stays on until reset, or until told again), <b>counter</b> (on once in has come on count times), <b>clock</b> (on for seconds, off for rest), <b>fade</b> (0 to 100 over seconds), <b>level</b> (on once in is at least level). A state has a strength: 0 is off, 1 is all the way on, 2 to 100 is a percentage. z is metres off the floor, yaw radians. Needs FORMAT|2. A map holds 64.'),
        ('MOVER|map|x|y', 'What makes something you built move. It needs name=; every STRUCT, PRIM, FIXTURE and LIGHT with mover= that name goes with it, whoever stands on it included. dx, dy, dz: how far it goes. turn: how far it swings, in degrees, about x|y. spin: round and round instead, in degrees a second. It goes there while when= is on and comes back when it is not; loop=yes goes there and back by itself; follows= goes as far as a dial says. It sets name_at to 1 at home and 2 at the other end, and stops for anybody it would crush. A map holds 64.'),
        ('CONVEYOR|map|x|y|z|length|width|yaw', 'A belt. It carries loose props and people the way yaw faces, z metres up. speed is metres a second (below 0 it runs backwards). With takes= and side=, it is a sorter: that goes off to its left or right and the rest goes on. A map holds 96.'),
        ('TRACK|map|x1|y1|z1|x2|y2|z2|kind', 'A length of rail for mine carts. Pieces whose ends meet are one line. kind is <b>plain</b>, <b>powered</b> (throws a cart from the first end to the second at speed) or <b>brake</b> (a cart stops there). With when=, powered and brake work only while that is on. Off the ground it stands on trestles. A map holds 256.'),
        ('CART|map|x|y', 'A mine cart, on whatever TRACK is nearest. Push it from the ends, get in from the side, throw things in. It rolls downhill by itself. A map holds 16.'),
        ('CHUTE|map|x1|y1|z1|x2|y2|z2', 'A pipe that takes loose props in at its first end and lets them out at its second. over= goes up that far, across and down; via= gives the corners one by one. A map holds 64.'),
        ('MACHINE|map|kind|x|y|z|yaw', '<b>dispenser</b>: hands out a copy of gives= each time when= comes on, or every so many seconds. <b>maker</b>: throw what wants= says in the hopper, wait seconds, and gives= comes out in the tray. A map holds 32.'),
        ('STORAGE|map|kind|x|y|z|yaw', 'A <b>crate</b>, <b>chest</b>, <b>locker</b> or <b>shelf</b> that keeps things. They open by hand (a shelf is always open), and what is dropped in stays in, saves included. holds= is what is in it to begin with; full= says how full it is, 0 to 100. A map holds 64.'),
    ]),
    ('Danger', [
        ('HAZARD|map|kind|x1|y1|x2|y2|bottom|top|damage[|state|value|invert|period|onTime|phase]', 'Hurts whoever stands in the box, damage per second. Kinds in the hazard table. state/value/invert/period/onTime/phase switch it like a LIGHT.'),
        ('STATION|map|kind|x|y|z|yaw', 'Something a crew uses. kind is <b>medbay</b> (a downed player in reach gets up after seconds, keeping what they carried), <b>socket</b> (its state, sets, is 1 while the cell standing in it has charge), <b>charger</b> (fills a cell), '
         '<b>dropoff</b> (props with worth= that land in it are taken and added to the state sets) <b>teammate</b> (somebody to practise on when playing alone: begins hurt or down, again after so many seconds) or <b>store</b> (one thing on a shelf, sells=ITEM, for price= or its usual price: bought with E between shifts, out of what the crew earned by meeting its quota). z is metres off the floor, yaw radians. Each brings its own model; look=NUMBER gives it another, look=none leaves it to what you built there. when=STATE: it only works while that is set.'),
        ('LIFT|map|x1|y1|x2|y2', 'A lift: a car in a shaft between the floors beside it. The box is its footprint. It finds its stops, its door side, its gates and its call buttons by itself; every one can be set with the named fields below (look, stops, sides, floors, speed, start, wait, shaft, wall, tall, gates, lamp, needs, locked, name). A map holds 16.'),
        ('COMPACTOR|map|x1|y1|x2|y2|bed|raised|period[|stopState]', 'A crushing ceiling that cycles every period seconds.'),
        ('CRATE|map|x|y|z|size', 'A heavy crate to shove: it slides along the axis it was pushed until something stops it and comes to rest on a floor cell. z is the floor it stands on (above the map\'s first floor), size 0 to 3 m.'),
        ('CRATE_PLATE|map|x|y[|state]', 'A floor plate. Its state is 1 while a crate rests on it.'),
        ('CRATE_RESET|map|state', 'Setting this state sends every crate on the map home.'),
        ('NAV_HINT|map|x|y|z|kind', 'A hint for the people and creatures that find their own way: kind 0 a path point, 1 a cover spot. z is the height of the floor it stands on.'),
        ('HUNG_SUIT|map|x|y|z|facing', 'An empty suit hung by its hood from a hook at x, y, z (absolute height).'),
        ('CHAIN|map|ax|ay|az|length|radius[|creature|ox|oy|oz]', 'A free hanging physics chain from ax, ay, az. With a creature number (its CREATURE record, from 0) it hangs from that creature at offset ox (right), oy (forward), oz (up from its feet).'),
        ('LEAD|map|ax|ay|az|bx|by|bz|length|radius[|material|live|...|loose]', 'A cable between two points; length longer than the gap makes it sag. material 8 is red; live 1 shocks. A loose cable (18th field 1) lies free at its far end.')]),
    ('Animation', [
        ('ANIM|map|name|rig|seconds|loop', 'An authored animation. rig: skinbot (posed limb by limb), creature:K (a CREATURE kind), person:V (an ACTOR visual), model:N (any model of the model list) or none (sounds, states and jolts only). The Animator in the Builder writes these.'),
        ('ANIM_KEY|map|anim|channel|time|ease|a|b|c|d|e|f', 'A key at time seconds. root: right, forward, up metres from the spawn, turn, nose up, roll degrees. head (skinbot, creatures, people): turn, up, cock degrees. A person or a creature on two legs also has joints, each turn, lift, lean in degrees on top of whatever clip is playing (lift is the way the joint goes when it is used: a limb forward and up, an elbow or a knee shut): chest, waist, shoulderL, shoulderR, elbowL, elbowR, hipL, hipR, kneeL, kneeR, footL, footR. armL armR legL legR (skinbot): that blade tip right, forward, up metres from where it stands. clip (creatures, people): clip number, phase 0 to 1 (a creature: 0 stands, 1 walks, 2 strikes, 3 flinches, 4 dies, and past that whatever else its kind can do: a mining robot crawls with 5 and reaches out with 6). size (models): width, height, depth factors. sound: sound number, gain. state: value, state name (sets it: doors, lamps, scripts, other spawns). shake: strength of a jolt to the view. view: 0 to 1, how hard the view is drawn to the body (never in VR). Between keys values run straight; ease 1 slows out of this key.'),
        ('CREATURE_MOVE|map|who|moment|anim[|state|value]', 'Plays an animation in a creature\u2019s place when it reaches a moment: wake, notice, windup, strike, hold, hurt or death. who: skinbot, kind:K or a creature\u2019s name=. With a state, only while it has that value; the first move that fits is played, so a director chooses by setting states. The skinbot\u2019s own numbers are named fields on its FIXTURE: skinbot.sight (10 m), skinbot.reach (1.95), skinbot.stare (x1), skinbot.jump (3 m, the point-blank scare), skinbot.windup (0.32 s), skinbot.lunge (0.9 s), skinbot.hold (1.45 s), skinbot.damage (68), skinbot.speed (x1).'),
        ('ANIM_SPAWN|map|name|anim|x|y|z|yaw[|state|value|radius|delay|life|once|face|scale]', 'Plays an animation at a spot, facing yaw degrees (0 east, 90 south). It starts when the state is at its value and the player is within radius metres (leave either out to skip it). delay seconds later the body appears; life seconds after that it is gone (0: when the animation ends; a looping one stays). once 1 plays once a save. face 1 turns it to the player. scale sizes the body (not the skinbot).')]),
    ('Scripting', [
        ('DECAL|map|job|fluid|plane|x|y|z|size|yaw[|alpha|door|r|g|b]', 'Blood, goo, ichor or oil laid by hand, from the same sheets and drawn the same way as the marks a shot creature leaves. job 0-5: pool, splat, burst, streak, drip, drops. fluid 0 blood, 1 goo, 2 ichor, 3 oil. plane 0 lies on the floor (yaw spins it), plane 1 stands on a wall that faces yaw (radians; 0 faces +x, 1.5708 faces +y). x, y, z is the middle (z the floor or the height on the wall), size 0.02-3 m from the middle to the edge. alpha thins it (0-1). door is a door number whose leaf it rides, opening and closing with it. r, g, b (0-1, all three) tint the fluid: any colour. Up to 256 a map.'),
        ('ITEM_TEXT|map|item|name|text|kilograms', 'How an item reads in the backpack: its name (up to 28 characters), a line about it (up to 140) and its weight. With any of these named fields it can be used from there: verb= the word on the button (EAT), health= gives back that much, speed= walks and runs that many times faster, stamina= runs that many times longer, numb=1 no hit takes health until it wears off and then all of them do (never below 10), mends=1 stops a teammate bleeding, quiet= makes it a suppressor for the handgun, good for that many rounds, seconds= how long speed, stamina and numb last, price= what a store asks, look= the model that lies on the floor. Five are built in: volt_mine, field_meal, bandage, detta_beer and suppressor.'),
        ('OBJECTIVE_TEXT|map|id|text', 'Objective wording (1 to 120 plain characters), used by SCRIPT_ACTION OBJECTIVE.'),
        ('SCRIPT_EVENT|map|id|x1|y1|x2|y2|bottom|top|requireState|requireValue|needClear', 'Fires once when you enter the box (and the gates pass). requireState may be empty (then requireValue is 1). needClear 1 also waits for the map\'s creatures to die.'),
        ('SCRIPT_REQUIRE|map|event|name|op|value', 'One more gate on an event (up to 8). op is = != < <= > >=. name is a state, or a live value: @kills and @remaining (creatures killed and hostiles left on the event\'s map), @health, @map (the map the player is on). A squad of this map\'s actors is counted with @squad_killed:NAME (by the player), @squad_alive:NAME and @squad_away:NAME (alive, but gone to another map). What lies in the event\'s box: @props (how many loose things) and @worth (what they are worth together), or only one group with @props:ore. People: @players, @players_here (on their feet in the box), @crew_up, @crew_hurt and @crew_down.'),
        ('SCRIPT_TRIGGER|map|event|where|match|repeat[|once]', 'How the event fires. where: box (its box, the default), map (anywhere on its map) or campaign (on any map). match: all gates must hold (default) or any one. '
         'repeat 1: fire again each time the gates turn true (each time you walk in), instead of once ever.'),
        ('SCRIPT_ACTION|map|event|STATE|name|value', 'What an event does, up to 16 per event, in order. Other kinds: OBJECTIVE id status(1 active, 2 done), ITEM id count, CHECKPOINT, COMPLETE (ends the campaign), SHAKE amount.'),
        ('SCRIPT_ACTION|map|event|ADD|name|amount', 'Adds to a state (negative takes away). Use it as a counter: crystals found, wardens killed, relays attuned.'),
        ('SCRIPT_ACTION|map|event|TAKE|item|count', 'Takes quest items back, the opposite of ITEM.'),
        ('SCRIPT_ACTION|map|event|RETREAT|squad|x|y|z', 'One living member of that squad (the engineer if there is one, else the nearest) runs for the spot on foot, and can die on the way. x and y may lie past the map\'s edge: 12, 42 is the middle of the map to the south. Squads are named by ACTOR_FACTION.'),
        ('SCRIPT_ACTION|map|event|SEND|who|x|y|z|yaw|state', 'The companion called who (its display= name, on its feet and with you) walks to that spot (z is the height itself, as in RETREAT; -999 is the floor it is on), faces yaw and stays at it. state is 1 while it stands there and 0 the moment it is called away, so an event can wait for it with SCRIPT_REQUIRE. Set its orders= state to 1 to have it follow you again. Gate the event on @follower:who = 1 so it is not asked of somebody who is not here.'),
        ('SCRIPT_ACTION|map|event|TIP|text|seconds', 'An info line: the blue i at the lower right, for 1 to 20 seconds, up to 120 characters. For what the player wants or notices, not how to do it.'),
        ('SCRIPT_ACTION|map|event|MESSAGE|text|seconds', 'A caption for 0.5 to 15 seconds, up to 96 characters. {name} in the text shows that state\'s value: RELAYS {relays} / 2.'),
        ('TIMED_SEQUENCE|map|startState|doneState|x1|y1|x2|y2|bottom|top|duration|finish|soundInterval|soundCutoff|sound|gain|pitch[|loop|soundX|soundY|soundZ]', 'A clock that runs once startState is set: it drives SEQUENCE_CUE lines and ACTOR movement.'),
        ('ACTOR|map|clockState|visual|height|loop|tool|index[|dropsSidearm]  +  ACTOR_KEY|map|index|timeMs|x|y|z|yaw|clip|phase', 'A person following keyframes on a clock. Two keys at the same spot (clip 0) make them stand idle, as in the Life room.'),
        ('SEQUENCE_CUE|map|clock|timeMs|sound|soundX|soundY|gain|pitch|caption[|soundZ|voice|aiRadius]', 'A sound, a caption or a spoken line when a clock (a TIMED_SEQUENCE\'s startState) reaches timeMs. aiRadius: how far away creatures and guards hear it.'),
        ('SEQUENCE_SIGHT|map|sequence|actor|metres', 'Holds a TIMED_SEQUENCE (by its order on the map) until you can see that person within so many metres.'),
        ('CARGO_LIFT|map|x1|y1|x2|y2|lower|upper|speed|callState|releaseState|positionState|downState|arrivedState|descendedState', 'The big freight platform: one a map, worked by states. For an ordinary lift use LIFT, which works itself.'),
        ('VISIBLE_GROUP|map|group', 'Keeps another group of maps loaded and drawn because you can see it from here.')]),
    ('People, in detail', [
        ('ACTOR_AI|map|index|mode|enableState|speed|followDistance|dangerRange', 'What the person with that index does. mode 0: only his keys, 1: lives here and runs from trouble, 2: follows you, 3: a guard (needs ACTOR_GUARD and at least one ACTOR_PATROL). enableState: not until this is set.'),
        ('ACTOR_GUARD|map|index|sightRange|sightDot|recognitionMs|searchMs|alertState', 'A guard\'s eyes: how far, how narrow (0 is half round, 0.9 a slot), how long he makes sure, how long he searches, and a state set when he raises the alarm.'),
        ('ACTOR_WEAPON|map|index|weapon|aimMs|recoveryMs|attackRange|damage', 'A guard\'s gun: 1 shotgun, 2 pistol, 3 flamethrower (it reaches 5.2 m whatever attackRange says). With nobody to chase, a man with a flamethrower goes round his post burning whatever grows there. The riot guard (visual 17) ignores this record: he has a shield, runs at whoever he is after and shoves them over.'),
        ('ACTOR_PATROL|map|index|x|y|z|pauseMs[|look]', 'One post on a guard\'s round, in order. look: the way he faces while he waits there.'),
        ('ACTOR_ROLE|map|index|role', 'A guard\'s job in his squad: 0 none, 1 assault, 2 engineer, 3 sharpshooter, 4 heavy, 5 medic, 6 rusher, 7 incinerator. (role= on the ACTOR line does the same by name.)'),
        ('ACTOR_TACTICS|map|index|suppress|grenades', 'suppress 1: keeps your head down while the others move. grenades: how many he carries.'),
        ('ACTOR_FACTION|map|index|faction|squad', 'Whose side: 0 none, 1 yours, 2 facility, 3 creatures, 4 raiders, 5 nobody\'s. People with the same squad name act together.'),
        ('ACTOR_STANCE|map|index|state', 'The state that holds what the squad thinks of you: 0 as its side says, 1 hostile, 2 a truce, 3 friends. Triggers and conversations can change it.'),
        ('ACTOR_VOICE|map|index|voice', 'A voice from the bank, 1 to 12, instead of the one that goes with the body.'),
        ('ACTOR_HEALTH|map|index|health|damageState|deadState', 'How much they can take, where the damage is kept, and the state set when they die.'),
        ('ACTOR_RISE|map|index|seconds', 'How long a guard lies there when he is knocked over; 0: he stays down.'),
        ('ACTOR_SUSPEND|map|index|ceiling', 'Hung by a line from that height.'),
        ('ACTOR_TALK|map|index|node', 'The DIALOGUE that opens when you talk to them.'),
        ('ACTOR_PRELUDE|map|index|idleMs|approachMs', 'Holds a scripted person on his first pose, then walks him up, before his keys begin.'),
        ('ACTOR_PLATFORM|map|index|width|depth|thickness', 'Makes a scripted person a moving floor instead: you can stand on it.')]),
    ('Prefabs (FORMAT|2)', [
        ('PREFAB|name', 'Starts a prefab: the records up to PREFAB_END are a group, placed as often as you like by PREFAB_PLACE. Write their positions in metres from the group\'s own origin, '
         'and put <code>@</code> in their map field (it is replaced by the placement\'s map). A prefab may hold FIXTURE, CLUTTER, PROP, LIGHT, CREATURE, PICKUP, CRATE, CRATE_PLATE, NAV_HINT, '
         'TERMINAL, SIGN, AMBIENT, EMITTER, PIPE, PRIM, STRUCT, HAZARD, WATER, DARK, ZONE, SHELTER, COMPACTOR, LIFT and WET; not the records that name others by number (ACTOR, LEAD, SCRIPT_...). '
         'Define it above its first PREFAB_PLACE. The Campaign Builder\'s <b>Make prefab</b> writes one from what you picked.'),
        ('PREFAB_END', 'Ends the PREFAB block.'),
        ('PREFAB_PLACE|map|prefab|x|y|z|yaw[|prefix]', 'Sets the prefab down: its origin at x, y (map metres), raised by z, turned by yaw (radians, 1.5708 a quarter turn). '
         'Points and yaws turn with it; boxes (STRUCT, HAZARD, WATER...) and quarter facings (PRIM, STRUCT) only by quarter turns. prefix goes before every name= in it, '
         'so the same prefab placed twice gives a_desk and b_desk: names are unique per map. The Builder\'s <b>Place prefab</b> adds one.')]),
]

# Named fields (FORMAT|2), section 9 of the guide. The Campaign Builder reads the
# data-named / data-label rows for its inspector; the engine's own list is
# src/world/EntityTraits.cpp knownNamedKeys (keep the two the same).
# key, label, value, applies to, what it does
NAMED_FIELDS = [
    ('name', 'Name', 'letters, digits, _ or -', 'any record', 'Names the record so scripts (and later physics joints) can point at it. Unique on its map: a second record with the same name is refused.'),
    ('p.KEY', 'Custom property', 'a number or text', 'any named record', 'Your own value on the thing, read and written by scripts as <code>@name.KEY</code>. Scripts see a whole number (text reads 0; true reads 1). '
     'It starts at the value written here once a game; after that it is whatever scripts made it, and saves keep it.'),
    ('mass', 'Mass (kg)', '0.01 to 1000', 'CLUTTER, loose chairs, CLOTH', 'How heavy the prop is: how far a blow throws it, how hard it hits, whether you can lift it (25 kg and over you cannot). A CLOTH: its weight in all.'),
    ('health', 'Health', '0 to 100000', 'CLUTTER', 'The damage it takes before it breaks, instead of its model\'s own.'),
    ('breakable', 'Breakable', '1 or 0', 'CLUTTER', '0: it never breaks, however hard it is hit or shot. 1 on a model that does not break gives it 20 health.'),
    ('density', 'Density (kg/m3)', '10 to 20000', 'CLUTTER', 'How it sits in WATER: under 1000 it floats, riding at that share of its height; over, it sinks.'),
    ('floats', 'Floats', '1 or 0', 'CLUTTER', 'Floats or sinks whatever its material says.'),
    ('friction', 'Friction', '0 to 4', 'CLUTTER', 'How fast it slides to a stop: about 1 is ordinary, 0 is ice, 4 stops at once.'),
    ('restitution', 'Bounce', '0 to 1', 'CLUTTER', 'How much of its speed it keeps off a floor or another prop: 0 dead, 1 a rubber ball.'),
    ('frozen', 'Frozen', '1 or 0', 'CLUTTER', 'Held exactly where it was put, even in the air: nothing moves it and it cannot be picked up. On a named prop it is a property: '
     '<code>SCRIPT_ACTION|map|event|STATE|@name.frozen|0</code> lets it go.'),
    ('anchored', 'Anchored', '1 or 0', 'CLUTTER, FIXTURE', 'Fixed in place for good. On a chair FIXTURE it is the same as the anchored field: the chair is not turned loose.'),
    ('volume', 'Container volume (litres)', '0 to 5000', 'CLUTTER', 'An open-top container holding this much: the rim stands where the opening holds it. 0: not a container. Any model can be made one.'),
    ('soft', 'Soft', '1 or 0', 'CLUTTER', '0 makes a padded model (a mattress, a cushion) rigid.'),
    ('solid', 'Solid', '1 or 0', 'FIXTURE', 'Whether you collide with it, as the solid field.'),
    ('material', 'Material', 'paper cardboard plastic wood metal glass ceramic electronic cloth organic', 'CLUTTER', 'What it is made of: how it sounds, bounces, floats and breaks.'),
    ('clarity', 'Clear for', 'metres, 0.1 to 60', 'WATER', 'How far you can see through the water. Left out, it follows murk.'),
    ('colour', 'Colour', '#RRGGBB', 'WATER', 'The colour the water turns things as you look deeper into it. Left out, it is the coolant\'s green-blue.'),
    ('waves', 'Waves', '0 to 3', 'WATER', 'How much the water moves by itself: 1 as it comes, 0 still as glass. Things that fall in or wade through make their own waves either way.'),
    ('foam', 'Foam', '0 to 2', 'WATER', 'The scum along its edges and round what stands in it: 1 as it comes, 0 none.'),
    ('tank', 'Its floor', 'yes or no', 'WATER', 'yes: the water stops at its bed, so there can be a room under it, or air. A raised pool, a cistern on a roof, an aquarium. Give it something to stand in: a floor and walls. no (left out) is a hole full of water, all the way down.'),
    ('current', 'Current', '0 to 4', 'WATER', 'How fast the water runs, in metres a second. It carries swimmers, waders and everything that floats. 0.6 is gentle, 1.4 strong; nobody swims against 2.6.'),
    ('heading', 'Runs toward', 'degrees', 'WATER', 'Which way the current goes on the plan: 0 right, 90 down, 180 left, 270 up.'),
    ('air', 'Air', 'yes or none', 'ZONE', 'none: nothing to breathe in this area. A breath lasts 45 seconds, then it hurts; the AIR meter shows only while there is a question about it.'),
    ('dry', 'Dry room', 'yes or no', 'ZONE', 'A room with air in it at the bottom of a WATER. The water stops at the edges of the area, from its bottom (put that at the floor) to its top (the ceiling), and a pane of glass in the wall looks out into the sea. A hole in the floor is a moon pool: the water stands in it, and you can drop in and climb out. Build the walls yourself; draw the area to the middle of them. Rooms may touch.'),
    ('flood', 'Floods when', 'a state name', 'ZONE', 'The sea comes in while that state is set, and is pumped out when it is not: a lever, a broken window, an airlock. Whatever floats, floats; whoever is in there swims.'),
    ('full', 'Says how full in', 'a state name', 'ZONE, STORAGE', 'STORAGE: a state that holds how full it is, 0 to 100. That state holds how full the room is, 0 (dry) to 100 (gone), all the while. An outer hatch that follows it at 100 and an inner one at 0 are an airlock that waits for its water.'),
    ('floodtime', 'Takes this long (seconds)', '0 to 600', 'ZONE', 'How long a dry room takes to fill, and to pump out again. 20 if left out; 6 is an airlock, 90 is a slow death.'),
    ('land', 'Land', '1 or 0', 'MAP (outdoors)', '0: the sky of an outdoor map and no ground at all. Everything anybody stands on is what you build, as deep as you like: a roof garden, a basement with daylight in it, a platform over nothing.'),
    ('height', 'Leaf height (metres)', '1 to 12', 'DOOR', 'How tall the door is. Left out it is 2.35 m swinging and 2.48 m sliding. The way through, the wall over it, fire, dents and rounds all follow. Make sure the ceiling is higher.'),
    ('airwhen', 'Air comes on with', 'a state name', 'ZONE', 'No air in this area until that state is set: a switch, a repaired pump.'),
    ('rooted', 'Broke the floor', '1 or 0', 'FIXTURE (a plant)', 'It came up through the floor: the slab round it is cracked open with soil in the hole, and the break moves with it. The Builder turns it on for a plant you put on a floor; 0, or leaving it out, keeps the floor whole.'),
    ('burns', 'Burns', '1 or 0', 'CLUTTER, FIXTURE, CLOTH, a DOOR that swings', 'Whether it can catch fire, whatever it is made of. On a FIXTURE, 1 makes it something that grew there: rooted, but it burns away; the cave funguses, nest pods, webs and meat are that already, and 0 keeps them as scenery. Wood, cardboard, paper, cloth and plastic burn by themselves; 0 makes a crate fireproof, 1 lets a painted steel thing burn.'),
    ('conducts', 'Carries current', '1 or 0', 'CLUTTER', 'Whether electricity runs through it, whatever it is made of. Metal does by itself. A live wire touching it then makes it live too, and everything metal touching that.'),
    ('alight', 'Starts on fire', '1 or 0', 'CLUTTER, CLOTH, a DOOR that swings', 'It is burning when the map opens, and burns out from there. Something that cannot burn is left alone.'),
    ('p.liquid', 'In the bottle: water / oil / chemical', 'water, oil or chemical', 'CLUTTER (a glass bottle)', 'What it holds, and spills when it breaks. Oil burns.'),
    ('p.fill', 'How full', '0 to 1', 'CLUTTER (a glass bottle), CLUTTER or FIXTURE (a fire extinguisher)', 'How much is left in it. An extinguisher is full unless this says less; a full one sprays for about a quarter of a minute. On a wall or on the floor, anybody can take it: E, then hold FIRE.'),
    ('tint', 'Tint', 'r,g,b (each 0 to 4) or #rrggbb', 'CLUTTER, FIXTURE', 'Multiplies its texture: <code>1,0.25,0.25</code> paints a crate red, <code>0.5,0.5,1</code> cools a desk blue.'),
    ('scale', 'Size', '0.05 to 20', 'CLUTTER 7, FIXTURE, CREATURE, ACTOR', 'Multiplies its size (and a body\'s reach), on top of its width, depth and height.'),
    ('texture', 'Texture of model', 'a model ID', 'CLUTTER, FIXTURE', 'Draws it with another model\'s sheet.'),
    ('emissive', 'Glow', '0 to 8', 'CLUTTER, FIXTURE', 'It gives off light in its own (tinted) colour: 0.5 a faint glow, 2 a lit sign. It lights nothing else; add a LIGHT for that.'),
    ('impact', 'Impact sound', 'a sound bank name', 'CLUTTER', 'What it sounds like when it strikes something: metal_bang, glass_bang, debris... (the AMBIENT names).'),
    ('faction', 'Side', 'ally enemy neutral player creature raider wary', 'CREATURE, ACTOR', 'Whose side it is on, as the console summon\'s: an ally fights creatures and raiders, an enemy fights you, a neutral runs.'),
    ('ai', 'AI', 'creature: idle patrol wander guard hunt follow; actor: scripted civilian escort guard', 'CREATURE, ACTOR', 'Its standing order (a creature) or its mind (a man). A man made guard holds the spot he stands on.'),
    ('hp', 'Health (body)', '1 to 100000', 'CREATURE, ACTOR', 'How much it takes to kill. A man given hp can die (his damage and dead states are made for him).'),
    ('weapon', 'Weapon', 'rifle handgun flamethrower none', 'ACTOR', 'What a man carries; none disarms him.'),
    ('role', 'Squad role', 'assault engineer sharpshooter heavy medic rusher incinerator', 'ACTOR', 'A guard\'s role in his squad.'),
    ('display', 'Display name', '1 to 40 characters', 'CREATURE, ACTOR', 'The name the game shows for it (the console, what you aim at).'),
    ('glaze', 'Glass look', 'clear dirty tinted frosted wired block diamond roundel honeycomb stained', 'BREAKABLE (glass); STRUCT, PRIM (glass, the last five)', 'How the glass looks: dirty is filmed with grime, tinted bronze, frosted milky, wired has a wire mesh cast in it. block is glass block and takes a beating; diamond, roundel and honeycomb are small panes held in lead; stained is a church window.'),
    ('cracked', 'Starts cracked', '0 to 8', 'BREAKABLE (glass)', 'Star cracks the pane already has when the map loads; it is weaker there.'),
    ('cols', 'Bays', '0 to 48 (0: by spacing)', 'GLAZING', 'How many bays the window wall is split into.'),
    ('spacing', 'Mullion spacing (m)', '0.3 to 8', 'GLAZING', 'Metres between mullions when cols is 0.'),
    ('rows', 'Rows', '1 to 8', 'GLAZING', 'Rows of panes from sill to head, with a transom between them.'),
    ('sill', 'Sill height (m)', '0 up to the head', 'GLAZING, BREACH', 'Where the glass (or the hole) starts, above the floor.'),
    ('head', 'Head height (m)', 'up to top - bottom', 'GLAZING, BREACH', 'Where the glass (or the hole) stops, above the floor.'),
    ('frame', 'Frame width (m)', '0.02 to 0.3', 'GLAZING', 'The face of every mullion, transom, sill and head.'),
    ('depth', 'Frame depth (m)', '0.02 to 1', 'GLAZING', 'How deep the frame stands in the wall.'),
    ('look', 'Look', 'GLAZING: aluminium metal steel dark-steel wood, or a material. LIFT: cage mine freight passenger platform', 'GLAZING, LIFT, STATION, SIGNAL, CHUTE', 'LIFT: cage, mine, freight, passenger, platform, scissor, slab, birdcage, lantern, screw or grown. CHUTE: glass or steel. What a window frame is made of, what kind of lift it is, or the model number a STATION wears (none: you built one there).'),
    ('door', 'Doorway bay', '-1 or a bay from 0', 'GLAZING', 'That bay is a doorway, open to the floor, with a pane over it.'),
    ('door_head', 'Doorway height (m)', '1.5 up to the head', 'GLAZING', 'The top of the doorway.'),
    ('pane', 'Pane kind', 'c d t f w m e x b l o h s', 'GLAZING', 'Every pane\'s kind: clear, dirty, tinted, frosted, wired, mesh, empty, pre-cracked, glass block, leaded diamonds, roundels, honeycomb, church window.'),
    ('panes', 'Pane kinds', 'a letter a pane', 'GLAZING', 'Each pane\'s own kind, bay by bay along the wall and bottom to top; panes past the end take pane.'),
    ('infill', 'Fill the wall back', '1 or 0', 'GLAZING, BREACH', 'Builds the cut wall tiles back below the sill and above the head (round the hole).'),
    ('cut', 'Cut the wall', '1 or 0', 'GLAZING', '0 stands it in an opening without cutting anything.'),
    ('wall', 'Wall material', 'a STRUCT material', 'GLAZING, BREACH, LIFT', 'LIFT: what a walled shaft and a passenger car are made of. Elsewhere: What the wall built back below the sill and above the head (or round the hole) is made of (3, the wall finish).'),
    ('shape', 'Hole shape', 'ragged arch rect', 'BREACH', 'Ragged is knocked through: tall in the middle, falling away to the sides, with notches and teeth.'),
    ('rebar', 'Rebar', '1 or 0', 'BREACH', 'Bars hanging from the lip and standing out of the jambs (concrete only).'),
    ('rubble', 'Rubble pieces', '0 to 60', 'BREACH', 'Pieces of wall on the floor either side.'),
    ('seed', 'Seed', 'a whole number', 'BREACH', 'Another seed gives another ragged outline, chips and rubble.'),
    ('toward', 'Rubble side', '1 or -1', 'BREACH', 'Which side of the wall most of the rubble falls: -1 throws it to the other side.'),
    ('axis', 'Pin or rail', 'x y z or a,b,c', 'JOINT', 'The way a hinge turns about or a slider runs along (a hinge: x if left out; a slider: z).'),
    ('length', 'Length (m)', '0 to 30', 'JOINT, CLOTH', 'A rope, chain, spring, rod or winch: its length; a pulley: both ropes together. Left out: as laid out. A strap or a cable (CLOTH): its length.'),
    ('min', 'Least', 'degrees (hinge) or metres', 'JOINT', 'How far a hinge turns one way (negative), a slider runs back, or a winch reels in.'),
    ('max', 'Most', 'degrees (hinge) or metres', 'JOINT', 'How far a hinge turns the other way, a slider runs on, or a winch pays out.'),
    ('cone', 'Swing (degrees)', '0 to 179', 'JOINT ball', 'How far a ball joint swings from where it was laid out.'),
    ('cone2', 'Swing across (degrees)', '0 to 179', 'JOINT ball', 'The swing the other way, for an oval cone (a shoulder). The cone if left out.'),
    ('twist', 'Twist (degrees)', '0 to 179', 'JOINT ball', 'How far a ball joint twists either way.'),
    ('stiffness', 'Springiness (Hz)', '0 to 60 (CLOTH 1 to 120)', 'JOINT, CLOTH', 'A spring: how stiff (3 if left out). A hinge or slider with it springs back to where it was laid out. A CLOTH: how firmly its links hold (30).'),
    ('damping', 'Damping', '0 to 10', 'JOINT', 'How soon a spring stops bouncing: 0 bounces on, 1 settles at once (0.5).'),
    ('motor', 'Motor', 'speed servo off', 'JOINT', 'speed: turns (or runs, or reels) at a speed; servo: goes to the target and holds there.'),
    ('speed', 'Speed', 'JOINT: degrees or metres a second. LIFT: 0.1 to 8 metres a second', 'JOINT, LIFT, CONVEYOR, TRACK powered, CHUTE, MACHINE', 'Machines: metres a second. How fast the motor goes. On a joint, 0 with a force is a brake. A lift runs at 1.6 if left out, and always eases away and in.'),
    ('floors', 'Floor names', 'words with commas between, lowest first', 'LIFT', 'What the car says it goes to: LOBBY,CLINIC,DIRECTOR. FLOOR 1, FLOOR 2... if left out.'),
    ('stops', 'Stops at (heights)', 'metres with commas between, lowest first', 'LIFT', 'The floor heights it serves: 0,4,8. Every floor beside it if left out.'),
    ('sides', 'Opens on', 'n, e, s, w with commas between', 'LIFT', 'The sides it may open on. One side, facing the open floor, if left out; a second only where a floor needs it.'),
    ('start', 'Starts at', '1 is the lowest; SHIFT: a state', 'LIFT SHIFT, SIGNAL, STORAGE', 'SIGNAL switch, latch: 1 starts it on; dial: where it is set. STORAGE: open or shut. LIFT: the stop the car stands at when the map begins. SHIFT: the state that starts the clock.'),
    ('wait', 'Runs by itself (seconds at each floor)', '0 to 600', 'LIFT, MOVER', 'MOVER with loop: how long it stands at each end. Above 0 the lift goes up and down on its own, standing this long at each floor. 0: it waits to be called.'),
    ('shaft', 'Shaft', 'posts, mesh or walls', 'LIFT', 'What stands round the car. The look chooses if left out.'),
    ('tall', 'Car height', '2.1 to 6 metres', 'LIFT', 'Room inside the car. 2.4 if left out.'),
    ('gates', 'Gates', '0 or 1', 'LIFT', '0: no doors on the car and no gates on the landings. Mind the gap.'),
    ('lamp', 'Own lamp', '0 or 1', 'LIFT', 'A lamp in the roof of the car. A LIGHT set inside the car takes its place and rides with it.'),
    ('needs', 'Needs state', 'a state name', 'LIFT, STORAGE', 'STORAGE: locked until this is on. The lift is dead until this state is set: a breaker, a key, a door code.'),
    ('locked', 'Says when dead', 'plain words', 'LIFT, STORAGE', 'STORAGE: what it says when it will not open. What the landing says while the lift has no power: FREIGHT LIFT / FUSE PULLED.'),
    ('force', 'Motor force', 'newtons (N m about a hinge)', 'JOINT', 'The most the motor pushes with: a load heavier than this stalls it.'),
    ('target', 'Motor target', 'degrees or metres', 'JOINT', 'Where a servo goes to (a winch: the length it reels to).'),
    ('switch', 'Runs while', 'a state name', 'JOINT', 'The motor runs only while this state is set (a lever).'),
    ('breaks', 'Snaps at (N)', '0 and up', 'JOINT', 'The pull that snaps it, with a sound; 0 or left out never. A rope or chain also snaps when shot through.'),
    ('state', 'Sets when it snaps', 'a state name', 'JOINT', 'A state set to 1 when it snaps or is shot through: a script hears it.'),
    ('over', 'Wheel', 'a,b,c', 'JOINT pulley, CHUTE', 'CHUTE: how far up it goes before it goes across. Where propA\'s rope goes over (absolute).'),
    ('over2', 'Second wheel', 'a,b,c', 'JOINT pulley', 'Where propB\'s rope goes over (absolute).'),
    ('ratio', 'Ratio', '0.1 to 10', 'JOINT pulley', 'How much rope one side pays out for the other\'s: 2 lifts twice the load half as far.'),
    ('radius', 'Thickness (m)', '0 to 0.1', 'JOINT, CLOTH', 'How thick the rope or chain is drawn; a cable (CLOTH): how thick it is.'),
    ('drop', 'Hangs down (m)', '0.1 to 8', 'CLOTH curtain', 'How far a curtain hangs from its rail (1.6 if left out).'),
    ('width', 'Width (m)', '0.01 to 0.5', 'CLOTH strap', 'How wide a strap is (0.05 if left out).'),
    ('loose', 'Far end free', '1 or 0', 'CLOTH cable', '1: a cable hangs from its first end alone, its far end lying free.'),
    ('tread', 'Step tops material', 'a structure material 0 to 51 (not 1, 4, 6, 9, 17 or 30)', 'STAIR', "What the steps are walked on: the top 4 cm of each step. The Builder's Paint tool sets it on a click on a step top."),
    ('riser', 'Step fronts material', 'a structure material 0 to 51 (not 1, 4, 6, 9, 17 or 30)', 'STAIR', "The step fronts and the body under the tops. Blank: the step tops' material."),
    ('stringer', 'Side rails material', 'a structure material 0 to 51 (not 1, 4, 6, 9, 17 or 30)', 'STAIR', 'The side rails (with the rails field on).'),
    ('deck', 'Balcony floor material', 'a structure material 0 to 51 (not 1, 4, 6, 9, 17 or 30)', 'LAYER', "What the balconies (= tiles) on this storey are walked on. The Builder's Paint tool sets it on a click on a balcony."),
    ('edge', 'Balcony edge material (LAYER) / broken edge (BREACH)', 'LAYER: a structure material 0 to 51 (not 1, 4, 6, 9, 17 or 30); BREACH: concrete brick clean', 'LAYER, BREACH', "LAYER: the balconies' edges and undersides, under a 4 cm walking face (blank: the balcony floor's). BREACH: what shows in the broken edge, a concrete core with rebar, brick, or a clean cut."),
    ('railing', 'Railing material', 'a structure material 0 to 51 (not 1, 4, 6, 9, 17 or 30)', 'LAYER', 'The railings along the open balcony edges.'),
    ('trim', 'Edge trim material', 'a structure material 0 to 51 (not 1, 4, 6, 9, 17 or 30)', 'STRUCT', "A flooring's edge: a band of this material along its sides, the rest the material field. The Builder's Flooring tool lays it; its Paint tool paints it on a click near the edge."),
    ('trimwidth', 'Edge trim width (m)', '0.01 to 1', 'STRUCT with trim', 'How wide the edge band is. 0.1 if left out.'),
    ('drape', 'Follows the ground', '1 or 0', 'STRUCT on the land', '1: a flooring laid over the ground that follows its slope, a path or a patio on a hill. You walk on the ground itself; nothing to bump into.'),
    ('footing', 'On a slope', 'pad foundation stilts stepped', 'STRUCT', "Stands a room or a floor on the land (or raised off a floor): the box is its footprint, its top the floor in the material field. pad: the ground under it is made level; foundation: a base reaches down to the ground on the low side; stilts: posts hold it and you can walk under it; stepped: terraces up the slope with steps between. Things inside it stand on its floor; its walls stand on it; a door on a raised edge gets steps down to the ground. The Builder's Room tool gives every room on a slope one."),
    ('snap', 'Floor sits on', 'low mean high fixed', 'STRUCT with footing', 'Which ground under the footprint the floor is measured from (mean if left out). fixed: the bottom field is the height itself. Move the footprint and it measures the ground again.'),
    ('raise', 'Raise (m)', '0 to 6', 'STRUCT with footing', "Lifts the floor that far above its ground (indoors, above the floor below) on a base of the base material. The Builder raises it by pulling the floor's edge up in the 3D view."),
    ('base', 'Foundation material', 'a structure material 0 to 51 (not 1, 4, 6, 9, 17 or 30)', 'STRUCT with footing', 'The base, the posts and the door steps. 42 (cast concrete) if left out.'),
    ('cap', 'Floor edge material', 'a structure material 0 to 51 (not 1, 4, 6, 9, 17 or 30)', 'STRUCT with footing', "A band round the floor's top edge (a stone lip on a brick base)."),
    ('capwidth', 'Floor edge width (m)', '0.02 to 0.5', 'STRUCT with cap', 'How wide that band is. 0.1 if left out.'),
    # The sky, changed for one map, and a terminal's words (CustomCampaign.cpp).
    ('sun_turn', 'Sun: which way (degrees)', '-360 to 360', 'MAP (outdoors)', 'Where the sun stands round the map: 0 east, 90 south, 180 west, 270 north. The sky\'s own if left out.'),
    ('sun_height', 'Sun: how high (degrees)', '1 to 90', 'MAP (outdoors)', '5 is a long-shadowed evening, 90 straight overhead. The sky\'s own if left out.'),
    ('sun_strength', 'Sun: how bright', '0 to 6', 'MAP (outdoors)', '0 no sun, 2 a clear day. The sky\'s own if left out.'),
    ('sun_colour', 'Sun: colour', '#RRGGBB', 'MAP (outdoors)', '#FFB070 is a low orange sun. The sky\'s own if left out.'),
    ('clouds', 'Drifting clouds', '1 or 0', 'MAP (outdoors)', 'The Exclusion Zone\'s weather: sunbeams and ground mist under any sky, and clouds that move where the sky has no picture of its own (zone_overcast, industrial_night).'),
    ('wildlife', 'Outdoor life', '1 or 0', 'MAP (outdoors)', 'Wind, birds and crickets by the ground you stand on, frogs at the ponds, and fires and anomalies you hear before you see.'),
    ('music', 'Music level', '0 to 1', 'MAP', 'How loud the score plays here: 0 silent, 1 as mixed. The sky\'s own if left out (zone_overcast 0.3).'),
    ('grade', 'Colour grade', '0 to 1', 'MAP', 'How much of the game\'s cold indoor look (teal shadows, stronger colour) lies over this map: 0 none, 1 full. Left out: full indoors, none outdoors.'),
    ('dark_vision', 'Dark vision', '0 to 1', 'MAP, DARK', 'How far the player\'s own eyes take over in the dark: grey, dim, soft and shimmering, clearer the longer they stay, and spoiled by any light. 1 is fully, 0 is plain black as a camera sees it. Left out: 1 indoors and in a DARK box, 0 outdoors, where the night sky has a look of its own. A DARK box may give its own.'),
    ('climb', 'Climbing height', '0 to 2.5', 'MAP', 'How high anybody can pull themselves up in here, in metres. Facing something and pressing jump goes over it if it is thin, and up onto it if it is not. Left out: 2, which is as high as a tucked jump has always reached. 0 is not at all. To keep people off one wall, build it higher than that.'),
    ('stamina', 'Running time', '0 to 600', 'MAP', 'How many seconds anybody can run flat out in here before they have to walk for a bit. Left out: whatever the campaign says. 0 is for ever.'),
    # What lies past the edge (Horizon.h).
    ('horizon', 'Past the edge', 'the set= name of a HORIZON, or none', 'MAP', 'Which HORIZON this map looks out on. Left out: the one without a name, if the map is outdoors on the land.'),
    ('set', 'Horizon name', 'a name', 'HORIZON', 'What a map asks for with horizon=. Left out, it is round every outdoor map.'),
    ('ground', 'Ground material', 'a structure material, or none', 'HORIZON', 'What the land out there is made of. none: nothing there at all, for towers over a gulf. Grass and leaf litter if left out.'),
    ('floor', 'Ground height (m)', '-400 to 400', 'HORIZON', "How high its ground starts where there is no TERRAIN. Match the map's floor, or go far under it for a drop. 0 if left out."),
    ('rough', 'Lumps (m)', '0 to 60', 'HORIZON', "How uneven its ground and roof are. They are level at the map's edge and at full strength 12 m out."),
    ('roof', 'Roof height (m)', '-400 to 800', 'HORIZON', "Puts a roof over it. Match the map's ceiling. It comes down to the ground at the far end, so a cave is closed. Open sky if left out."),
    ('roof_material', 'Roof material', 'a structure material', 'HORIZON', "The ground's if left out."),
    ('model_size', 'Model size', 'low,high (0.1 to 60)', 'HORIZON', 'How many times their own size the models stand. A rock at 1 cannot be seen at 300 m; try 2,12. 0.8,1.3 if left out.'),
    ('towers', 'Towers (m high)', 'low,high (0 to 800)', 'HORIZON', 'Concrete slabs between these heights, most of them nearer the low one. Under a roof a tall enough one holds it up.'),
    ('tower_size', 'Tower width (m)', '4 to 120', 'HORIZON', 'Roughly how wide. 18 if left out.'),
    ('tower_material', 'Tower material', 'a structure material', 'HORIZON', '15 (concrete) if left out.'),
    ('gap', 'Nothing nearer than (m)', '0 to 1000', 'HORIZON, PRIM bars', 'PRIM bars: the gap between them in metres. Keeps towers and models this far from every map, so there is a gulf to look across. 0 if left out.'),
    ('lights', 'Tower lights', '0 to 1', 'HORIZON', 'How many windows are lit. They keep their colour through haze, so they read further than the walls do.'),
    ('info', 'Says when it is dead', '1 to 120 characters', 'TERMINAL', 'An info line when somebody tries it before it can work. No page opens.'),
    ('prompt', 'Says it does', '1 to 40 characters', 'TERMINAL', 'The words after the E key until it is used: START THE PUMP. OPERATE LOCAL CONTROL if left out.'),
    ('desk', 'On a steel desk', '0 or 1', 'TERMINAL', 'A records computer on its own small steel desk, not on a metal cabinet. Raised off the floor, it is a bare screen for a desk you built.'),
    ('steps', 'Steps at doors', '1 or 0', 'STRUCT with footing', '0: no steps from a door on a raised edge down to the ground outside (they come by themselves where the drop is over 0.25 m).'),
    ('terrace', 'Terrace length (m)', '1 to 12', 'STRUCT with footing=stepped', 'How long each terrace is along the footprint. 3 if left out.'),
    # Material turns, read by the STRUCT, PRIM, STAIR, LAYER and SURFACE parsers (CustomCampaign.cpp turnField).
    ('turn', 'Turn', '0 90 180 270 (any angle 0 to 360)', 'STRUCT, PRIM, MOVER', "MOVER: how far it swings, in degrees, -3600 to 3600. Turns the material's pattern on every face, so planks, tiles, brick courses, tread plate and grating run the other way. 0 if left out. The Builder's Paint tool turns it with R while painting, and the inspector's Turn picks it."),
    ('skinbot.wake', 'Skin stealer comes when', 'a state name', 'FIXTURE (skin stealer)', 'Nobody is there until this state is set; then it stands where it was placed. Clear the state and it leaves as soon as the player cannot see it. Left out, it is always there.'),
    ('skinbot.roam', 'Skin stealer roams when', 'a state name', 'FIXTURE (skin stealer)', 'Once this state is set the skin stealer leaves its spot and travels the maps, going where it last heard the player. Other placed skin stealers stay away while it does.'),
    ('skinbot.rooms', 'Maps it may enter', 'map numbers, 180,181,182', 'FIXTURE (skin stealer)', 'The maps the roaming skin stealer may walk into. Left out, any it can reach.'),
    ('skinbot.travel', 'Seconds per map', 'seconds', 'FIXTURE (skin stealer)', 'How long the roaming skin stealer takes to cross one map out of sight. 12 if left out.'),
    ('skinbot.grace', 'Peace after a hunt', 'seconds', 'FIXTURE (skin stealer)', 'How long it stays away after giving up a hunt. 90 if left out.'),
    ('parts', 'Missing parts', 'name:state:RRGGBB,...', 'CREATURE', 'Pieces the body is missing until each is put back: carry the prop with that part= name to it and let go. The state is set when it goes on; the last one listed only fits after the others. The colour paints that piece (leave it off to keep the body paint). Mining robot pieces: head, arm, leg.'),
    ('part', 'Is the part', 'a part name', 'CLUTTER', 'This loose prop is that missing piece of a body (see parts=).'),
    ('group', 'Group', 'a word', 'CLUTTER, MACHINE', 'MACHINE: what it hands out counts as this. What it counts as: ore, tools, anything. A drop-off with takes= takes only its group, and a script counts it with <code>@props:ore</code>.'),
    ('worth', 'Worth', '1 to 100000', 'CLUTTER, MACHINE', 'MACHINE: what each one is worth. What a drop-off adds for it, and what <code>@worth</code> adds up.'),
    ('charge', 'Power cell: lasts (seconds)', '1 to 36000', 'CLUTTER', 'Makes it a power cell: how long it runs a STATION socket before it is flat.'),
    ('sets', 'The switch it runs', 'a state', 'STATION, CONVEYOR sorter, TRACK, CHUTE, MACHINE', 'Machines count what they have done in it; a TRACK holds 1 in it while a cart is on it. socket: 1 while the cell in it has charge. dropoff: what was brought in is added to it. charger: 1 when the cell is full.'),
    ('takes', 'Takes only', 'a group', 'STATION, CONVEYOR, CHUTE', 'Belts and pipes: a group, or a model\'s number. Only things whose group= is this. Left out: anything that fits.'),
    ('dig', 'Stuck in the rock', '1 to 1000', 'CLUTTER', 'How much hitting it takes to come loose. Until then it hangs where you put it, no hand takes it and nothing moves it. A fist does 1, a pick what its digs= says. Noise carries: things that hunt hear it. On the next shift, one that was paid for is back in the rock.'),
    ('digs', 'Digs', '1 to 60', 'CLUTTER', 'It is a pick: held, Fire swings it (in VR you swing it), and one blow does this much to anything with dig=. Where people get out of breath, swinging it is what does it.'),
    ('jobs', 'Jobs a shift', '0 to 10', 'SHIFT', 'How many TASKs are handed out in one shift (2).'),
    ('goal', 'The job', 'a few words', 'TASK', 'What the screen says under the clock while it is on.'),
    ('does', 'Done when this', 'a state name', 'TASK', 'The state that says it has been done.'),
    ('count', 'Reaches', '1 to 100000', 'TASK, SIGNAL counter, MACHINE, STORAGE', 'Counter: how many times (3). MACHINE: how many it has (8, 24 at most). STORAGE: a state that holds how many things are in it. What does= has to reach (1).'),
    ('pays', 'Pays', '0 to 100000', 'TASK', 'Credit, on the spot (10).'),
    ('seconds', 'How long (seconds)', '0.1 to 3600', 'STATION SHIFT TASK, SIGNAL, MOVER, MACHINE', 'SIGNAL: how long it stays on, waits or takes. MOVER: how long the way there takes. MACHINE: how long a maker works (3). medbay: to get somebody up (4). charger: to fill a cell (20). SHIFT: how long the shift is (600).'),
    ('radius', 'Reach (m)', '0.3 to 12', 'STATION, SIGNAL sound, CHUTE', 'Sound sensor: how far it hears (8), half that through a wall. CHUTE: half its width (0.3). medbay: how near is near enough (2.6). dropoff: how wide it catches (1.1).'),
    ('in', 'Listens to', 'up to 4 states, with commas between', 'SIGNAL', 'What it hears. A Cable dragged to it in the Builder fills this in. Empty: a clock runs by itself, anything else waits.'),
    ('out', 'The switch it runs', 'a state', 'SIGNAL', 'What it says: 1 or 0, or 0 to 100 from a dial or a fade. Put the same name wherever a state is asked for.'),
    ('reset', 'Starts again on', 'a state', 'SIGNAL latch, counter', 'Lets a latch go, or starts a count from nothing.'),
    ('reads', 'Its number goes to', 'a state', 'SIGNAL counter, light', 'The number behind it: how many so far, or how light it is from 0 to 100.'),
    ('rest', 'Then off for (seconds)', '0.05 to 3600', 'SIGNAL clock', 'As long as it is on, if left out.'),
    ('level', 'At least', 'a number', 'SIGNAL level, light', 'How much is enough (50).'),
    ('notches', 'Clicks round', '1 to 20', 'SIGNAL dial', 'How many steps there are from nothing to all the way (5).'),
    ('dims', 'As bright as this is strong', 'a state', 'LIGHT', 'A dial, a fade or any switch. 0: dark. 1 or 100: as bright as the lamp gets. It goes on top of the lamp\'s own switch and flicker.'),
    ('opens', 'Opens as far as this is strong', 'a state', 'DOOR that slides', 'A dial opens it part of the way; a button opens it and lets it shut. Nobody opens it by hand.'),
    ('drive', 'Turns as fast as this is strong', 'a state', 'JOINT with a motor', 'At 0 the motor holds still.'),
    ('lit', 'Lights up while this is on', 'a state', 'LEAD', 'A signal cable: it glows along its length, with a pulse running from its first end to its second, as bright as the state is strong.'),
    ('ripples', 'Sea light on the walls: 0 none, 1 usual', '0 to 3', 'ZONE with dry', 'How much of the sea\'s light comes in through the windows and moves about on the walls, the floor and the ceiling. A hole in the floor lights the ceiling.'),
    ('angle', 'Turned (degrees)', '-360 to 360', 'STRUCT, PRIM', 'Turns it where it stands, about its middle, clockwise on the plan. It is as solid as it looks. Not for floors, trims or cloth.'),
    ('mover', 'Moved by', 'the name of a MOVER', 'STRUCT, PRIM, FIXTURE, LIGHT', 'It goes wherever that goes.'),
    ('repeat', 'Copies', '3x4 or 3x4x2: across, down the plan, up', 'STRUCT, PRIM, FIXTURE, CLUTTER, LIGHT and most things that stand somewhere', 'That many of it, step apart, the first where the record says. A named one gets _2, _3 and so on. 1024 at most.'),
    ('step', 'Each copy further by', 'x,y,z in metres', 'anything with repeat=', 'How far each copy is from the last, each way.'),
    ('glass', 'Glass colour', 'RRGGBB', 'STRUCT and PRIM of glass (material 17), BREAKABLE, GLAZING', 'Colours the glass: c03020 is red. In a window wall it is every pane. Lamps and sun that shine through it come out that colour, on the floor, the walls, the haze and whoever walks past; break the pane and the light is plain again.'),
    ('glasses', 'Pane colours', 'RRGGBB,-,RRGGBB', 'GLAZING', 'Each pane\'s own colour, in the order of panes=; - takes glass=.'),
    ('art', 'Own picture', 'the name of a SIGN_ART', 'MATERIAL', 'A picture of yours instead of the base material\'s colours; the base still says how it shines and wears. size is how many metres wide one of it is. It travels in the map, so guests see it too.'),
    ('dx', 'Goes right (m)', '-24 to 24', 'MOVER', 'Left, below 0.'),
    ('dy', 'Goes down the plan (m)', '-24 to 24', 'MOVER', 'Up the plan, below 0.'),
    ('dz', 'Goes up (m)', '-30 to 30', 'MOVER', 'Down, below 0.'),
    ('spin', 'Goes round (degrees a second)', '-240 to 240', 'MOVER', 'Round and round about x|y, by itself or while when= is on.'),
    ('loop', 'There and back', 'yes or no', 'MOVER', 'It never stops for long: wait seconds at each end.'),
    ('ease', 'Gently', 'yes or no', 'MOVER', 'Starts and stops softly (yes). no: like a machine that does not care.'),
    ('follows', 'As much as this says', 'a state, 0 to 100', 'MOVER, CONVEYOR', 'A MOVER goes that share of the way; a belt runs at that share of its speed.'),
    ('legs', 'Stands on legs', 'yes or no', 'CONVEYOR', 'no, for one that hangs or lies on something.'),
    ('side', 'Puts it off to its', 'left or right', 'CONVEYOR', 'Where what takes= names goes.'),
    ('via', 'Corners', 'x,y,z;x,y,z from the first end', 'CHUTE', 'The bends between its two ends, up to 14.'),
    ('gives', 'Gives', 'a model\'s number', 'MACHINE', 'What comes out.'),
    ('wants', 'Wants', 'ore*3,358: groups or models, and how many', 'MACHINE maker', 'What has to go in for one of what comes out. Four different things at most.'),
    ('every', 'One every (seconds)', '0.2 to 3600', 'MACHINE dispenser', 'By itself, on a clock.'),
    ('holds', 'Has in it', '358*2,57: models, and how many', 'STORAGE', 'What is in it when the map begins.'),
    ('room', 'Is full at', '1 to 200', 'STORAGE', 'How many things it takes to call it full. Its own size, if left out.'),
    ('open', 'On while it is open', 'a state', 'STORAGE', '1 open, 0 shut. A script that sets it opens or shuts it.'),
    ('size', 'Size', '0.4 to 2.5', 'STORAGE', '1 is as made.'),
    ('begins', 'Starts out: fit / hurt / down', 'fit, hurt or down', 'STATION teammate', 'How they are when the map opens.'),
    ('sells', 'What is on the shelf', 'an item: volt_mine, field_meal, bandage, detta_beer or your own', 'STATION store, SHIFT_SAY', 'One thing a shelf spot. Put several side by side. SHIFT_SAY when=bought: the line is only about this item.'),
    ('price', 'What it costs', '0 to 100000', 'STATION store, ITEM_TEXT', 'Left out on a shelf: whatever the item usually costs.'),
    ('again', 'Hurt again after (seconds)', '0 to 3600', 'STATION teammate, MACHINE', 'A dispenser that is out: yes takes back the oldest (as it is, left out), no stays empty. So there is always somebody to practise on. 0: once.'),
    ('character', 'Body (0, 1, 2)', '0 to 2', 'STATION teammate', 'Which of the players\' bodies they wear.'),
    ('counts', 'Counts the switch', 'a state', 'SHIFT', 'What the drop-offs add to.'),
    ('quota', 'Quota', '1 to 100000', 'SHIFT', 'How much has to come in before the clock runs out.'),
    ('warnings', 'Missed quotas before it is lost', '1 to 9', 'SHIFT', 'At this many the lost= state is set, and every creature awake on a map with somebody in it knows where they are.'),
    ('lost', 'Sets when lost', 'a state', 'SHIFT', 'Whatever sleeps on it wakes up.'),
    ('called', 'Counts what', 'up to 16 letters', 'SHIFT', 'The word on the counter: ORE.'),
    ('who', 'Who thinks here: everybody / players / guards / creatures', 'everybody, players, guards or creatures', 'DECISION', 'Who stops here to choose. players are the computer players.'),
    ('chance', 'How likely', '0 to 10', 'CHOICE', 'Beside the other choices: 3 is picked three times as often as 1. 0 never.'),
    ('only', 'Only for: always / hurt / fit / hunting / calm', 'always, hurt, fit, hunting or calm', 'CHOICE', 'hurt: under half their health. hunting: after somebody they have lost sight of.'),
    ('slow', 'Speed when it is close (m/s)', '0.2 to 8', 'CHASE', 'How fast it comes when it is nearly on you.'),
    ('fast', 'Speed when it is behind (m/s)', '0.2 to 12', 'CHASE', 'How fast it comes when you have got away from it. Not under slow.'),
    ('near', 'Slows down this near (m)', '0.5 to 20', 'CHASE', 'At this gap it is down to slow.'),
    ('far', 'Hurries when this far (m)', '1 to 60', 'CHASE', 'At this gap it is up to fast. More than near.'),
    ('hurts', 'Damage when it grabs', '0 to 500', 'CHASE', 'What one grab costs.'),
    ('done', 'Over when this is on', 'a state name', 'CHASE', 'The state that ends it. It is also set when it reaches the end of its line.'),
    ('ends', 'At the end it: stops / breaks', 'stops or breaks', 'CHASE', 'breaks leaves it dead at the end of the line (a fan, a press). stops lets it go about its business.'),
    ('rides', 'Rides on (a creature)', 'the name of a creature', 'LIGHT', 'The lamp is on that creature: it goes where it goes, shines where it faces and goes out when it dies or sleeps.'),
    ('casts', 'Moving things throw shadows', '1 or 0', 'LIGHT', '1: people, creatures and loose things cast shadows from this lamp too, not only the walls. A few near lamps at a time; use it where the shadow is the point.'),
    ('while', 'Only while its state is on', '1 or 0', 'ANIM_SPAWN', '1: it plays only while the state that starts it holds, and stops when that is taken away. 0: once started it plays on.'),
    ('hollow', 'People go inside it', '1 or 0', 'FIXTURE', '1: a duct, a pipe, a tank. Its inside is lit by what gets in there and not by the room around it.'),
    ('words', 'Says', 'up to 112 characters', 'SHIFT_SAY', 'What goes up on every screen.'),
    ('respawn', 'Comes back (seconds)', '0 to 3600', 'PICKUP', 'How long after it is taken it lies there again, for everyone in the game. 0 or left out: never.'),
    ('armor', 'Armor', 'yes or no', 'ACTOR', 'Whether this person counts as armored, which doubles their health. Left out, enemies in a vest are armored; staff, the Investigator and your own side are not.'),
    ('throws', 'Throws things', 'no, yes or often', 'CREATURE', 'Whether it picks up loose things and throws them at you. Left out, its kind decides: brutes, wardens, chimeras, miners and transformed do when they cannot reach you, each up to a weight it can lift.'),
    ('attached', 'Attached', 'no, loose, yes or firm', 'CLUTTER, FIXTURE, CLOTH', 'It stays exactly where you put it, on a wall, a hook or nothing at all, until somebody takes it or hits it. Then it is a loose thing like any other. loose: a nudge does it. yes: a hand, a thrown thing, a good shot. firm: a hand or a blast. A FIXTURE with this can be taken off its wall. On a cable or a strap it is what its ends take before they let go (yes if left out). Fire extinguishers are attached by themselves. A thing that only sinks a little into the floor needs none of this: it sleeps where you put it until it is touched.'),
    ('folds', 'Folds', '0 to 0.15', 'CLOTH curtain', 'How deep a curtain hangs in folds, in metres (3 cm if left out). 0 is flat as a board.'),
    ('battered', 'Battered', '0, 1 or 2', 'CLUTTER, DOOR', 'How bent it already is when the map opens: 0 as new, 1 knocked about, 2 a wreck. The same dents every time. For metal things and steel doors; wood and bars do not dent.'),
    ('boards', 'Boarded up', '0 to 4', 'a DOOR that swings', 'So many planks nailed across it on the side it opens to. It does not open until they are off: fists, rounds, thrown things and blasts take them, one at a time, and it is heard. Creatures and guards tear them down too if the door has a strength.'),
    ('quiet', 'Rounds it lasts', '0 to 999', 'ITEM_TEXT', 'Makes the item a suppressor for the handgun, good for that many rounds (half as many again on Easy, a third fewer on Hard).'),
    ('bends', 'Takes dents', '1 or 0', 'CLUTTER', 'Whether blows leave dents in it, whatever it is made of. Larger metal things do by themselves; 0 keeps one smooth.'),
    ('when', 'Only when this is on', 'a state name', 'a Film camera, STATION, MOVER, CONVEYOR, TRACK, CHUTE, MACHINE', 'MOVER: it goes there while this is on. A dispenser hands one out each time it comes on. The other machines work only while it is on. STATION: it only works while the state is set. Film camera: '+'When that state turns on, the game stops the player and shows this camera\'s move, once. Cameras on the same state play one after the other. Jump skips. Left out, the camera is only for the Builder\'s own films.'),
    ('zoom', 'Zoom', '0.7 to 4.5', 'a Film camera', 'How close the lens is at the start: 1 as the eye sees, 3 a close-up.'),
    ('zoomto', 'Zoom to', '0.7 to 4.5', 'a Film camera', 'How close the lens is at the end of the move.'),
    ('bars', 'Black bars', 'yes or no', 'a Film camera', 'The black bands above and below while the player is shown it.'),
    ('eyeshine', 'Eyes shine back', 'RRGGBB, or off', 'CREATURE', 'The colour its eyes throw back at the player\'s torch, seen from further than the torch lights it. Its kind\'s own if left out: huntsman pale green, wasp amber, warden red, chimera yellow-green. The other kinds have no eyes to shine, so it does nothing on them.'),
    ('body', 'Whose body', 'distilled, hollowed, receiver', 'CREATURE (kind 7)', 'What this Transformed used to be. distilled only looks different. hollowed is an empty suit, flat on the floor until somebody comes within two and a half metres, makes a loud noise near it or shoots it (give it a wake state and it waits for that instead). receiver plays other people\'s cries for help while you are near, and when it sees you it tells every creature within 16 metres. Left out, it wears the work suit.'),
    ('wrecked', 'Wrecked when', 'a state name', 'CREATURE', 'While that state is set the body comes apart: its fitted parts (see parts=) come off and lie where it stood, and it has to be built again. The state clears itself.'),
    ('keeps', 'You keep its (part)', 'one of its parts', 'CREATURE', 'When it is wrecked this part comes away in your hand instead of landing on the floor, and it goes back in by itself, last, once the rest are on.'),
    ('scrapped', 'Destroyed for good when', 'a state name', 'CREATURE', 'When that state is set the parts on it come off and stay on the floor, the body is gone, and the part you keep comes to you. It can be built again from another body with the same kept part.'),
    ('by', 'Played by', 'a companion\'s name', 'ANIM_SPAWN', 'The companion with that display= name plays it himself. It waits until he is there and starts from where he stands.'),
    ('talk', 'Talk (dialogue node)', 'a DIALOGUE node name', 'CREATURE', 'The player can talk to this ally with E: its line floats above it and the replies stand beside it. Replies set states, which orders= can read.'),
    ('orders', 'Takes orders from', 'a state name', 'CREATURE', 'That state commands it: 1 follow, 2 stay where it is, 3 fight what comes near.'),
    ('voice', 'Voice line', 'a recorded line name', 'SCRIPT_ACTION MESSAGE', 'Plays that recorded line from the body the caption names (D4: ...), or beside the player.'),
    ('ends', 'Cable ends', 'clamp, bare', 'LEAD', 'A cable is drawn with a small block at each end where it is tied off. bare leaves the blocks out, for a mass of cable that should read as one tangle.'),
    ('cable', 'Cable material', '0 to 20', 'CHAIN', 'What a hanging chain is made of: left out it is chain links; 7 and up is a torn cable, dark and loose (LEAD’s materials).'),
    ('treadturn', 'Step tops turn', '0 90 180 270 (any angle 0 to 360)', 'STAIR', "Turns the step tops' material: planks across the flight or along it. 0 if left out."),
    ('deckturn', 'Balcony floor turn', '0 90 180 270 (any angle 0 to 360)', 'LAYER', "Turns the balconies' floor material on this storey. 0 if left out."),
    ('wallturn', 'Walls turn', '0 90 180 270 (any angle 0 to 360)', 'SURFACE', "Turns the map's wall finish (above a painted dado band, the paint). 0 if left out."),
    ('floorturn', 'Floors turn', '0 90 180 270 (any angle 0 to 360)', 'SURFACE', "Turns the map's floor finish on the walking face. 0 if left out."),
    ('ceilingturn', 'Ceilings turn', '0 90 180 270 (any angle 0 to 360)', 'SURFACE', "Turns the map's ceiling finish. 0 if left out."),
    ('skirting', 'Skirting board', 'a material number (0-51, 54-80, 200-247)', 'SURFACE', "A board along the foot of every wall, in this material. None if left out."),
    ('skirtheight', 'Skirting height', '0.03 to 1', 'SURFACE', "How tall the skirting is, in metres. 0.12 if left out."),
    # PRIM options, read by the PRIM parser (CustomCampaign.cpp).
    ('hand', 'Winds', 'left or right', 'PRIM spiral', 'Which way a spiral stair winds as you climb it: right (if left out) turns anticlockwise on the plan, left the other way.'),
    ('rails', 'Rails', 'both left right none', 'PRIM catwalk, PRIM ladder', "Which sides of a catwalk have a 1.1 m guard rail, as you walk toward its facing: both if left out. On a ladder, none draws nothing at all and leaves the climb, to lay over a ladder model."),
    ('thick', 'Thickness (m)', '0.05 to 1.5', 'PRIM arcwall, culvert, tower', "A curved or round wall's thickness (0.3 if left out) or a culvert's concrete shell (0.2)."),
    ('tilt', 'Tilts up toward its front (degrees)', '-75 to 75', 'PRIM tilt', 'How steeply the slab climbs the way it faces. Its lowest corner stays at z.'),
    ('lean', 'Leans to the side (degrees)', '-75 to 75', 'PRIM tilt', 'How steeply it climbs across its width as well.'),
    ('top', 'Width at the top (share)', '0.1 to 1', 'PRIM tower', 'How wide the round wall is at the top, as a share of its full width.'),
    ('waist', 'Width at the waist (share)', '0.1 to 1', 'PRIM tower', 'Its narrowest, part of the way up: a cooling tower is about 0.6. Left out, it goes straight from foot to top.'),
    ('foot', 'Width at the foot (share)', '0.1 to 1', 'PRIM tower', 'How wide it is at the ground. 1 if left out.'),
    ('arc', 'How much of the ring (degrees)', '45 to 360', 'PRIM tower', 'Less than 360 leaves a gap in the wall on the side it faces, to walk in by.'),
    ('fixed', 'Height', '1 or 0', 'STRUCT, PRIM (outdoors)', '1: its heights are what they say, and the ground under it has no part in it. For a wall across a slope, a floor in a cellar, a bridge. 0 (left out) is measured from the ground.'),
    ('fine', 'Shape of the ground', '1 or 0', 'TERRAIN', '1: slopes are slopes, and a brush can move the ground by ten centimetres. 0 (left out): every metre is rounded to a whole metre, as in older maps.'),
    ('edgefade', 'At the edge', '1 or 0', 'MAP (indoors)', '0: no haze closes in where the maps stop. For a long view out of an open side. Under a daylight sky there is none anyway.'),
    # Underground (CaveField.h), read by World::settleExclusionFacilityOnTerrain.
    ('cave', 'In a cave', '1 or 0', 'FIXTURE CLUTTER CREATURE PICKUP LIGHT on the land', 'Measured from the floor of the carved cave under it (CAVE records), not from the land on top: a lantern in the mine, not on the hill over it.'),
    ('lure', 'Draws the Pointer', '1 or 0', 'LIGHT', 'A Pointer goes to moving light, and takes this lamp for one: while it burns the creature comes to it and waits where it went out. For a chase rig, a hand lamp, a bulb about to go. Of several, it goes to the one that came on last. 0 if left out.'),
    ('shun', 'Skin stealer keeps off (m)', '0 to 8', 'LIGHT', 'A hunting skin stealer will not come this near the lamp while it is lit: it goes round, or waits at the edge. Hang the lamp on a prop and a rope and the safe place swings with it. 0 if left out.'),
]


def table(header, rows):
    out = '<table><tr>%s</tr>' % ''.join('<th>%s</th>' % esc(h) for h in header)
    for r in rows:
        out += '<tr>%s</tr>' % ''.join('<td>%s</td>' % (c if isinstance(c, str) and c.startswith('<') else esc(c)) for c in r)
    return out + '</table>'


def shots():
    os.makedirs(IMAGES, exist_ok=True)
    listing = os.path.join(ROOT, '.build', 'guide-shots.txt')
    os.makedirs(os.path.dirname(listing), exist_ok=True)
    number = {m['name']: m['index'] for m in starter.build().maps}
    with open(listing, 'w') as fh:
        for name, m, x, y, yaw, pitch, lift, _ in SHOTS + SHOWCASE_SHOTS:
            fh.write('%s %d %g %g %g %g %g\n' % (name, number[m], x, y, yaw, pitch, lift))
    subprocess.run([os.path.join(ROOT, 'RawMetal.exe'), '--zone-pack=' + PACK, '--zone-shots=' + listing], cwd=ROOT, check=True)
    from PIL import Image
    for name, *_ in SHOTS + SHOWCASE_SHOTS:
        ppm = os.path.join(ROOT, '.build', 'shot', name + '.ppm')
        Image.open(ppm).convert('RGB').save(os.path.join(IMAGES, name + '.jpg'), quality=86, optimize=True)
        os.remove(ppm)


def sky_list():
    """The catalog skies (src/world/SkyboxCatalog.h) named for a MAP skybox field."""
    import re
    text = open(os.path.join(ROOT, 'src', 'world', 'SkyboxCatalog.h'), encoding='utf-8').read()
    rows = re.findall(r'\{"(\w+)", "([^"]+)", (\d+), (true|false)(, [^}]*)?\}', text)
    own = ['<code>%s</code> (%s)' % (i, html.escape(l)) for i, l, r, t, haze in rows if haze]
    brutal = [i for i, l, r, t, haze in rows if not haze and i.startswith('skybox_')]
    return ('Each of these brings its own light and air: the sun or the moon where the panorama has it, in its colour, a fill of its own colour and strength, and how far the eye opens (a night stays dark). The MAP ambient turns its fill around 0.3 (0.3 keeps the sky as made; 0.15 halves it), and MAP haze fields replace its air: ' + ', '.join(own) + '. '
            'The %d Brutal panoramas are <code>skybox_emx_1</code> to <code>skybox_emx_35</code> and <code>skybox_plain_emx_1</code> to '
            '<code>skybox_plain_emx_14</code>. The Campaign Builder\'s Map sky list shows every one by name.' % len(brutal))


def main():
    if '--shots' in sys.argv:
        shots()
    s = starter.build()
    index = {'maps': [{'name': m['name'], 'col': m['col'], 'row': m['row']} for m in s.maps], 'items': s.index}
    where = {}
    for it in s.index:
        where.setdefault(it['title'], it)
    mapname = {i: m['name'] for i, m in enumerate(s.maps)}
    scripts_map = next(i for i, m in enumerate(s.maps) if m['name'] == 'Scripts')
    models = starter.models()

    o = ['<!doctype html><html><head><meta charset="utf-8"><title>Custom maps: the guide</title><style>%s</style></head><body><main>' % CSS]
    o.append('<h1>Making custom maps</h1><p class="lede">A custom map is one <b>.rmc</b> file: a RawMetal Campaign. Put it in <code>custom maps</code> beside the game, '
             'start the game, and pick it under <b>CUSTOM MAPS</b> on the title screen. Inside, an .rmc is readable text you write by hand. This guide shows how it works, with '
             '<b>Starter Map (old).rmc</b> as the worked example: a walkable debug world with every part of a map lined up and labelled. '
             '<b>Starter Map.rmc</b> is the new museum, which those exhibits are moving into.</p>')
    o.append('<nav><a href="#start">Quick start</a><a href="#editor">Editor workflow</a><a href="#file">The file</a><a href="#space">Space and height</a><a href="#levels">Levels</a><a href="#stitch">Stitching maps</a><a href="#outdoors">Outdoors and terrain</a><a href="#scripting">Scripting</a><a href="#records">Records</a><a href="#format2">Format 2</a>'
             '<a href="#starter">Starter Map (old) tour</a><a href="#values">Value tables</a><a href="#models">All models</a><a href="#errors">When it fails</a></nav>')

    o.append('<h2 id="start">1. Quick start</h2>')
    o.append('<figure>%s<figcaption>Where everything lives after you unzip the game.</figcaption></figure>' % folder_diagram())
    o.append('<ol><li>Copy <code>Starter Map (old).rmc</code> to <code>My Map.rmc</code> in the same folder.</li>'
             '<li>Right-click it, choose <b>Open with</b>, then <b>Notepad</b> (tick <i>Always use this app</i> so .rmc files open in Notepad from then on). '
             'Change the <code>CAMPAIGN|STARTER MAP|0</code> line to <code>CAMPAIGN|MY MAP|0</code> and save.</li>'
             '<li>Start the game: <b>CUSTOM MAPS</b> now lists MY MAP. Each .rmc file is its own campaign.</li>'
             '<li>Delete the parts you do not want, move the rest, and add your own. Restart the game, or reopen the CUSTOM MAPS menu, to reload.</li></ol>')
    o.append('<div class="note"><b>Starting from a blank Notepad file?</b> Notepad saves it as <code>My Map.txt</code>. Turn it into a campaign by renaming it to '
             '<code>My Map.rmc</code>. If you cannot see the <code>.txt</code> on the end, open File Explorer, choose <b>View</b>, then <b>Show</b>, and tick '
             '<b>File name extensions</b>. Windows asks whether you are sure you want to change the extension: choose <b>Yes</b>. '
             'Saves follow the map through the rename.</div>')
    o.append('<div class="note">The game rescans the folder every time the CUSTOM MAPS menu opens, so you can edit, save and reopen the menu without quitting. '
             'Any file that fails to load is skipped and listed in <code>RawMetal-custom-maps.txt</code> next to the game, with the line number of the problem.</div>')
    o.append('<p>A smallest working map, one closed room 6 x 6 m with a lamp:</p><pre>%s</pre>' % esc(
        '--- CUSTOM_CAMPAIGN_DATA_START ---\nCAMPAIGN|TINY ROOM|0\n'
        'MAP|0|Tiny room|0|0|3.5|3.5|0|0|3|0.3|industrial_night|0|0|0|0|0\n'
        'LAYER|0|0|Floor|0|0\n' + '\n'.join('ROW|0|0|%d|%s' % (y, ('########' if y in (0, 7) else '#......#') + '#' * 16 if y < 8 else '#' * 24) for y in range(24)) +
        '\nLIGHT|0|4|4|2.85\n--- CUSTOM_CAMPAIGN_DATA_END ---'))

    o.append('<h2 id="file">2. The file</h2>')
    o.append('<figure>%s<figcaption>Anything before the start marker is ignored. Every line between the markers is one record: a tag, then fields split by <code>|</code>. Lines starting <code>#</code> are notes.</figcaption></figure>' % anatomy_diagram())
    o.append('<p>Save as plain text (UTF-8 or ASCII). Numbers use a dot for decimals. A field can be left empty (<code>||</code>) where the reference says it is optional.</p>')
    o.append('<h3>Reading a record</h3><figure>%s<figcaption>A FIXTURE record: in map 4, model 27 (a CRT monitor) at x 12.5, y 6, '
             'standing on a 0.75 m plinth, 0.42 x 0.40 x 0.38 m, turned to face south, solid.</figcaption></figure>' %
             record_diagram('FIXTURE|4|27|12.5|6|0.75|0.42|0.4|0.38|3.1416|1', ['record', 'map', 'model', 'x', 'y', 'base', 'width', 'depth', 'height', 'yaw', 'solid']))

    o.append('<h2 id="space">3. Space and height</h2>')
    o.append('<figure>%s<figcaption>One map from above: 24 x 24 metres, one tile per metre. x grows east, y grows south. '
             'Positions are map metres, so 12 12 is the middle of any map.</figcaption></figure>' % coordinate_diagram())
    o.append('<figure>%s<figcaption>The tile grid: the 24 ROW records of a layer. Tiles give you rooms quickly; STRUCT boxes give you anything finer.</figcaption></figure>' % tiles_diagram())
    o.append('<figure>%s<figcaption>Side view. Every height is in metres from the map\'s bottom layer.</figcaption></figure>' % heights_diagram())
    o.append('<h2 id="levels">4. Levels: stacking floors in one map</h2>')
    o.append('<p>A map can have several layers, one above another. Layer 0 is the ground floor. Each upper layer is its own LAYER record and '
             'its own 24 ROW records, where <code>=</code> is solid deck and <code>.</code> is open air. Climb between them with a STAIR whose '
             'top meets the deck edge. <b>Levels</b> in the Starter Map (old) (east of Life) is this exact room.</p>')
    o.append('<figure>%s<figcaption>One map, two layers, from the side. Heights are always from the bottom layer, so a desk on the deck has base 3.5.</figcaption></figure>' % levels_diagram())
    o.append('<pre>%s</pre>' % esc('LAYER|4|0|Hall floor|0|0\nROW|4|0|0|########################      (24 rows: walls and floor)\n...\n'
                                   'LAYER|4|1|Upper deck|3.5|0.25\nROW|4|1|1|............===========.      (24 rows: = is deck, . is air)\n...\n'
                                   'STAIR|4|6|10|12|12|0|3.5|18|0|1|1|0.08|1     (x 6-12, rises east to 3.5)\n'
                                   'FIXTURE|4|24|20|14|3.5|1.4|0.7|0.75|0|1        (a desk ON the deck)'))
    o.append('<ul><li>Leave headroom: the slab hangs <i>thickness</i> below its elevation, so a deck at 3.5 with thickness 0.25 leaves 3.25 m underneath.</li>'
             '<li>Put the MAP ceiling above the highest deck plus head height (7.5 here), and light both floors: a LIGHT under the deck and one over it.</li>'
             '<li>A deck can carry on into the next map: give that map an upper layer at the same elevation with <code>=</code> tiles on the shared edge.</li>'
             '<li>Use ZONE bottom/top to label each floor separately: the HUD then names the floor you stand on.</li></ul>')

    o.append('<h2 id="stitch">5. Stitching maps together</h2>')
    o.append('<p>One map is 24 x 24 m. Bigger places are several maps laid edge to edge on a grid: '
             '<b>east-west</b> (side by side, the seam runs north-south) and <b>north-south</b> (one above the other on the plan, the seam runs east-west). '
             'A campaign can hold up to 180 maps, and you walk across a seam with no loading screen.</p>')
    o.append('<figure>%s<figcaption>Four maps, two of each kind of seam. Green: open seams. Red: closed edges.</figcaption></figure>' % stitch_diagram())
    o.append('<ol><li>Give every map an origin on the 24 m grid: <code>0 0</code>, <code>24 0</code>, <code>0 24</code>, <code>24 24</code>... '
             '(origin is MAP fields 4 and 5). Map numbers are separate from position: map 7 may sit anywhere.</li>'
             '<li>On each shared edge set the open flag on <b>both</b> maps: openE on the west map and openW on the east one; openS on the north map and openN on the south one.</li>'
             '<li>Keep the edge tiles floor on both sides. Row 23 of the north map meets row 0 of the south map; column 23 of the west map meets column 0 of the east map. '
             'A <code>#</code> in either closes that metre of the seam, so you can make doorways in a long seam.</li>'
             '<li>Match what crosses the seam: the same floor height (layer elevation), similar ceilings, and the same SURFACE if it should look like one room. '
             'Outdoors, terrain is one surface across the whole campaign, so it lines up by itself.</li>'
             '<li>Keep each thing inside its own map\'s 0-24 square: split a long wall into one STRUCT per map at the seam.</li></ol>')
    o.append('<p>The Starter Map (old) is %d maps stitched like this; every open edge is a seam. <b>Seams</b>, under Ground paint, marks one of each with a dirt strip and a sign '
             'naming both maps\' flags, and a closed edge at its east end.</p>' % len(s.maps))
    o.append('<figure>%s</figure>' % grid_diagram(index))

    o.append('<h2 id="outdoors">6. Outdoors and terrain</h2>')
    o.append('<p>A map is outdoors when its MAP environment is <code>1</code>. With the skybox <code>zone_overcast</code> (grey day) or '
             '<code>brutal_wasteland</code> it also gets real ground: a smooth heightfield shaped by the campaign\'s TERRAIN record and covered in rock and soil. '
             'There is no ceiling, sun and sky light it, and you can mix outdoor and indoor maps in one campaign.</p>')
    o.append('<figure>%s<figcaption>The ground in profile: TERRAIN noise between base - amplitude and base + amplitude, levelled by TERRAIN_FLAT boxes.</figcaption></figure>' % terrain_diagram())
    o.append('<pre>%s</pre>' % esc('TERRAIN|2026|1|2.5|30|0.45                      rolling ground around 1 m\n'
                                   'TERRAIN_FLAT|0|264|72|266|0|8                   level ground where the indoor row opens\n'
                                   'TERRAIN_FLAT|37|275|44|281|3.5|5                a plateau\n'
                                   'TERRAIN_CUT|50|275|58|281|-3                    a cellar, three metres down\n'
                                   'GROUND|24|284|48|286|6|1                        a gravel road\n'
                                   'HORIZON|60|6|6|121,122,118,150,73              what is past the edges: woods\n'
                                   'MAP|n|Starter Map / Ground paint|0|264|...|1|2.8|0.2|brutal_wasteland|1|1|0|1|...'))
    o.append('<ul><li><b>World metres.</b> TERRAIN_FLAT, GROUND and HORIZON are not tied to a map: their x, y are world positions (map origin plus map x, y). '
             'A pad at map 12 6 on the map with origin 24 264 is at 36 270.</li>'
             '<li><b>Heights follow the ground.</b> On an outdoor map every base, z, bottom and top is measured from the ground under it. A tree with base 0 '
             'stands on the hillside; a sign with z 1.6 is 1.6 m above the ground at its spot.</li>'
             '<li><b>Rows outdoors.</b> Leave the tiles <code>.</code>: the open flags are the boundary. <code>#</code> tiles still build 2.8 m walls if you want ruins.</li>'
             '<li><b>Smooth or stepped.</b> <code>fine=1</code> on the TERRAIN makes a slope of a slope. Without it the ground goes up a metre at a time. New land made in the Campaign Builder is fine land; an older map keeps its steps until you say otherwise.</li>'
             '<li><b>Holes.</b> <code>TERRAIN_CUT</code> takes a square hole out of the land. Things put in it stand on its floor.</li>'
             '<li><b>Indoor to outdoor.</b> You walk half a metre above a TERRAIN_FLAT\'s height: a flat at 0 '
             'walks at +0.5, a flat at -1 at -0.5. The player only steps up 0.215 m without jumping, so ground can never meet a floor at 0 flush. '
             'Level the ground at -1 outside the door and build the difference as STRUCT steps: a landing at 0, then steps at -0.17 and -0.34. '
             'Every door of the Starter Map (old)\'s facility is built this way.</li>'
             '<li><b>Which sky.</b> <code>zone_overcast</code> lays a low steam over ground below about 4 m, so low terrain reads milky white; '
             '<code>brutal_wasteland</code> has no steam and darker air, and the Starter Map (old)\'s forest uses it with a blue-grey MAP haze.</li>'
             '<li><b>More skies.</b> ' + sky_list() + '</li>'
             '<li><b>Buildings outdoors</b> are FIXTURE models (houses, sheds, the outdoor set) on a TERRAIN_FLAT pad, or STRUCT boxes. Add a SHELTER inside if the campaign has a STORM.</li></ul>')

    o.append('<h2 id="scripting">7. Scripting: making things happen</h2>')
    o.append('<p>Doors that unlock, lamps that switch, counters, messages, the end of the campaign: all of it is <b>states</b> and <b>events</b>. '
             'A state is a named whole number, 0 until something sets it (<code>starter_lever</code>, <code>relays</code>). Terminals, broken glass, '
             'timed sequences and events set states; doors, lights, terminals, creatures and events listen for them. An event is a SCRIPT_EVENT '
             'with the records below it that name it. <b>Scripts</b> in the Starter Map (old) (east of Levels) has one working station for each idea here.</p>')
    o.append('<figure>%s<figcaption>One event, left to right. Only SCRIPT_EVENT is required: on its own it fires once, the first time you walk into its box.</figcaption></figure>' % script_diagram())
    o.append('<h3>Patterns</h3>')
    o.append(table(['You want', 'Write'], [
        ('A switch that opens a door', '<code>TERMINAL|...|1|LEVER|...|door_power|0</code> and <code>DOOR|...|door_power|1</code>. No event needed.'),
        ('A counter: collect three crystals', '<span>One box event per crystal with <code>ADD|crystals|1</code>, then an event gated <code>SCRIPT_REQUIRE|map|open|crystals|&gt;=|3</code>.</span>'),
        ('Two conditions at once (AND)', 'requireState on the SCRIPT_EVENT plus a SCRIPT_REQUIRE, or several SCRIPT_REQUIREs. All must hold.'),
        ('Either of two (OR)', '<code>SCRIPT_TRIGGER|map|ev|map|any|0</code> with one SCRIPT_REQUIRE per choice.'),
        ('Something every time you enter', '<code>SCRIPT_TRIGGER|map|ev|box|all|1</code>. Without repeat, an event fires once ever.'),
        ('After the last creature dies', '<code>SCRIPT_REQUIRE|map|ev|@remaining|=|0</code> with <code>where map</code>; add <code>@kills &gt;= 1</code> so an empty map does not count.'),
        ('A warning at low health', '<code>SCRIPT_REQUIRE|map|ev|@health|&lt;|30</code>, where map, repeat 1, a MESSAGE action.'),
        ('A switch on one map that changes another', '<span>Set a state; anything on any map can listen for it. For an event that must run wherever you are, use <code>where campaign</code>.</span>'),
        ('Show progress', '<code>SCRIPT_ACTION|map|ev|MESSAGE|RELAYS {relays} / 2|4</code>.')]))
    o.append('<pre>%s</pre>' % esc(
        '# The Starter Map (old) vault: a lever AND three crystals, checked anywhere on map %d.\n'
        'SCRIPT_EVENT|{n}|starter_vault_open|0|0|24|24|-1|5|starter_lever|1|0\n'
        'SCRIPT_REQUIRE|{n}|starter_vault_open|starter_crystals|>=|3\n'
        'SCRIPT_TRIGGER|{n}|starter_vault_open|map|all|0\n'
        'SCRIPT_ACTION|{n}|starter_vault_open|STATE|starter_vault|1\n'
        'SCRIPT_ACTION|{n}|starter_vault_open|MESSAGE|VAULT OPEN: LEVER AND CRYSTALS >= 3 (ALL GATES)|4\n'
        'DOOR|{n}|17|20|7.5|0|0|0|0|0|0|starter_vault|1            (the door listens for the state)'
        .replace('{n}', str(scripts_map)) % scripts_map))
    o.append('<ul><li>Event names are unique across the whole file, and the SCRIPT_REQUIRE, SCRIPT_TRIGGER and SCRIPT_ACTION lines go after their SCRIPT_EVENT.</li>'
             '<li>A map-wide or campaign-wide event still needs a box in its SCRIPT_EVENT: use <code>0|0|24|24</code>.</li>'
             '<li>States are saved with the game, so counters and switches survive a reload.</li>'
             '<li>repeat 1 fires on the change, not every frame: a box event fires once per visit, a gate event once each time its gates go from false to true.</li></ul>')

    o.append('<h2 id="records">8. Records</h2><p>Fields in <code>[brackets]</code> are optional and can be left off the end. '
             'Every record\'s second field is the map number it belongs to.</p>')
    for title, recs in RECORDS:
        o.append('<h3>%s</h3>' % esc(title))
        o.append(table(['Record', 'What it does'], [('<code>%s</code>' % esc(r), d) for r, d in recs]))
    o.append('<p>The format also covers armed guards, dialogue and cargo lifts (the Ashfall Exclusion Zone and the shipped chapters '
             'are built from them). This guide covers the parts every map needs.</p>')

    o.append('<h2 id="format2">9. Format 2: names, overrides, properties, prefabs</h2>'
             '<p>Start the file with <code>FORMAT|2</code> and any record can carry <b>named fields</b> after its own: <code>key=value</code>, as many as you like, in any order. '
             'They change that one thing without a new record kind:</p><pre>%s</pre>' % esc(
                 'FORMAT|2\nCAMPAIGN|My map|0\n...\n'
                 'CLUTTER|0|7|8|8|0|0|17|0.6|0.6|0.6|0|0|#0|name=red_crate|tint=1,0.25,0.25|mass=3\n'
                 'CLUTTER|0|7|10|8|1.2|0|17|0.5|0.5|0.5|0|0|#0|name=held_box|frozen=1\n'
                 'FIXTURE|0|27|6|16|0|0.42|0.4|0.38|0|1|name=vault|p.code=1234\n'
                 'ACTOR|0|clock|4|1.6|0|0|0|name=turncoat|faction=enemy\n'
                 'CREATURE|0|0|4|20|0|1|0||||faction=ally|ai=guard|display=Rex|hp=500\n'
                 'SCRIPT_REQUIRE|0|open|@vault.code|=|1234\n'
                 'SCRIPT_ACTION|0|open|STATE|@held_box.frozen|0'))
    o.append('<ul><li>A key the game does not know is kept as it is, so a map made for a newer build keeps its fields through an older game\'s export and the Builder\'s save.</li>'
             '<li>Values with a <code>|</code> in them are written <code>%7C</code>, as everywhere else.</li>'
             '<li><b>Scripts</b> name a record\'s property as <code>@name.key</code> (<code>@2:name.key</code> for a record on map 2) wherever they take a state: '
             'SCRIPT_REQUIRE, and SCRIPT_ACTION STATE and ADD.</li>'
             '<li>In the Campaign Builder the inspector lists every named field under the record\'s own, with these labels; empty a row to remove it and use the last row to add one.</li></ul>')
    o.append('<table><tr><th>Field</th><th>Name</th><th>Value</th><th>On</th><th>What it does</th></tr>' + ''.join(
        '<tr data-named="%s" data-label="%s"><td><code>%s=</code></td><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>' % (esc(k), esc(label), esc(k), esc(label), esc(v), esc(on), d)
        for k, label, v, on, d in NAMED_FIELDS) + '</table>')
    o.append('<p><b>Prefabs</b> are the PREFAB, PREFAB_END and PREFAB_PLACE records in section 8: a group written once and set down anywhere, turned and raised, its names prefixed.</p>')

    o.append('<h2 id="starter">10. The Starter Map (old) tour</h2><p>Pick <b>STARTER MAP (OLD)</b> under CUSTOM MAPS. Everything stands on a plinth with a sign: '
             'the big text is its ID (the number you type in the record), the small text its name. Stand next to anything and the HUD, top left, '
             'names it in full. Nothing in it can hurt you unless you climb into a hazard pen, walk the gas strip in Scripts, wake a creature (by hitting it, or with a switch that wakes one) '
             "or step onto the Machine room's electrodes.</p><div class=\"shots\">")
    for name, *_, caption in SHOTS:
        if os.path.exists(os.path.join(IMAGES, name + '.jpg')):
            o.append('<figure><img src="guide/%s.jpg" alt="%s"><figcaption>%s</figcaption></figure>' % (name, esc(name), esc(caption)))
    o.append('</div><p>To copy anything you see, search <code>Starter Map (old).rmc</code> for its sign text (for example <code>|#27|</code> or <code>HAZARD 4</code>): '
             'the records just above it build that exhibit.</p>')
    o.append('<h3>The Showcase</h3><p>Through the gap in Welcome to Props, then east: a row of rooms for the newer systems, one aisle through them all. '
             'Everything that needs triggering has a switch (a terminal: E) beside it, and the creatures sleep until a switch or a wound wakes them. '
             'Its states all start <code>sc_</code>. At the way in, a sign gives the console command <code>THIRDPERSON</code> '
             "(open the console with <b>~</b>): the camera over Claire's shoulder, and the same again for first person.</p>")
    o.append(table(['Room', 'What is in it', 'What to do'], SHOWCASE))
    o.append('<div class="shots">')
    for name, *_, caption in SHOWCASE_SHOTS:
        if os.path.exists(os.path.join(IMAGES, name + '.jpg')):
            o.append('<figure><img src="guide/%s.jpg" alt="%s"><figcaption>%s</figcaption></figure>' % (name, esc(name), esc(caption)))
    o.append('</div>')

    def size(k):
        w, d, h = k['w'], k['d'], k['h']
        g = lambda v: ('%g' % round(v, 2))
        return '%s x %s x %s' % (g(w), g(d) if d > 0 else '(from h)', g(h))
    # The engine's own table (src/world/PrimitiveKinds.h), grouped as the Builder's Shape palette shows it.
    PRIM_KINDS = [(k['kind'], k['label'], k['group'], size(k), k['blurb']) for k in starter.prim_kinds()]
    o.append('<h2 id="values">11. Value tables</h2>')
    o.append('<h3>STRUCT materials</h3>' + table(['material', 'look'], sorted(starter.MATERIALS.items())))
    o.append('<h3>The player\'s scale</h3><p>Build to these and everything works: the PRIM defaults already do.</p>' + table(['measure', 'metres', 'what it means'], [
        ('standing height / eyes', '1.6 / 1.42', 'openings to walk through need 1.75 m clear; put windows and slots around 1.42'),
        ('crouched / prone height', '1.05 / 0.58', 'the lowest crawlspace is 0.6 m'),
        ('width (radius 0.2)', '0.4', 'gaps under 0.4 m stop her but can be seen and shot through'),
        ('automatic step', '0.215', 'risers and ledges up to this are walked; stairs use 0.17'),
        ('jump / crouch-jump', '1.04 / 1.1', 'guard rails and parapets of 1.1 m need a crouch-jump'),
        ('doors', '1.2 x 2.2', 'the doorframe and core door size')]))
    o.append('<h3>PRIM kinds</h3><p>In the Campaign Builder\'s Shape palette order, with the plain name and group it shows them under.</p>' + table(['kind', 'in the Builder', 'group', 'default w x d x h', 'what it builds'], PRIM_KINDS))
    o.append('<h3>SURFACE sets</h3>' + table(['value', 'finish'], [(-1, 'default')] + list(enumerate(starter.SURFACES))))
    o.append('<h3>Creatures, pickups, hazards, clutter</h3>')
    o.append(table(['value', 'CREATURE kind', 'PICKUP kind', 'HAZARD kind', 'CLUTTER kind'],
                   [(k, (starter.CREATURES[k] + (' (the cursed equipment: dormant until power, a worked terminal or a wound wakes it; live current kills it)' if starter.CREATURES[k] == 'Machine' else '')) if k < len(starter.CREATURES) else '',
                     (starter.PICKUPS + ['MAC-11 .380 ammo', 'MAC-11', 'Handgun', 'Shotgun', 'Sniper rifle', '.308 rifle rounds', 'Medkit (for a teammate)'])[k] if k < 10 else '', starter.HAZARDS[k] if k < 8 else '',
                     (starter.CLUTTER_KINDS + ['a model: see CLUTTER 7'])[k] if k < 8 else '') for k in range(max(8, len(starter.CREATURES)))]))
    o.append('<h3>ACTOR visuals</h3>' + table(['visual', 'body'], list(enumerate(starter.ACTORS))))

    o.append('<h2 id="models">12. All %d models</h2><p>Use the ID as the FIXTURE model. Width x depth x height is the model\'s own size in metres: '
             'stretch all three by the same factor to keep it in proportion. "Where" is its plinth in the Starter Map (old) (map name, x, y).</p>' % len(models))
    o.append('<div class="warn">Models 13 (electrical cabinet) and 47 (open container) still draw almost black in custom maps. For a container use 48 (closed).</div>')
    rows = []
    for slot, name, w, d, h, _ in models:
        it = where.get('#%d' % slot)
        loc = '%s, %g %g' % (mapname[it['map']], it['x'], it['y']) if it else ''
        rows.append((slot, name, '%.2f x %.2f x %.2f' % (w, d, h), loc))
    o.append(table(['ID', 'name', 'size (m)', 'where'], rows))

    o.append('<h2 id="editor">Editor: selection, floors and export</h2>')
    o.append('<p>The editor uses the game engine and saves native <code>.rmc</code> files. Use the matching game and editor build, '
             'then save your campaign into the game&#39;s <code>custom maps</code> folder and choose it under <b>CUSTOM MAPS</b>.</p>')
    o.append('<h3>Pick and reshape</h3><ul>'
             '<li><b>Shift-click</b> adds or removes objects from the selector. Drag a selection box in the plan to select several; Shift adds that box to the current selection. '
             'Move, Turn, Copy and Delete operate on the selection. An ordinary click picks one object.</li>'
             '<li>The plan and 3D view outline the object under the pointer. Selected objects have visible handles. Drag a footprint corner to resize it; a pipe or cable has endpoint handles.</li>'
             '<li>In 3D, select a wall or ceiling and drag its highlighted upper edge upward to create headroom. A map wall follows the native MAP ceiling. '
             'For a separate thin roof slab, drag the underside edge: the slab lifts with its thickness intact. Escape cancels the drag; one Undo restores the whole edit.</li>'
             '<li>Wall and floor finishes use metre-based texture repeats. Resizing changes how many repeats fit on a face rather than stretching one image over it. '
             'Model and material IDs remain native.</li></ul>')
    o.append('<h3>Floors / layers dock</h3><p>The adapting right dock has <b>Inspector</b> and <b>Floors / layers</b> tabs. '
             'The layer stack shows floor names, elevations, visibility and locks, with a small plan preview. '
             'Other-floor outlines let you align a new floor with the building below it.</p>')
    o.append(table(['Command', 'Result'], [
        ('New Layer... (Ctrl+Shift+N)', 'Name a new floor and choose its elevation and thickness. New upper floors reserve 2.4 m of headroom by raising the MAP ceiling when needed.'),
        ('New from Visible', 'Create an editable composite group of copies of the visible floors. Relative floor heights, stairs, masks and native materials remain intact.'),
        ('New Layer Group', 'Organize selected floors together.'),
        ('Duplicate Layers (Ctrl+Shift+D)', 'Copy selected floors and their native objects together, preserving cross-floor relationships.'),
        ('Merge Down', 'Move the active floor content onto the floor below and combine their tile layouts.'),
        ('Delete Layers', 'Remove selected floor content and retain a valid, contiguous layer list. The map keeps at least one floor.'),
        ('Stack', 'Change the order in the dock. Elevation remains a separate physical property.'),
        ('Mask', 'Use a plan selection as an editing-view mask, invert it, or remove it.'),
        ('Transparency', 'Adjust visibility while editing in 2D and 3D.'),
        ('Transform', 'Resize the floor footprint, flip the layout, or edit elevation and thickness.')]))
    o.append('<p><b>Visibility, opacity and masks are editing aids.</b> They are saved with the project as editor comments. '
             'They do not silently delete geometry from the exported playable map. Play uses the complete authored map and its real collision. '
             'To make a permanent hole, erase the floor tiles or edit its native geometry.</p>')
    o.append('<p>The standing player is <b>1.6 m</b> tall. Check the dock&#39;s headroom readout before playing an upper floor: '
             'a deck at 3.5 m under a ceiling at 4.5 m has only 1 m of room. Raise that ceiling, or lift the underside of an explicit roof slab. '
             'Place the player start on the intended floor.</p>')
    o.append('<p>On an upper layer, <code>.</code> is empty space and <code>=</code> is a walkable deck with positive thickness. '
             'The upper-floor Floor tool offers <b>Floor</b> or <b>Open space</b>; choose any floor material, including concrete. Open space cuts the floor geometry for ramp openings. The Paint tool paints local rectangles or stripes; Fill paints the connected room. Material-painted floors export as native STRUCT geometry, with metre-scale UVs. Upper <code>#</code> walls reach the authored MAP ceiling and inherit the map wall finish. '
             'Keep the game engine updated for this upper-wall behavior.</p>')
    o.append('<h3>Project history and recovery</h3><p>Each project has its own Undo and Redo history. New, Open, Starter and campaign imports reset the previous project&#39;s editing history and selection. Escape or returning a drag to its start restores the clean state. Recovery waits for a gesture to finish; failed saves keep the previous file and recovery copy, and recovery-write errors appear in the status bar. Duplicated and merged floors retain automatic dressing ownership and room settings. Copy cables with their owners to keep the new set connected, or copy a cable alone to make an independent copy using the engine-resolved endpoints.</p>')
    o.append('<h3>Corridors</h3><p>Choose <b>Corridor</b> and drag from clear floor in one room to clear floor in another. The tool finds a two-metre-wide route, including clearance for its walls, around authored furniture and uninvolved rooms. Reversing the drag gives the same result. Upstairs it builds native floor geometry and preserves existing floor materials and ramp openings. Native wall openings affect the active storey; wall sections above and below are retained. Automatic lamps fill coverage gaps, and managed furniture keeps the saved passage clear. Already-connected rooms, blocked routes and insufficient headroom make no changes. One Undo restores the complete operation.</p>')
    o.append('<h3>Adding adjoining maps</h3><p>Click <b>+ Map</b> and choose North/top, South/bottom, West/left or East/right. Occupied edges are disabled. The new map shares the ground-floor elevation, a short three-tile opening joins the edges, and the editor switches to its ground floor. Uncheck <b>Open a passage between maps</b> in that menu to keep the original walls and boundary settings intact. One Undo restores the whole join. The native renderer draws the active map and nearby maps within 48 m, while distant maps stay out of the draw list.</p>')
    o.append('<h3>Managed dressing and manual content</h3><p>Autodressing starts on and can be disabled. It uses room context, usable space, access and furniture relationships. '
             'It repairs conflicting generated placements while keeping valid ones stable. Unmarked older maps are user-authored. '
             'Manually editing a generated item makes it yours. New walls take priority and remove the furniture or items they physically intersect; Undo restores both.</p>')

    o.append('<h2 id="errors">13. When it fails</h2>')
    o.append(table(['You see', 'Why, and the fix'], [
        ('The map is not in CUSTOM MAPS', 'Open RawMetal-custom-maps.txt beside the game. Each file is OK or ERROR with the line number and record. The file must end in .rmc and sit directly in custom maps (not a subfolder). A name like My Map.rmc.txt means Notepad added .txt: rename it to end in .rmc only.'),
        ('ERROR custom map rows must be exactly 24 characters', 'Count the tiles: every ROW has 24 characters, no spaces.'),
        ('ERROR ... missing CUSTOM_CAMPAIGN_DATA markers', 'Both marker lines must be present exactly as shown, three dashes each side.'),
        ('ERROR custom campaign maps require contiguous MAP records', 'Number maps 0, 1, 2... with no gap, each with one MAP record.'),
        ('ERROR custom map chunk footprints overlap', 'Two maps share an origin area: origins must be 24 m apart.'),
        ('ERROR SCRIPT_REQUIRE (or SCRIPT_TRIGGER, script action) references an undeclared event', 'Put it after the SCRIPT_EVENT it names, with the same map number and the name spelled the same.'),
        ('A scripted event never fires', 'Check each gate in the HUD with a MESSAGE showing {state}; a box event needs you inside its box and between bottom and top; @remaining counts sleeping creatures too.'),
        ('You fall through the floor or start in a wall', 'The spawn tile must be floor (.) and inside 0-24.'),
        ('A model is invisible or inside out', 'Check width/depth/height are positive and its yaw; try yaw 0 and 3.142.'),
        ('It is too dark', 'Raise MAP ambient (0.3-0.4) or add LIGHT records just below the ceiling.')]))
    o.append('<p style="color:#6a707a;margin-top:40px">Generated by tools/campaign/make_custom_map_guide.py.</p></main></body></html>')
    with open(os.path.join(MAPS, 'GUIDE.html'), 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(o))
    print('GUIDE.html written (%d models, %d shots)' % (len(models), sum(os.path.exists(os.path.join(IMAGES, n[0] + '.jpg')) for n in SHOTS)))


if __name__ == '__main__':
    main()
