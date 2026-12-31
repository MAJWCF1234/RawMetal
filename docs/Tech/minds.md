---
tags: [tech, ai]
aliases: [Minds, AI]
---

# Minds

Nobody in the building is told where you are. They see, hear, remember and guess. A second mind above them decides when the next thing happens.

![A guard who has come to look at a fire](images/mind-guard.jpg)

## Two minds

```mermaid
flowchart TD
    subgraph one["Each creature or guard"]
        S["Senses<br/>sight, sound, light, smoke"] --> M["Memory<br/>where, and how sure"]
        M --> P["A plan<br/>idle, look, search, chase, attack"]
        P --> A["Move, shoot, throw, hide"]
    end
    subgraph two["The Director"]
        N["How is the player taking it?"] --> T["When, and who"]
    end
    T --> P
    A --> N
```

The Director may choose when something happens and who it happens to. It never tells a creature where anybody is.

## A guard

```mermaid
stateDiagram-v2
    Patrol --> Curious: a noise, a glimpse, a body
    Curious --> Patrol: nothing there
    Curious --> Alert: sees you
    Alert --> Evasion: loses you
    Evasion --> Alert: finds you
    Evasion --> Caution: the clock runs out
    Caution --> Patrol: it wears off
```

Guards call for help by radio, and you can stop the call. They cover each other, treat their wounded, drag bodies out of sight, search lockers and kick in doors. A truce with a squad is one shared number, so it holds in every map.

## What a hunter learns

An `AI` zone with `learns=` keeps notes on the crew: do they run, creep, hide in lockers, wave a torch about. A creature that has lost somebody looks where people like that go. Two of them after one of you split up: one comes straight on and is loud, the other walks round. The notes are states, so scripts can read them and a save keeps them.

## Making up their own minds

A `DECISION` is a place to think, and each `CHOICE` is a thing to do from there. Computer players, guards and creatures all use them. In the Builder it is the **What next** tool: click the point, then click the things to do.

```mermaid
flowchart LR
    D["Comes to the point"] --> F["Drops what does not suit<br/>hurt, hunting, a state"]
    F --> W["Picks one of the rest,<br/>by its chance"]
    W --> G["Does it, and may set a state"]
    G -. "near another point" .-> D
```

## Something behind you

A `CHASE` runs none of the hunting code. It has one way in and one way out. It is fast when you feel safe, and only a little slower than you once you can hear it. Keeping moving is always enough. Stopping never is.

## Things that are not like the others

| Creature | Its one rule |
| --- | --- |
| Pointer | It has no eyes. It goes to light that moves |
| The equipment | A machine among machines, until something wakes it |
| Hollowed | An empty suit, flat until you are nearly on it |
| Receiver | Plays back voices, and tells the others |
| Skin stealer | Will not cross into a lamp it shuns |

![Three of the changed: distilled, hollowed, receiver](images/mind-changed.jpg)

## Tests

`guard-training`, `guard-contact`, `nerves`, `creatures`, `creature-moves`, `pointer-rules`, `skinbot-hunt`, `vent-chase`, `transformed-rules`, `engine.ai`, `engine.alarm`, `engine.caution`, `engine.decisions`, `engine.ai-director`.

## Read next

[Shared perception](../AI/ai-perception.md) · [Operations](../Systems/operations.md) · `src/game/ai/README.md` for where the code lives.
