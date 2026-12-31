---
tags: [tech, rendering, glass]
aliases: [Glass]
---

# Glass

Glass colours light, keeps out neither light nor sight, and breaks from the hole outwards.

![Patterned panes and the picture they throw on the floor](images/glass-lead.jpg)

## Light through colour

A shadow map can only say yes or no. It cannot say red. So the panes near you are kept in a short table, and everything that asks how much of a lamp it can see also asks the table what is in the way.

```mermaid
flowchart LR
    L["Lamp or sun"] --> T{"Does the line<br/>cross a pane?"}
    T -- no --> W["White light"]
    T -- yes --> C["Its colour, and its picture<br/>if it has one"]
    C --> F["Floor, bodies, haze,<br/>and the baked bounce"]
    W --> F
```

- The nearest 128 coloured panes count, and up to 24 for one lamp.
- Honest red glass passes so little light that the room behind it is only dark. The strongest channel is lifted, and a trace of white gets by, so it reads as red light.
- A pane shot out stops colouring. A half-broken one does half.
- Clear, dirty, tinted, frosted and wired glass without `glass=` leaves the light white.

![Sunlight through two kinds of leaded glass](images/glass-sun.jpg)

## How it breaks

```mermaid
stateDiagram-v2
    [*] --> Whole
    Whole --> Holed: a round goes through
    Whole --> Cracked: a heavy knock
    Holed --> Falling: holes too close together
    Cracked --> Falling: another knock
    Falling --> Teeth: the middle is gone
    Teeth --> [*]
```

The cracks are rays from the hit with rings round it. Every piece is worked out from the size of the pane, the place it was hit and one seed (`GlassFracture.h`). So the pieces that fall, the ones on the floor and the teeth left in the frame agree with each other, after a load and on every guest's screen.

![A pane whole, holed, and after a crate went through](images/glass-break.jpg)

## Making it

| Field | On | Means |
| --- | --- | --- |
| `glass=RRGGBB` | A glass block, a `BREAKABLE`, a `GLAZING` | Its colour |
| `glasses=A,-,B` | `GLAZING` | A colour a pane; `-` takes `glass=` |
| `glaze=` | A glass block | `block`, `diamond`, `roundel`, `honeycomb`, `stained` |
| `pane=`, `panes=` | `GLAZING` | The same patterns as letters, pane by pane |

Glass block is tougher than the rest: 140 health where other panes have 20.

## Tests

`glass`, `glass-cost`, `storefront`, `heavy-impacts`.
