# Frame pacing: why the game does not stutter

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
