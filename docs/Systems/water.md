---
tags: [systems, rendering, water]
aliases: [Water]
---

# Water

With pictures: [Water](../Tech/water.md).

Standing water is the `WATER` record: a box with a bed and a surface. The same box floats the props (`Buoyancy.cpp`), slows the player and is drawn. Water 5 cm deep or less is a film and belongs to the floor's wetness (`Wetness.cpp`), not to any of this.

## What an artist sets
`WATER|map|x1|y1|x2|y2|bed|surface[|murk][|clarity=][|colour=][|waves=][|foam=][|tank=]`

| Field | Default | What it does |
|---|---|---|
| `murk` | 0 | 0 clean coolant to 1 ditch. Sets how far you see, how dull the colour is and how thick the scum. |
| `clarity=` | from murk | Metres you can see through it (.1 to 60). 0 murk is 9 m, 1 murk is 35 cm. |
| `colour=#RRGGBB` | teal, brown when murky | The colour that is left when the depth has taken the rest. |
| `waves=` | 1 | How much it moves by itself, and how strong the light on the bed is. 0 to 3. |
| `tank=` | no | `yes`: it stops at its bed. Under it is air, a room, or nothing at all, and it shows its underside through a glass floor. |
| `foam=` | 1 | Scum where it stands against something, froth where it is hit. 0 to 2. |

Old maps have none of the named ones and get the defaults.

## In it (`game/Climb.cpp`)

Up to 1.35 m it is waded; past that she swims, lying flat in the crawl's 0.58 m hull, so a flooded duct is a way through.
Left alone she floats, eyes 12 cm clear. Forward goes where she looks once she is under or looking down; jump is up, crouch
is down, sprint is faster and louder. Pressing at a side whose top is within 0.95 m of the surface climbs out; so does a
ladder. Guns stay down and do not fire (in VR the gun stays in the hand and does not fire).

`current=` and `heading=` move swimmers all the way, waders by how deep they stand, and floating props through the same drag
that slows them in still water. Dead bodies and creatures ignore it, and creatures still walk along the bottom.

One breath is 45 s (30 at a sprint) and comes back in 2.5. Then 9 health every 0.9 s. The same breath is spent in a ZONE with
`air=none`, or `airwhen=STATE` until the state is set. Each player's game draws their own meter; the host counts everybody's
and is the one who hurts them (`Game::updateAir`).

## How it is drawn
1. The room is drawn first. When water (or a soft particle) is in the frame, the picture and its depth are copied (`GpuRenderer`, `splitScene`: the copy soft particles already had). No water in the frame, no copy.
2. `scene.frag` draws the surface over it. It reads the copy where the ripples bend it to, dims it by how much water the look goes through, adds what the water scatters, and fades out over the last 3.5 cm against whatever it touches. It leaves the lean of its surface in the material target (red 1 to 7 means water; no roughness comes out that low).
   `scene.frag` is built three times (`WaterPart`): a room with no pool in sight, one with, and the water itself. A pool counts as in sight when its box, .8 m wider and 1.6 m higher, is in the picture; without one the room is drawn by the first build and pays nothing for water.
3. `post.frag` puts the mirror on: Fresnel by the leaning normal, the screen march, then the room probe, then the sky.

`SoftwareRenderer::sendWater` sends up to 16 basins within 80 m, nearest first, in the lamp header (`lampGrid.water`). Past the sixteenth, water is drawn with stock values.

**Caustics** are one net per pixel on the static world under a surface and up to 1.6 m above it on the walls. It is a drawing, not a simulation, except that the real waves focus it too (`waveFocus`). The bed of a pool is no longer glossy.

**Underwater** (`post.frag`): fog by the metre up to the surface, in the water's own colour; the surface from below is a window straight up and a mirror past 49 degrees. The picture sways a little (`composite.frag`, and for screenshots `SoftwareRenderer::render`).

## Dry rooms

A `ZONE` with `dry=yes` is a room with air in it inside a `WATER`: it needs its bottom (the floor) and its top. `flood=STATE`
lets the sea in while that state is set and pumps it out when it is not, over `floodtime=` seconds; `full=STATE` holds how
full it is, 0 to 100, for doors and events. Everything asks `World::waterSurface(x,y,z)` with a height, never without one.

- **Under an open floor** the air holds the water 15 cm below it: a hole is a moon pool. Under a dry room, a flooded one fills
  to that room's floor and stops, so a shaft can lift a player to the next storey.
- **Windows** are ordinary glass. `post.frag` marches each ray minus the dry rooms and fogs only the wet part of it.
- **An airlock** is one room with `flood=` and `full=` on two states, and two `DOOR ... follow` on the second, at 0 and at 100.
- **A window that matters** is a `BREAKABLE` whose brokenState is the room's `flood=`.
- 24 dry rooms are drawn at once. One room over a map's edge is two zones on the same state.
- **The sea's light** comes in through whatever looks out on it (`renderer/SeaWindows.h`, `scene.frag` `seaLight`): every pane with
  water behind it throws a moving patch down across the floor, a fainter one up onto the ceiling and a wash of the water's own colour;
  a moon pool, or the water in a room that is filling, does the ceiling. Panes in one frame are one window, 24 windows are lit at
  once, nearest first, and they are found again only when a pane breaks or a room fills. Deeper water lets less through, and it is the
  day's light if there is a day. `ripples=` on the `ZONE` is how much of it there is (1; 0 none, up to 3). It falls on the static world,
  not on props or people, and furniture does not stop it.
- Water does not run through open doors: shut them on the same state.
- `Game::updateDry` runs the levels; a guest runs its own from the same states.

The demo is `custom maps/Fathom House.rmc` (`tools/campaign/make_fathom_house.py`); lab tubes `fathom-house`, `fathom-look`.

## Waves
`game/WaterField.h`: a patch of heights 16 m across in 5 cm cells, 60 steps a second. One patch, kept near the player. It is asleep unless something is in the water.

- `Game::updateWaves` (`WaterFx.cpp`) feeds it: splashes `strike` it, and waders, creatures, people and moving props `shoulder` through it.
- Walls and anything standing in the water reflect it. The patch's own edge swallows it.
- `Game::waterLevel` is the surface with the wave on it. Whatever floats should ask this and not `World::waterSurface`. Waves under 4 mm do not count, so a calm crate is a calm crate.
- It is the same every time for the same play. It is not saved.

Tuning (`core/Tune.h`): `water.wave_speed`, `water.wave_damp`, `water.shoulder`, `water.froth_life`, `water.ride`.

## Where it is not
- **The headset and the software renderer** keep the old painted surface. They show the waves by cutting the surface fine where they run (`WaterRipples.cpp`), and underwater they keep the old tint and haze.
- Glass, decals and shadow films under water are missing from the see-through picture: they are drawn after the copy is taken.
- Caustics fall on the static world only, not on props or people. The sun's come through the surface but do not bounce onto walls.
- `RM_NO_SOFT_DEPTH=1` turns the copy off, and the surface goes back to paint: the A/B switch.

## Checking it
`python tools/dev/lab.py run --feature=NAME`: `water-look` (stills of the basins; clear shows its bed, foul does not), `water-waves` (the patch by itself and in the game), `water-wake` (a wader, a round and a fall, filmed), `water-record` (the fields), and the older `water-props`, `water-splashes`, `water-ripples`, `water-maps` (every map; about 17 minutes in one piece, or set `RM_PART=0/4` to `3/4` and run the four side by side).

## Boxes that meet

Two WATER boxes at the same surface height that touch are one body of water: the surface, the bed and the current run through the join (`World::shoreOf`). The bed only rises to the bank where there is a bank. Give each reach of a river its own `heading=` and what floats goes round the bends. The Waterworks in both Starter Maps is four such boxes in a ring (`tools/campaign/waterworks.py`).
