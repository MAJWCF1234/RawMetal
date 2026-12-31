# Frame pacing: why the game does not stutter

With pictures: [Renderer](../Tech/renderer.md).

Fixed 2026-12-23 (v1.9.19). On six walks at 1080p on a 3060 Ti the worst frame went from 91, 39, 52, 79, 92 and 15 ms to 19, 14, 12, 22, 17 and 9. The pictures are the same.

## The rules
- **Nobody asks the driver for memory in play.** Windows takes about 0.65 ms a megabyte to move a new allocation in the first time it is used, and even a 30 KB request can wait 180 ms after a load. Geometry lives in 256 MB blocks reserved at the start (`GpuRenderer::Impl::streamBlocks`): five on a card of 11 GB or more, four from 7.5 GB, two from 5.5 GB, one from 3.5 GB. Starting the game takes about 0.7 s longer for it.
- **Cards without Resizable BAR** are fed 8 MB a frame through a staging buffer (`fillStages`). Small things are written straight into half of the 256 MB window.
- **Tables grow a little at a time.** The light and sight caches are 64 small tables (`Shares.h`); one big one took 10 ms to double.
- **Old caches are thrown away by a worker** (`SoftwareRenderer::dropLighting`), never by the frame.
- **The next map is prepared 4 ms a frame** and can stop inside a wall (`cellTurn` in Scene3D.cpp).
- **A dead body** takes about 4 ms to make (`Carcass::build`). It has to come out the same to the bit, or saves and guests disagree.
- **Lettering and particle sheets** are drawn by a side thread at the start (`warmFonts`).

## What is left
- About 6 ms, once, when a door or window changes in the middle of a fight: the guards redraw their walking map (`NavGraph.cpp`).
- VR does not use the reserved memory yet. It needs a headset to test.

## Measuring
- `--perf-profile=LIST --perf-window=1920x1080` with a scene ending in `walk` times every frame of a walk through the maps. Time on a card nobody is playing on (`RM_GPU=1`).
- `RM_TRACE_CHUNKS=1` writes `chunk-time.csv` (what each frame spent on which map) and `stream-buffers.csv` (a page count of 0 means the geometry did not fit in the blocks).
- `RM_NO_STREAM_POOL=1` turns the blocks off. `RM_STREAM_STAGED=1` acts like a card without Resizable BAR.

## Where the time goes (measured 2026-12-30)
62 maps at 1080p with 4x MSAA on a 3060 Ti: about 122 to 129 fps in the middle of the list. Two things decide it.
- **The card**, 3 to 6 ms a frame on the main picture: every pixel works out every lamp near it, live.
- **The processor**, 1 to 14 ms. It builds bodies, hands, cables and curtains again each frame and lights them by the corner. Observation Ring (87) is the worst at about 10 ms.

What was learnt:
- **Code that never runs still costs.** Coloured glass in the main shader took a fifth of the frame rate in rooms with no glass. Rare effects get their own version of the shader (`GlassPart`, `WaterPart` in `scene.frag`), picked by the map.
- Painted weathering costs 5 to 10% of the main picture where nothing is painted. Its own version would be worth about 2% of the frame rate, so it was left alone.
- **Rooms with water asked every light ray again each frame** (`LightVisibility::volumeKey` remembered them only for custom maps). Water Treatment (47) went from 68 to 111 fps with the same picture.
- Light that can never change could be worked out ahead of time, in the game only. Lamps that switch, flicker or move stay live, and the Builder stays live throughout (MJ, 2026-12-30).
