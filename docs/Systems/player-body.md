# The player's body: Claire

With pictures: [Bodies](../Tech/bodies.md).

The protagonist has a body. Looking down shows Claire's belt, skirt, legs and
boots stepping in time with the footsteps, and her silhouette throws the floor
shadow under the nearest lamp. Forced third person shows all of her, with the
equipped gun in her hands.

## Model and textures

`O:/retro official/Characters/Claire/Claire.fbx` and its ten PNGs, the user's own
character (rigged, with full fingers). They are copied unchanged into the
gitignored library at `src/assets/library/player/`:

| Resource | File |
| --- | --- |
| 2300 | `Claire.fbx` |
| 2301 | `claire-animation.bin` (40 clips, RMS1: bones) |
| 2302-2311 | `SOCKS.png` (her skin), `BELTS`, `PANTS`, `BOOTS`, `VEST`, `SKIRT`, `JACKET`, `MASK`, `EYES`, `HAIR` |
| 2312 | `claire-animation.bin.anchors` (right and left hand per sample) |
| 111 | `claire-arms.fbx`: her own arms on the first-person rig (below) |

Faces find their texture by FBX material name. The bake maps every finger
joint too (`Index1_R` for Mixamo's `RightHandIndex1`), and carries each wrist
and finger bend in its forearm's frame, so her hands close on the gun. Her rig names its bones its own
way (`Hips`, `Spine1-3`, `LegUp_L`, `Arm_R`...). `RawMetalCreatureBake --takes`
maps Mixamo's names onto them.

## Clips

Her bank ships as bones (RMS1, `src/renderer/SkeletalBank.h`) and is skinned back to vertices on load: 1.4 MB instead of
19.5. The takes it was cut from are not all kept, so `RawMetalSkeletalFit` worked the bones out from the old vertex bank
(`claire-animation.vertices.bin`, which stays beside it as the master for the tools that splice clips). After changing that file:

```
RawMetalSkeletalFit src/assets/library/player/Claire.fbx src/assets/library/player/claire-animation.vertices.bin src/assets/library/player/claire-animation.bin
```

It prints how far off every number is (96% are identical, all but a few thousand within a millimetre) and refuses a bad fit.
The miner, the Pointer and the snatcher went the same way. `tools/assets/slim_fbx.py` does the models themselves.

Rebuild after changing the model or the takes. `P` and `Q` are
`source-assets/mixamo-motion/investigator-direct/pro-rifle-pack` and `.../special`,
`A` is `.../assault-direct/special` and `C` is `.../claire-direct` (her own
Mixamo downloads, see its README). Rebuild the tool first if it is stale:
`cmake --build .build/vs2022 --config Release --target RawMetalCreatureBake`.

```
RawMetalCreatureBake --takes src/assets/library/player/Claire.fbx src/assets/library/player/claire-animation.bin \
 "P/idle.fbx:1:64" "P/run forward.fbx:1:16" "P/run backward.fbx:1:16:loop" "P/run left.fbx:1:16:loop" \
 "P/run right.fbx:1:16:loop" "P/sprint forward.fbx:1:16:loop" "P/idle crouching.fbx:1:64:loop" \
 "P/walk crouching forward.fbx:1:31:loop" "P/walk crouching backward.fbx:1:31:loop" \
 "P/walk crouching left.fbx:1:31:loop" "P/walk crouching right.fbx:1:31:loop" "P/jump loop.fbx:1:30:loop" \
 "P/death from the front.fbx:1:104" "P/walk forward.fbx:1:31:loop" \
 "Q/prone-idle-lying-down-prone-with-rifle.fbx:1:107:loop" "Q/prone-forward-moving-forward-while-in-prone-position.fbx:1:57:loop" \
 "P/walk backward.fbx:1:30:loop" "P/walk left.fbx:1:31:loop" "P/walk right.fbx:1:31:loop" \
 "A/crawl-backwards-in-prone.fbx:1:24:loop" "A/standing-to-crouched.fbx:1:16" "C/crouch to stand with rifle.fbx:1:89" \
 "Q/crouch-to-prone-crouching-to-laying-prone-transition.fbx:1:44" "Q/prone-to-crouch-transition-transition-from-prone-to-crouch.fbx:1:44"
```

Clip order:

| Clip | Use |
| --- | --- |
| 0 | idle |
| 1-4 | run forward, back, left, right (the player's 3.6 m/s) |
| 5 | sprint |
| 6 | crouched idle (a kneel) |
| 7-10 | crouch-walk forward, back, left, right |
| 11 | falling |
| 12 | death |
| 13 | walk forward (under 2 m/s) |
| 14, 15 | prone idle and crawl |
| 16-18 | walk back, left, right (under 2 m/s) |
| 19 | crawl backward |
| 20-23 | transitions: stand to crouch, crouch to stand (first 55 %), crouch to prone, prone to crouch |

| 24, 25 | rifle aim idle, crouched aim idle (`P/idle aiming`, `P/idle crouching aiming`) |
| 26, 27 | rifle shot, rifle reload |
| 28-31 | turn on the spot left, right, crouched left, right (`P/turn 90 ...`, `P/crouching turn 90 ...`, baked with `:drift`) |
| 32 | pistol held low (UAL `Pistol_Idle_Loop`) |
| 33-35 | pistol aimed level, up, down (UAL `Pistol_Aim_Neutral`, `_Up`, `_Down`) |
| 36, 37 | pistol shot, pistol reload (UAL `Pistol_Shoot`, `Pistol_Reload`) |
| 38 | hit reaction (`basic-shooter-pack/hit reaction`) |
| 39 | landing (`P/jump down`) |
| 40 | up a ladder (`Q/climbing-ladder-climbing-up-a-ladder`, turned round with `:about`: it was shot from behind) |
| 41, 42 | swimming, treading water (UAL `Swim_Fwd_Loop`, `Swim_Idle_Loop`) |
| 43 | over a ledge, a crate, a wall (`Q/climbing-to-top-climbing-up-a-ladder-to-standing`, its first 76 frames) |

Clips 40-43 are for a body seen from outside: other players, third person,
replays. Climbing goes by the metre climbed, so somebody who stops half way up
stops moving their arms. On a ladder or in water there is no floor to stand on,
so the body hangs by its hips (`ClaireOutside::hipsAt`).

`bash tools/player/bake_players.sh OUT_DIR` bakes all 44 clips onto all four
characters. Two clips of Claire's and two of Kit's were cut from takes that are
not written down here, so those two get new clips added on the end instead:
`append_claire_clips.py` for Claire (then `RawMetalSkeletalFit`), and
`join_bone_banks.py` for Kit.

Clips 0-27 are the bake above plus v1.1.14's four (24-27). The turns and the
third-person holds are baked on their own and joined to it with
`tools/player/append_claire_clips.py` (its docstring has the join). `U` is
`source-assets/medic-motion/UAL1_Standard.fbx`, the Quaternius library from
`O:/retro official/Animations`; `FILE@ACTION` takes one of its actions (Unreal
mannequin bones, its `A_TPose` as the rest) and `:sN` samples a window N times:

```
RawMetalCreatureBake --takes Claire.fbx turns.bin "P/idle.fbx:1:8" "P/idle.fbx:1:8" \
 "P/turn 90 left.fbx:1:31:drift" "P/turn 90 right.fbx:1:31:drift" \
 "P/crouching turn 90 left.fbx:1:39:drift" "P/crouching turn 90 right.fbx:1:38:drift"
RawMetalCreatureBake --takes Claire.fbx holds.bin "U@Pistol_Idle_Loop:1:50:s25:loop" "U@Pistol_Aim_Neutral:1:5" \
 "U@Pistol_Aim_Up:1:5" "U@Pistol_Aim_Down:1:5" "U@Pistol_Shoot:1:19" "U@Pistol_Reload:1:50" \
 "B/hit reaction.fbx:1:13" "P/jump down.fbx:1:20"
python tools/player/append_claire_clips.py claire-animation.bin base.bin:0:28 turns.bin:2:6 holds.bin
```

(`B` is `investigator-direct/basic-shooter-pack`; the two idles lead the turn
bake only because a bake's first two takes are closed into loops.) The bank
holds up to 64 clips; these eight cost about 0.8 MB of the packed exe.

A change of stance while standing still plays its transition once (0.45 s
down to a kneel, 0.9 s up, 0.95 s to and from prone). One gait cycle is two
footsteps (`Game::bodyGait`), so her feet land on the step sounds. A change of
clip blends over 0.2 s.

## The Limitator

The second body, for multiplayer and anyone who would rather not be Claire:
`Settings::character` 1 (0 is Claire), `RemotePlayer::character` for others.
`O:/retro official/Limitator.zip`, a masked man in a black tactical suit,
Mixamo-rigged, 4,790 triangles, two 1024x512 textures. Made from it into the
gitignored library at `src/assets/library/player/`:

| Resource | File |
| --- | --- |
| 2290 | `Limitator.fbx` (`tools/player/build_limitator.py` from the pack's) |
| 2291 | `limitator-animation.bin` (40 clips, RMS1: kept as bones) |
| 2292 | `limitator-animation.bin.anchors` |
| 2293, 2294 | `LimitatorBody.png`, `LimitatorHead.png` (the left halves of the pack's, 512x512: see below) |

- The pack's mesh is bound in a pose its armature does not rest in.
  `build_limitator.py` makes the drawn T-pose the rest, applies the armature's
  scale and turn, keeps four weights a vertex and names his bones Claire's way,
  so the bake, `ClaireOutside` and the renderer read him as they read her.
  He is 2.7 m in his file; like hers, his mesh is scaled to 1.7 m from outside
  and to the eye in first person.
- The pack's textures are mirror images left and right and no face crosses
  the middle, so the script folds every face onto the left half and writes
  the halves (`... build_limitator.py -- Limitator.fbx OUT.fbx TEXTURE_DIR`).
  It writes the FBX's arrays undeflated, which the packer packs smaller.
  Lossy WebP was tried and turned down: on his near-black suit its colour
  noise lit up green and red under the lamps.
- His clips are Claire's takes, retargeted onto his rig by the same tool, in
  `ClaireOutside::Clip` order, all 40 in one bake (her command list above, with
  her turns and holds in place; `B/firing rifle.fbx:1:6` and
  `B/reloading.fbx:1:79` are the rifle shot and reload):

  ```
  RawMetalCreatureBake --skeletal-takes src/assets/library/player/Limitator.fbx src/assets/library/player/limitator-animation.bin \
   "P/idle.fbx:1:64" "P/run forward.fbx:1:16" ... "B/hit reaction.fbx:1:13" "P/jump down.fbx:1:20"
  ```

- `--skeletal-takes` writes the bank as bones: each sample's skin-cluster
  transforms instead of its vertices (`src/renderer/SkeletalBank.h`). `Mesh`
  skins it back into the RMA3 bank `--takes` would have written when it loads,
  so nothing that poses a body changes. The bake refuses a bank that loads
  back more than a millimetre off. 1.4 MB for a 23 MB vertex bank, packed to 567 KB;
  his five files pack to 988,764 bytes (Claire's bank alone packs to 8.2 MB).
- He loads the first time he is asked for (`SoftwareRenderer::playerBody`).
  Missing or broken files make him Claire.
- His head material (hood and mask) and whatever his arm bones carry are left
  out in first person. His facing is his mask's front from his head's middle.
- The viewmodel's and the VR avatar's arms are still Claire's arms, dressed in
  his sleeve and glove (each the part of his body texture his forearm or hand
  faces use).
- His suit is near-black cloth: its gloss is Claire's cloth's (0.05). At more
  it caught the lamp overhead and his leg read flat grey from above.
- Lab: `python tools/dev/lab.py run --feature=limitator` (fixture
  `limitator-turn`): his holds from outside, then first person 60 degrees
  down standing, kneeling and prone. Looking down, no body face may cover the
  crosshair within 15% of the frame's height of it (the faces drawn are
  projected; the check names any by bone and material).
  `limitator.character 0` in `lab/tune.txt` runs the same takes on Claire,
  and `limitator.down` sets the look-down pitch (the game's units: radians
  times 140, -146.6 by default). Kneeling at 60 degrees Claire's raised shin
  reaches the edge of that circle (3 faces); his does not.

## Leon

The third body: `Settings::character` 2, `RemotePlayer::character` 2, a normal
third row on the CHARACTER page (and in SETTINGS, GAMEPLAY). A small white
cat person with a bow at his throat and black stockings, drawn in first
person, third person, VR and for other players, on the Limitator's pipeline.
Made from a stylised avatar (three meshes, flat-colour materials, a 133-bone
rig already in a T-pose, 24,742 triangles) into the gitignored library at
`src/assets/library/player/`:

| Resource | File |
| --- | --- |
| 2270 | `Leon.fbx` (`tools/player/build_leon.py`; 12,696 triangles, 7,034 vertices, 62 bones) |
| 2271 | `leon-animation.bin` (the same 40 clips, RMS1: kept as bones) |
| 2272 | `leon-animation.bin.anchors` |
| 2273-2276 | `LeonFur.png`, `LeonInner.png`, `LeonBlack.png`, `LeonMetal.png` (8x8 solid colours, one a material) |

Credit: Leon's model is based on "Boykisser Custom Low Poly Avatar (Scratch Model)" by NEGATIVEMARE (https://skfb.ly/pO6ZD), licensed under CC BY 4.0 (http://creativecommons.org/licenses/by/4.0/). Changes: the three meshes were joined and reduced, the rig was mapped onto the game's skeleton, the materials were reduced to flat colours, and it is animated with the game's character animations.

- `build_leon.py` (`blender -b --python tools/player/build_leon.py -- SOURCE.fbx
  src/assets/library/player/Leon.fbx src/assets/library/player`) bakes the
  drawn pose, applies the scale and turn (+Z ahead, +X his left, 1.76 m with
  his ears; like the others he is scaled to 1.7 m from outside and to the eye
  in first person), names the bones Claire's way and merges every other bone's
  weights (ears, tail, hair, eyes, jaw, butt) onto its nearest kept ancestor:
  the tail follows the hips and the ears the head, so the tail is stiff.
  The rig has one chest bone: its weights are split across Spine1-3 by height;
  its finger weights (on the tip joints only) are spread over each finger's
  three joints, and some of the chest and upper arm near the shoulder goes to
  the shoulder bones, because `ClaireOutside` wants both. The toes are the
  foot's weightless leaf bones.
- The torso's weights are graded up the spine (`tools/player/leon_grade.py`,
  v1.6.6 fix for "his spine snaps when turning"). The takes turn the chest
  almost wholly through Spine3 (Spine1 and Spine2 bend, they hardly twist:
  measured in the lab, Spine1 and Spine2 turn with the hips, Spine3 23 degrees
  past them in a turn on the spot). The avatar's torso was all Hips up to
  1.09 m and its chest weights were cut at the joints, which sit 7.5 cm apart,
  so the whole twist landed in 10 cm of his belly and the waist snapped there;
  the Limitator spreads the same twist over 30 cm. Now a vertex's torso share
  (Hips + Spine1-3) goes to Spine3 in a smooth step from 0.90 m to 1.33 m
  (from 0.1 below to 1.3 of the way from the Hips joint, 0.933 m, to the
  Spine3 joint, 1.238 m), and the rest goes Hips to Spine1 (0.89-1.01 m) to
  Spine2 (to 1.12 m); vertices far behind the hips (the tail) keep their
  weights. Still four weights a vertex. `build_leon.py` applies it while it
  merges the weights; `tools/player/regrade_leon.py IN.fbx OUT.fbx` applies
  the same function to a built `Leon.fbx` (the shipped one was made that way,
  without the avatar's source file on hand; Blender's round trip drops four
  zero-area triangles, 11,973 now). The bank was baked again with the command
  below (the same command still reproduces the Limitator's bank byte for byte).
- Lab: the `spineturn` tube (fixture `spineturn`, `lab/tune.txt`
  `spineturn.character N`) turns a body 100 degrees on the spot and back, then
  turns while walking, and dumps the drawn faces; `python tools/dev/spine_pop.py`
  measures the rotation of each 5 cm band of the torso a frame. Shear (the
  largest difference between neighbouring bands, degrees a frame) turning on
  the spot: Leon 1.54 before, 0.68 after, the Limitator 0.94; the largest share
  of the twist on two neighbouring bands 0.56 before, 0.24 after (Limitator
  0.26). Walking: 0.69 before, 0.58 after (Limitator 0.41). Claire's many
  meshes do not measure cleanly with it.
- The body's skin under the stockings is deleted (an outward ray meets the
  stockings): a coarser skin poked through them. The meshes are joined and
  collapsed in three passes with the mesh's mirror symmetry kept (after merging
  flat faces, 1 degree, never across a material): the plain body (torso, arms,
  legs, stockings) first, with the head, the paws and the thighs' tops held; then
  the head to about 5,600 triangles (`LEON_HEAD`); then the paws to about 3,000
  (`LEON_PAWS`). The arms are held too and never cut (see below). The paws are the hands with their fingers (weighted to the hand
  and finger bones, 0.62 m out) and the feet (weighted to the foot bones, below
  0.14 m): they are 8,000 of the source's triangles (round fingers, the wrist
  fur), and a first cut to 6,000 triangles turned the fur tufts into slivers and
  the hands into shards, so they keep about 40%. The small fur tufts stay: held,
  they read as fur. Result: 12,696 triangles, about 5,300 the head, 3,500 the
  paws, 1,100 the arms, 1,200 the thighs' tops and 1,600 the rest. The engine lights a body by
  its faces (it ignores smoothing), so more triangles read as smoother skin.
  Four weights a vertex.
- His arms (v1.6.6 fix for "your new guy has broken arms"). Two faults, both in
  the build, none in the engine or the bake:
  - The source's arms are tubes of 16-vertex rings (shoulder, 0.29 m, the elbow
    at 0.42 m, 0.55 m, the wrist). They were collapsed with the plain body and
    the planar merge dissolved rings along the straight tube, so triangles ran
    from the upper arm (0.21 m out) across the elbow to the forearm and paw
    (0.55-0.72 m): with the elbow bent they were flat sheets, a web from the
    upper arm to the paw. The arms (vertices at least half on `Arm`/`ForeArm`,
    0.14 m out and more, `LEON_ARM_X`) are now held in every cut and left out of
    the planar merge: no face spans the elbow by more than the source's own
    13 cm (it was 34 cm), at the cost of about 700 triangles.
  - The avatar's upper-arm joint sat inside the chest, 0.125 m out, while its
    skin turns from chest to arm at 0.15-0.18 m. The bake sets each arm
    segment's direction from the takes (minimum direction dot 1 on every clip,
    so the retarget was exact), and Claire's takes are the rifle pack's: even
    unarmed her arms are held forward, as the Limitator's are. Hung from that
    narrow yoke, his long arms (shoulder to wrist 30% of his height, the
    Limitator's 21%) brought his hands together in front of his crotch and
    crossed the forearms. The joint now sits at 0.17 m (`LEON_SHOULDER_X`).
    Measured from the bank's hand anchors (wrists apart, share of his height):
    idle 0.060 -> 0.076, walk 0.043 -> 0.080, crouched 0.048 -> 0.083, run
    0.065 -> 0.081, the pistol held low -0.037 (crossed) -> 0.017; the
    Limitator's 0.097, 0.122, 0.128, 0.109, 0.085.
  - Still so: unarmed, all three bodies walk and stand in the rifle pack's
    ready pose (no relaxed-arms takes), so his paws stay in front of his belly
    rather than swinging at his sides; and in first person the arms seen are the
    viewmodel's (Claire's arms in his flat fur, below), unchanged.
  The shipped `Leon.fbx` is now built from the avatar's file by `build_leon.py`
  (the spine's grade included) and the bank baked again with the command
  below; the Limitator's bank still bakes byte for byte. `spine_pop.py` after:
  shear on the spot 0.66, walking 0.45 (the Limitator 0.94, 0.41).
- Four materials (`LeonFur`, `LeonInner` for the inner ears and paw pads,
  `LeonBlack`, `LeonMetal`), each an 8x8 PNG of the material's base colour
  (the engine finds a body's texture by material name). Gloss 0.05, as the
  other cloth.
- The clips are Claire's takes, the same 40 as the Limitator's, in one
  `--skeletal-takes` bake. The rig has no toe joint, so the foot's leaf bone is
  named `Toe_L`/`Toe_R`; nothing in `RawMetalCreatureBake` changed. The bake with
  this command on `Limitator.fbx` is byte-identical to his shipped bank
  (`P`, `Q`, `A`, `C`, `B`, `U` as above, `$S` is `source-assets`):

  ```
  RawMetalCreatureBake --skeletal-takes src/assets/library/player/Leon.fbx src/assets/library/player/leon-animation.bin \
   "P/idle.fbx:1:64" "P/run forward.fbx:1:16" "P/run backward.fbx:1:16:loop" "P/run left.fbx:1:16:loop" "P/run right.fbx:1:16:loop" \
   "P/sprint forward.fbx:1:16:loop" "P/idle crouching.fbx:1:64:loop" "P/walk crouching forward.fbx:1:31:loop" \
   "P/walk crouching backward.fbx:1:31:loop" "P/walk crouching left.fbx:1:31:loop" "P/walk crouching right.fbx:1:31:loop" \
   "P/jump loop.fbx:1:30:loop" "P/death from the front.fbx:1:104" "P/walk forward.fbx:1:31:loop" \
   "Q/prone-idle-lying-down-prone-with-rifle.fbx:1:107:loop" "Q/prone-forward-moving-forward-while-in-prone-position.fbx:1:57:loop" \
   "P/walk backward.fbx:1:30:loop" "P/walk left.fbx:1:31:loop" "P/walk right.fbx:1:31:loop" "A/crawl-backwards-in-prone.fbx:1:24:loop" \
   "A/standing-to-crouched.fbx:1:16" "C/crouch to stand with rifle.fbx:1:89" \
   "Q/crouch-to-prone-crouching-to-laying-prone-transition.fbx:1:44" "Q/prone-to-crouch-transition-transition-from-prone-to-crouch.fbx:1:44" \
   "P/idle aiming.fbx:1:62:loop" "P/idle crouching aiming.fbx:1:58:loop" "B/firing rifle.fbx:1:6" "B/reloading.fbx:1:79" \
   "P/turn 90 left.fbx:1:31:drift" "P/turn 90 right.fbx:1:31:drift" "P/crouching turn 90 left.fbx:1:39:drift" "P/crouching turn 90 right.fbx:1:38:drift" \
   "U@Pistol_Idle_Loop:1:50:s25:loop" "U@Pistol_Aim_Neutral:1:5" "U@Pistol_Aim_Up:1:5" "U@Pistol_Aim_Down:1:5" "U@Pistol_Shoot:1:19" "U@Pistol_Reload:1:50" \
   "B/hit reaction.fbx:1:13" "P/jump down.fbx:1:20"
  ```

  (Run it from a shell that does not rewrite `:` and `@` arguments as paths:
  Git Bash needs `MSYS2_ARG_CONV_EXCL='*'`, and the prefixes written out in full.)
- The arm fix adds about 12,700 bytes packed (LZMS of the three changed files:
  `Leon.fbx` +14,228, the bank -202, the anchors -1,302; measured with plain
  LZMS, not a package run).
- Packed, his seven files are 950,982 bytes since the spine fix (`Leon.fbx`
  338,698, the bank 582,288, the anchors 29,550, four textures 446 together;
  v1.6.5's were 946,976: `Leon.fbx` 337,020, the bank 582,410, the anchors
  27,100; the 5,997-triangle
  first Leon packed to 788,952, so the heavier mesh costs 158,024 bytes more,
  20%); the Limitator's pack to 771,782 without his textures. In the lab the
  `leon` tube renders a frame in 14.4 ms against the `limitator` tube's 11.6.
- He loads the first time he is asked for (`SoftwareRenderer::playerBody(2)`,
  `RemoteBodies::body(2)`). Missing or broken files make him the Limitator,
  and the Limitator Claire (the CHARACTER page says so). The wire carries the
  character as one byte: 2 fits, and an older build, which clamps it to 1,
  draws the Limitator.
- First person leaves out the faces his head bone carries (ears, hair, the
  bow) and anything his arm bones carry; his facing is the front of those
  head faces from their middle. The viewmodel's and the VR avatar's arms are
  still Claire's arms, every material of hers in his fur (a flat white, with
  her belts' straps still cut out); another player's VR arms are dressed the
  same way.
- Lab: `python tools/dev/lab.py run --feature=leon` is the `limitator` tube
  (fixture `limitator-turn`) on Leon: the same holds, hands on the gun, head
  facing, feet planted, and nothing of his body over the crosshair looking
  60 degrees down. His textures' floor is 8 px (they are flat colours).
  `multiplayer-ui` draws one remote player as Leon and shows the third row;
  `engine.net` has a guest play as Leon and checks the host sees character 2.

## Stances

Three, as Metal Gear has them (`Player`, `Game::updateMovement`):

| Stance | Hull | Eye | Speed |
| --- | --- | --- | --- |
| Stand | 1.60 m | 1.42 m | 3.6 m/s, 5.4 sprinting |
| Crouch (hold C) | 1.05 m | 0.92 m | 1.65 m/s |
| Prone | 0.58 m | 0.40 m | 0.9 m/s |

- A crouch where a kneel cannot fit is prone, and a kneel walking into such a
  passage drops onto her belly, so every 0.58 m crawlspace works as before.
- Z toggles prone anywhere; a jump or a sprint gets her up.
- Crouching in flight tucks to the prone hull, which keeps the crouch-jump over
  the Intake's 1.1 m dock bumper.
- `crouched` is true for both low stances, so stealth treats them alike; low
  cover hides only what is below it, so behind a desk she needs to be prone.
- The prone flag is not saved: on load a crouch re-derives it from the room.

## Views

- **First person.** Her whole body is under the camera, as the hybrid rigs of
  Battlefield, Call of Duty and Cyberpunk have it: gameplay drives the camera
  and her body follows. Her animated head sits 10 cm behind the eye wherever
  the clip carries it, so her legs fall under the view, and she is scaled so
  her eyes are the camera's. Her head, hair, mask and bare arms are left out
  (the viewmodel's arms are her own, below), as is anything within 25 cm of
  the eye and 18 cm below it, and anything up at the eye when crouched or
  prone. Her shadow is cast by her whole body, head included, from the faces
  turned to the lamp, so it darkens the floor once.
- **Third person.** For inspection and captures, off at every start: the
  console's `THIRDPERSON` (`ON`, `OFF`, or no argument to toggle), or
  `--third-person` on the command line. The camera goes out 0.55 m to her
  right shoulder and 1.75 m back along the look (1.1 m aimed), following the
  look up and down. It pulls in short of anything between her head and the
  lens, keeps a 0.4 m box clear round itself and eases back out after a wall.
  - Shots still leave her eye, so the crosshair moves to where her aim meets
    something solid.
  - Her death plays out.
- **From outside** (that camera, `setBodyOrbit` replays and the `--film`
  cameras, clean captures included) she is whole, head and hair and arms, at
  1.7 m, on the player's spot, and is posed in layers by
  `ClaireOutside` (src/renderer/ClaireOutside.h):
  - The legs keep the locomotion clip (walk, run, strafe, back-pedal,
    crouch-walk, crawl, stance changes, landing). Standing still she trails
    the look and steps round with a turn clip once it is 63 degrees behind;
    aiming cuts a turn short and swings her onto the look.
  - The torso and arms take the hold from the waist up, each vertex as far
    as her skin weights put it in the torso (the chest fully, the belly
    partly): the shotgun's rifle aim (24), shot (26) over the legs when
    moving; the pistol held (32), aimed level, up or down by the look (33-35),
    its shot (36) and reload (37); a hit (38). Standing still with the
    shotgun the aim, crouched aim and shot clips are whole-body.
  - The upper body turns about her chest with the look (a third of it at
    the carry). Aimed or firing, the fitted gun is measured and the body
    turned by what is left, twice, so the bore lies on the aim (the
    third-person test holds it within 5 degrees).
  - The gun is the world model fitted to her hands as the skin has them
    (each hand's palm, knuckles and fingertips give its frame): the shotgun,
    a real 870's 1.0 m long, with its trigger socket in the
    right fist and turned so its pump's line runs through the left; the
    pistol in the right fist along the forearm, its top toward the index.
  - Her left arm is bent (a two-bone reach on the skin, upper arm, forearm
    and hand by their weights) to put the hand on the pump's wood, which the
    rifle clips' longer reach would otherwise put past the muzzle, or round
    the pistol's grip when both hands are on it.
  - The shotgun reload is shell by shell: the right hand keeps the gun where
    it last held it, the left goes from the shells at her hip to the loading
    port three times. Prone, the gun lies nearly flat between her hands.
  - A torch rides the gun's right side, its lens lit while it is on (the
    beam itself still leaves her eye).
  - A change of hold blends over 0.2 s from the pose last drawn, which stays
    put while her facing turns.
- **In VR** she is the avatar (docs/Systems/avatar.md): this body under the
  headset, legs from the stick and the hips' facing, torso leaned and turned
  toward the head, and the viewmodel arms bent by IK onto the controllers.
- **Never drawn:** inside lockers, and in inspection or test cameras
  (`Game::inspectionCamera`, set by `mapInspection`).

## First-person arms

The viewmodel (resource 111) is Claire's own arms, sliced from `Claire.fbx` and
fitted onto the original arm rig (`src/assets/models/arms_rig.fbx`), so every
viewmodel action, the grip IK, the finger grips and the VR hands drive them
unchanged. Rebuild after changing her model:

```
blender -b --python tools/player/build_claire_arms.py -- src/assets/models/arms_rig.fbx  src/assets/library/player/Claire.fbx src/assets/library/player/claire-arms.fbx
```

- Faces kept are those whose every corner is mostly weighted to an arm bone
  (upper arm down to the fingertips); her vest and jacket stay with the torso.
- Each of her bones maps onto its rig bone: along the bone by their length
  ratio, so her elbow, wrist and knuckles land on the rig's joints; across it by
  one arm girth and one palm width, so she keeps her own proportions. The
  index-to-pinky line keeps the twist.
- Only the two shoulder cuts stay open: the renderer continues open rings into
  sleeves, and her armbands and cuffs are open tubes, so the script closes them.
- The rig's skeleton and its 18 actions are re-exported unchanged (the script's
  round trip moves no bone), with the original default pose, the first frame
  of `relax`.
- Her wrist was hard-weighted (one ring of triangles took every turn of the hand)
  and a third slimmer than the rig's. The script blends the hand's influence over
  the forearm's last rings and restores some wrist girth, and the renderer skins
  the arms with dual quaternions (`Mesh(111)`), so the grip's large hand-to-forearm
  twist turns the wrist instead of pinching it to a twisted neck.
- The shotgun has its own hold (`kShotgunHold`, `ShotgunView` in Scene3D.cpp),
  chosen from a sweep of layouts: the gun turned 0.08 rad in toward the
  crosshair and low on the right so the stock clears the frame, as close to
  the eye as her fists are, the arm rig
  placed so the trigger arm bends at about 57% of its reach with its elbow
  out to the side (`ArmHold::elbow`) and the support arm at 89%, with room for
  the smoke test's sway and recoil. `RAWMETAL_SHOTGUN_VIEW` ("gx gy gz ax ay az
  toe tx ty tz sx sy sz scale") overrides the layout for tuning without a rebuild.
  The whole assembly is drawn at 1.3 times the viewmodel scale, grown about
  the arm rig's centre so reach and grip are unchanged: at 1.0 the gun and
  her arms looked small beside her own legs under the view.
- The shotgun now has two layouts (`shotgunView` in Scene3D.cpp), blended by
  `Game::aimBlend()` over about a fifth of a second:
  - hip: the gun's axis runs from off the bottom-right, its stock tucked under
    her shoulder, to the crosshair (toe 0.26 rad, tilt 0.18 rad);
  - aimed (right mouse, not sprinting, reloading or switching): square to the
    view with the bore on the crosshair line. `RAWMETAL_SHOTGUN_AIM` tunes it
    as `RAWMETAL_SHOTGUN_VIEW` tunes the hip.
- Her hands sit on measured parts of the Remington (`kTriggerSocket`,
  `kSupportSocket`): the right on the stock's narrow wrist behind the trigger
  guard, the left on the rear of the pump's wooden fore-end (the model's
  `Bolt` part, wide from z -3.0 to -1.5), riding it as the pump is worked.
- The support hand is held swing-only (`ArmHold::swingOnly`): it aims its
  fingers along the fore-end and keeps the roll its forearm gives it. Forcing
  it palm-up was half a turn from the forearm, which wrung the wrist, then
  (rolled into the forearm) the elbow, and flipped sides when the gun swayed.
  `ArmHold::forearmRoll` can give the forearm part of a hand's turn; the
  shotgun's trigger arm takes half, every other hold none.
- Faces keep her ten materials; her arm skin and gloves are the `BOOTS`
  texture. The viewmodel and VR hands pick her textures by material name, and
  frame the arms about the original rig's centre (`kArmsRigCenter`), not the
  mesh's bounds.

## Inspection

`RawMetal.exe --body-inspection` films her on the most open floor of the
Foundry, shotgun drawn. It renders eight poses (idle, run, back, strafe,
sprint, crouch, crouch-walk, jump) from five views: looking down, behind,
beside, three-quarter, and the live third-person camera. Then her hands on
the gun close up from four sides, and first person looking ahead: idle,
walking, firing, reloading, fists and a jab, then crouched (ahead, low,
looking down, walking), standing and walking looking down, and prone (ahead,
looking down, crawling). Frames go to
`.build/body/`, with a line per frame in `body-inspection.txt`.

`RawMetal.exe --third-person-inspection` films her from outside in the same
room, each take with the shotgun and then the pistol (idle, walk, run, strafe,
back-pedal, crouch-walk, turn on the spot, aimed level, up and down, a shot,
walking aimed, a reload, the torch on; then a prone crawl and a jump): a
turnaround of eight bearings for the idle and aimed holds, every take at
30 fps from the front, side and back with the camera fixed in the room, and
one over-the-shoulder frame of each, into `tp-frames/` (PPM, with
`index.txt`).

`--each-test=third-person` runs the same takes over the shoulder and writes
`third-person-test.txt` (and every frame's numbers to
`third-person-frames.txt`). It fails a take if any frame does not draw her or
loses her head, any vertex is more than 1 cm into the floor, her left hand is
more than 5 cm off the pump's line or off its wood, both hands on the pistol
are more than 8 cm apart, an aimed gun is more than 5 degrees off the aim,
a foot moves more than 1 cm a frame standing (blends between holds aside), a
turn on the spot ever has neither foot planted (the steadier moving more than
1.2 cm a frame), or an aim or shot is never aimed.

`RawMetal.exe --arms-inspection` renders the arms close up: the shotgun idle and
just fired, fists and the pistol, each as played and then the rig from eight
sides at arm's length, into `.build/arms/`.

It also writes `arms-inspection.txt`: for each hand, the arm's reach as a
share of its length, the wrist's twist from the bind pose, the elbow's
direction, and the middle finger's curl toward the computed palm normal
(positive when that hand's palm cross product is the right way round). It
fails if a palm curls away, a wrist twists past 55 degrees or an elbow past
45 (fists are reported only: they are keyed, not solved), a wrist jumps more
than 8 degrees in a frame while the shotgun sways, or an arm is
past 97% of its reach.

## Shotgun (authored rig, v1.1.13)

The shotgun no longer uses the IK hold above. Claire's arms are refitted onto the
RetroWeaponPack's animated first-person rig and its shotgun clips are baked by
`tools/player/build_claire_fp_shotgun.py` into resource 2313
(`src/assets/library/player/claire-fp-shotgun.fbx`, from
`src/assets/library/fparms/.../FP_Arms_Shotgun_01_Anims.blend`):

- 13 clips (idle, aim, walk, walk_aim, run, crouch, fire, fire_aim, reload_start,
  reload_step, reload_end, draw, hide), posed by name (`fpShotgunClip`).
- The Remington rides baked reference points (`gun_*`, `pump_*` bones):
  `fpShotgunPoint` maps any point of the model into view space each frame.
- Arm girth is the pack arms' girth (her slim forearm stretched to the pack
  length read as a twig); the elbow and wrist weights blend across the joint.
- Aimed: the pack framing, lowered 0.02 m so the rear sight sits on the
  crosshair (`RAWMETAL_FP_PUSH` "hip aim drop" tunes it).
- Reload is shell by shell at the clips' own pace (`Game::ShellStart`,
  `ShellInsert`, `ShellFinish`), two shells per insert; firing with a shell in
  the tube cuts it short.
- The arms and guns are lit by the world probe at the eye (the same six-sided
  `exteriorLight` her body and props use).
- `--arms-inspection` gates the shotgun on contact: left fingertips within
  0.05 m of the pump's axis, the right index within 0.03 m of the trigger.

## Leaning round a corner (src/game/Lean.cpp; tube `peek`)

- Hold Q (left) or E (right) when that key has nothing else to do: no one to knock out, nothing to use. The key decides when it
  goes down, so a prompt that turns up while you lean does not pull you back.
- `Player::lean` is metres to the right, up to 0.44, less if something is in the way (`Game::leanRoom`). Only `Player::head()`
  moves: the view, the sights and the shot start there. The body, its collision and what hits it stay.
- Guards and creatures test the head as well as the body while it is out.
- Not at a run, prone, off the ground, hidden, carrying something, or in VR. Not saved.
- In a match the others see you step half as far out as your head goes; there is no leaning pose.
