---
tags: [tech, world, water]
aliases: [Water and rooms under it]
---

# Water and rooms under it

You can see into it, it has waves, it pushes back, and you can build a dry room at the bottom of it. The full account is [Water](../Systems/water.md); this is the picture version.

![A clear tank: its floor, and the light moving on it](images/water-look.jpg)

## Drawing it

```mermaid
flowchart TB
    A["The room is drawn"] --> B["Picture and depth are copied<br/>only if water is in sight"]
    B --> C["The surface reads the copy,<br/>bent by the waves,<br/>dimmed by the depth"]
    C --> D["Mirror: more of it<br/>the lower you look"]
    D --> E["Light nets on the floor<br/>and lower walls"]
```

A room with no pool in sight pays nothing for water. The nearest 16 pools within 80 m are drawn in full.

## Waves

One patch of real waves, 16 m across in 5 cm cells, follows the player and runs 60 times a second. A dropped crate makes a ring; walls send it back. The patch sleeps until something is in the water.

![A stream in the woods, and a pool from below](images/water-stream.jpg)

## Dry rooms

```mermaid
stateDiagram-v2
    Dry --> Filling: its state is set
    Filling --> Full
    Full --> Pumping: its state is cleared
    Pumping --> Dry
    Filling --> Pumping
```

A `ZONE` with `dry=yes` is air inside a `WATER`. A window in it shows the sea with the right amount of fog, because each look counts only its wet part. A hole in the floor is a moon pool. Two states and two doors make an airlock.

![Fathom House, under twenty metres of sea](images/water-fathom.jpg)

**Fathom House** (`custom maps/Fathom House.rmc`) is the demo: a hall, a shaft that floods and lifts you to the next floor, an airlock and a diving bell.

## Breath

The same meter is used under water, in rooms without air and in unpowered mines. The head decides, not the feet: a bubble at the ceiling is worth finding.

## Tests

`swim`, `water-look`, `water-waves`, `starter-water`, `air`, `airlock`, `fathom-house`, `fathom-coop`.
