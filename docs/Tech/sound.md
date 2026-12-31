---
tags: [tech, audio]
aliases: [Sound]
---

# Sound

Sound says where things are. Walls dull it, rooms ring with it, and the music gives way when somebody has seen you.

## From a thing to your ears

```mermaid
flowchart TB
    A["Something makes a noise"] --> B["How far, which side"]
    B --> C{"Walls between?"}
    C -- yes --> D["Duller and quieter"]
    C -- no --> E["As it is"]
    D --> F["The mask they wear,<br/>if it is a voice"]
    E --> F
    F --> G["The room's ring"]
    G --> H["Your ears"]
    A -.-> I["Guards and creatures<br/>hear the same noise"]
```

- Voices are coloured by what the speaker wears: nothing, a face plate, a respirator or a sealed hood.
- A room's ring is measured from its size and walls, or set with `REVERB`.
- Only so many sounds play at once. Shots and steps come first; machines and water fill what is left.
- Under water everything is dull.

## Music

```mermaid
stateDiagram-v2
    Area: The area's own score
    Alert: The alert loop
    Area --> Alert: a guard has you
    Alert --> Evasion: he has lost you
    Evasion --> Alert: found again
    Evasion --> Area: they stand down
```

The two fade across each other at equal power, so there is no dip in the middle. The sting of being seen pushes the score down for a moment.

## For artists

| You want | Use |
| --- | --- |
| A hum, a drip, rain | `AMBIENT` as a loop |
| A creak now and then | `AMBIENT` with a gap and a spread |
| A voice when something happens | `AMBIENT` on a state |
| A hall that rings | `REVERB` |
| Quiet music on one map | `MAP music=` |

In the Builder these are the Sound tools, with the sound bank to listen through.

## Tests

`audio-mix`, `water-audio`, `skinbot-audio`, `death-voices`, `engine.ambience`, `engine.reverb`, `engine.alert-music`, `engine.audio-events`, `engine.npc-voices`. `RawMetal.exe --audio-test=full` mixes every campaign map.
