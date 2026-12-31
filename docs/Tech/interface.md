---
tags: [tech, interface]
aliases: [Screens and pictures]
---

# Screens and pictures

What is shown over the world, or inside it: menus, small print, the photo camera and the films.

## Where each thing is drawn

```mermaid
flowchart TD
    A["The game"] --> B["In the world<br/>terminals, holograms, name tags, the photo frame in a headset"]
    A --> C["Over the picture<br/>health, prompts, info lines, minimap"]
    A --> D["Instead of the picture<br/>title, menus, films"]
    B --> E["Lit, hidden and<br/>reflected like anything else"]
    C --> F["In a headset, a sheet<br/>floating in front of you"]
```

## Info lines

The small print with the blue *i*. A line comes up at the lower right, stays long enough to read twice, and goes. It is there so that nobody has to print instructions on the wall of a factory.

![An info line](images/ui-info.jpg)

## Photo mode

Pause, then PHOTO MODE. The camera leaves your head and flies, but not through walls. A map can take the camera too, with the Builder's film shots. In a headset you hold a frame in your fist, and what is inside it is the picture.

![Photo mode](images/ui-photo.jpg)

## Doors, boards and what they tell you

A broken or glazed door shows what it is by how it looks. No sign says "press E".

![A glazed door, shut and open](images/ui-doors.jpg)

## Films

The logos and the DepthWorks fly-by play before the title. Hold any key to skip.

The title itself is a hologram thrown by the little projector at the lower left, over the building's own cameras.

![The title](images/ui-title.jpg)

## Read next

[The minimap](../Systems/minimap.md) · [Cameras, mirrors and monitors](../Systems/live-views.md) · [VR](../Systems/vr.md)

## Tests

`info-lines`, `photo`, `photo-film`, `vr-photo`, `door-look`, `title-film`, `engine.inventory`, `engine.settings`, `engine.radar`.
