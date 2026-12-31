"""Take the rubbish out of .build.

  python tools/dev/clean_build.py            says what would go, and how big it is
  python tools/dev/clean_build.py --delete   does it

.build is where builds, test runs and experiments land, and for a year nothing ever left. It got to 115 GB, most of it
the game: every lane of every suite run had its own copy, eight hundred of them.

What goes: whole test-run folders, unpacked downloads, our own programs and what the compiler left beside them, and raw
frames (.ppm). All of it can be made again. Release packages go once GitHub has them; the newest two stay.
What stays, always: anything a person or a script wrote (Blender files, films, sound, Python, notes, pictures), the live
build trees, and every folder listed in KEEP. When in doubt it stays. A gigabyte is cheaper than an afternoon.
"""
import argparse, os, re, shutil, subprocess, sys, collections

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BUILD = os.path.join(ROOT, '.build')
# The build trees, the test roots and the frame-rate lists: used by the next build, not left over from the last one.
KEEP = {'vs2022', 'native-ui', 'roots', 'packs', 'toolchain', 'downloads'}
RUN = re.compile(r'(^|-)suite($|-|\d)|^one-|^tubes$|^emb$|^idm$|^retest$|^hitch-alone$|^godseries-|^ch2-readiness-')
UNPACKED = re.compile(r'^(dl\d+|itch\d+|v\d{4}x|play-v[\d.]+|pp-old|base18|old110|rc2-try|one)$')
HAND = {'.blend', '.psd', '.kra', '.mp4', '.webm', '.gif', '.fbx', '.glb', '.svg', '.py', '.ps1', '.sh', '.cpp', '.h', '.inc'}
OURS = re.compile(r'^(rm|rawmetal|depthworks|audit-now|interactive-preview|base|before|after|old|new)', re.I)
LEFT = {'.ilk', '.pdb', '.iobj', '.ipdb', '.ppm', '.pch', '.res'}


def compiled(path):
    """A compiler's .obj, not a model's: ours share the extension with Wavefront, and only one of them is replaceable."""
    try:
        with open(path, 'rb') as f:
            head = f.read(4)
        return head[:2] == b'\x64\x86' or head == b'\x00\x00\xff\xff'
    except OSError:
        return False


def link(entry):
    return entry.is_symlink() or bool(getattr(entry.stat(follow_symlinks=False), 'st_file_attributes', 0) & 0x400)


def walk(folder):
    """Every file, never through a junction: some of these folders point at the real maps and models."""
    for e in os.scandir(folder):
        if link(e):
            continue
        if e.is_dir(follow_symlinks=False):
            yield from walk(e.path)
        elif e.is_file(follow_symlinks=False):
            yield e


def hasLink(folder):
    for e in os.scandir(folder):
        if link(e):
            return True
        if e.is_dir(follow_symlinks=False) and hasLink(e.path):
            return True
    return False


def version(name):
    return tuple(int(x) for x in re.findall(r'\d+', name))


def published():
    out = subprocess.run(['gh', 'release', 'list', '-L', '200', '--json', 'tagName', '-q', '.[].tagName'], cwd=ROOT, capture_output=True, text=True)
    return set(out.stdout.split()) if out.returncode == 0 else set()


def plan():
    whole, files = [], []
    runs = [e for e in os.scandir(BUILD) if e.is_dir() and e.name.startswith('suite-')]
    newest = max(runs, key=lambda e: e.stat().st_mtime).name if runs else ''   # its reports are what the last release stands on
    on = published()
    for e in sorted(os.scandir(BUILD), key=lambda e: e.name.lower()):
        if link(e):
            continue
        if e.is_file():
            x = os.path.splitext(e.name)[1].lower()
            if x in LEFT or (x == '.exe' and (OURS.match(e.name) or e.stat().st_size > 50e6)):
                files.append(('programs and raw frames', e.path, e.stat().st_size))
            continue
        if e.name in KEEP:
            continue
        if e.name == 'lab':   # the live lab keeps its objects and its program; the renamed old programs go
            files += [('programs and raw frames', f.path, f.stat().st_size) for f in os.scandir(e.path)
                      if f.is_file() and re.match(r'RawMetalLab[-.].+\.exe$', f.name)]
            continue
        if e.name == 'release':
            seen = sorted((d for d in os.scandir(e.path) if d.is_dir() and d.name.startswith('v')), key=lambda d: version(d.name))
            for d in seen[:-2]:
                if d.name in on and not hasLink(d.path):
                    whole.append(('old release packages, on GitHub', d.path, sum(f.stat().st_size for f in walk(d.path))))
            continue
        got = list(walk(e.path))
        hand = sum(os.path.splitext(f.name)[1].lower() in HAND for f in got)
        kind = 'test runs' if RUN.search(e.name) else 'unpacked downloads' if UNPACKED.match(e.name) else None
        if kind and e.name != newest and not hand and not hasLink(e.path):
            whole.append((kind, e.path, sum(f.stat().st_size for f in got)))
            continue
        for f in got:
            x = os.path.splitext(f.name)[1].lower()
            size = f.stat().st_size
            if x in LEFT or (x == '.exe' and (OURS.match(f.name) or size > 50e6)) or (x == '.obj' and compiled(f.path)):
                files.append(('programs and raw frames', f.path, size))
    return whole, files


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--delete', action='store_true')
    a.add_argument('--list', help='write every path that would go to this file')
    o = a.parse_args()
    whole, files = plan()
    size = collections.Counter()
    count = collections.Counter()
    for kind, _, s in whole + files:
        size[kind] += s
        count[kind] += 1
    for kind in size:
        print(f'{size[kind] / 1e9:7.1f} GB  {count[kind]:5d} {"folders" if any(k == kind for k, *_ in whole) else "files"}  {kind}')
    print(f'{sum(size.values()) / 1e9:7.1f} GB  in all')
    if o.list:
        with open(o.list, 'w', encoding='utf-8') as f:
            for kind, p, s in whole + files:
                f.write(f'{kind}\t{s}\t{os.path.relpath(p, BUILD)}\n')
    if not o.delete:
        print('nothing deleted; add --delete')
        return 0
    failed = 0
    for _, p, _ in files:
        try:
            os.remove(p)
        except OSError as e:
            failed += 1
            print('kept', os.path.relpath(p, BUILD), e.strerror)
    for _, p, _ in whole:
        shutil.rmtree(p, onerror=lambda f, path, e: print('kept', os.path.relpath(path, BUILD)))
        failed += os.path.exists(p)
    print('done' if not failed else f'done, {failed} could not go (open somewhere)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
