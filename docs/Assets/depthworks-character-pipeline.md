# Depthworks character pipeline — GoldSrc-informed profile

This is an authoring profile for Depthworks/RawMetal, not an attempt to make the
runtime load GoldSrc `.mdl` files. GoldSrc StudioMDL compiled a reference SMD plus
animation SMDs described by a QC script; the analogous Depthworks path is an FBX
source rig plus `BakeCleanupDirect.py`, which produces the engine's evaluated
vertex-animation resources.

## What carries over from Counter-Strike 1.6-era character work

- Build a readable game silhouette first, then use the diffuse to carry seams,
  faces, insignia, wear and small material cues.
- Keep a **single skinned game mesh** and a small material/texture set. The
  authoring source can have separate body, clothing and gear objects, but the
  published mesh should be joined where that does not prevent animation.
- Use a neutral bind pose and a deliberately named, finite animation list.
  A reference mesh and one clip per action is still the cleanest interchange
  boundary, even though Depthworks bakes evaluated vertices instead of SMD.
- Prefer an atlas over many tiny textures. The target for a hero character is
  one 1024×1024 sRGB diffuse; it may be painted at 2048 first and downsampled
  once with a sharp filter.

The exact applications Valve's Counter-Strike team used for every source asset
are not established by the limits page, so this profile does not claim a
specific DCC history. It reproduces the durable format ideas: reference mesh,
named clips, constrained materials, QC-like manifest, and compile-time audit.

## Depthworks limits

| Concern | GoldSrc reference | Depthworks profile | Reason |
| --- | --- | --- | --- |
| Main character triangles | 1,000–3,000 typical | **1,800–2,000 target**, 3,000 review threshold, 9,000 reject threshold | Fits the requested PSX/CS 1.6 visual lane while retaining head/hands/gear. |
| Render meshes | 32 submodels | **1 export mesh** (32 source meshes maximum) | Runtime actor work is cheapest and easiest to validate as one joined render mesh. |
| Texture | indexed/paletted MDL texture era | **1 × 1024×1024 sRGB diffuse** | Matches the requested detail level and the existing authored-material workflow. |
| Skeleton | format-specific | **up to 65 deform bones; maximum 4 influences/vertex** | Matches the existing full-finger Depthworks/Mixamo intake while keeping DCC sources predictable. |
| Attachments | 4 | **4 named anchors** (`ATT_*`) | Depthworks can bake attachment anchors; keep weapons, muzzle, head and one utility anchor. |
| Controllers | 8 | **8 named controller properties** (`CTRL_*`) | Authoring convention only; controls are baked before runtime. |
| Animation sequences | 256 | **32 runtime clips maximum; 512 samples/clip maximum** | The current `Mesh.cpp` loader rejects more than 32 clips and more than 512 samples per clip. |

The 9,000-triangle threshold is a deliberately conservative authoring reject
gate, not a claim that the Depthworks renderer has GoldSrc's exact OpenGL cost.
Depthworks must still be profiled with the actual actor count and scene.

## MPFB → game character

1. Use MPFB as the anatomical, bind-pose and joint-placement source. Keep that
   original in `DW_SOURCE`; never export it as the game mesh.
2. Establish character proportions and clothing on the source. Make garments
   clean shells or deliberate attached forms; do not rely on stacks of hidden
   cloth to survive reduction.
3. Run `PrepareDepthworksCharacter.py` in Blender. It duplicates the source
   meshes to `DW_GAME`, makes an automatic decimation proposal towards the
   chosen triangle budget, triangulates the game copies, and emits a profile.
4. **Manually correct the proposed game mesh.** Save triangles for face planes,
   hands, boots, equipment silhouette and character-defining clothing breaks;
   remove loops from broad cloth, hidden backs and internal surfaces. A global
   decimator is a first pass, not final topology.
5. UV only the game mesh to one non-overlapping 0–1 set. Bake/project source
   base colour/AO onto it using a cage or short ray distance. Inspect underarms,
   chin, fingers, straps and overlapping garments for projection bleed.
6. Paint the final `CHR_<name>_D_1024.png` diffuse: crisp photo-derived cloth
   grain and wear in focal areas, restrained grime, no noisy whole-sheet dirt.
7. Export FBX and use the existing Depthworks bake tool to produce the mesh,
   animation, semantic-arm and attachment resources. Run the normal animation
   verifier and in-engine gameplay-distance check.

## Automation

Run in Blender (3.6+):

```text
blender -b --python-exit-code 1 --python tools/PrepareDepthworksCharacter.py -- \
  --source C:\assets\my_character.fbx \
  --output diagnostics\characters\my_character \
  --name my_character --target-tris 2000 --save-blend
```

The script creates `DW_SOURCE` and `DW_GAME`, writes
`depthworks-character-profile.json`, and exits non-zero for hard failures. It
warns for human-review cases such as decimation, texture/mat layout and
non-manifold geometry. The JSON is the QC-like handoff manifest for the baker;
it is not an engine runtime asset.

## References

- Valve's open Half-Life SDK includes the original StudioMDL compiler source:
  <https://github.com/ValveSoftware/halflife/blob/master/utils/studiomdl/studiomdl.c>
- GoldSrc limits and the SMD/QC compile pattern are documented in the period
  model-export tutorial: <https://the303.org/tutorials/gold_mdl.htm>
