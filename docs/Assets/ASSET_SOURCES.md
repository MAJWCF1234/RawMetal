# Asset source provenance

This file centralizes source/provenance notes that were previously scattered through `src/assets/**/SOURCES.md` and related notes.

Availability note, October 10, 2026: the user has taken the external source drive
away temporarily. Treat `O:/retro official` as offline; project copies and embedded
resources remain the working asset set. See [project notes](../Design/PROJECT_NOTES.md).

## First-person arms
Source archive: `psx-first-person-arms-free-game-assets.zip`.
The supplied `arms_rig.glb` / `arms_rig.fbx` expose 18 clips including grab, guard, jab, knife, relax and rest motions. RawMetal uses the supplied rig data for firearm hand poses and unarmed animation.

## Audio
Source library: `O:/retro official`.
RawMetal audio was copied or converted from the purchased/source library while leaving originals unchanged. Runtime resources include shotgun fire/pump, metal and concrete footsteps, jump/landing, pickup/hurt, creature calls/attacks/deaths, machine ambience, door, melee, clutter impacts, lift motor/creak/snap/crash, and reactor/music loops.

The player handgun's effects (resources 2260-2264, `src/assets/audio/pistol-*.wav` masters, RMS1 `.sfx` from `tools/EncodeEffects.py`'s encoder) come from `Audio/Sound Effects/Firearms`: the shot `Fire/pistol_fire_ufx_2.ogg`, the dry click `Misc/pistol_universal_empty_barrel_ufx_1.ogg`, the magazine `Reloading/pistol_reloading_mag_out_ufx_1.ogg` and `pistol_reloading_mag_in_ufx_1.ogg`, and the slide `Racking/pistol_racking_ufx_1.ogg`. Each was folded to mono at 44.1 kHz and brought to about -24 to -26 LUFS under a -3 dBFS limiter.

A torn electrical lead's arc (`Sound::LeadArc`, resource 2347, the RMS1 `src/assets/library/audio/lead_arc.sfx` embedded from its `lead_arc.wav` master beside it) comes from the ROT Horror Audio Bundle v1.9: `ROT - Horror Audio Bundle v1.9/ROT - Horror Audio Bundle/Audio/Sound Effects/Misc/electric_shock_mx_1.ogg` (the same clip is at the library root's `Audio/Sound Effects/Misc/`). It was raised 5 dB and trimmed to 2.7 s, kept 44.1 kHz stereo PCM16; the spark bursts drawn at a torn end keep time with its crackles (`leadArc` in `src/world/World.h`). Like the rest of `src/assets/library/`, the master and the `.sfx` stay out of git.

The Campaign Builder's interface sounds use no purchased audio. `tools/Level Editor/editor/PrepareSounds.py` synthesizes all fifteen with numpy (felt and wooden taps, small marimba and kalimba notes, a soft bell, a low soft tone for a refusal) into 22.05 kHz mono PCM16 under `tools/Level Editor/.build/sounds/`, which is build output; `BuildEditor.cmd` makes them when they are missing, and `--check` proves each is under a second, quiet, soft at its onset and free of low rumble. Until 2026-11-17 they were cut from `O:/retro official/Complex/`; its `Music/BassPluckLoop.wav` (the old `musicKey`, a 31 Hz bass drop) played on every finished room and every save and read as a horror sting.

Surface-lift/reactor sources include Rust & Blood v1.1d, ROT v1.9, and Echoes v2.1 assets. Runtime WAV effects are 44.1 kHz PCM16; MP3 music is decoded at runtime.

## Physical clutter
Primary source: `PSX Bunkers v1.8.8.zip` under `O:/retro official`.
Runtime clutter includes trash, MRE, power supply, PCB and floppy-disc meshes/textures. The glass bottle remains from the purchased Street Furniture asset set.

## Weapon effects
`muzzle-flash.png` came from:
`O:/retro official/Weapons & Items/RetroWeaponPack_V1/Assets/RetroWeaponsPack/FX/Textures/MuzzleFlash.png`.

## Environment
Source library: `O:/retro official`.
Imported assets include generator, barrel, crate, concrete/brick/metal surfaces, hazard stripes, chemical/machinery/confined-space signage, terminal panels and warning graphics. Originals were not modified.

## Skies (make_skies.py, 2026-11-17)
`tools/library/make_skies.py` brings five purchased panoramas in as neural x2 sky packets (2048 x 512, the Brutal format) under the gitignored `src/assets/library/skies/`, with the PNG master each was cut to beside it, and makes five more itself with numpy into the tracked `src/assets/ai/skies/`. Resources 2900-2909; the list, labels and each sky's haze are `EXTRA_SKIES` in `tools/library/register_skyboxes.py`. Sources, all under `O:/retro official/`, originals unchanged:
- `psx_clear_day` (Clear day): `Textures/PSX_Daysky_HDRI/DAYSKY.hdr`, 2048 x 1024 Radiance, exposure 1.15, sRGB.
- `psx_starry_night` (Starry night): `Textures/PSX_Nightsky_HDRI/PSX_NIGHTSKY.hdr`, Reinhard at 1.6, sRGB.
- `dusk_afterglow` (Dusk afterglow): `Environments/Bus_stop/Skybox/Skybox.png`, as is.
- `cloudy_night` (Cloudy night): `Environments/DINER/Skybox/Skybox.png`, lifted 1.7 with gamma 0.9 (it is exposed for a lit diner).
- `treeline_night` (Treeline night): `Environments/6twelve/Skybox/pano.png`, 1024 x 512, enlarged to 2048 x 1024.
Made here: `grey_overcast`, `cold_dawn`, `storm_front`, `ember_eclipse` (a black sun in red ash) and `resonance_aurora` (violet curtains over a starfield).

## Facility
Purchased sources include Modular Retro FPS Kit v1.5 and PSX Bunkers v1.8.8. RawMetal uses supplied columns, vents, ceiling lamps, generators, shelving, wall cabinets and computer/control-terminal assets. Model UVs and per-face material assignments are retained.

## Architectural materials
Purchased sources: PSX Textures v3.1 and PSX Textures II v1.6.
Runtime material families include wall-grey, wall-painted, bulkhead, grating and concrete-floor with matching normal maps where supplied.

## Pickups
Copied from `O:/retro official`:
- first aid: `Models/FBX/Props/first_aid_kit_hr_1.fbx`
- first-aid texture: `Textures/first_aid_kit_hr_1.png`
- shotgun shells: `Weapons & Items/PSXAmmoBoxes/12g/12g_Green_240.fbx`
- shell texture: `Weapons & Items/PSXAmmoBoxes/12g/Textures/12G_240px.png`
- 9 mm rounds (`pickups/9mm.fbx`, resource 104): `Weapons & Items/PSXAmmoBoxes/9mm/9mm_240.fbx`
- 9 mm texture (`pickups/9mm.png`, resource 105): `Weapons & Items/PSXAmmoBoxes/9mm/Texture/9mm_240.png`

## Pressure Works
Copied from the purchased `O:/retro official` library:
- pump: `Models/FBX/machinery_1.fbx`
- compressor: `Models/FBX/Large Props & Machinery/machinery_mx_1.fbx`
- pipe: `Models/FBX/Large Props & Machinery/pipe_ax_1.fbx`
- gate: PSX Mega Pack II sample `gate_1.fbx`
- wall/floor/metal surfaces: Sewer environment textures

## Reactor instruments
Source: `E:/retro official/PSX Tech v1.2.3.zip`.
- model: `PSX Tech/Models/other-formats/FBX/control_panel_etx_1.fbx`
- texture: `PSX Tech/Textures/electronics_etx_part_1.png`

## Reactor Stalker
- model: `E:/retro official/Characters/Characters_psx/Models/Killers/Character_Monster_03.fbx`, mesh `Character_Monster_03`, 1,386 triangles, with matching texture
- motion: Quaternius Universal Animation Library Standard, `Unity/UAL1_Standard.fbx`
- used clips: `Idle_Loop`, `Walk_Loop`, `Punch_Cross`, `Hit_Chest`, `Death01`
- the supplied animation library declares CC0 1.0

`src/tools/bake_creature.cpp` retargets and bakes the creature animation into RawMetal's compact runtime format.

## Cleanup squad

User supplied `Cleanupteam.zip` from Downloads on October 11, 2026. Originals
are retained under `source-assets/cleanup-team/`; SHA256 and byte counts were
verified before removing the six specifically requested Downloads originals.
`source-assets/cleanup-repairs/cleanup-team-transfer-20261011.json` records the transfer.

The archive's `MercenariesPack/final.blend` supplies Assault, Engineer and
Sharpshooter, Heavy, Medic and Rusher meshes. Their corresponding body/head PNGs are copied unchanged.
Runtime derivatives are under `src/assets/actors/cleanup/`, generated by
`tools/ImportCleanupActor.py`. Source UVs/materials are preserved, with engine
axis conversion and a 1.6 m standing height. Runtime arm calibration and six
baked vertex animation clips are newly authored here; the source contained no
combat rig or locomotion/death clips. They are prototype motion, not supplied
skeletal animations.

Investigator, Limitator and the three separately supplied texture files remain
safely retained as originals. They are not embedded in this squad pass. The
Limitator is reserved for sparse future use; ordinary squads use cleanup members.

## Engineer military drone

The supplied `Downloads/military-drone-low-poly/source/Drone1.zip` originals are
retained under `source-assets/military-drone/`. `tools/ImportMilitaryDrone.py`
preserves UVs and textures and bakes the supplied Idle and Walk animations.
Runtime derivatives are embedded from `src/assets/actors/drone/`, normalized
to a 0.90 m span. Deployment, supervision and repair use shared engine behavior.

## Medic treatment and sidearm

The reconnected library is mounted at `O:/retro official`. Medic treatment uses
`Animations/Universal Animation Library 2[Standard]/Unity/UAL2_Standard.fbx`,
the `Chest_Open` action. The library's supplied License.txt declares CC0 1.0.
Source and license are retained in `source-assets/medic-motion/`; its grounded
retarget bake and hand anchors come from `tools/BakeMedicTreatment.py`.
`Weapons & Items/RetroWeaponPack_V1/.../Guns/Pistol_01` supplies the Medic's
handgun model and original albedo, retained in `source-assets/medic-handgun/`.
`tools/ImportMedicHandgun.py` converts its axes with UVs and physical scale intact.
