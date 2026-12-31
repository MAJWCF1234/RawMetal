# Third-party notes

This file centralizes small version/provenance notes that were previously scattered across several ThirdParty README files. License text that must travel with vendored code remains beside that dependency.

## OpenKTG (retired in preview.11)
Preview.10 used public-domain OpenKTG by Fabian "ryg" Giesen (2007), synced from the local
`kkrieger-werkkzeug3-master/ktg` checkout (also
https://github.com/farbrausch/fr_public/tree/master/ktg).

The vendored source, recipe generator and experiments are now preserved in
`H:\Archives\RawMetal\texture-recipes-20261018`, including the original license
and provenance notes. They are no longer built or shipped. See
[neural-textures-expanded-20261018](neural-textures-expanded-20261018.md) and the historical
[procedural-textures-20261018](procedural-textures-20261018.md). The neural implementation and weights
are project-authored; no third-party model weights are shipped.

## meshoptimizer
Vendored decoder subset of meshoptimizer v0.25, pinned to commit:
`6daea4695c48338363b08022d2fb15deaef6ac09`

Upstream: https://github.com/zeux/meshoptimizer

The MIT license remains at:
`src/ThirdParty/meshoptimizer/LICENSE.md`

## stb_image
Vendored stb_image v2.30 by Sean Barrett and contributors.

Recorded SHA-256:
`1F8C1B6B408F26E3B20CBFBBD4758AFB3DC9B837FF1E17C258928F406148A87C`

Upstream: https://github.com/nothings/stb

The MIT/public-domain license alternatives are included in the vendored `stb_image.h`.

## Archive support
RawIron/RawMetal package tooling uses a bounded ZIP-compatible reader for `.ripak` packages and reuses vendored stb code for raw DEFLATE decoding. The reader rejects unsupported or unsafe archive features such as traversal paths, links/reparse entries, encryption, ZIP64 and split archives.

## Epic Online Services
The repository has an optional EOS SDK slot under `src/ThirdParty/EOS`. Proprietary EOS SDK binaries and live credentials must not be committed. Any local EOS configuration containing client secrets remains outside source control.

## Leon (Boykisser Custom Low Poly Avatar)
Credit: Leon's model is based on "Boykisser Custom Low Poly Avatar (Scratch Model)" by NEGATIVEMARE (https://skfb.ly/pO6ZD), licensed under CC BY 4.0 (http://creativecommons.org/licenses/by/4.0/). Changes: the three meshes were joined and reduced, the rig was mapped onto the game's skeleton, the materials were reduced to flat colours, and it is animated with the game's character animations.

## Prototyping Textures 32px (debug materials)
Structure materials 54-80 are "Prototyping Textures 32px" by Emerald Eel, CC0 / public domain (credit appreciated, not required). Built by `tools/library/debug_materials.py` from the pack; each 32 px tile is scaled to 256 px with nearest-neighbour sampling.

## Carnegie Mellon motion capture (the Incinerator)
The Incinerator's flamethrower sweep is baked from subject 79, trial 77 of the CMU Graphics Lab Motion Capture Database, free to use, commercial work included. Acknowledgment asked for and given: "The data used in this project was obtained from mocap.cs.cmu.edu. The database was created with funding from NSF EIA-0196217." Source and note: `source-assets/cmu-mocap`; built by `tools/BakeIncinerator.py`. His body and the flamethrower are from purchased packs.
