---
tags: [tech, testing, generated]
aliases: [Test catalogue]
---

# Test catalogue

Written by `tools/dev/doc_tests.py` from what the tests say about themselves. Do not edit it by hand; run the script.

**470 lab tests** and **85 game tests**. How to run them: [Testing](testing.md).

| Group | Tests |
| --- | --- |
| [Engine tests](#engine-tests) | 80 |
| [Whole chapters, played](#whole-chapters-played) | 53 |
| [Every room, looked at](#every-room-looked-at) | 77 |
| [Loose props at rest](#loose-props-at-rest) | 22 |
| [Physics](#physics) | 54 |
| [Fire, smoke and growths](#fire-smoke-and-growths) | 18 |
| [Water and air](#water-and-air) | 23 |
| [Light and drawing](#light-and-drawing) | 25 |
| [People and creatures](#people-and-creatures) | 57 |
| [Players, guns and hands](#players-guns-and-hands) | 32 |
| [Playing together](#playing-together) | 10 |
| [Screens, sound and film](#screens-sound-and-film) | 7 |
| [Everything else](#everything-else) | 12 |

## Engine tests

Quick checks of one rule each. `RawMetal.exe --each-test=NAME` runs the same ones.

| Test | What it checks |
| --- | --- |
| `engine.lamp-shadow-budget` | Vulkan lamp shadow work stays bounded when streaming grows the atlas |
| `engine.net-loopback` | --net-loopback-test: the in-memory session hub: lobbies, codes, quick match, host hand-over, packets |
| `engine.decisions` | a guard, a creature and a computer player pick what to do next at a placed decision point |
| `engine.operations` | the crew rule, power cells, drop-offs and the shift, alone and with two guests |
| `engine.lifts` | LIFT records: their floors, doors, calls and riders, in every look there is |
| `engine.glass-looks` | every kind and colour of glass in a window wall, a pane and a solid; what is refused; and the leaded sheets meet at their edges |
| `engine.machinery` | walls at an angle, movers, belts, carts on rails, pipes, machines and boxes that keep things; copies in rows; a save in the middle; and a guest at the works |
| `engine.signals` | every signal box on a wall, by hand, by noise and by light; what obeys them; a save in the middle; and a guest at the button |
| `engine.minimap` | the drawn plan is what the collision says, and stays put while its neighbours are asked for |
| `engine.bots-arena` | eight computer players in the Prototype Arena |
| `engine.bots-industry` | eight computer players in Industry Deathmatch |
| `engine.bots-easy` | eight of the easy ones |
| `engine.bots-deadly` | eight of the deadly ones |
| `engine.net` | --net-test: matches over the loopback hub: several Games in one process play deathmatch and co-op |
| `engine.eos` | --eos-test: signs in to Epic's Dev sandbox, hosts a lobby, finds it, leaves (needs the internet and baked keys) |
| `engine.vr` | --vr-test: the avatar's solve, arms and mirror chain, the fore-end snap, comfort maths and menu, hand hardening (no headset) |
| `engine.vr-bench` | one Quest eye headless at render scales 1-0.7 (timings in vr-bench.txt; passes when Vulkan draws) |
| `engine.movement` | --each-test=movement: hulls and stances (stand, kneel, prone, VR crawl view), jumps, stairs, the low duct |
| `engine.doors` | --each-test=doors: weight, hand, shove, sounds, battering, lock fields |
| `engine.hearing` | --each-test=hearing: who hears what, through what, how far |
| `engine.settings` | --each-test=settings: the pause menu's rows (sliders, toggles, pull highlight), their persistence, restart and quit |
| `engine.controller` | --each-test=controller: the pad's motors, its button names in the prompts and aim assist on the look stick |
| `engine.scene-reuse` | a game built where the last one was (same address, tiles and edit count) draws only its own content |
| `engine.skyboxes` | all 47 purchased skies decode, preserve terrain and switch on the native renderer |
| `engine.door-axis` | --each-test=door-axis: doors along Y |
| `engine.walk-in` | --each-test=walk-in: into an open container, up stairs onto a balcony, along its rail |
| `engine.ai-director` | --each-test=ai-director: an AI over a zone, its menace and beat, the LIGHTS, NOISE and LATER blocks |
| `engine.map-format` | --each-test=map-format: named fields, names, overrides, prefabs, properties, FORMAT 2 |
| `engine.door-leaf` | --each-test=door-leaf: gate leaves |
| `engine.primitives` | --each-test=primitives: every PRIM kind expands, scaled to the player; the new shapes walked |
| `engine.human-ragdoll` | --each-test=human-ragdoll: every Chapter 2 body at rest, a killed guard, a reload |
| `engine.body-drag` | --each-test=body-drag: a body taken by the hand, dragged, dropped, saved |
| `engine.corpse-hitch` | --each-test=corpse-hitch: frame spikes on the way into a room full of dead |
| `engine.carcass` | --carcass-test: creature carcasses fall, fold and come apart |
| `engine.gore` | --gore-test: the carcass test, then creatures shot and blown apart as the renderer draws them |
| `engine.chimera-hunt` | --each-test=chimera-hunt: the bite, the meal, the return |
| `engine.audio` | --audio-test: the bank decodes, masks, speech caps, the mix (smoke; --audio-test=full for every map) |
| `engine.audio-events` | --each-test=audio-events |
| `engine.npc-voices` | --each-test=npc-voices: who speaks, when, once |
| `engine.dialogue` | --each-test=dialogue |
| `engine.saves` | --each-test=saves |
| `engine.save-format` | save sections: the load paths and backups, damaged and unknown sections, stores, physics hook, the misplaced save folder |
| `engine.save-refit-room` | custom-room saves of formats 12-27 refit to 28 with backups and re-save byte-exact |
| `engine.save-refit-early` | campaign saves of formats 1-6 refit to 28 with backups and re-save byte-exact |
| `engine.save-refit-late` | campaign saves of formats 7-11, 19 and 27 refit to 28 with backups and re-save byte-exact |
| `engine.save-real` | real saves from past releases (%LOCALAPPDATA% save folders, lab/fixtures/saves, RM_REAL_SAVES=dir;dir), copied to a temp folder: load, refit, re-save byte-exact |
| `engine.saves-in-play` | saves written in play on maps 0-109 (deaths, debris, fights, checkpoints, seams) all load; RM_SAVE_MAPS=a-b narrows |
| `engine.load-saves` | every *.rms in RM_LOAD_SAVES loads in this build (old releases' saves upgrade) |
| `engine.map-audit-1` | --map-audit over every fourth campaign map from 0 (RM_AUDIT_MAPS=a-b); every map-audit-N.txt in the job folder |
| `engine.map-audit-2` | the same from map 1 |
| `engine.map-audit-3` | the same from map 2 |
| `engine.map-audit-4` | the same from map 3 |
| `engine.map-audit-custom` | --map-audit over every map of the custom campaigns in "custom maps" (RM_AUDIT_CUSTOM=file;file narrows) |
| `engine.radar` | the guards on the handset |
| `engine.cleanup-tank-aim` | every Cleanup body aimed about: hands, waist, feet |
| `engine.cleanup-die` | every Cleanup man on a keyed track has health and a dead state; 95's sitting engineer is shot dead |
| `engine.campaign-maps` | --campaign-map-test: every map loads, spawns fit, routes, gates and set pieces |
| `engine.scripting` | --each-test=scripting: script events, actions, checkpoints |
| `engine.console` | --each-test=console: the console, map ids, god, fps |
| `engine.friendly-ai` | --each-test=friendly-ai: NPC AI, saves of its state |
| `engine.stealth` | --each-test=stealth: takedowns, restraint, saves |
| `engine.ai` | --each-test=ai: guards, hearing, friendly AI and the creatures (Game::testAI) |
| `engine.creature-schedule` | --each-test=creature-schedule: creature schedules, wake, bite and fight timings |
| `engine.creature-behaviour` | --each-test=creature-behaviour |
| `engine.machine` | --each-test=machine: the cursed equipment |
| `engine.summon` | console summon: kinds, placement, allegiances, fights, aimed commands, transient through a save |
| `engine.noclip` | console noclip: through walls, up and down, sprint, not saved |
| `engine.streaming` | --each-test=streaming: door streaming, seams both ways, Ashfall residency, visible halls |
| `engine.clutter` | --each-test=clutter: junk and shards lift, fall, land and sound |
| `engine.props` | --each-test=props: model props, breaking, held and thrown |
| `engine.glass` | --each-test=glass: panes, breakables, blasts |
| `engine.physics-stages` | --each-test=physics-stages: props through the physics stages |
| `engine.prop-saves` | --each-test=prop-saves: props and their state through a save |
| `engine.combat` | --each-test=combat: shots, barrels, melee |
| `engine.handgun` | --each-test=handgun: firearms, ammo and water surface hits |
| `engine.rmc-export` | --each-test=rmc-export: every map exported to RMC, loaded back, compared record by record |
| `engine.world-isolation` | --world-isolation-test: maps keep their own light, wetness and records |
| `engine.particles` | --each-test=particles: determinism, budgets, walls, records, dressed maps |
| `engine.light-probes` | --each-test=light-probes: bounce, crystal, every map's bake |
| `engine.third-person` | --each-test=third-person: Claire from outside |

## Whole chapters, played

Players made of code play a chapter by its keys, in several orders and at several skills.

| Test | What it checks |
| --- | --- |
| `intake-noob` | Research Intake combat trials, noob |
| `intake-pro` | Research Intake combat trials, pro |
| `intake-god` | Research Intake combat trials, god |
| `chapter-play-noob` | Chapter 2, noob profile, route 1 with reloads |
| `first-play-noob` | Chapter 1, noob profile, route 1 with reloads |
| `chapter-play-pro` | Chapter 2, pro profile, route 1 with reloads |
| `first-play-pro` | Chapter 1, pro profile, route 1 with reloads |
| `chapter-play-god` | Chapter 2, god profile, route 1 with reloads |
| `first-play-god` | Chapter 1, god profile, route 1 with reloads |
| `chapter-play-near` | Chapter 2 played from its first door to its last line, order 0 |
| `chapter-play-1` | Chapter 2 played from its first door to its last line, order 1 |
| `chapter-play-2` | Chapter 2 played from its first door to its last line, order 2 |
| `chapter-play-3` | Chapter 2 played from its first door to its last line, order 3 |
| `chapter-play-4` | Chapter 2 played from its first door to its last line, order 4 |
| `chapter-play-5` | Chapter 2 played from its first door to its last line, order 5 |
| `first-play-near` | Chapter 1 played from the service gallery to the great door, order 0 |
| `first-play-1` | Chapter 1 played from the service gallery to the great door, order 1 |
| `first-play-2` | Chapter 1 played from the service gallery to the great door, order 2 |
| `first-play-3` | Chapter 1 played from the service gallery to the great door, order 3 |
| `first-play-4` | Chapter 1 played from the service gallery to the great door, order 4 |
| `first-play-5` | Chapter 1 played from the service gallery to the great door, order 5 |
| `chapter-probe` | One walk, step by step |
| `chapter-plan-1` | Floor plans for chapter-play, kept on disk |
| `chapter-plan-2` | Floor plans for chapter-play, kept on disk |
| `chapter-plan-3` | Floor plans for chapter-play, kept on disk |
| `chapter-plan-4` | Floor plans for chapter-play, kept on disk |
| `chapter-plan-5` | Floor plans for chapter-play, kept on disk |
| `chapter-plan-6` | Floor plans for chapter-play, kept on disk |
| `chapter-plan-7` | Floor plans for chapter-play, kept on disk |
| `chapter-plan-8` | Floor plans for chapter-play, kept on disk |
| `first-plan-1` | Floor plans for first-play, kept on disk |
| `first-plan-2` | Floor plans for first-play, kept on disk |
| `first-plan-3` | Floor plans for first-play, kept on disk |
| `first-plan-4` | Floor plans for first-play, kept on disk |
| `first-plan-5` | Floor plans for first-play, kept on disk |
| `first-plan-6` | Floor plans for first-play, kept on disk |
| `first-plan-7` | Floor plans for first-play, kept on disk |
| `first-plan-8` | Floor plans for first-play, kept on disk |
| `chapter-walk-1` | Rooms 68-76 walked from every way in to every way out with the player's keys |
| `chapter-walk-2` | Rooms 77-86 walked from every way in to every way out with the player's keys |
| `chapter-walk-3` | Rooms 87-97 walked from every way in to every way out with the player's keys |
| `chapter-walk-4` | Rooms 98-109 walked from every way in to every way out with the player's keys |
| `chapter-walk-5` | Rooms 180-192 walked from every way in to every way out with the player's keys |
| `chapter-walk-6` | Rooms 193-204 walked from every way in to every way out with the player's keys |
| `chapter-walk-c1-1` | Rooms 0-8 walked from every way in to every way out with the player's keys |
| `chapter-walk-c1-2` | Rooms 9-16 walked from every way in to every way out with the player's keys |
| `chapter-walk-c1-3` | Rooms 17-24 walked from every way in to every way out with the player's keys |
| `chapter-walk-c1-4` | Rooms 25-32 walked from every way in to every way out with the player's keys |
| `chapter-walk-c1-5` | Rooms 33-40 walked from every way in to every way out with the player's keys |
| `chapter-walk-c1-6` | Rooms 41-49 walked from every way in to every way out with the player's keys |
| `chapter-walk-c1-7` | Rooms 50-58 walked from every way in to every way out with the player's keys |
| `chapter-walk-c1-8` | Rooms 59-67 walked from every way in to every way out with the player's keys |
| `intake-setup` | Research Intake deployment, kit and save/load |

## Every room, looked at

Pictures and measurements of every map: holes, gaps, lamps off their fittings.

| Test | What it checks |
| --- | --- |
| `tour-1` | Pictures of rooms 68-75, for a person to judge |
| `tour-2` | Pictures of rooms 76-84, for a person to judge |
| `tour-3` | Pictures of rooms 85-93, for a person to judge |
| `tour-4` | Pictures of rooms 94-101, for a person to judge |
| `tour-5` | Pictures of rooms 102-109, for a person to judge |
| `tour-6` | Pictures of rooms 182-187, for a person to judge |
| `tour-7` | Pictures of rooms 188-193, for a person to judge |
| `tour-8` | Pictures of rooms 194-203, for a person to judge |
| `tour-9` | Pictures of rooms 204-204, for a person to judge |
| `tour-10` | Pictures of rooms 180-181, for a person to judge |
| `tour-c1-1` | Pictures of rooms 0-8, for a person to judge |
| `tour-c1-2` | Pictures of rooms 9-16, for a person to judge |
| `tour-c1-3` | Pictures of rooms 17-24, for a person to judge |
| `tour-c1-4` | Pictures of rooms 25-32, for a person to judge |
| `tour-c1-5` | Pictures of rooms 33-40, for a person to judge |
| `tour-c1-6` | Pictures of rooms 41-49, for a person to judge |
| `tour-c1-7` | Pictures of rooms 50-58, for a person to judge |
| `tour-c1-8` | Pictures of rooms 59-67, for a person to judge |
| `void-one` | Rooms 188-188: every place a person can stand, looking for what nobody drew |
| `void-1` | Rooms 68-73: every place a person can stand, looking for what nobody drew |
| `void-2` | Rooms 74-79: every place a person can stand, looking for what nobody drew |
| `void-3` | Rooms 80-86: every place a person can stand, looking for what nobody drew |
| `void-4` | Rooms 87-93: every place a person can stand, looking for what nobody drew |
| `void-5` | Rooms 94-100: every place a person can stand, looking for what nobody drew |
| `void-6` | Rooms 101-109: every place a person can stand, looking for what nobody drew |
| `void-7` | Rooms 182-185: every place a person can stand, looking for what nobody drew |
| `void-8` | Rooms 186-189: every place a person can stand, looking for what nobody drew |
| `void-9` | Rooms 190-191: every place a person can stand, looking for what nobody drew |
| `void-10` | Rooms 192-193: every place a person can stand, looking for what nobody drew |
| `void-11` | Rooms 194-197: every place a person can stand, looking for what nobody drew |
| `void-12` | Rooms 198-203: every place a person can stand, looking for what nobody drew |
| `void-13` | Rooms 180-181: every place a person can stand, looking for what nobody drew |
| `void-14` | Rooms 204-204: every place a person can stand, looking for what nobody drew |
| `void-c1-1` | Rooms 0-8: every place a person can stand, looking for what nobody drew |
| `void-c1-2` | Rooms 9-16: every place a person can stand, looking for what nobody drew |
| `void-c1-3` | Rooms 17-24: every place a person can stand, looking for what nobody drew |
| `void-c1-4` | Rooms 25-32: every place a person can stand, looking for what nobody drew |
| `void-c1-5` | Rooms 33-40: every place a person can stand, looking for what nobody drew |
| `void-c1-6` | Rooms 41-49: every place a person can stand, looking for what nobody drew |
| `void-c1-7` | Rooms 50-58: every place a person can stand, looking for what nobody drew |
| `void-c1-8` | Rooms 59-67: every place a person can stand, looking for what nobody drew |
| `shut-1` | Rooms 68-73 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-2` | Rooms 74-79 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-3` | Rooms 80-86 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-4` | Rooms 87-93 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-5` | Rooms 94-100 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-6` | Rooms 101-109 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-7` | Rooms 182-185 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-8` | Rooms 186-189 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-9` | Rooms 190-191 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-10` | Rooms 192-193 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-11` | Rooms 194-197 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-12` | Rooms 198-203 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-13` | Rooms 180-181 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-14` | Rooms 204-204 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-c1-1` | Rooms 0-8 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-c1-2` | Rooms 9-16 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-c1-3` | Rooms 17-24 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-c1-4` | Rooms 25-32 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-c1-5` | Rooms 33-40 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-c1-6` | Rooms 41-49 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-c1-7` | Rooms 50-58 with every door shut: cracks round the frames, with nothing loaded behind them |
| `shut-c1-8` | Rooms 59-67 with every door shut: cracks round the frames, with nothing loaded behind them |
| `door-heads` | the wall over a lifting door is as thick, as high and as real as the walls beside it; every shipped map's doors listed |
| `fixture-heights` | Every campaign fixture's height, and the floor and ceiling, for tools/campaign/refresh.py |
| `flush-1` | Rooms 0-22: two surfaces in one place, where a person can see it |
| `flush-2` | Rooms 23-45: two surfaces in one place, where a person can see it |
| `flush-3` | Rooms 46-67: two surfaces in one place, where a person can see it |
| `flush-4` | Rooms 68-81: two surfaces in one place, where a person can see it |
| `flush-5` | Rooms 82-95: two surfaces in one place, where a person can see it |
| `flush-6` | Rooms 96-109: two surfaces in one place, where a person can see it |
| `flush-7` | Rooms 180-192: two surfaces in one place, where a person can see it |
| `flush-8` | Rooms 193-204: two surfaces in one place, where a person can see it |
| `lamp-views` | lamps mounted at their own faces: caged bulbs, flush fittings, one housing per lamp (map audit L: LAMPS) |
| `look` | the look against v1.4.1 on fixed views: mean brightness, horizontal reflection bands, and no reflection on matte finishes (wood, concrete, paint) |
| `prop-walls` | each pushable prop shoved at a sprint into its nearest wall: none ends inside a solid or beyond the wall |
| `room-views` | rooms of the Starter Map from a list of places (RM_VIEWS), in pictures |

## Loose props at rest

Furniture goes to sleep and stays where it was put.

| Test | What it checks |
| --- | --- |
| `props-wake` | Which loose props are awake, second by second, on RM_LAB_WAKE |
| `props-wade-c1-1` | Nobody shoves the furniture on maps 0-16 about on the way to work |
| `props-wade-c1-2` | Nobody shoves the furniture on maps 17-33 about on the way to work |
| `props-wade-c1-3` | Nobody shoves the furniture on maps 34-50 about on the way to work |
| `props-wade-c1-4` | Nobody shoves the furniture on maps 51-67 about on the way to work |
| `props-wade-1` | Nobody shoves the furniture on maps 68-74 about on the way to work |
| `props-wade-2` | Nobody shoves the furniture on maps 75-81 about on the way to work |
| `props-wade-3` | Nobody shoves the furniture on maps 82-88 about on the way to work |
| `props-wade-4` | Nobody shoves the furniture on maps 89-95 about on the way to work |
| `props-wade-5` | Nobody shoves the furniture on maps 96-102 about on the way to work |
| `props-wade-6` | Nobody shoves the furniture on maps 103-109 about on the way to work |
| `props-wade-7` | Nobody shoves the furniture on maps 180-192 about on the way to work |
| `props-wade-8` | Nobody shoves the furniture on maps 193-204 about on the way to work |
| `props-rest-1` | Loose props on maps 0-33 go to sleep |
| `props-rest-2` | Loose props on maps 34-67 go to sleep |
| `props-rest-3` | Loose props on maps 68-90 go to sleep |
| `props-rest-4` | Loose props on maps 91-109 go to sleep |
| `props-rest-5` | Loose props on maps 110-145 go to sleep |
| `props-rest-6` | Loose props on maps 146-179 go to sleep |
| `props-rest-7` | Loose props on maps 180-192 go to sleep |
| `props-rest-8` | Loose props on maps 193-204 go to sleep |
| `props-settle` | Every loose prop woken and left five seconds: where it lies, for tools/campaign/refresh.py --settled |

## Physics

The solver and what is built on it.

| Test | What it checks |
| --- | --- |
| `attached` | clocks, extinguishers, sunken crates and cables: still until touched, then loose; saved either way |
| `balance` | a living man keeping his feet: shoved, shot, tripped, against a wall, over; 60 and 144 frames a second, cost |
| `get-up` | knocked over and up again: how long, which way up, no room, killed, saved, told (getup.txt) |
| `get-up-film` | getting up as strips for judging (balance-getup-*.png) |
| `balance-film` | the balance scenes as strips for judging (balance-*.png) |
| `ragdoll` | a man killed beside a step falls, folds over its edge and comes to rest on the floor (Carcass, humanCorpse) |
| `body-push` | a dead man and the props round him push each other: slid into, dropped on, pinned, dragged, fallen among; saves, 60 and 144 frames a second, cost |
| `body-fall-cost` | five men falling at once: solver, game and skin milliseconds (fall-cost.txt) |
| `body-push-film` | the body-push scenes as strips for judging (body-push-*.png) |
| `cloth` | curtains, straps and cables (CLOTH): a curtain hangs, parts when walked through and settles; a cable drapes over a crate; a strap swings when shot; the record round trip; the cost |
| `cloth-room` | the Starter Map's curtain, strap and loose cable in SHOWCASE: PHYSICS: they hang, settle and sleep, and the curtain parts when she walks through it |
| `containers` | props in open containers rest on the inner floor, ride along when it is carried, shoved or thrown, spill when it tips or breaks, and keep through saves and authoring |
| `debris` | what breaks leaves pieces of itself: a barrel's hull, a crate's splinters, a ceiling tile's slabs, boarding, a wooden prop; each shard drawn with its source's sheet (v1.4.2: barrels threw power supply units) |
| `dents` | drums and doors take dents (dents.txt) |
| `dents-film` | dented drums and doors (dents-film.png) |
| `drill` | the Waterworks Yard's obstacle lane and its roofs, played (drill.txt) |
| `drill-old` | the same in the old Starter Map (drill.txt) |
| `falling-prop-impact` | modeled props falling onto stationary player and creature bodies: mass-scaled vertical blows without skipped head contacts at 60/120/180/240 Hz |
| `gibs` | authored gibs: chairs, crates, a bottle and a monitor break into pieces cut from their own meshes in Blender, as Vectra props that assemble back into the prop, keep its mass, settle and save; a crate dropped on a bottle crushes it into its neck and shards; a table without a set is still sliced |
| `heavy-impacts` | heavy props crack and break glass by the energy of the blow (holds glass only cracks), and knock loose props aside and over; resting stacks stay put |
| `held-prop-contacts` | carried heavy props sweep and push living bodies without impact damage |
| `physics-in-place` | a body among, and a fire lit among, the props of real campaign rooms |
| `physics-in-place-film` | physics-in-place as strips for judging (in-place-*.png) |
| `joints` | Vectra's joints on the bare core: hinge, ball, slider, weld, distance, rope, spring, pulley, motors, limits, breaking, mass ratios, heavy loads, warm starting by key |
| `joints-room` | the Starter Map's joints corner played: a swinging lamp, a rope crate shot down, a seesaw, a sprung gate, a pulley lift ridden, a rope bridge walked, saves, the cost |
| `liquids` | liquid in bottles: water, oil and a green chemical slosh on a damped spring, pour past their level into falling drops and growing puddles, leak from a round's hole down to it, spill when broken, weigh what they hold and save their level |
| `rails` | handrails are not for standing on (rails.txt) |
| `physgloves` | Physgloves: point at a loose prop and flick; it pops to the hand on an arc and is caught, falls if missed, lurches if heavy, swings on its rope if hung; desktop G, the mouse flick and a VR hand |
| `prop-body-contacts` | a moving heavy prop reaches and displaces walking guards and creatures |
| `prop-use` | creatures throw, clear and hide behind props (prop-use.txt) |
| `prop-use-film` | a throw, from the side and from in front (prop-use-*.png) |
| `ragdoll-rig` | the human rigs as Humanoid cuts them (rig-labels.png) |
| `ragdoll-fall` | a man (or a creature) killed in a set way falls, lies and holds his shape: limits, no self-overlap, rigid sections, nothing in the floor or a wall (Carcass, humanCorpse) |
| `rigid-ab` | Vectra against the legacy prop physics: stacks, materials, a barrel on a ramp and stairs, chairs, a doorway, tunnelling, cost |
| `rigid-trace` | a rigid scene traced frame by frame (debugging) |
| `rigid-probe` | the solids round a point of a map (debugging) |
| `rigid` | the prop scenes on Vectra |
| `rigid-legacy` | the prop scenes on legacy (RM_PROPS=legacy), for side by side |
| `softbody` | mattresses, the bedroll, ward beds and cushions give under the player, props, creatures and the dead, recover and sleep; straps stay on the mattress |
| `vectra-emergence` | behaviour from the solver alone: seesaw, dominoes, off-centre hits, centre of mass, a ramp from a prop, collapse, water, uneven ground |
| `vectra-gaps` | Vectra against Alyx's bar: hinge and slider friction and detents, seams, water, breaking, active-only stepping |
| `vectra-queries` | rays, shape casts and overlaps against turned and compound shapes; gunfire past a turned crate's corner and under a chair's seat; shielding by geometry |
| `vectra-ccd` | continuous collision: a spinning plank beside a 3 cm post, thin boards and crates thrown at each other at 25 m/s, a bottle at 30 m/s at a 3 cm wall |
| `vectra-drive` | Space::drive holds the turn it asks for to a torque: a driven plank levered into a doorframe rests against it, still, instead of shaking or going through |
| `vectra-grip` | the floor's own material against a prop's (World surface materials into Space::prepare): a shoved crate slides further on a puddle than on concrete |
| `vectra-slide` | props shoved and thrown onto concrete through Game::update: how far they slide after landing and when they stop |
| `vectra-stack` | a 100 kg drum on a 1 kg crate stays put (the shock pass: Settings::shockNormal), set down or dropped on it |
| `vectra-scale` | the cost of a step with 400 resting props and 20 fast shards through them |
| `vectra-scrape` | a shoved crate raises its scrape level (Manifold::slideSpeed into Clutter::scrapeLevel, the AudioEngine's loop) that stops at rest; a rolled drum its roll level |
| `vectra-shapes` | capsules and convex hulls: mass, a pipe rolling smoothly, a rock and gib shards resting on their true faces, rays on the true surface, cones and bottles in the game, the cost of a heap |
| `vectra-shove` | props against people and things by weight: thrown and rolled into a guard and a creature, dropped on glass and on a mug, held up as a shield; legacy and Vectra |
| `mattress` | the chained mattress: sags carried by one end, drapes over a step, wobbles when struck and settles, still at rest |
| `vectra-feel` | pictures: a crate shoving a guard, a heavy and a light throw, a mattress draped over a step |
| `walk-over` | A heavy panel lying flat is walked over; the same panel on its edge is a wall |

## Fire, smoke and growths

| Test | What it checks |
| --- | --- |
| `burn-doors` | wooden doors catch, burn through and are saved; the player on fire; burning puddles in saves; doors-burn.txt, heat-door.png, heat-player.png |
| `burn-bodies` | people alive and dead, a curtain and a strap on fire: catching, spreading, water, saves, cost; burn.txt and burn-*.png |
| `heat` | fire, heat and current by material: what catches, what conducts, water, oil, a torn lead, saves, 60 and 144 frames a second, cost |
| `heat-film` | things burning and live steel as strips for judging (heat-*.png) |
| `fire-yard` | the museum's fire corner played: smoke, the fan, the crystal, the man who comes to look |
| `growth` | the Growth brush's pieces: ivy and moss flat on a wall, creepers hanging from the ceiling and a ledge (hanging plants that drift, part and flinch), grass through the floor, none of it solid |
| `growths-reel` | your six in a row, filmed (RM_GROWTHS_REEL=file.mp4) |
| `growths-yard` | the Starter Map's scrapyard: the growths, the Incinerator and the man with the plate (yard-*.png) |
| `growth-death` | burnt they wither and stand, blown up they burst, behind a wall they do not care; growth-death.txt |
| `growth-death-reel` | a drum goes off among four of them (RM_GROWTHS_REEL=file.mp4) |
| `growths` | every growth that moves: frames fit, feet stay, loops close; growths.txt |
| `growths-film` | every growth, calm and too hot (growths-*.png) |
| `incinerator` | the Incinerator: what a growth is, burning them, fighting with it, the tank on his back, saves; incinerator.txt |
| `incinerator-film` | him at work, at war, from the wrong end, and blowing up (incin-*.png) |
| `plants` | plant physbones: wind on the GPU for every cutout plant, a spring per plant near the eye that bends away from whoever walks through it, flinches at a round and springs back (Foliage.h, scene.vert) |
| `rooted` | plants placed by hand break the slab they stand in (rooted=1), and only those |
| `smoke` | firelight on a body, guards and fires, smoke by the cell, extractors and draughts, the extinguisher, resonance drinking fire; smoke.txt |
| `smoke-film` | a room filling, an extinguisher, a draught, a crystal: strips for judging (smoke-*.png) |

## Water and air

| Test | What it checks |
| --- | --- |
| `airlock` | the Airlock kit: two hatches on one cycle state, one open at a time (Door::follow) |
| `climb` | ladders: up, over, down, off, saved, a hatch, walked past (climb.txt) |
| `swim` | deep water: across, down, up, air, currents, a pool ladder, a room without air (swim.txt) |
| `climb-film` | ladder and water as she sees them (climb-*.png) |
| `fathom-house` | Fathom House played through: dry rooms, a flooding well, a broken window, an airlock, a bell, a save |
| `fathom-coop` | Fathom House with a host and two guests over a bad line: the well, a late arrival, a guest's bullet, the lock, the bell (fathom-coop.txt) |
| `fathom-limits` | what a map file may ask for: 300 maps, 5.6 MB, land -28 to 26, no land, a start on an upper floor |
| `fathom-look` | pictures of Fathom House from a list of places |
| `water-lifetime` | restarts discard old water impacts and splash-only inspection input draws |
| `starter-water` | all real Starter Map water volumes react to bank/vertical shots and player InputState firing |
| `water-audio` | real water strikes remain audible at ten metres and leave a wet cue beneath the shotgun tail |
| `water-look` | a still of each of the campaign's basins: clear, deep, foul, wide, and two from under it |
| `water-wake` | a wader's wake, a round and a fall on the coolant, filmed |
| `water-record` | WATER's clarity, colour, waves and foam: read, refused out of range, written back as they were |
| `water-props` | props float or sink by density, bob and tilt afloat, drift, sink slowly to the bed and stay; water slows a throw; a wader shoves a float; a save keeps it |
| `water-splashes` | jumps, steps, wakes, bodies and throws into water splash by size, sound by size, alert the AI; spray, crown and rings scale with energy |
| `water-ripples` | rings and splashes on the Starter Map's welcome pool, filmed before, after and later |
| `water-maps` | in every campaign map and Ashfall chunk with water, a crate floats, a can sinks to the bed and a round splashes |
| `water-waves` | waves spread, bounce off walls, lose no water, die down and sleep; a crate rides them; a wader leaves a wake; the cost of a step |
| `waterworks` | the Waterworks in the Starter Map: ladder, board, river, a held breath, the map's camera, played as shipped (waterworks.txt) |
| `waterworks-yard` | the Waterworks Yard in the Starter Map: dents, fire, thrown crates, getting up, played as shipped (waterworks.txt) |
| `waterworks-old` | the Waterworks in Starter Map (old): ladder, board, river, a held breath, the map's camera, played as shipped (waterworks.txt) |
| `waterworks-old-yard` | the Waterworks Yard in Starter Map (old): dents, fire, thrown crates, getting up, played as shipped (waterworks.txt) |

## Light and drawing

| Test | What it checks |
| --- | --- |
| `actor-shadows` | creatures and people beside a lamp throw their shadow on the floor: pixels darkened by the shadow film, against the same room without them |
| `particles` | the air: steam leaks and jets, smoke, fire, a grenade's trail and blast; budgets, nothing inside walls, cost per frame |
| `probes` | light probes: the bounce in a dark corner, crystal glow, reflections on a polished floor (A/B with --no-probes, --detail-probes view) |
| `atrium` | the Starter Map's atrium as shipped: a storefront of mixed panes (one breaks alone, mesh never shatters), a walk-through breach with the court's light coming through, creepers that swing as you pass, a save keeping the broken pane |
| `breach` | holes broken through walls (BREACH): the wall cut to a ragged, arched or square outline and built back round it, chipped edges, rebar and rubble; the player, the creatures' walk, rounds and light go through |
| `card-lost` | The graphics card fails mid-game and is put back to work |
| `caves` | CAVE records: a mouth, a tunnel and a cavern carved into the land render as cave rock with no holes, the player walks in, the rock holds, cave=1 things stand on the cave floor, it is dark underground, and export keeps them |
| `culling` | buried faces left out where solids overlap: triangles and cost both ways, identical pictures without shapes, no hidden or z-fighting faces kept |
| `dark-vision` | the dark as an eye has it: lit rooms untouched, shapes without colour, adapting and losing it, noise, eyes in the torch, map fields, cost; dark-vision.txt, dark-room.png, dark-eyes.png |
| `dark-vision-look` | real maps before and after dark vision, from the views listed in DARK_LOOK (dark-look-*.png) |
| `far-origin` | three joined rooms walked and drawn at the origin and 2.4 and 4.8 km out: the same places, the same crates, pictures as sharp |
| `floor-wear` | dust along the walls and not in the middle, polish on the path, oil where it was spilt, and nothing outside the room |
| `floors` | stair and balcony finishes, a building on terrain (one level floor, no terrain through it) and laid flooring, drawn as the game draws them |
| `glass-cost` | the frame at a wall of coloured glass, with and without the coloured light (RM_MAP) |
| `glass` | glass breaks a piece at a time: rounds hole it, close holes let pieces fall as shard props, thrown props punch holes their size, bodies and fists break it, holds glass spiderwebs and sags, glass crunches underfoot, saves keep the holes |
| `instancing` | draw calls, triangles (static cache / per-frame upload / actor stream) and frame time in busy scenes (Ashfall forest, Chapter 2, the Starter Map); creatures in the actor stream against the CPU path, pixel for pixel |
| `live-paint` | the Builder's live painting: a dab of the brush starts from what was on the screen and grows into the painted map; plants sprout once, and the end is what the game draws |
| `material-turn` | a plank floor turned a quarter runs the other way; no turn draws as before (GPU and software) |
| `materials` | physically based materials: furnace, class ranges, Fresnel bound and specular variation (anti-plastic) on fixed views |
| `materials-cpu` | the CPU fallback's surface-map shading: brightness held, specular varying across surfaces (run with --software) |
| `open-space` | frame time, draws, triangles and chunk counts of a big outdoor world (the Ashfall zone, a generated 4-13 chunk square forest) standing and walking across chunk boundaries |
| `shadow-film` | the painted shadow is one shape: one layer, solid, soft, fading, still (shadow-film.txt) |
| `storefront` | window walls (GLAZING): a storefront cut into a wall of tiles, its frame solid, every glass pane breaking on its own, chain-link mesh that stops a body and nothing else, a doorway bay, panes of every kind, a save keeping the broken ones |
| `weathering` | the Weathering brush's marks: cracks, dirt, rust, damp, worn and oil on floors and up walls, each on its own side and at its own height, quick enough to brush by |
| `wetness` | local wetness: dry floors stay dry, wet round water, under leaks and drains, rain only on what sees the sky |

## People and creatures

| Test | What it checks |
| --- | --- |
| `ai-manager` | Play the map built, saved, reopened and undone in the Builder manager regression. |
| `chimera` | R-117 hunts the man it was set on, kills him with a bite that takes his head, and feeds (Hunter.cpp) |
| `blood` | blood decals for each fluid (goo, ichor, blood, oil): splats and pools on the floor, tinted per creature (Scene3D marks, m_bloodDecals) |
| `creature-moves` | a creature plays an authored clip at its moments; states choose between moves; skinbot numbers come from its fixture |
| `brute` | a Brute that has seen the player beyond a locked breakable door comes to it and beats it down (starter-map bug 1: a solid leaf is never battered) |
| `chimera-shot` | the Chimera under fire: feeding it must take the shot (bug 3); hurt past its threshold it runs and is gone only out of sight (bug 2) |
| `d4-crank` | a companion machine does a job with you, and survives being saved in the middle |
| `d4-end` | a story scene plays to its end, is saved, and is still over afterwards |
| `d4-repair` | a machine is put back together from parts you carry |
| `death-voices` | nothing vocal from the dead: shot bodies, a scripted scream loop, a transformed man's moan loop, radio and dialogue cut, a reload |
| `death-variety` | ten people die two seconds apart, then four transformed workers: distinct cries, no take twice running, the mix as a WAV |
| `machine` | the cursed equipment (CreatureKind::Machine, kind 8) is drawn: in a plain room, in the Starter Map's LIFE row and in its showcase room (map 40) |
| `nerves` | the director reading the players: fear, calm, who has strayed, and a role for each of a pack |
| `engineering-director` | Run the authored Service Spine Director on campaign map 180. |
| `engineering-floors` | Chapter 2 Engineering (182-203): lock-in, keycard, breakers, part, generator, power, and the crawl ducts |
| `engineering-hunt` | Engineering's caged robots wake, get out and reach the player; the skin stealer hunts in 192 and 197 |
| `foot-players` | the players' own bodies walking, and looking down at your feet (*.png) |
| `foot-slide` | every body on every sort of path: how far a planted sole moves, old and new (foot-slide.txt) |
| `foot-slide-game` | the same in the game: guard, staff, steps heard, a save in mid stride |
| `foot-film` | the old walk and the new, side by side (foot-film/*.png) |
| `guard-contact` | Squad cutoff and radio call timing |
| `guard-training` | Guard spacing, confidence and combat regression checks |
| `miner-view` | Engineering's mining robots: they twitch and spark asleep in their cages, then walk, strike and die on their own clips |
| `one-door` | A companion in the only doorway gets out of it, and a fall down the reactor shaft is the end of it |
| `pointer-rules` | the Pointer goes to light that moves, and to nothing else it could be expected to notice |
| `pointer-maps` | R-46 does what Dunne's tape says it did (84); R-47 stands over Hale until the desk lamp gutters (83) |
| `held-joints` | people posed joint by joint by an authored animation (held-joints.txt, held-joints.png) |
| `riot` | the riot guard: the charge, the shove, dodging it, what the plate stops, saves; riot.txt |
| `riot-film` | him coming, shoving, from the wrong end, and being shot at (riot-*.png) |
| `ch2-scares` | Every scare in Engineering, walked into: it starts, it sounds, it puts things back |
| `skinbot-lamp` | a skin stealer comes to the edge of a shunned lamp's light and no further |
| `skinbot-lamp-out` | the same room with the lamp out: it walks straight in |
| `skinbot-lamp-swing` | a lamp swinging on a rope: it stays out of the light wherever the light has got to |
| `skinbot-walk` | the skinbot walks over a slab and a crate and turns |
| `starter-skinbot-course` | The actual Showcase Sound exhibit walks, climbs, turns and comes back unprompted |
| `starter-skinbot-props` | Props brought into Showcase Sound change the Skinbot's walk |
| `starter-skinbot-impact` | A thrown crate glances off Skinbot, which stumbles before charging |
| `skinbot-catch` | Skinbot chooses a different supported catch step for each shove |
| `starter-skinbot-hunt` | The Showcase Sound terminal and a map rule use the same live hunt switch |
| `skinbot-hunt` | Skinbot searches for evidence, backs away from a torch, and can miss a committed strike |
| `skinbot-audio` | The real mixer follows Skinbot's moving blades, motor and impacts |
| `skinbot-roam` | One skin stealer for Engineering: it travels to a noise, arrives unseen and never doubles |
| `skinbot-strike-view` | the skinbot's stare, rear, stab, impale and release, filmed from the side |
| `skinbot-summon-view` | a skinbot made by the console is drawn where it stands and walks its beat |
| `spineturn` | a player body turning on the spot and while walking, its drawn faces dumped for tools/dev/spine_pop.py |
| `gait-table` | the strides in every body's clips against world/GaitData.inc (writes a new one) |
| `summon` | console summons with allegiances: allies fight hostiles, creatures and guards fight each other, neutrals run (Summon.cpp) |
| `transformed-rules` | the Hollowed lies flat until somebody is close, and the Receiver calls for help and then calls the others |
| `transformed-look` | the three bodies standing, walking, rising and dead |
| `transformed-maps` | the new bodies where Chapter 2 has them |
| `triage` | map 72: the patient turns and gets up whichever way the player comes past, and a save in the middle does not lose him; triage.txt |
| `vent-spots` | Pictures from the cameras in RM_LAB_SPOTS |
| `vent-film` | The chase filmed with its sound, into RM_LAB_FILM |
| `vent-chase` | The duct out of Engineering: it can be got through, it kills you if you stop, it repeats and it saves |
| `vent-look` | Pictures of the crawl, ahead and behind, for a person to judge |
| `vent-routes` | creatures route by their own size: small ones follow the player through a culvert, big ones go round, or wait at the mouth when there is no way round |
| `walk-shapes` | arches, culverts and stairs by their mesh's shape at any turn: crouched through, under and up |

## Players, guns and hands

| Test | What it checks |
| --- | --- |
| `backpack` | The inventory: everything carried is listed, picked with the keys, dragged to a new place and used |
| `claire` | third-person Claire turning through her holds (fists, shotgun, pistol, crouched) over her shoulder |
| `crew-vr` | Operations with made-up tracked hands: a cell, a medkit and a drag (crew-vr.txt) |
| `door-marks` | bullet holes and blood on a lifting door rise with its leaf (Game::pinToDoor, Door::carry) |
| `door-marks-swing` | bullet holes and blood on a swinging door turn round its hinge with the leaf (Door::carry) |
| `door-look` | Pictures: glazed and boarded doors whole and broken, the suppressor on the gun, the New Game page |
| `door-play` | glazed doors, boards, doors blocked by what stands behind them, guards who kick them in; the records and the save |
| `suppressor` | the handgun's suppressor, the three difficulties and where a new game may start |
| `peek` | holding Q or E with nothing else to do leans: the eyes go, the feet stay, and a guard can see the head |
| `doors` | a swinging door: weight off the latch, its stop, the latch, its lock and a creature beating it down (World doors, DoorPlay) |
| `doorway-kits` | the Doorway kits' doors stop a walker shut, open on E and let them through |
| `gun-rig` | a fixed mount fires the shotgun and the sniper rifle at a pole, a wall's end, a plinth and a ledge: no mark may hang over an edge |
| `kit-doors` | the heavy door, mesh door and ticket gate kits open on their state (Door::follow) |
| `kit-pistol` | the first-person handgun: hip, aim, fire and reload (KIT_WHO=0 for Claire) |
| `kit-viewmodels` | Kit's own hands and sleeves across all four first-person rigs |
| `kits` | the Kits Gallery as shipped: every Builder kit has its PREFAB block and is placed once as a PREFAB_PLACE; their pieces stand in the game |
| `limitator` | the Limitator (Settings::character 1) turned through his holds from outside, then first person 60 degrees down standing, crouched and prone |
| `kit` | Kit: her own body and first-person sleeves and hands through the character holds |
| `leon` | Leon (Settings::character 2) through the same holds from outside, then first person 60 degrees down standing, crouched and prone |
| `mac11` | the MAC-11: full auto, climb and bloom, both reloads seen in first person, the cases every gun throws, third person and the floor pickups |
| `goods` | every drink, meal, bandage and beer placed in the main game, reached for (goods.txt) |
| `pellets` | the shotgun fires eight seeded pellets in a cone (Game::pelletDirection) |
| `sniper` | the sniper rifle: hip, scope at the eye, one bolt-action shot |
| `sniper-gear` | the sniper rifle's gear: the pickups on the floor, the inventory line, the third-person hold |
| `vault` | over and up: heights, a window, a duct, a rail, a crate, caught in the air, a headset (vault.txt) |
| `vault-film` | going over and up as she sees it (vault-*.png) |
| `vr-fit` | VR body fit: short, average and tall players (one long-armed) drive the same Claire; headset put on at a desk, then full-stretch reaches, arms out, one overhead; her size never changes and her hands stay on the arms |
| `vr-guns` | VR guns in scripted hands: the shotgun two-handed (fore-end snap, fire, pump), a pistol magazine from the belt pouch part way up the well, a shell part way into the loading port; pictures of the VR drawing through the scripted head |
| `vr-hands` | VR hands on Vectra from scripted poses: a crate carried in two hands (follows, tilts, rolls, back to one hand, dropped); hands as kinematic bodies that push a light box no faster than 2.5 m/s and stop at a 35 kg drum's surface |
| `vr-photo` | photo mode and saying something in a headset, with made-up hands (vr-photo.txt) |
| `doorsteps` | every way out of an indoor hall of the Starter Map onto the land, walked (waterworks.txt) |
| `doorsteps-old` | the same for Starter Map (old) (waterworks.txt) |

## Playing together

| Test | What it checks |
| --- | --- |
| `communication` | chat box (talking and typing), speaking marks on the scoreboard and a name tag, PAUSE alone and in a match, every SETTINGS page with a fake mic and device list |
| `crew-look` | Operations in pictures: collected by the units, and GAME OVER |
| `multiplayer-ui` | other players drawn where they stand (standing, running, aiming, crouched, dying, VR), the match HUD, and the title's multiplayer pages over a loopback hub |
| `saves-across` | Saves written on older maps, loaded on these: every prop once and where it belongs (RM_LOAD_SAVES, RM_SAVE_WRITE) |
| `shift-sim` | a whole Operations shift in the Claim, four people over a bad line, played by hand (shift-sim.txt) |
| `work` | ore out of the rock with a pick, and the supervisor's jobs: alone, saved, and as a guest (work.txt) |
| `work-look` | the pick, the swing and a job on the screen, in pictures |
| `store-worth-1` | what the company store's goods are worth in ore: a crew of 1 works the Claim with and without them (store-worth.txt) |
| `store-worth-2` | what the company store's goods are worth in ore: a crew of 2 works the Claim with and without them (store-worth.txt) |
| `store-worth-4` | what the company store's goods are worth in ore: a crew of 4 works the Claim with and without them (store-worth.txt) |

## Screens, sound and film

| Test | What it checks |
| --- | --- |
| `animation` | an authored animation clip and its spawn: waits, plays the posed skinbot, sounds, despawns, once; its records export and load back |
| `audio-mix` | a walk and a fight in campaign maps with the audio engine mixed headless: every one-shot reaches the mixer, foley sits above the score |
| `info-lines` | Info lines (TIP, objectives, a dead control): said once, gone by themselves, never over a prompt (info-*.png) |
| `photo` | photo mode and the shots a map shows (photo.txt) |
| `photo-film` | photo mode's screens and a shot (photo-*.png) |
| `promo` | Stills and films at any size, from the orders in RM_LAB_PROMO |
| `title-film` | the film before the title: the reel, the clock, hold to skip (title-film.txt, title-*.png) |

## Everything else

| Test | What it checks |
| --- | --- |
| `crawl-kits` | the crawlspace kits: a vent run, a crawl tunnel and a big pipe stop a standing player and let her crawl (or crouch) through |
| `editor-pieces` | the shower stall, blast-door frame and mine entrance can be walked into and through |
| `editor-kit-photos` | the shower, rebar, cracked slab and fluorescent bank kits as the Starter Map places them |
| `parts156` | the 104 models imported for 1.5.6 those in Parts Gallery 4 stand once each on the level yard, has its mesh and real textures (no 4x4 swatch), and is drawn where it stands (a software close-up's depth) |
| `map-format` | map format 2 overrides in play: a tinted crate, a frozen prop a script lets go, a custom property read by a script (EntityTraits.h) |
| `mine` | the Starter Map's underground as shipped: walk in through the cave mouth, down the drift to the crystal cavern; everything stands on the cave floor, the lanterns light it, it is dark under the rock, and the pool lies in its basin |
| `parts` | the Parts Gallery as shipped: all 76 models imported for 1.5.3 stand in it, each with its mesh and real textures (no 4x4 swatch), on the level yard |
| `ward-look` | Pictures: the campaign's curtains hanging, pushed through and seen from the next map, and what is in the jars |
| `refresh-look` | Pictures: a lamp on its flex, a cable off its tray, hung suits, rust, damp, moss, water with a colour, a door that has been hit |
| `ward-things` | Every campaign curtain is walked through both ways and hides a man; every bandage goes in the pack and heals; jars hold liquid |
| `claim` | the Claim in the Starter Map: bleeding, dragging, power, a shift and the hunt, played as shipped (waterworks.txt) |
| `claim-old` | the Claim in Starter Map (old) (waterworks.txt) |

## The game's own suite

What `tools/dev/suite.py` runs before a release:

`skinbot-rig`, `skinbot-walk`, `debug-layer`, `projection`, `command-arguments`, `content-integrity`, `load-validation`, `skyboxes`, `glass-looks`, `signals`, `machinery`, `operations`, `hazmat`, `creature-animation`, `cleanup-tank-aim`, `combat`, `weapon-motion`, `audio-events`, `settings`, `inventory`, `flashlight`, `multiplayer-menu`, `radar`, `pickups`, `movement`, `progression`, `ai`, `creature-behaviour`, `chimera-hunt`, `machine`, `gantry`, `lift`, `reactor`, `engine-regression`, `gameplay-fixes`, `saves`, `systems`, `console`, `lift-mix`, `glass`, `physics-stages`, `props`, `clutter`, `service-maps`, `streaming`, `unarmed`, `npc-voices`, `mechanisms`, `lifts`, `campaign-maps`, `crates`, `chapter-route`, `chapter-sequence`, `darkness`, `caution`, `lockers`, `locker-guards`, `locker-capture`, `door-leaf`, `door-axis`, `walk-in`, `ai-director`, `sniper`, `map-format`, `made-material`, `doors`, `ambience`, `reverb`, `alarm`, `alert-music`, `stance`, `dialogue`, `storm`, `zone-people`, `handgun`, `human-ragdoll`, `body-drag`, `corpse-hitch`, `starter-corpse-hitch`, `third-person`, `scripting`, `light-probes`, `world-isolation`, `primitives`, `particles`.
