"""THIRD-PARTY-NOTICES.txt: the licence of every piece of somebody else's code that is linked into the programs.

MIT and BSD ask one thing for all that work, which is that their text goes where the binary goes. For a year it did not.

  python tools/release/notices.py          writes docs/Assets/THIRD-PARTY-NOTICES.txt
  python tools/release/notices.py --check  1 if that file is not what this would write (package.py asks)

A library added to src/ThirdParty and linked goes in LINKED. One that only a tool uses does not ship, and stays out.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LIB = ROOT / 'src' / 'ThirdParty'
OUT = ROOT / 'docs' / 'Assets' / 'THIRD-PARTY-NOTICES.txt'


def whole(*names):
    return '\n\n'.join((LIB / n).read_text(encoding='utf-8', errors='replace').strip() for n in names)


def tail(name, mark):
    """A single-header library keeps its licence at the end of itself, in a comment."""
    text = (LIB / name).read_text(encoding='utf-8', errors='replace')
    at = text.rindex(mark)
    return text[at:].replace('*/', '').strip()


LINKED = [
    ('meshoptimizer (decoder)', 'https://github.com/zeux/meshoptimizer', lambda: whole('meshoptimizer/LICENSE.md')),
    ('libwebp', 'https://chromium.googlesource.com/webm/libwebp', lambda: whole('libwebp/COPYING', 'libwebp/PATENTS')),
    ('OpenVR SDK', 'https://github.com/ValveSoftware/openvr', lambda: whole('openvr/LICENSE')),
    ('ufbx', 'https://github.com/ufbx/ufbx', lambda: whole('ufbx/LICENSE')),
    ('miniaudio', 'https://miniaud.io', lambda: tail('miniaudio/miniaudio.h', 'This software is available as a choice')),
    ('stb_image', 'https://github.com/nothings/stb', lambda: tail('stb/stb_image.h', 'This software is available under 2 licenses')),
]


def text():
    rule = '=' * 78
    out = ['DEPTHWORKS AND THE CAMPAIGN BUILDER: THIRD-PARTY SOFTWARE', rule, '',
           'Both programs contain the libraries below, under the licences printed with them.',
           'Art and sound that asks for credit is in CREDITS.txt.', '',
           'Online play uses Epic Online Services. (c) Epic Games, Inc. The service and its SDK',
           "are Epic's, under Epic's own terms.", '']
    for name, home, licence in LINKED:
        out += [rule, name, home, rule, '', licence(), '']
    return '\n'.join(line.rstrip() for line in '\n'.join(out).splitlines()) + '\n'


if __name__ == '__main__':
    want = text()
    if '--check' in sys.argv:
        sys.exit(0 if OUT.is_file() and OUT.read_text(encoding='utf-8') == want else 1)
    OUT.write_bytes(want.encode('utf-8'))
    print(OUT, len(want), 'characters,', len(LINKED), 'libraries')
