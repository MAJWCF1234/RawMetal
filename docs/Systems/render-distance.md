# Render distance and big open maps

With pictures: [Land](../Tech/land.md).

How far an outdoor map is drawn, what limits it, what it costs, and how to build a big map that holds
its frame rate. Code: `Game::viewDistance` (Settings.cpp), `SoftwareRenderer::render` (chunk set),
`drawScene` in `Scene3D.cpp` (far LOD, fixture cells), `GpuRenderer` (cache culling, view fade),
`post.frag` (the fade). Proof: the `open-space` lab tube (`src/lab/tubes/OpenSpace.cpp`, fixtures
`lab/fixtures/open-*.lab`, the generated world in `src/lab/StressZone.cpp`).

## What limited the view (before)

- A custom campaign draws every chunk whose nearest point is within **48 m** of the eye; nothing
  beyond, except the Painterly Horizon strip past the outer edge of the whole map.
- The CPU far plane was **70 m** outdoors (160 m indoors). The GPU has no far clip (infinite
  reverse depth), so the 48 m chunk ring was the real limit.
- Every drawn chunk was drawn whole: its full static cache, every tree mesh, wherever the camera looked.
- Shadows: three sun cascades out to 70 m; every cache with shadow runs is offered to them.
- Custom campaigns keep every chunk resident; resting props in every chunk were simulated every frame.

## The knobs

- **VIDEO > VIEW DISTANCE**: NEAR (x0.7), NORMAL (x1, default), FAR (x2), VERY FAR (x3.5). Saved in the
  settings file (appended field; older files load with NORMAL).
- **The map's own distance**: `TerrainShape::viewDistance` (0 = engine default). The default is 70 m, and
  a sky's row in `SkyboxCatalog.h` may name another (`zone_overcast` 110 m). A map sets its own with the
  MAP `view` field (20 to 1500 m).
- `Game::setViewDistance(m)` fixes a distance (the lab's `view` key, captures).
- Final distance = map distance x choice, clamped 20-400 m. It sets the CPU far plane outdoors, the chunk
  ring (`max(48, V - 22)` m to the chunk's nearest point) and the fade.

At NORMAL on a 70 m map nothing changes: same far plane, same 48 m ring, no fade.

## The LOD scheme

- **Full detail** (`Game::fullDetailRange()`, 48 m): chunks as before.
- **Far chunks** (beyond 48 m, back to near inside 44 m so the line does not thrash): one cache per chunk
  (slot `FarChunkCaches`): the terrain mesh, the horizon strip, structures; a tree is its Painterly
  Horizon impostor alone; anything 6 m or wider keeps its real mesh (buildings); rocks, walls and wrecks
  become a textured box; props under 1.2 m are left out; no lamps, doors, signs, props, probes or
  per-frame extras. Far caches cast no sun shadow (the cascades end at 70 m anyway). Switching drops
  the other LOD's caches so memory does not grow while walking.
- **Fixture cells**: a near terrain chunk with 16+ fixtures bakes them in nine 8 m caches
  (`FixtureCellCaches`) instead of inside its main cache. Each cell is quicker to bake and is culled on
  its own. Cells further than 20 m from the eye bake only while the frame's budget (8 ms,
  `setBuildBudget`) lasts; a fresh scene bakes everything for its first 12 frames.
- **Cache culling**: every static cache is skipped when its bounding sphere is outside the view frustum
  (not in VR: the second eye replays the first eye's batches, so VR keeps drawing everything).
- **The fade** (`post.frag`, `LampHeader::viewFade`): beyond 70 m of view distance, surfaces melt into
  the horizon colour (the procedural sky at the horizon, or the haze colour) from 0.62 V to 0.97 V, so the
  edge of the draw is haze, never a cut.
- **Far props asleep**: a resident chunk more than 80 m away whose props all sleep (no breakables) is not
  simulated (`Clutter.cpp`).

## Software renderer

It uses the same chunk ring and far-chunk LOD, but has no impostors: far trees become boxes. It costs
370-1500 ms a frame in these forests at 960x540 even at 70 m, so it is a fallback. Keep it on NORMAL or NEAR.

## Numbers (RTX 5060 Ti, 960x540, Vulkan, lab)

`play` is the lab's serial frame (update + render, the GPU waited on every frame, readback excluded);
the game overlaps the CPU with the GPU, so its frame is closer to `max(CPU, GPU)`.

| scene | view | chunks drawn | cached tris | draws | shadow draws | GPU shadows + scene | update | play |
|---|---|---|---|---|---|---|---|---|
| stress 13x13, before | (48 m ring) | 21 | 4.45 M | 570 | 31,000 | 6.3 + 5.3 ms | 8.0 ms | 28.6 ms |
| stress 13x13, after | 70 m | 21 | 2.09 M | 279 | 31,048 | 6.5 + 3.8 ms | 0.8 ms | 20.6 ms |
| stress 13x13, after | 140 m | 97 | 2.51 M | 567 | 31,048 | 6.6 + 4.4 ms | 1.0 ms | 22.7 ms |
| stress 13x13, after | 250 m | 169 | 2.92 M | 929 | 31,048 | 6.4 + 4.8 ms | 1.0 ms | 23.5 ms |
| stress 8x8, before | (48 m ring) | 21 | 4.37 M | 568 | 29,980 | 6.1 + 6.2 ms | 2.9 ms | 23.9 ms |
| stress 8x8, after | 250 m | 64 | 2.28 M | 478 | 30,025 | 6.1 + 5.5 ms | 0.5 ms | 21.1 ms |
| Ashfall zone, before | (48 m ring) | 18 | 1.05 M | 1185 | 13,519 | 1.1 + 1.9 ms | 5.3 ms | 21.2 ms |
| Ashfall zone, after | 250 m | 20 | 0.57 M | 785 | 14,066 | 1.1 + 1.6 ms | 4.1 ms | 19.4 ms |

The "before" update times include props that had not yet fallen asleep (the tube now lets the world
settle for 4 s first), so read the update column with care. The 13x13 stress world (169 chunks, about
200 fixtures a chunk, 312 m a side; the engine holds 180 chunks) draws to 250 m with the GPU at about
12-13 ms a frame and the CPU at about 10 ms: inside 16.6 ms when overlapped, 23.5 ms serial in the lab.
What limits it now: the sun cascades (31,000 shadow draws, 6.5 ms GPU), which do not grow with distance.

Walking across chunk borders is below, under "Walking hitches".

## How to build a big map

- Use stitched terrain chunks, any outdoor sky, and a `HORIZON` record so the edge of the world is land, not void.
- Underground or between worlds, give the HORIZON a `set=` and a roof, towers or other ground, and name it in MAP `horizon=`
  (map-format.md, "Past the edge").
- Trees from the library that have impostors (pines, oaks, aspens, leafy) cost almost nothing far away.
- Big buildings (6 m+) keep their mesh at every distance: few of them per chunk.
- Keep props that move (CLUTTER) few; they cost only near the player once they rest.

## Edges (Game::edgeReach, Game::viewFade)

Each frame five rays across the view (custom campaigns) walk the maps' 24 m squares from the eye. A ray that
leaves the last map through a closed side (a wall) reaches on; through an open side it stops there, plus a
`HORIZON` strip's depth if that map has one. When the nearest such edge is nearer than the view distance,
the fade ends at it (at least 12 m out), eased over about a second as the player turns or crosses maps, and
pixels with nothing drawn take the haze colour instead of the clear colour (`viewFade.z`, `post.frag`). A
neighbour map that is resident counts as ground, so a set of maps reads as one.

None of that under a sky you can see: a daylight or picture sky has something past the edge already, and the haze used
to close in 12 m from an open side with the whole sky behind it. `MAP edgefade=0` turns it off elsewhere too.

A picture sky is a ball 1800 m out (`m_skyBall`), so nothing on a map is behind it. It is not fogged by its distance:
`post.frag` gives it the haze it had at 80 m, which is what every map was lit against.

## Underground megastructures

- **MAP view** (field 28, 20-1500 m; `ChunkDefinition::viewDistance`): how far a map is seen. It replaces the
  engine's 70 m; the VIEW DISTANCE choice still multiplies it, capped at 1500 m. Indoors it also lifts the
  CPU far plane past 160 m and turns the fade on.
- **The darkness tone** is the map's own haze (MAP hazeR/G/B/density): distance melts into it, and so does
  the void. No sky is needed.
- **Far lamps glow**: a far chunk bakes each lamp as a self-lit fitting in its colour (warm under 4000 K,
  cold above), lighting nothing. In `post.frag` bright pixels (luminance 1.2-4 in HDR) keep their colour
  through the fade, so a lit district reads across a gulf.
- **Depth**: the GPU uses reverse infinite depth, so there is no far-plane precision limit, and 4.8 km from the origin
  looks and plays the same (below).
- **Stress map**: `custom maps/Brutalist City.rmc` (`tools/campaign/make_brutalist_city.py`). It is 12 x 12
  maps (288 m a side) of concrete towers up to 160 m, with sky bridges, scrap and 569 lamps. A gulf 96 m wide
  runs down the middle, and one bridge crosses it 60 m up. MAP view is 600 m, and the east edge is open on
  nothing. Lab fixtures: `open-city` (from the bridge), `open-city-edge` (the east edge).
  - From the bridge, all 144 maps are drawn. 7.5 ms and 0.9 M cached triangles (2026-12-24, RTX 3060 Ti); an older
    reading here said 19.7 ms and 17.7 M.
  - Towers stand dark against the blue-grey haze, with sodium and white lamps lit across the gulf.

## Walking hitches

Time a walk with the game itself, not the lab. The lab draws the floor plan whole every frame and has no reserved
geometry memory, so it reports stalls the game does not have. `RM_KEEP_WORLD=FILE` on the `open-space` tube writes the
generated forest out as a map; then `--perf-profile=LIST --zone-pack=FILE --perf-window=1920x1080` walks it, and
`RM_TRACE_CHUNKS=1` writes `chunk-time.csv`, which names the slow phase.

The generated 8 x 8 forest (about 200 trees, rocks and wrecks a map), 1920x1080, RTX 3060 Ti, a run across two borders. Before is two walks,
after is four, on a quiet machine (nothing building):

| | median | 99 in 100 under | worst | frames over 33 ms, of 620 |
|---|---|---|---|---|
| before | 24.1 ms | 38 to 45 ms | 96 to 99 ms | 19 to 22 |
| after | 23.8 ms | 34 to 35 ms | 46 to 65 ms | 7 to 11 |

Of the slow frames left, most are 25 to 37 ms of `render_setup` as a border is crossed; which part of it has not been
pinned down. One traced walk also spent 98 MB outside the memory reserved for scenery (frame-pacing.md), so a
map as heavy as this one is past what an 8 GB card has set aside.

What it took (2026-12-24):

- **Land is not asked which way is up.** Every corner of every triangle asked the physics which side of it was outside,
  about ten thousand times for one far map. Terrain and the land past the edge come out of a height field and know.
  The pictures are the same to the last pixel (`open-stress-8-v250`, `open-stress-13-v70`, `open-ashfall-v250`).
- **A far map arriving is sliced** (2 ms a frame, finished on a worker), like one that changes detail. It is behind the haze.
- **Fixture cells are sliced** (4 ms a frame at most) while the player is over 20 m away and the far map stands in for them.
  A cell of forest was 13 to 20 ms in one piece.
- **Light and floor marks go to the card inside the frame** (`sendProbeCopies`). Each map's probes and floor masks were
  submitted on their own and waited for, six times over, behind everything else the card was doing: 15 to 23 ms whenever
  any map, big or small, was first drawn or its floor changed.
- A cell within 20 m, the player's own map, and anything edited in the Builder are still baked at once.

## Checked, and nothing to do

- **Terrain LOD**: far maps already merge flat ground of one kind into large faces (`DistantGround.h`).
- **Instancing**: repeated modules along a wall or a floor already share one range of vertices (`sortStaticCache`).
- **Occlusion**: big opaque walls and slabs already hide what is behind them (`addOpaqueWall`, the `culling` tube).
  The Brutalist City, which has nothing underground to hide behind, draws all 144 maps in 7.5 ms on an RTX 3060 Ti.
- **Far from the origin** (`far-origin` tube): three joined rooms played and drawn at the origin, 2.4 km and 4.8 km out. The
  player and the crates end up in the same place to a tenth of a millimetre, and the pictures are as sharp. Only the
  stains differ: floor wear is noise laid over the world.

## What limits it now

The sun's shadows in a dense forest: about 30,000 shadow draws, 6 to 7 ms of the card, whatever the view distance. That is
the cost of the trees within 70 m, not of the open world.
