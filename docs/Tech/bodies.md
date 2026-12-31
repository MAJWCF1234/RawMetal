---
tags: [tech, animation, bodies]
aliases: [Bodies]
---

# Bodies

How people and creatures stand, walk, fall and lie. Clips give the character; the engine works out where the feet and hands really go.

![The players' own bodies](images/body-players.jpg)

## From clip to picture

```mermaid
flowchart TB
    C["Clip<br/>a walk somebody made"] --> F["Feet<br/>held where they land"]
    F --> B["Balance<br/>arms out, a step back"]
    B --> J["Joints bent by hand,<br/>if an animation says so"]
    J --> S["Skin and shadow"]
    S --> D{"Dead?"}
    D -- yes --> R["Carcass:<br/>the same mesh, now loose"]
    D -- no --> S2["Drawn"]
```

## Feet

A straight walk is the clip as it was made. On turns, starts, stops, stairs and shoves the feet are planted: a foot that is down stays down while the body goes over it, and one in the air is already on its way to where it will be needed (`BipedWalker.h`). The same walker stands under a player in a headset, where nobody can tell us about the legs. See [Walking](../Systems/walking.md).

## The skin stealer

![The skin stealer crossing a floor it has never seen](images/body-skinbot.jpg)

It has no walk clip at all. Each foot stays put until the body has carried it too far from comfort. A leg may lift only while the legs beside it stand. The body rides on the feet that hold it. Its climbing, its turning and its limp all come out of those rules (`SkinbotWalker.h`).

```mermaid
stateDiagram-v2
    Planted --> Lifting: too far from its comfortable place,<br/>and its neighbours stand
    Lifting --> Reaching: clear of the floor
    Reaching --> Planted: lands on whatever is there
```

## Hands in the vent

The thing that follows you through a duct puts each hand on the metal and pulls itself past it. Where the hands go is worked out from how far along it is, and nothing else (`Handholds.h`). So a guest, a loaded save and a photograph all have the same hand in the same place.

## Falling

A dead body is its own mesh in the pose it died in, cut into sections that are real rigid bodies. The engine finds the sections and joints from the triangles, so a new creature falls properly with no extra work. Bodies can be dragged, burnt and pushed, and they push back.

![Shoved in the back, he sits into it, gets his feet under him and stands](images/body-balance.jpg)

## Armour

People in armour have twice the health. The engine knows by what they wear; `ACTOR armor=` overrules it. The riot guard also carries a plate that stops rounds from the front.

![Rounds spark off the riot guard's plate, then find the man](images/body-riot.jpg)

## Making your own movement

The Builder's **Animator** writes `ANIM`, `ANIM_KEY` and `ANIM_SPAWN`. The preview and the game sample them with the same code (`Animation.h`).

## Tests

`foot-slide`, `foot-slide-game`, `stride`, `gait-table`, `balance`, `get-up`, `ragdoll-fall`, `skinbot-walk`, `skinbot-catch`, `held-joints`, `riot`, `limitator`, `leon`, `kit`, `engine.human-ragdoll`.

## Read next

[Player bodies](../Systems/player-body.md) · [Minds](minds.md) · [Physics](physics.md)
