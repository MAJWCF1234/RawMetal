# Chapter 2 Engineering: pacing plan (2026-12-08)

Agreed from two expert reviews (a stealth-horror director and a level designer), then decided here. Change it freely.

## Rules
- Five big moments only. Everything else supports them or stays quiet.
- A trick works once to teach and once to pay off. Never three times.
- One body, in 187. Hanging skins only in 197, with one suit and one empty hanger in 191 as the plant.
- The brightest thing in a room is the thing that matters.
- D4 talks in relief and goes silent before danger, never as the only warning.
- Floor paper and blood only where they say something.

## Rooms
| Room | Tier | The one thing |
|---|---|---|
| 180 service spine | Big | First sight of the stalker, far off |
| 181 feed isolation | Quiet | Nothing: listen |
| 182 control room | Support | Lock-in, the live screens |
| 183 foreman office | Support | Keycard under the lamp; inspection tags signed ahead of their dates |
| 184 catwalk ring | Quiet | Footsteps on grating |
| 185 hoist house | Support | A frame still on the hoist |
| 186 vent fans | Support | Fan noise covers steps |
| 187 substation | Support | Three breaker lamps; the one body |
| 188 cable gallery | Big | The cable mass to one side, a clear lane past it |
| 189 big hall | Big | The generator |
| 190 lamp room | Support | D4's cell under one live lamp |
| 191 locker room | Support | Hiding lanes; one suit, one empty hanger |
| 192 robotics hall | Big | The cages, D4's already open |
| 193 compressor | Quiet | The thump |
| 194 parts store | Support | D4's arm; the empty slot |
| 195 test bay | Support | D4's head; a camera on an empty square |
| 196 pump room | Quiet | Water |
| 197 meat hall | Big | The lair and its skins |
| 198 cold store | Quiet | One table, one empty hook |
| 199 crusher | Support | The jaws that hold the breaker part |
| 200, 201 tunnels | Quiet | Nothing |
| 202 chapter 3 passage | Quiet | A lamp that lights with the power |
| 203 vent trunk | Support | One grille |

## Done since (2026-12-09)
- One skin stealer travels the chapter on noise (FIXTURE skinbot.roam / rooms / travel / grace); it arrives out of sight and never doubles.
- The real skin stealer already backs off from a flashlight aimed at it. Moving world lamps are still not read.
- D4 is rebuilt from head, arm, leg and personality drive (CREATURE parts=); the generator will not start without him; starting it calls the skin stealer; he is wrecked (parts scattered, CREATURE wrecked=) unless he reaches the Chapter 3 passage inside about 50 seconds.
- 192 is now on the critical path, because D4 hangs there.

## Done since (2026-12-15)
- 185's hoist lamp hangs on a cord, swings, and the skin stealer keeps out of its light (LIGHT shun=2.2).
- 185's floor has a history: feet polished door to door, oil under the hook and the cans, drag marks to the exit, loose pages.

## Done since (2026-12-16)
- Story beats: clawed door in 182, Claire's flagged badge in 183, bent restraint in 192, ore seam and assay tag in 199 (tools/campaign/engineering_beats.py).
- 199: running the crusher is heard, and the roaming skin stealer comes to look.
- 201: the tunnel's shutter is down on the way in (go round by the meat hall) and lets go once the crusher gives up the part; 199 says so.
- 180: the real skin stealer crosses the far end of the spine as you reach the east doorway, stops, looks, and goes. It only happens before the lockdown and never while the roaming one is loose.
- 203: seen through the cage taking a suit down. It hears you, the lamps die, it goes up through the ceiling, the lamps come back and the suit is still there. It is skipped if the roaming one is busy in 189.
- All three are tools/campaign/engineering_scenes.py: ordinary ANIM, DOOR, LIGHT and SCRIPT records, so the Builder opens them.

## Done since (2026-12-16)
- **180, the first attack is the real skin stealer.** FIXTURE `skinbot.wake=<state>`: it is not on the map until the state is set, and when the state is cleared it leaves the first moment nobody can see it. The bay lamp dies, then it is there; the breakers send it away. The stand-in creature is gone.
- **84 and 83 have their Pointers** (R-46, R-47: `src/game/ai/enemy/Pointer.cpp`, creature kind 10). No eyes. It goes to light that moves (a swung torch, a muzzle flash, a LIGHT with `lure=1`), stops where the light stopped, and grabs what it touches. A still torch, the plant's lamps and a silent player mean nothing to it. `tools/campaign/analysis_scenes.py` writes both scenes.
  - 84: what Dunne describes on the tape happens behind the glass while he says it.
  - 83: R-47 stands over Hale and the disk. Her drafts make the desk lamp gutter, and that fetches it to her door. If a hall guard sees it there he opens fire, and it goes for him.
- **The unvoiced lines are recorded:** 71, 77 and 82 announcements, both radio talks in 83, Dunne's tape in 84. Okafor's first line in 104 was recorded already and is now connected. The tape's title and END are labels and stay silent. LAB 4's drafts are text.

## Not done
- Nobody has played Chapter 2 from 68 to 109 with Engineering in the middle.
