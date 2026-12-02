# Chapter 2 Engineering: approved plan v3 (recovered from the user, 2026-12-01)

Source: the user's own words, pasted 2026-12-01. This is the approved plan: **3 floors, about 20 areas, 11 fear beats.**
The earlier copy of this plan was lost with an unsaved chat; this file is now the record.

**Upper floor:** control room, foreman office (note and keycard), catwalk ring, hoist house, vent fan house, wall vent,
power substation (3 breakers to throw while you're hunted, then a one-way drop to the parts store), cable gallery and crawl vents.

**Ground floor:** big area (the sealed Ch3 door), lamp room (voice), locker room (peeled worker), and the robotics hall at
the centre. The robotics hall is two storeys tall. Its caged robots open row by row, it has 3 flanking loops, and it
changes on each of your 3 visits. Also on this floor: compressor room, parts store, test bay, and a vent track where the
skinbot follows you from below.

**Basement (flooded):** pump room, the meat hall where the skinbot lives, cold store, scrap crusher and sump (holds the
part for breaker 3), and service tunnels.

The Director runs a fight, then a quiet stretch with fake scares, then another fight. Maps 180 and 181 are built for it
(use the `maps engineering` command).

## From the earlier notes (docs/Content/chapter2-engineering-notes-20261124.md)
- The doors behind the player lock until Engineering is complete; the escape is a crawl through a vent, crouched.
- Robots act as zombies: they stand in cages, come alive and hunt. The boss is the skin stealer (skinbot): a robot wearing a
  stolen worker's skin, crawling on all fours. Leave meat and parts lying around.
- Power: the breakers restore power, which opens the Chapter 3 door the Investigator sealed.

---
# DRAFT build plan (Claude, 2026-12-01): for the user to correct. Nothing below is approved.

## Where it is built
- Chapter 2's levels are built-in chunks written in C++ (src/world/CampaignChapter*.cpp, tables in WorldDefinition.h).
  Chapter 2 is sealed (`Chapter2Released=false` in CampaignExport.h): only dev builds see it.
- `WorldChunkCapacity` is **182** and Engineering already holds chunks **180** (Service Spine: pump bay, Engineering Director)
  and **181** (Feed Isolation: switchgear, generator, transformer). Twenty areas do not fit.
- **Recommendation:** raise the capacity to 204 (WorldDefinition.h; `CampaignChunkCount` follows; 49 uses, mostly array sizes and
  save checks) and add the new areas as chunks **182-203**. The same pipeline, Director, saves and exporter apply.
  Needs: an old-save load test, the 180-map placement check, the exe size check (now 99.6 of 125.8 MB).

## The areas as chunks (proposed; floors by height, not by separate maps)
| Floor | Area | Chunk | Job |
|---|---|---|---|
| Upper | Control room | 182 | start of the lock-in; terminal, window over the hall |
| Upper | Foreman office | 183 | note and keycard |
| Upper | Catwalk ring | 184 | looks down on the robotics hall; first sight of the skinbot |
| Upper | Hoist house | 185 | one-way lift/drop down; noisy machinery |
| Upper | Vent fan house | 186 | fan sounds mask the skinbot; start of the crawl route |
| Upper | Power substation | 187 | 3 breakers to throw while hunted; one-way drop to the parts store |
| Upper | Cable gallery | 188 | long crawl-ish corridor; ties to the crawl vents |
| Upper | Wall vent, crawl vents | kits | not chunks: Builder vent kits inside 186/188 |
| Ground | Big area (sealed Ch3 door) | 189 | the goal; the door opens when power is restored |
| Ground | Lamp room (voice) | 190 | the voice scene |
| Ground | Locker room (peeled worker) | 191 | meat and the peeled worker; the skinbot's trophy |
| Ground | **Robotics hall (2 storeys)** | 192 | caged robots open row by row; 3 flanking loops; changes on each of 3 visits |
| Ground | Compressor room | 193 | loud room: hearing and hiding |
| Ground | Parts store | 194 | drop landing; the generator part |
| Ground | Test bay | 195 | dead-end fight space; bait for the Director |
| Ground | Vent track | kits | the skinbot follows from below: audio and a vent grille |
| Basement | Pump room | 196 | flooded; wet footsteps; reuses 180's pumps |
| Basement | Meat hall (skinbot lair) | 197 | where it lives; the skin racks |
| Basement | Cold store | 198 | quiet: fake scare space |
| Basement | Scrap crusher and sump | 199 | the part for breaker 3 |
| Basement | Service tunnels | 200-201 | links, dark, vent ends |
Chunks 180 and 181 stay as the entry spine (Deep Access Control -> pump bay) and the isolation room; to be placed where the plan says
(proposal: 180 becomes the ground-floor entry/service spine, 181 the compressor/feed room: **to confirm**).

## Fear beats: MY READING, not the approved list (the list of 11 was not recovered)
1. The doors lock behind you (silence, then the bolt).
2. First sight of the skinbot far below from the catwalk ring; it does not look up.
3. The foreman's note and the keycard: the story, and the knowledge that it is coming.
4. The lamp room voice.
5. The peeled worker in the locker room.
6. The robotics hall, visit 1: the cages open row by row; you run the loop.
7. A fake scare in the quiet after (Director "quiet" block: noise, light, nothing).
8. The skinbot stares, then strikes (new stab animation), then you get away through a vent.
9. The substation: throwing the 3 breakers while hunted; the one-way drop.
10. The flooded basement: the meat hall and the part in the sump; the skinbot's lair.
11. The crawl out through the vent, crouched, with it under the floor following you; then the Ch3 door.

## What exists and what is new
Exists: vent and crawl kits, the Director with fight/quiet/fight rules (chunk 180, `engineering-director` lab tube), the skinbot
(stalk, stare, stab, `summon skinbot`), power and door states, locks that open by state, `maps engineering` console jump.
New: the 20 chunks; caged mining robots as a creature kind (zombie, cage doors open by state); a repairable breaker/generator
mechanic; one-way drops; a flooded-floor look; vents that can be opened from both ends; a skinbot that can travel between maps
(it is one per map today, so it needs the multi-map work the console summon also lacks).

## Build order (each step ends with photos and a passing check)
1. Raise the capacity; add empty chunks 182-203 with names, links and doors; old-save and placement checks.
2. Walkable greybox of all areas with the lock-in, power states and the escape vent route (proof: a walk-through video).
3. Dress the areas (purchased packs, meat, parts), lights and sound.
4. Caged robots (import the XRK packs, register the creature, cage doors).
5. Skinbot across maps, the Director rules for all areas, the 11 beats.
6. Playtest pass and the Ch3 door.
