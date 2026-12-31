---
tags: [tech, world, machines]
aliases: [Machines, signals and lifts]
---

# Machines, signals and lifts

Belts, rails, pipes, machines that hand things out, boxes that keep them, and the small boxes on walls that tell them when. All of it is on show in **The Works**, in the Starter Map.

![The Works: a belt with a sorter on it](images/machines-belts.jpg)

## One idea

The engine believes the world is made of upright boxes. A thing that turns or moves is a handful of plain boxes and one place they are at. Whoever asks what is in the way has the question turned round into the thing's own frame, where the boxes are still square.

```mermaid
flowchart LR
    Q["A step, a round,<br/>a ray of light"] --> T["Turned into<br/>the part's own frame"]
    T --> B["Plain square boxes"]
    B --> A["The answer,<br/>turned back"]
```

## The machines

| Record | What it is | A map holds |
| --- | --- | --- |
| `MOVER` | Slides or turns every part that names it | 64 |
| `CONVEYOR` | A belt, or a sorter | 96 |
| `TRACK` and `CART` | Rails that join by themselves, and a cart on them | 256 and 16 |
| `CHUTE` | A pipe that carries loose props | 64 |
| `MACHINE` | Hands things out, or makes one thing from others | 32 |

![An ore cart on its rails](images/machines-cart.jpg)

![Lockers and shelves keep what you put in them](images/machines-storage.jpg)

![A pipe for loose props, and two machines](images/machines-pipes.jpg)

## Signals

A signal reads up to four states and writes one. You hang boxes on a wall and run a cable; there is nothing to program.

```mermaid
flowchart LR
    B["button"] --> A["and"]
    L["light on it"] --> A
    A --> T["delay"]
    T --> D["door"]
    T --> R["lamp"]
```

Buttons, switches, dials, ears and light meters go in. `and`, `or`, `not`, `delay`, `latch`, `counter`, `clock`, `fade` and `level` sit in the middle. Lamps, doors, belts, lifts and scripts come out. Because each is a state, a save keeps it and a guest sees it.

## Lifts

`LIFT` is one record. The engine works out the floors, the side it opens on, the gates, the shaft and the buttons from what is built round it.

![Three of the eleven: lantern, screw and grown](images/lift-wide.jpg)

`look=` is `cage`, `mine`, `freight`, `passenger`, `platform`, `scissor`, `slab`, `birdcage`, `lantern`, `screw` or `grown`.

![The birdcage at its gate](images/lift-birdcage.jpg)

A lift is two states: where it is and where it is wanted. Scripts, saves and co-op get lifts for nothing.

## Tests

`engine.machinery`, `engine.signals`, `engine.lifts`, `engine.lift`, `engine.gantry`. The pictures here are from the Starter Map's workshops.
