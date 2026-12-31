---
tags: [tech, overview]
aliases: [Engine overview, How it fits together]
---

# How it fits together

RawMetal is the engine, DepthWorks is the game, and the Campaign Builder is the editor. The game is one exe with its models, pictures and sound packed inside. This page is the map; every box on it has a page of its own in [the illustrated guide](Index.md).

![A lab behind coloured glass, a guard, and the light the glass throws on the floor](images/glass-lab.jpg)

## The parts

```mermaid
flowchart TD
    B["Campaign Builder window<br/>tools/Level Editor/editor"] -- "map text, live" --> P
    R[".rmc map files"] --> P["Map reader<br/>src/world/CustomCampaign.cpp"]
    P --> W["World<br/>what is solid, wet, lit<br/>src/world"]
    W --> G["Game<br/>rules, people, physics, scripts<br/>src/game"]
    G --> V["Vectra<br/>rigid bodies and joints<br/>src/game/physics"]
    G --> M["Match<br/>host and guests<br/>src/net"]
    G --> S["Renderer<br/>src/renderer"]
    G --> A["Audio<br/>src/audio"]
    S --> D["Screen or headset"]
    A --> E["Speakers"]
    G <--> K["Saves<br/>src/game/Saves.cpp"]
```

| Part | Knows | Does not know |
| --- | --- | --- |
| World | Where everything is, and what a ray or a body hits | Who the player is |
| Game | Who is doing what, and why | How any of it is drawn |
| Renderer | How it looks from here | How to change the game |
| Match | Which machine decides | The rules it is carrying |
| Builder | The map as text | Nothing the engine does not also check |

## One frame

```mermaid
sequenceDiagram
    participant I as Input
    participant G as Game::update
    participant W as World
    participant R as Renderer
    participant C as Graphics card
    I->>G: keys, mouse, pad or headset
    G->>W: move, ask what is solid
    G->>G: physics, creatures, guards, fire, scripts
    G->>R: the finished moment, read only
    R->>R: bake maps that changed, inside a time budget
    R->>C: shadows, scene, light in the air, finish
    C-->>I: a picture
```

## Four ideas that hold everywhere

**A map is text.** Every wall, lamp and lift is a line in a `.rmc` file. The Builder, the campaign and the player maps use the same reader, so there is no private campaign format. The reference is [Map format 2](../Systems/map-format.md).

**A thing that is true is a state.** A lift's height, a job, a burnt growth and a crew member's bleeding are named numbers. States are saved, sent to guests and read by scripts already. A new feature that uses one gets saves and co-op with it.

**The host decides.** In a match one machine runs the world. A guest runs only their own body, and draws the rest from what the host says. See [Multiplayer](../Systems/multiplayer.md).

**What never changes is worked out once.** Walls, still lamps and bounced light are baked when a map comes in. What moves is worked out every frame. The Builder bakes nothing you have to wait for: an edit shows as you make it.

## Sizes worth knowing

| Thing | Size |
| --- | --- |
| A map | 24 m a side |
| Maps in a campaign | 512 |
| Creatures a map may hold in co-op | 1,024 |
| Loose props a map may hold in co-op | about 32,000 |
| Models that ship | 677 |
| The exe | 110 MB at v1.10.14, with a limit of 200 MB |

## Read next

[The renderer](renderer.md) · [The Builder and the live picture](builder.md) · [Testing](testing.md)
