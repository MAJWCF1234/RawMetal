"""Pack the weathering masks scene.frag reads (weatherMap) out of Screaming Brain Studios' Noise Texture Pack (CC0).

python tools/library/make_weather_masks.py "O:/retro official/noise-texture-pack/256x256" src/assets/effects

weather_a: R big cracks, G hairline web, B breakup, A blotches.  weather_b: R runs, G rust, B grain, A small cracks.
Everything but the cracks is flattened to an even spread of values: then "half covered" on the slider is half the wall,
and not whatever the noise felt like.
"""
import sys
import numpy as np
from PIL import Image

SHEETS = {
    "weather_a": ["Cracks/Cracks_07", "Cracks/Cracks_04", "=Super Noise/SuperNoise_05", "=Milky/Milky_02"],
    "weather_b": ["=Melt/Melt_01", "=Turbulence/Turbulence_01", "=Grainy/Grainy_02", "Cracks/Cracks_08"],
}


def channel(root, name):
    a = np.asarray(Image.open(f"{root}/{name.lstrip('=')}-256x256.png").convert("L"))
    if not name.startswith("="):
        return a
    order = np.argsort(a.ravel(), kind="stable")
    rank = np.empty(a.size)
    rank[order] = np.arange(a.size)
    # Equal pixels stay equal, or flat areas turn to static.
    total = np.bincount(a.ravel(), weights=rank, minlength=256)
    count = np.maximum(np.bincount(a.ravel(), minlength=256), 1)
    return np.round((total / count)[a] * 255 / (a.size - 1)).astype(np.uint8)


root, out = sys.argv[1:3]
for sheet, names in SHEETS.items():
    Image.fromarray(np.dstack([channel(root, n) for n in names]), "RGBA").save(f"{out}/{sheet}.png", optimize=True)
    print(sheet, "written")
