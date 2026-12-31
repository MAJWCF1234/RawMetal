---
tags: [tech, simulation, fire]
aliases: [Fire, heat and smoke]
---

# Fire, heat and smoke

Fire is not an effect placed on a thing. A thing gets hot, and if its stuff burns, it burns. Everything else follows from that.

![A fire in the yard, with its smoke](images/fire-yard.jpg)

## The rules

```mermaid
flowchart TD
    H["Heat<br/>touch, flame, glare"] --> W{"Is it wet?"}
    W -- yes --> D["It dries first"] --> H
    W -- no --> Q{"Hotter than<br/>its stuff allows?"}
    Q -- no --> C["It cools again"]
    Q -- yes --> F["It burns"]
    F --> H
    F --> S["Soot into the air"]
    F --> B["Burnt out: black,<br/>and one knock from pieces"]
    X["Water, powder"] --> F2["Out"]
    F -.-> F2
```

It runs ten times a second over the loose things of a map (`Heat.cpp`). Each material says how it takes heat: how much it soaks up, when it catches, how long it lasts and whether it carries current.

| Thing | What fire does to it |
| --- | --- |
| Wood, cloth, paper | Catches, spreads, ends as char |
| Steel | Gets hot and lights what leans on its far side |
| Glass | Cracks |
| A fuel drum | Goes off after four seconds in it |
| Oil on the floor | One spark, and it burns away |
| Crystal | Drinks the fire and gives it back as an arc |
| People and creatures | Catch after most of a second in flames; water puts them out |

![One crate lights the next, over a minute](images/fire-spread.jpg)

Crystal hands fire back as electricity, to whatever stands nearest.

![Crystal giving a fire back as an arc](images/fire-crystal.jpg)

## Smoke you cannot see through

Smoke fills cells a metre across and 0.6 m high. It climbs, spreads under the ceiling and comes down. The picture and the guards read the same cells: if you cannot see him, he cannot see you. The good air is at the bottom, so crouch. Fans, open doors and extractors move it.

![A room filling from the ceiling down, over 42 seconds](images/fire-smoke.jpg)

An extinguisher's powder uses the same cells. It sinks, and is gone in seconds.

![An extinguisher putting a fire out](images/fire-out.jpg)

## What grows

Growths breathe. In fire they thrash, shrivel, blacken and stop, and stay standing as husks. A blast close by bursts them. The **Incinerator** is the man employed to do this, and his flame goes through the same rules as every other flame.

![The Incinerator at work in the scrapyard](images/fire-incinerator.jpg)

![A drum among growths, before the splinters land and after](images/fire-growths.jpg)

## For guests

The host works out the fire. Guests are told how burnt a thing is and draw the same picture. Nobody sends anybody a fire.

## Tests

`heat`, `heat-film`, `burn-doors`, `burn-bodies`, `smoke`, `fire-yard`, `incinerator`, `growth-death`, `growths`.

## Read next

[Physics](../Systems/physics.md), under "Heat, fire and current" and "Smoke".
