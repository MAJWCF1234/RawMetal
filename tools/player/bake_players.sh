#!/bin/bash
# Every clip of every player character, in ClaireOutside::Clip order, onto the four bodies at once.
#   bash tools/player/bake_players.sh OUT_DIR
# Look at what comes out before you copy it over src/assets/library/player. (docs/Systems/player-body.md)
cd "$(dirname "$0")/../.." || exit 1; export MSYS2_ARG_CONV_EXCL='*'
M=source-assets/mixamo-motion; P=$M/investigator-direct/pro-rifle-pack; Q=$M/investigator-direct/special; A=$M/assault-direct/special; C=$M/claire-direct; B=$M/investigator-direct/basic-shooter-pack; U=source-assets/medic-motion/UAL1_Standard.fbx
OUT=${1:?where to}; mkdir -p "$OUT"
TAKES=("$P/idle.fbx:1:64" "$P/run forward.fbx:1:16" "$P/run backward.fbx:1:16:loop" "$P/run left.fbx:1:16:loop" "$P/run right.fbx:1:16:loop"
 "$P/sprint forward.fbx:1:16:loop" "$P/idle crouching.fbx:1:64:loop" "$P/walk crouching forward.fbx:1:31:loop"
 "$P/walk crouching backward.fbx:1:31:loop" "$P/walk crouching left.fbx:1:31:loop" "$P/walk crouching right.fbx:1:31:loop"
 "$P/jump loop.fbx:1:30:loop" "$P/death from the front.fbx:1:104" "$P/walk forward.fbx:1:31:loop"
 "$Q/prone-idle-lying-down-prone-with-rifle.fbx:1:107:loop" "$Q/prone-forward-moving-forward-while-in-prone-position.fbx:1:57:loop"
 "$P/walk backward.fbx:1:30:loop" "$P/walk left.fbx:1:31:loop" "$P/walk right.fbx:1:31:loop" "$A/crawl-backwards-in-prone.fbx:1:24:loop"
 "$A/standing-to-crouched.fbx:1:16" "$C/crouch to stand with rifle.fbx:1:89"
 "$Q/crouch-to-prone-crouching-to-laying-prone-transition.fbx:1:44" "$Q/prone-to-crouch-transition-transition-from-prone-to-crouch.fbx:1:44"
 "$P/idle aiming.fbx:1:62:loop" "$P/idle crouching aiming.fbx:1:58:loop" "$B/firing rifle.fbx:1:6" "$B/reloading.fbx:1:79"
 "$P/turn 90 left.fbx:1:31:drift" "$P/turn 90 right.fbx:1:31:drift" "$P/crouching turn 90 left.fbx:1:39:drift" "$P/crouching turn 90 right.fbx:1:38:drift"
 "$U@Pistol_Idle_Loop:1:50:s25:loop" "$U@Pistol_Aim_Neutral:1:5" "$U@Pistol_Aim_Up:1:5" "$U@Pistol_Aim_Down:1:5" "$U@Pistol_Shoot:1:19" "$U@Pistol_Reload:1:50"
 "$B/hit reaction.fbx:1:13" "$P/jump down.fbx:1:20"
 "$Q/climbing-ladder-climbing-up-a-ladder.fbx:1:19:loop:about" "$U@Swim_Fwd_Loop:1:41:s20:loop" "$U@Swim_Idle_Loop:1:101:s25:loop" "$Q/climbing-to-top-climbing-up-a-ladder-to-standing.fbx:1:76:s30")
# Claire's clothes are ten meshes, so she is baked as skin first and has her bones worked out afterwards. The others go straight to bones.
BAKE=.build/vs2022/tools/RawMetalCreatureBake.exe; L=src/assets/library/player
$BAKE --takes $L/Claire.fbx "$OUT/claire-animation.vertices.bin" "${TAKES[@]}" > "$OUT/claire.log" 2>&1 &
for who in Limitator:limitator Leon:leon Kit:kit; do
 $BAKE --skeletal-takes "$L/${who%%:*}.fbx" "$OUT/${who##*:}-animation.bin" "${TAKES[@]}" > "$OUT/${who##*:}.log" 2>&1 &
done; wait; tail -qn 1 "$OUT"/*.log
.build/vs2022/tools/RawMetalSkeletalFit.exe $L/Claire.fbx "$OUT/claire-animation.vertices.bin" "$OUT/claire-animation.bin"; mv "$OUT/claire-animation.vertices.bin.anchors" "$OUT/claire-animation.bin.anchors"
# Two old clips of Claire's and two of Kit's came from takes nobody wrote down. To leave them be and add only the last N clips:
#   append_claire_clips.py (Claire, before the fit) and join_bone_banks.py (Kit)
