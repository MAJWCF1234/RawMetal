# Visual direction: institutional brutalism

The facility looks like a public institution that was built to last and was then used hard: poured concrete, painted dados, tile and steel, cold light from the ceiling, and warmth only where somebody hung a lamp.

The reference board lives in `docs/Design/references/depthworks-board/`. It is kept out of the repository because it is other studios' art (Control, Half-Life 2, Layers of Fear and a stock photograph). This page is our reading of it.

## Colour

| Name | Hex | Where |
|---|---|---|
| Poured concrete | `#A3A79F` | walls, columns, coffered ceilings |
| Institutional teal | `#3C6B63` | dados, doors, railings, the shadows of the grade |
| Aged metal | `#3A4246` | pipes, gantries, plant |
| Cold fluorescent | `#B8DAD7` | the overhead grids |
| Sodium amber | `#A88C46` | wall bulkheads, a desk lamp, a lit window |
| Oxidized red | `#7A3328` | rust, alarm lamps, old blood, a painted arrow |

- Shadows and mids lean teal. Highlights stay neutral, so a warm lamp still reads warm against them.
- Saturation sits in the colours you'd expect to find there: a teal dado, a red arrow, an amber lamp. It never sits in the concrete.

## Light

- **Cold overhead grids.** Rows of fluorescent fittings carry the room. They are bright where they are and leave the corners alone.
- **Isolated amber and blue practicals.** A bulkhead lamp, a caged bulb, a lit office seen through glass. One or two to a view, never an even wash.
- **Contrast.** The board runs from near black to near white in the same frame. A room that is mid-grey everywhere is wrong even if every lamp is the right colour.
- **Haze where there is height**, so the overheads throw shafts.

## Surfaces

- Concrete, tile and steel. Wet floors that mirror the lamps. Grime at the foot of the walls, oxidation on the metal.
- Checker and two-tone tile for the civic and security spaces. Painted dados in the old institutional parts.

## Spaces

- Split levels: walkways over halls, offices above plant.
- Arched or coffered circulation. Long sightlines through glass and railings.
- Plant rooms are full: pipes at every height, hung on chains and brackets.

## How the engine does it

- `tools/campaign/board_lights.py` sets the colour of the ordinary lamps: ceiling lamps cold, wall lamps sodium. It leaves lamps on switches, pulses and gels alone.
- `tools/campaign/board_contrast.py` doubles those cold ceiling lamps, once per map (it leaves a comment so a second run skips the map).
- The display grade (`composite.frag` `displayGrade`, mirrored in `GpuRenderer.cpp` `gradePixel` for captures) pulls shadows and mids toward teal, then sets contrast and saturation. Its values are in `LookTuning.h`.
- How much of the grade a map gets is its MAP `grade=` (0 to 1). Left out, it is full indoors and none outdoors (`World::displayGrade`). It fades over about a second between maps that differ.
- `.build/board/stats.py` measures a set of pictures in the board's terms: brightness, contrast (5th and 95th percentile), share of near black, saturation, warm or cold highlights, teal midtones. Run it on the board and on a survey of the maps, and compare.

## Where we stand (2026-12-17)

Measured with `stats.py` on the board and on fifteen views of the campaign:

| | mean | 95th pct | near black | saturation | highlight warmth | midtone teal |
|---|---|---|---|---|---|---|
| Board | .22 | .55 | 11% | .37 | +.02 | +.02 |
| v1.9.13 | .17 | .32 | 10% | .23 | +.08 | -.02 |
| v1.9.15 | .18 | .34 | 8% | .35 | -.04 | +.03 |
| Lamps doubled | .21 | .40 | 5% | .35 | -.04 | +.03 |

- Colour now matches: teal mids, saturation in the right places, amber left on the wall lamps.
- Contrast is closer but not there. Doubling the cold overhead lamps brought the average up to the board's and the bright end from .34 to .40; the board's is .55. Pushing the grade's contrast crushed the dark maps to black. Lowering a map's flat fill does nothing: auto exposure opens up to meet it. Floors are already damp by default (wetness .3 indoors), so more wetness means puddles in offices.
- What is left of the gap is the size of the bright areas, not their strength. The board's highlights are windows, lit glass and whole lit walls; ours are small fittings. That is per-room work: lit glass, light boxes, a lit wall at the end of a corridor.
- Outdoor maps take no grade unless they ask for it (MAP `grade=`). The Silent Acre and the Starter Map park look as they did before v1.9.14.
