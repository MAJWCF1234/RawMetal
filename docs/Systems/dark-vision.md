---
tags: [systems, rendering]
aliases: [Dark vision, Eyes in the dark]
---

# Dark vision: the dark as an eye has it

With pictures: [Light](../Tech/light.md).

In the dark the picture stops being a camera's and becomes an eye's: grey, dim, soft, never quite black, faintly shimmering, and clearer the longer the player stays. Any light spoils it. What is lit stays exactly as it was.

## What happens

| | |
|---|---|
| Where | `shaders/darkvision.glsl`, included by `composite.frag` (window, headset) and `darkvision.frag` (captures). It runs on the scene's own light, before the display curve. |
| How dark it is | The exposure stage's meter: a log average for the picture (`sceneDark`), then each pixel's own light. Above both gates nothing runs. |
| Rods | No colour, a touch of blue, low contrast, a small blur, and a floor of very dark grey instead of black. |
| Where you look | Adapted, the centre is dimmer and softer than the sides. Not adapted, the view closes in from the edges. |
| Noise | Laid by view angle and play time, not by pixel or frame, after the TAA. It is neither smeared nor faster at a high frame rate, and is stronger where there is less light. |
| Getting used to it | `DarkEyes` in `DarkVision.h`: about 14 seconds in, about one second out, less for a flash in the face. A torch that is on caps it however dark the hall. A load starts adapted. |
| The light left over | A DARK box takes all of a room's ambient light. `darkResidue` gives back about a sixth, or there would be no shapes to find. |

The detail is thrown away, not hidden, so a brighter monitor shows a brighter blur.

A headset has no exposure stage: there the processor estimates the light where the player stands, the hole in the centre is only a hint, and both eyes get the same noise at the same angle. The software renderer has none of this.

## Eyes in the torch

`EyeShine.h` lists the eyes per kind of creature, and `Scene3D.cpp` (`shineEyes`) draws the glints while the torch is on, up to 38 m. Huntsman pale green, wasp amber, warden red, chimera yellow-green. The others have no eyes to shine, and people never do.

## For artists

- `dark_vision=` on a MAP, and on a DARK box to overrule the map in there: 1 all of it, 0 none. Left out: 1 indoors and in a DARK box, 0 outdoors (a night sky has a look of its own).
- `eyeshine=RRGGBB` or `eyeshine=off` on a CREATURE.
- Players have DARK VISION and SHIMMER IN THE DARK under SETTINGS > VIDEO.

## Tuning

`RM_LOOK="name=value,..."` before starting: `darkLow` `darkHigh` (how dark the picture must be), `darkPixelLow` `darkPixelHigh` (the same for one pixel), `darkResidue`, `darkAdapt` (seconds), `darkBlur`, `darkHalf`, `darkFloor`, `darkGain`. The glint is `eye_shine` in `lab/tune.txt`.

## Checking

```
python tools/dev/lab.py run --feature=dark-vision --out=DIR
DARK_LOOK=list.txt python tools/dev/lab.py run --feature=dark-vision-look --out=DIR
```

Captures keep the camera's picture unless told otherwise: `--eyes=fresh` (just in from the light) or `--eyes=adapted`.
