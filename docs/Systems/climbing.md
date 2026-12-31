# Climbing: ladders, ledges and the water's edge

With pictures: [Bodies](../Tech/bodies.md).

`src/game/Climb.cpp` has the ladders, the swimming and the haul at the end of either. `src/game/Vault.cpp` has everything else a person goes over or up.

## What the player does

- **Jump, facing something.** Thin (about 0.65 m deep at a walk, 1.35 m at a run): over it, keeping her speed. Deeper: up onto it.
- **Hold jump in the air.** She catches an edge up to 1.3 m over her feet. If she is already going to clear it, she just clears it.
- **Hold crouch.** No help at all: the old tuck jump, unchanged.
- **In a headset.** The jump button does the same. Or grip the edge with an empty hand and pull down 20 cm.
- Leaning on something too high to jump says `JUMP / PULL UP` or `JUMP / GO OVER`.

## The rules

- Reach is 2 m from the floor she left. A tuck jump has always got her feet to 2.06 m, so nothing opened that was shut. `MAP climb=` changes it (0 to 2.5, 0 for never).
- Whatever is on the far side decides how she arrives: standing, kneeling (a window) or flat (a duct).
- A drop of more than 2.2 m on the far side is an edge, not a wall. She is not helped over it.
- Loose crates of 8 kg and more can be gone over. Nobody can stand on one, so she never goes onto one.
- Anything heavy that lies flat and is no higher than an ankle (9 cm: a fallen panel, a plank) is walked over. It neither stops her nor slides away (`Game::underfoot`, lab `walk-over`).
- Not with a body, a prisoner, a teammate or a heavy crate in her hands, and not while hurt or lying down.
- Out of breath (where a map has `stamina=`) it takes a third longer.
- The gun goes away for it and comes back up after. No firing meanwhile.

## How it knows

`ledgeAt` walks her own hull forward to the first thing that stops it, asks for the highest top within reach with air over it, and then walks along that top: floor again within the depth she can clear is *over*, otherwise somewhere with something under the middle of her is *onto*. At the moment she starts across it looks once more, and lets go if a door has shut or somebody has stood there.

Tests: lab `vault` (rules), `vault-film` (what she sees), `drill` and `drill-old` (the Waterworks Yard's lane and roofs in both Starter Maps); the guest's is in the match test.
