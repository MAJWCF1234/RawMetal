---
tags: [tech, builder]
aliases: [The Builder and the live picture]
---

# The Builder and the live picture

The Campaign Builder is a window round the real engine. What you see in it is the game's own picture, made by the game's own code. How to use it is in the Builder's guide (`GUIDE.html` in the download); this page is how it works.

![The Builder with a map open](images/builder-window.jpg)

## Two halves

```mermaid
sequenceDiagram
    participant Y as You
    participant W as Window
    participant E as Engine thread
    Y->>W: drag a wall
    W->>W: change the map's text
    W->>E: here is the text (in memory)
    E->>E: read only the map that changed
    E->>E: rebuild only that map
    E-->>W: it is in the picture
    W->>E: the next change
```

- One change is on its way at a time, so a drag never queues up behind itself.
- The engine's reader is the only reader. A line it refuses is refused in the Builder, with the reason.
- There is no bake step. Light, water, plants and ground are live.

## Watching it run: F6

```mermaid
stateDiagram-v2
    Editing --> Running: F6. A copy is set aside
    Running --> Editing: Esc, F6 or an edit. The copy comes back
    note right of Running
      Guards walk, triggers fire,
      props fall. The map's text
      does not change.
    end note
```

The copy that comes back is the same scene as far as the renderer is concerned. It keeps the walls and light it had built, and builds again only a map the run really changed.

| | Before | Now |
| --- | --- | --- |
| Start again after stopping | 4,860 ms | about 50 ms |

## Pieces, not brushes

![The Breach tool: its settings, the plan and the live picture](images/builder-breach.jpg)

A tool places a thing: a wall, a lift, a belt, a growth. A ghost shows it first, and land levels itself under a building. Every record has a card in the inspector with its fields in words. Nothing the engine can do needs hand-written text.

A kit is a whole small room that goes down in one piece.

![Six kits from above](images/builder-kits.jpg)

The Builder can also show what is really solid, over what is drawn.

![A wall as drawn, and what stops you](images/builder-collision.jpg)

## Where the code is

| Part | Place |
| --- | --- |
| The window | `tools/Level Editor/editor` |
| The live picture | `tools/Level Editor/src/platform/EditorPreview.cpp` |
| The engine copy | `tools/Level Editor/src`, kept in step by `tools/editor/sync_engine.py` |
| How to work on it | `tools/Level Editor/EDITOR.md` |

A new engine feature is not finished until it can be placed and changed here.

## Tests

`--editing-test` runs nearly everything. Shorter ones: `--simulate-test`, `--layout-test`, `--outdoor-test`, `--shape-test`, `--cave-test`, `--growth-test`, `--weather-test`, `--audit-test`, `--multiplayer-test`, `--crash-test`, `--recovery-test`.
