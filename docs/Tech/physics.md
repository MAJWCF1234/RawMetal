---
tags: [tech, physics]
aliases: [Physics in pictures]
---

# Physics in pictures

Vectra is RawMetal's own rigid-body solver. This page shows what it does in play. [Physics](../Systems/physics.md) has the detail and [[Vectra-physics-engine-book|the Vectra book]] has the mathematics.

![Joints in the showcase: a swinging lamp, a seesaw, a rope](images/phys-joints.jpg)

## A step

```mermaid
flowchart TB
    A["Frame time"] --> B["Steps of 1/120 s,<br/>six a frame at most"]
    B --> C["Who touches whom"]
    C --> D["Four small substeps<br/>contacts, friction, joints"]
    D --> E["Fast things swept,<br/>so they do not pass through"]
    E --> F["Still things sleep"]
```

Things that sleep cost almost nothing. A room of furniture sleeps until somebody touches it. Props fixed to a wall or standing in the floor are `attached=`: still until taken or hit, loose afterwards.

## What is built on it

| Thing | What it does | |
| --- | --- | --- |
| Joints | Hinge, ball, slider, weld, rope, spring, pulley, motor | `JOINT` |
| Cloth | Curtains and straps part as you walk through | `CLOTH` |
| Dents | Drums and doors keep the mark of a blow | up to 8 on a thing |
| Liquid | A bottle's contents slosh, pour and run out | `p.liquid=`, `p.fill=` |
| Pieces | Chairs and crates break into parts of their own mesh | made by `make_gibs.py` |
| Physgloves | Point at a loose thing, flick, catch it | in a headset or by key |

![Dents in drums and a door](images/phys-dents.jpg)

![Water, oil and two chemicals, at rest and shoved](images/phys-liquid.jpg)

![Broken things break into their own parts](images/phys-gibs.jpg)

![The Physgloves fetching a box](images/phys-throw.jpg)

Cloth is the same idea with threads for bones. It hangs, blows, tears and burns.

![A curtain settling after somebody went under it](images/phys-cloth.jpg)

## Creatures use it too

A creature can pick up a crate and throw it, bat one aside, or get behind it. The crate stays physical all the way: it can be blocked, shot out of its hands, or miss.


## In a match

The host moves the props and guests draw them. A guest's push is sent to the host, so two people can carry the same thing.

## Tests

Everything starting `vectra-`, and `joints`, `joints-room`, `cloth`, `dents`, `liquids`, `gibs`, `softbody`, `containers`, `body-push`, `prop-use`, `physgloves`, `attached`, `props-rest-1` to `-8`.
