"""Every picture and link in docs that points at something of ours: is it there?

  python tools/dev/check_docs.py            all of docs/Tech, and the front pages
  python tools/dev/check_docs.py --all      every page (the old notes have old holes in them)
"""
import os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DOCS = os.path.join(ROOT, 'docs')
pages, names = [], set()
for d, dirs, files in os.walk(DOCS):
    dirs[:] = [x for x in dirs if x != '.obsidian']
    for f in files:
        rel = os.path.relpath(os.path.join(d, f), DOCS).replace(os.sep, '/')
        names |= {rel, os.path.basename(rel)}
        if f.endswith('.md'):
            pages.append(rel)
            names |= {rel[:-3], os.path.basename(rel)[:-3]}
if '--all' not in sys.argv:
    pages = [p for p in pages if p.startswith('Tech/') or p in ('Home.md', 'README.md', 'Systems/Index.md')]
pages += ['../README.md', '../MAP_SYSTEM.md', '../tools/Level Editor/EDITOR.md']   # what GitHub shows first
bad, used = [], set()
for p in pages:
    t = re.sub(r'```.*?```', '', open(os.path.join(DOCS, p), encoding='utf-8', errors='replace').read(), flags=re.S)
    for link in re.findall(r'\[\[([^\]]+)\]\]', t):
        to = re.split(r'\\?\|', link)[0].split('#')[0].strip()
        if to and to not in names:
            bad.append((p, link))
    for to in re.findall(r'!?\[[^\]]*\]\(([^)\s]+)\)', t):
        if re.match(r'[a-z]+:', to) or to.startswith('#'):
            continue
        full = os.path.normpath(os.path.join(DOCS, os.path.dirname(p), to.split('#')[0].replace('%20', ' ')))
        used.add(full)
        if not os.path.exists(full):
            bad.append((p, to))
# There on this disk and not on GitHub is as good as missing. (Files not added yet show up here too, once.)
known = {os.path.normpath(os.path.join(ROOT, f)) for f in subprocess.check_output(['git', '-C', ROOT, 'ls-files', '-c', '-o', '--exclude-standard'] if '--new' in sys.argv else ['git', '-C', ROOT, 'ls-files'], text=True, encoding='utf-8').splitlines()}
local = sorted(f for f in used if os.path.isfile(f) and f not in known)
images = os.path.join(DOCS, 'Tech', 'images')
idle = [f for f in sorted(os.listdir(images)) if os.path.join(images, f) not in used]
for p, to in bad:
    print('missing', p, '->', to)
for f in local:
    print('only here, not in git', os.path.relpath(f, ROOT))
for f in idle:
    print('nobody shows', f)
print(f'{len(pages)} pages, {len(bad)} broken')
sys.exit(bool(bad))
