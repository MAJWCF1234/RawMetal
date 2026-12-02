"""Build the debug (prototype) structure materials from the free prototyping texture pack.

  python tools/library/debug_materials.py

Reads O:/retro official/prototyping-textures-32px (Emerald Eel, CC0) and writes
src/assets/library/textures/debug_*.png (gitignored, shared through the library
junction): each 32 px tile scaled to 256 px with nearest-neighbour sampling, so
the grid lines stay crisp, one tile to a metre. They are registered in src/assets.rc
as resources 2444-2470 and loaded by SoftwareRenderer as STRUCT materials 54-80
(World.h FirstDebugMaterial), in the order of DEBUG below; tools/campaign/
make_starter_map.py names them for GUIDE.html and the Builder's palette.
"""
import os
import sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'src', 'assets', 'library', 'textures')
PACK = 'O:/retro official/prototyping-textures-32px'
FIRST_RESOURCE, FIRST_MATERIAL, SIZE = 2444, 54, 256

# (file stem after "Prototype_", material name). Order is the material order.
DEBUG = [
    ('grey', 'debug grey'), ('grey_dark', 'debug dark grey'), ('white', 'debug white'), ('black', 'debug black'),
    ('red', 'debug red'), ('red_carmine', 'debug carmine'), ('orange', 'debug orange'), ('orange_ochre', 'debug ochre'),
    ('yellow', 'debug yellow'), ('yellow_gold', 'debug gold'), ('green', 'debug green'), ('green_lime', 'debug lime'),
    ('cyan', 'debug cyan'), ('cyan_fountain', 'debug fountain cyan'), ('blue', 'debug blue'),
    ('blue_persian', 'debug persian blue'), ('purple', 'debug purple'), ('pink', 'debug pink'),
    ('checkers_01', 'debug checkers 1'), ('checkers_02', 'debug checkers 2'), ('checkers_03', 'debug checkers 3'),
    ('checkers_04', 'debug checkers 4'), ('water', 'debug water'), ('trigger', 'debug trigger volume'),
    ('symbol_cross', 'debug invisible wall (cross)'), ('symbol_no', 'debug no entry'), ('symbol_skull', 'debug death volume (skull)'),
]


def main():
    os.makedirs(OUT, exist_ok=True)
    for stem, _ in DEBUG:
        src = os.path.join(PACK, 'Prototype_%s_32x32px.png' % stem)
        image = Image.open(src).convert('RGB')
        if image.size != (32, 32):
            sys.exit('%s is %s, expected 32 x 32' % (src, image.size))
        image.resize((SIZE, SIZE), Image.NEAREST).save(os.path.join(OUT, 'debug_%s.png' % stem), optimize=True)
    print('wrote %d debug materials (%d-%d), resources %d-%d' % (
        len(DEBUG), FIRST_MATERIAL, FIRST_MATERIAL + len(DEBUG) - 1, FIRST_RESOURCE, FIRST_RESOURCE + len(DEBUG) - 1))
    for i, (stem, _) in enumerate(DEBUG):
        print('%d RCDATA "assets/library/textures/debug_%s.png"' % (FIRST_RESOURCE + i, stem))


if __name__ == '__main__':
    main()
