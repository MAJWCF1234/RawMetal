---
tags: [design, narrative, campaign]
date: 2026-12-16
---

# The City of Angels (chunks 161-178)

The user's direction, 2026-12-16. It replaces The Deep: the pit arenas, the Maw, the Old City and the Deep Gate are gone.
Everything here is still sealed and unbuilt. The rooms exist, connect and load; they are empty.

## Canon (the user's words, put in order)
1. At the **cliff edge of the Scrap City** there is a **bridge**. Claire crosses it.
2. It lands on a huge underground megastructure: the **City of Angels**.
3. The beings in it are **at war**. Each has its own **territory**.
4. **Much of the city is abandoned and infested**, except the angels' territories.
5. In a territory there are **creature corpses**, and **members of that angel's caste** dominate it.
6. Claire **fights her way through**. In the **center is the gate**, the one the angels arrived through.
7. Then the **other side: the angels' home dimension**.
8. There **LAB 4 loses her humanity, Claire fights her, and lays her to rest**.

The old ending (LAB 4 goes through alone and sends Claire up) is dead. Do not write to it.

## The route
```
                 161 CLIFF EDGE
                 162 THE BRIDGE / SCRAP SIDE
                 163 THE BRIDGE / CITY SIDE
                 164 THE WALL
 167 OUTCAST --- 165 DEAD QUARTER --- 166 THE NEST
 169 STRING  --- 168 THE FRONT ------ 171 OSSUARY ------- 172 DEATH HALL
 170 STAGE       175 DARK HEART ----- 174 CELESTIAL ----- 173 PALE
     (angel)         (the gate)           COURT               TERRACES
                 176 THE OTHER SIDE / ARRIVAL
                 177 THE OTHER SIDE / LAST SHIFT
                 178 THE OTHER SIDE / HER REST
```
- **The Front is the hub.** The gate shows through its shut south door, so the player sees the goal long before reaching it.
  That door (`city_heart_open`) opens from the far side at the end and turns the whole route into a loop.
- **West is the Marionette Angel.** A dead end: go in, kill it, come back to the Front. What that opens is the way east.
- **East is the long way round:** Death, then Celestial, then the middle from its east side.
- **The gate is a real opening, not a loading trick.** 176 sits right behind 175, so the other side can be seen through it
  and walked into. No teleport is needed.

## The castes (a PROPOSAL, read off the models already bought)
| Territory | Angel | Caste | Looks like | The dead lying in it |
|---|---|---|---|---|
| String Streets, Stage | `marionette angel - pixel`, 2.5 m, a broken halo of spars | `marionette cursed` (its file calls it an underling), `seamstress`, `knitter` | Lines from the ceiling to everything; workshop light; things half sewn | Pale soldiers, opened and being restrung |
| Ossuary, Death Hall | `Creatures/Angel death`, 3.2 m, plaster and bone, hands that are not attached | None. It has no use for company | Bone, plaster, silence | Every kind, sorted |
| Pale Terraces, Court | `celestial angel - pixel` | `minion solid`, `blade soldier`, `floating organic artifact`: the same horned head and the same pale, red-split flesh | Clean and lit. The only place in the city that is kept | Puppets with their strings cut |
| Dark Heart | `sovern angel - pixel`, six arms | None shown | The gate, and nothing else standing near it | Angels |
| Outcast shop | `Angel-Outcast-PSX`, on his rig with 12 clips | Himself | A table, candles, masks | None. Nobody dies here |

**The infested part** belongs to nobody: `broodmother queen`, `xenobug`, its `larva` and `soldier`, `siltbug`, `ichor mite`,
`cursed wasp queen`. They stop at a territory's edge, and their corpses show where that edge is.

**Which files (MJ, 2026-12-24):** angels, their castes and every new creature come from the `- pixel` folders in `O:/retro official`.
They are already processed and small, so nothing gets made again from the heavy originals. Take the model, not the walking
export beside it (up to 43 MB). Angel death and the Outcast have no `- pixel` folder; theirs
are in `Creatures`, along with more that nobody has given a place yet.

**The Marionette Angel's fight (MJ, 2026-12-24):** a puppeteer's fight. What it fights with is **mannequins and twisted puppets** on
strings, and you can end up on one yourself. Models that fit: `crawling mannequin - pixel`, `low-poly-mannequin`,
`marionette cursed - pixel`, `Creatures/doll_angel`. Not designed further yet.

## The celestial form
The user, 2026-12-16: **the celestial forms are what the angels actually are.** Open question from the user: should more of
them be made?

Proposed answer (Claude, not confirmed): yes, three, and not before Chapter 2 is finished.
- In the city, Marionette, Death and Sovereign wear bodies they made or took. The Celestial Angel is the one that never
  bothered. That is why its territory is the clean one.
- Each of the other three gets one true form, shown late: when its body breaks, or on the other side where nobody needs one.
- They should read as one species: the crescent head, no face, pale flesh split along a red seam, too tall, the tail.
  The minion and the blade soldier already share it. Change the silhouette, keep those five.
- The Outcast's true form is never shown. He would find the question rude.

## How an angel is fought (a PROPOSAL)
Canon says angels **foresee the attacks that might come at them**. So a straight shot is the one thing that never works.
- It is already moving when the trigger is pulled. It sees what Claire means to do.
- What lands is what nobody meant: a falling load, another caste's blade, a trap sprung by its own soldier.
- The Outcast sells ways to make more of those. He knows how each fight goes and finds it funny that he cannot say.
- Each angel sees differently, so each fight is its own lesson. The Sovereign is the exam.

## The end
- **176 Arrival.** Her lamps, two by two, and LAB 4 at the end of them in her earlier form (fixture 638). The conversation
  that was in the old Dark Heart map moved here whole.
- **177 Last Shift.** She loses herself. The boss form is fixture 637, rooted to the floor, both hands on the keys.
- **178 Her Rest.** No enemies, no music until it is over. Claire carries her and the player does the burying.
  It should take as long as it takes.

## What it needs
| Need | State |
|---|---|
| The size: a city past the edge of the map | Exists: `HORIZON` draws up to 1500 m out. `tiny-megastructures-pack` has three pieces (92, 149 and 41 m) |
| Building pieces for streets | Exists: the brutalist kit and nine imported `cave_oldcity_*` pieces (arch, dais, gateway, pillars, walls); the gateway at 4-5 times its size is a 12-15 m gate |
| A drop under the bridge | Missing. The floor is 8 m down (heights stop at -30), so falling needs a kill volume or a fade |
| Five angels and their castes as creatures | Models exist. Most have no clips or only a walk |
| Factions that fight each other without Claire | Check what creature kinds can do to each other today before promising a war |
| An angel that dodges what it foresees | New. An engine rule with Builder fields, not five scripts |
| LAB 4's boss fight | New |

## Open, for the user
- Is the **Sovereign Angel** the one who holds the gate?
- Are these the right castes?
- The **Limitator** and the Cleanup Force's last assault lost their map (the old 177). The bridge would suit them.
- The **giant of the pit** lost its arena. `Creatures/scrapcityminiboss` could close the Scrap City instead.
- Her name.
