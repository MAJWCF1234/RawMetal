"""[[Obsidian links]] into ordinary ones. Obsidian reads both; GitHub prints the first kind as it stands, brackets and all.

  python tools/dev/plain_links.py           say which pages have any
  python tools/dev/plain_links.py --write   change them (links that lead nowhere are left alone, so check_docs still finds them)
"""
import os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DOCS = os.path.join(ROOT, 'docs')
listed = subprocess.check_output(['git', '-C', ROOT, 'ls-files', 'docs'], text=True, encoding='utf-8').splitlines()
# And the ones written today, which git has not met.
listed += [f'docs/{d}/{f}' for d in ('Tech', 'Archive') for f in os.listdir(os.path.join(DOCS, d)) if f.endswith('.md')]
listed = sorted(set(listed))
whole = {f[5:] for f in listed} | {f[5:-3] for f in listed if f.endswith('.md')}
short = {}
for f in listed:
    for name in {os.path.basename(f), os.path.splitext(os.path.basename(f))[0] if f.endswith('.md') else os.path.basename(f)}:
        short.setdefault(name, []).append(f[5:])


def find(name):
    name = name.strip().strip('/')
    if name in whole:
        return name if os.path.splitext(name)[1] and os.path.isfile(os.path.join(DOCS, name)) else name + '.md'
    if os.path.isfile(os.path.join(DOCS, name, 'Index.md')):
        return name + '/Index.md'
    hits = short.get(name, [])
    return hits[0] if len(hits) == 1 else None


def change(page, text):
    count = 0

    def one(m):
        nonlocal count
        picture, inside = m.group(1), m.group(2)
        parts = re.split(r'\\?\|', inside, maxsplit=1)
        name, _, part = parts[0].partition('#')
        to = find(name) if name else page
        if not to:
            return m.group(0)
        label = parts[1] if len(parts) > 1 and not parts[1].isdigit() else os.path.basename(name or part)
        rel = os.path.relpath(os.path.join(DOCS, to), os.path.dirname(os.path.join(DOCS, page))).replace(os.sep, '/').replace(' ', '%20')
        if part:
            rel += '#' + re.sub(r'[^\w\- ]', '', part.strip().lower()).replace(' ', '-')
        count += 1
        return f'{picture}[{label}]({rel})'

    out = []
    for i, bit in enumerate(re.split(r'(```.*?```|`[^`\n]*`)', text, flags=re.S)):
        out.append(bit if i % 2 else re.sub(r'(!?)\[\[([^\]\n]+)\]\]', one, bit))
    return ''.join(out), count


total = 0
for f in listed:
    if not f.endswith('.md'):
        continue
    path = os.path.join(ROOT, f)
    if not os.path.isfile(path):
        continue
    raw = open(path, 'rb').read()
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        continue
    new, n = change(f[5:], text)
    if n:
        total += n
        print(f'{n:4} {f}')
        if '--write' in sys.argv:
            open(path, 'wb').write(new.encode('utf-8'))
print(total, 'links')
