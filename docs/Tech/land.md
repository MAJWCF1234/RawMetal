---
tags: [tech, world, land]
aliases: [Land and shapes]
---

# Land and shapes

The ground is one surface under every map, and buildings are cut into it. Slopes are smooth to the centimetre; a wall is as straight as you drew it.

![The water garden from above: slopes, a pool, a cut stair](images/land-over.jpg)

## How the ground is made

```mermaid
flowchart TD
    A["TERRAIN<br/>rolling hills from one seed"] --> B["TERRAIN_FLAT<br/>roads and building sites"]
    B --> C["TERRAIN_SCULPT<br/>the brush"]
    C --> D["CAVE<br/>dug, filled, moved, smoothed"]
    D --> E["TERRAIN_CUT<br/>straight-sided holes"]
    E --> F["What you see, walk on and shoot"]
```

Each step changes the same field, and every map samples that one field in world metres. So two maps meet without a seam. The Builder uses the same header (`TerrainField.h`), so its ground is the engine's ground.

| `fine=0` | `fine=1` |
| --- | --- |
| Heights are whole metres, joined by slopes | Heights are kept as they come out |
| Old maps stay as they were | A slope steeper than about 4 in 1 turns back into steps |

## Cellars and pits

A `TERRAIN_CUT` is a box out of the land: 1 to 96 m a side, up to 256 of them. Whatever stands over it stands on its floor. Every question about the ground asks the cuts first.

![Down the cut stair, and the cellar under its glass roof](images/land-stair.jpg)

## Caves

A cave is a change to the ground's field, not a model in a hole. Its walls, roof and floor come from the same samples as the hill outside, and so does the mouth where it comes out. Under a carved roof the sky's light goes, and lamps and torches stay.

![Inside a dug cave](images/land-cave.jpg)

## Building parts

![A pool with straight walls on a slope](images/land-garden.jpg)

`PRIM` lays ready-made parts: wedges, cones, spiral stairs, culverts, catwalks, ladders. Newer ones are the upside-down ramp, the slab at any angle, the tapered round tower and the corner piece. All of them collide as they look. Faces buried inside a neighbour are not drawn, so overlapping parts read as one building.

![A shelter on upside-down brackets](images/land-shelter.jpg)

## Past the edge

`HORIZON` draws what can be seen past a map and never reached: woods, towers, a cavern. Nothing out there can be touched. Under a daylight sky the last map has no haze at its edge.

![Looking out past the last map](images/land-far.jpg)

## Tests

`caves`, `floors`, `culling`, `far-origin`, `open-space`, `walk-shapes`, `engine.primitives`, `engine.walk-in`. Builder: `--outdoor-test`, `--shape-test`, `--cave-test`.

## Read next

[Render distance](../Systems/render-distance.md) · [Water and rooms under it](water.md)
