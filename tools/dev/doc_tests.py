"""Write docs/Tech/test-catalogue.md: every test there is, with what it says it checks.

  python tools/dev/doc_tests.py            needs the lab built (tools/dev/lab.py build)
  python tools/dev/doc_tests.py --check    exit 1 if the page is out of date

Nobody keeps a list of eight hundred tests by hand and keeps it right. The tubes describe themselves; this only sorts them.
"""
import os, re, subprocess, sys, collections

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LAB = os.path.join(ROOT, '.build', 'lab', 'RawMetalLab.exe')
PAGE = os.path.join(ROOT, 'docs', 'Tech', 'test-catalogue.md')

# First match wins. A tube nobody has thought of lands in the last one, which is where to look for new ones.
GROUPS = [
    ('Engine tests', r'^engine\.', 'Quick checks of one rule each. `RawMetal.exe --each-test=NAME` runs the same ones.'),
    ('Whole chapters, played', r'^(chapter|first|intake)-', 'Players made of code play a chapter by its keys, in several orders and at several skills.'),
    ('Every room, looked at', r'^(tour|void|shut|room-views|prop-walls|door-heads|fixture-heights|flush|lamp-views|look$)', 'Pictures and measurements of every map: holes, gaps, lamps off their fittings.'),
    ('Loose props at rest', r'^props-', 'Furniture goes to sleep and stays where it was put.'),
    ('Physics', r'^(vectra|rigid|joints|cloth|dents|liquids|gibs|softbody|mattress|containers|debris|falling-prop|held-prop|heavy|prop-|physics-|physgloves|attached|balance|body-|get-up|ragdoll|carcass|instancing-x|walk-over|rails|drill)', 'The solver and what is built on it.'),
    ('Fire, smoke and growths', r'^(fire|smoke|heat|burn|incinerator|growth|rooted|plants)', ''),
    ('Water and air', r'^(water|swim|air|airlock|fathom|starter-water|climb)', ''),
    ('Light and drawing', r'^(probe|dark-vision|actor-shadows|shadow|culling|instancing|far-origin|open-space|materials|material-turn|glass|storefront|particles|atrium|weathering|floor-wear|wetness|breach|caves|floors|live-paint|card-lost)', ''),
    ('People and creatures', r'^(skinbot|starter-skinbot|creature|brute|chimera|machine|miner|pointer|riot|transformed|guard|nerves|death|vent|engineering|d4|one-door|summon|foot|stride|gait|spineturn|held-joints|triage|blood|ch2-scares|ai-manager|bodies|walk-shapes)', ''),
    ('Players, guns and hands', r'^(kit|leon|limitator|claire|mac11|sniper|suppressor|gun|pellets|peek|vault|backpack|goods|vr-|crew-vr|door)', ''),
    ('Playing together', r'^(multiplayer|communication|shift|store|work|crew|saves-across)', ''),
    ('Screens, sound and film', r'^(photo|info-lines|title|audio|promo|animation|vent-film)', ''),
    ('Everything else', r'', ''),
]


# This page is public and some tests tell the story. They say it here with less detail.
QUIET = {
    'd4-crank': 'a companion machine does a job with you, and survives being saved in the middle',
    'd4-end': 'a story scene plays to its end, is saved, and is still over afterwards',
    'd4-repair': 'a machine is put back together from parts you carry',
}


def anchor(title):
    # The way GitHub does it: small letters, no punctuation, dashes for spaces.
    return re.sub(r'[^\w -]', '', title.lower()).replace(' ', '-')


def main():
    out = subprocess.run([LAB, '--list'], cwd=ROOT, capture_output=True, text=True, encoding='utf-8', errors='replace').stdout
    tubes = re.findall(r'^  (\S+) - (.*)$', out, re.M)
    if len(tubes) < 100:
        sys.exit('the lab listed next to nothing; build it first')
    sys.path.insert(0, os.path.join(ROOT, 'tools', 'dev'))
    import suite
    engine = suite.suite_names()
    got = collections.OrderedDict((g[0], []) for g in GROUPS)
    for name, say in tubes:
        say = re.sub(r'\s*\{[^{}]*\}\s*$', '', say)
        say = re.sub(r'\s*\[friends:[^\]]*\]\s*$', '', say).strip().replace('|', '/')
        say = QUIET.get(name, say)
        for title, pattern, _ in GROUPS:
            if re.search(pattern, name):
                got[title].append((name, say))
                break
    lines = ['---', 'tags: [tech, testing, generated]', 'aliases: [Test catalogue]', '---', '', '# Test catalogue', '',
             'Written by `tools/dev/doc_tests.py` from what the tests say about themselves. Do not edit it by hand; run the script.', '',
             f'**{len(tubes)} lab tests** and **{len(engine)} game tests**. How to run them: [Testing](testing.md).', '',
             '| Group | Tests |', '| --- | --- |']
    lines += [f'| [{t}](#{anchor(t)}) | {len(v)} |' for t, v in got.items() if v]
    for title, _, about in GROUPS:
        if not got[title]:
            continue
        lines += ['', f'## {title}', '']
        if about:
            lines += [about, '']
        lines += ['| Test | What it checks |', '| --- | --- |'] + [f'| `{n}` | {s} |' for n, s in got[title]]
    lines += ['', '## The game\'s own suite', '', 'What `tools/dev/suite.py` runs before a release:', '', ', '.join(f'`{n}`' for n in engine) + '.', '']
    text = '\n'.join(lines)
    old = open(PAGE, encoding='utf-8').read() if os.path.exists(PAGE) else ''
    if '--check' in sys.argv:
        print('up to date' if old == text else 'out of date')
        return 0 if old == text else 1
    open(PAGE, 'w', encoding='utf-8', newline='\n').write(text)
    print({t: len(v) for t, v in got.items()})
    return 0


if __name__ == '__main__':
    sys.exit(main())
