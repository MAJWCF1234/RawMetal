---
tags: [tech, world, surfaces]
aliases: [Surfaces, wear and growth]
---

# Surfaces, wear and growth

A wall has a finish, then a history, then something living on it. Each is a layer over the last, and none of them replaces the finish underneath.

![Growth on a wall, with moss in the concrete itself](images/surface-growth.jpg)

## The layers

```mermaid
flowchart BT
    A["Finish<br/>concrete, tile, steel, or your own MATERIAL"] --> B["Wear<br/>dust, polish, oil, decay"]
    B --> C["Weathering<br/>cracks, dirt, rust, damp"]
    C --> D["Wetness<br/>under drips, round pools, down walls"]
    D --> E["Plants<br/>real models, moving in the wind"]
```

Wear, weather and water are baked into small masks with the map's light probes. The shader reads them for each pixel, so a rusty wall answers a lamp as rust does. Nothing is laid on top as a sticker.

## Wear and weathering

| Kind | Look | Goes on |
| --- | --- | --- |
| 0 dust | Pale and dull | Floors |
| 1 polish | Where feet go every day | Floors |
| 2 oil | Dark and slick | Floors |
| 3 decay | Damp and moss | Floors and walls |
| 4 cracks, 5 dirt, 6 rust, 7 damp | What years do | Floors and walls |

![The Weathering brush's six looks on one wall](images/surface-weathering.jpg)

## Plants need somewhere to grow

Grass on whole concrete looks wrong, so the floor reacts. Where low plants stand in decay, the slab cracks, its pieces lift, and there is soil round the stems. A plant placed by hand with `rooted=1` breaks its slab the same way.

```mermaid
flowchart LR
    P["A stroke of the Growth brush"] --> R["Plants as FIXTURE records"]
    P --> W["Damp and moss as WEAR kind 3"]
    R --> C["Low plants in decay"]
    W --> C
    C --> S["The slab breaks round them"]
```

In the Builder all of this happens in front of you: plants sprout, dirt builds up, cracks run. The map keeps only how it ends.

## Holes in walls

A `BREACH` is a hole broken through a wall. The wall is really cut: people, creatures, rounds and light all go through. The broken edge, the bent bars and the rubble come from one seed, so everybody sees the same hole.

![A breach: the cut, its broken edge and the bars](images/surface-breach.jpg)

## It happens while you watch

In the Builder a stroke plays out: rust creeps, cracks run, plants come up. The map keeps only how it ends.

![The same wall half a second and a second and a half after the brush](images/surface-live.jpg)

![The Atrium: moss, creepers, a broken wall and what blew in](images/surface-atrium.jpg)

## Making it

`MATERIAL`, `WEAR`, `WET`, `BREACH`, `FIXTURE growth=`. In the Builder: the **Growth**, **Weathering** and **Breach** tools. Fields are in [Map format 2](../Systems/map-format.md).

## Tests

`growth`, `rooted`, `floor-wear`, `weathering`, `wetness`, `breach`, `live-paint`, `engine.made-material`. Builder: `--growth-test`, `--weather-test`.
