---
tags: [tech, multiplayer]
aliases: [Playing together]
---

# Playing together

One player hosts and the rest join: eight by default, sixteen if the map asks (`maxplayers=`). Nobody opens a port. [Multiplayer](../Systems/multiplayer.md) and [Operations](../Systems/operations.md) have the full rules.

![Other players, their names and the match screen](images/net-players.jpg)

![Open games, and a lobby with its code](images/net-menu.jpg)

## Who decides

```mermaid
sequenceDiagram
    participant G as Guest
    participant H as Host
    participant O as Other guest
    G->>H: where I am, what I pressed, what I shot
    H->>H: runs the world: creatures, fire, props, scripts
    H-->>G: what is where now (newest wins)
    H-->>O: the same
    H-->>G: what happened: hits, doors, sounds (always arrives)
```

- A guest runs only their own body, so walking never waits for the line.
- States go to everybody. A lift, a job and a burnt growth need no message of their own.
- A guest without the map is sent it.
- If the host leaves, another player takes over and the game goes on.

## The layers

```mermaid
flowchart TD
    P["Pictures: scoreboard, chat, names"] --> M["Match: who hosts, who is where"]
    M --> S["Session: lobbies and packets"]
    S --> E["Epic Online Services"]
    S --> L["Loopback: a whole match in one process, for tests"]
```

Nothing above Session knows which one it has. So the tests play real matches with four people over a bad line, without a network.

## Operations

Operations is the planned co-op mode: a crew, a shift, a quota and a supervisor. Being shot down starts you bleeding, and a friend can drag you to a med bay. Three missed quotas end the run.

```mermaid
flowchart LR
    A["Shift starts"] --> B["Dig, carry, do jobs"]
    B --> C{"Quota met?"}
    C -- yes --> D["Company store"] --> A
    C -- no --> W["A warning"]
    W --> X{"Third one?"}
    X -- no --> A
    X -- yes --> Z["Game over"]
```

![A lump of ore, a pick, and a job from the supervisor](images/net-work.jpg)

If everybody goes down, the units collect you.

![A crew carried back to the sick bay](images/net-crew.jpg)

## Computer players

Bots fill a match. They walk the same floors with the same body, use the same weapons and stop to think at `DECISION` points.

## Tests

`multiplayer-ui`, `communication`, `shift-sim`, `crew-look`, `work`, `store-worth-1`, `fathom-coop`, `engine.net`, `engine.operations`, `engine.multiplayer-menu`.
