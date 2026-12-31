---
tags: [tech, rendering]
aliases: [The renderer]
---

# The renderer

Retro models and small pictures, lit the modern way. Vulkan draws the game; a software renderer draws the same triangles on a machine without it, and gives the tests a second opinion.

![Belts in the Works, lit by lamps with real shadows](images/machines-belts.jpg)

## A frame on the graphics card

```mermaid
flowchart TB
    A["Lamp shadows<br/>6 faces a lamp"] --> C
    B["Sun shadows<br/>3 rings"] --> C
    C["Scene<br/>light in linear colour,<br/>depth in alpha"] --> D["Occlusion<br/>dark in the corners"]
    D --> E["Light in the air<br/>shafts and haze"]
    E --> F["Exposure<br/>the eye adapts"]
    F --> G["Compose<br/>bloom, grade, dark vision"]
    G --> H["TAA<br/>steady edges, upscaling"]
    H --> I["Screen, or a file for a test"]
```

Tests, photo mode and the window all read the same last picture. What a test checks is what a player sees. The passes are described one by one in [the post pass](../Systems/render-post-pass.md).

![One frame, and three things the card knows about it](images/renderer-passes.jpg)

## Baking a map

A map's still geometry is built once and kept on the card. The renderer has to know when that copy has gone stale, so each map has a key.

```mermaid
flowchart TD
    A["A map is about to be drawn"] --> B{"Has its key changed?"}
    B -- no --> C["Draw the kept copy"]
    B -- yes --> D{"Is it the map you stand in?"}
    D -- yes --> E["Build it now"]
    D -- no --> F["Build a slice, 4 ms a frame,<br/>and draw the old copy meanwhile"]
    E --> C
    F --> C
```

The key is made of every fixture, wall, sign and finish that the bake draws, the lamps, the map's edit count and the game's own number (`Game::renderSerial`). A new game takes a new number, so two maps built at the same address in memory are never confused.

One exception is on purpose. When the Builder's F6 run stops, a copy set aside is put back in the original's place. It is the same scene, so it keeps the same number (`keepRenderSerial`), and `SoftwareRenderer::rewindScene` clears away only what the run left lying about. Before that, stopping rebuilt the whole neighbourhood and the next F6 waited five seconds for it.

## What keeps it quick

| Trick | What it does | Where |
| --- | --- | --- |
| Buried faces | Faces inside another solid are never drawn; two flush faces are drawn once | `ShapeCulling.h` |
| Fixture cells | A busy outdoor map bakes its props in nine 8 m squares, each skipped when out of sight | `Scene3D.cpp` |
| Far maps | Past 48 m a map is its land, its big buildings and flat stand-ins for trees | [render-distance](../Systems/render-distance.md) |
| Reserved memory | Geometry lives in blocks taken at the start, so play never waits for the driver | [frame-pacing](../Systems/frame-pacing.md) |
| Side threads | The next map, bounced light and old caches are handled off the main thread | `FrameWorker.h` |

## Textures

Pictures are small and stay square up close: the shader snaps to the middle of each texel and blends only across a one-pixel seam. Near the eye a fine grain fades in, so a big wall does not turn into flat blocks. Materials carry roughness and metal, and answer lamps the way real ones do.

## Tests

`engine.scene-reuse`, `culling`, `instancing`, `far-origin`, `open-space`, `materials`, `look`. See [testing](testing.md) for how to run them.

## Read next

[Light and shadow](light.md) · [Glass](glass.md) · [Render distance](../Systems/render-distance.md) · [Frame pacing](../Systems/frame-pacing.md)
