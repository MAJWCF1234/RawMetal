---
tags: [tech, rendering, light]
aliases: [Light and shadow]
---

# Light and shadow

Every lamp lights each pixel by itself and throws a real shadow. The soft light in between is lamp light that has bounced once.

![A man and a spider under one lamp, each with its shadow](images/shadow-people.jpg)

## What lights a pixel

```mermaid
flowchart TD
    L["Lamps<br/>up to 16 in each cell of the map's grid"] --> S{"Shadow map:<br/>is the lamp in sight?"}
    S --> G{"Coloured glass<br/>in the way?"}
    G --> P["The pixel"]
    U["Sun and sky"] --> C["Three shadow rings"] --> G
    B["Light probes<br/>one bounce, sky, crystal glow"] --> P
    M["The material<br/>rough, wet, metal"] --> P
    P --> X["Exposure, grade, dark vision"]
```

## Lamps

The space of a map is cut into cells, and each cell lists the lamps that reach it. A pixel looks up its own cell, so a hundred lamps cost no more than the few that are near. A lamp's shadow is six small pictures of what it can see. Each is softened over a 3 by 3 grid, so edges are soft and do not shimmer.

## Bounced light

Light probes stand a metre apart through the whole map. Each remembers the light arriving from six sides: what the lamps leave after one bounce with the colour of the wall in it, the glow of crystal, and outdoors how much sky it can see. They are baked on a side thread when a map comes in. A room with no lit lamp has nothing to bounce, and stays dark on purpose.

![Crystal glow without the bounce, and with it](images/light-bounce.jpg)

The Atrium has all of it at once: a sunbeam through a broken wall, its warm patch on the floor, and what comes off the concrete.

![The Atrium's broken wall](images/light-atrium.jpg)

## Shadows of people

A lamp casts a body's shadow properly when it can. When no lamp is casting for it, a soft painted shadow lies under the body: one shape, laid down once, fading with height (`ShadowFilm.h`). It used to be every face of the body laid on the floor one on top of the other, which looked like an x-ray.

## The dark

The dark is not a fault. Where it is dark enough, the eye takes over: grey, soft, a little noisy, better the longer you wait, and ruined by one look at a lamp. See [Dark vision](../Systems/dark-vision.md).

![One room: lights on, off as it used to look, off as you walk in, and after 14 seconds](images/dark-room.jpg)

## For artists

| You want | Use |
| --- | --- |
| A lamp | `LIGHT`, or any lamp model |
| A lamp that moves with a door or a crane | `LIGHT ... mover=NAME` |
| A sunbeam through a hole | A block of material 53 |
| A different sun on one map | `MAP sun_turn= sun_height= sun_strength= sun_colour=` |
| Less of the cold indoor grade | `MAP grade=` |

There is no bake button. The Builder shows light as you place it.

## Tests

`probes`, `actor-shadows`, `shadow-film`, `lamp-views`, `dark-vision`, `atrium`, `look`.
