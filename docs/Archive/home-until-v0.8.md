---
tags: [archive]
---

# The old front page, up to v0.8

October 2026, when the whole game had to fit in 32 MiB.

Shipped **v0.8.0** (2026-10-23): Night Shift update. Security Office prologue,
rebuilt maps 0-2, post-process renderer (AO, lamp shadows, haze, scatter) and a
redesigned UI. Root EXE **26.42 MiB**, **5.58 MiB free**. See `RELEASE_NOTES.md`.

Shipped **v0.7.2-preview.13** (2026-10-19): approved spatial audio first pass,
geometry-driven wall muffling and point-source stereo correction. Root EXE
**23.05 MiB**, **8.95 MiB free**. See [audio-spatial-pass1-20261019](../Performance/audio-spatial-pass1-20261019.md).

Shipped **v0.7.2-preview.12** (2026-10-19): second neural texture pass, **16 reduced
textures**, root EXE **23.05 MiB** (another **1.24 MiB** below preview.11),
**8.95 MiB free**. Validation and comparisons:
[preview12-stats-20261019](../Performance/preview12-stats-20261019.md) and [neural-textures-round2-20261019](../Assets/neural-textures-round2-20261019.md). FPS runs varied; no gain claimed.

| | |
| --- | --- |
| Performance | [Preview.12 patch statistics](../Performance/preview12-stats-20261019.md) · [Exclusion Zone](../Performance/Exclusion%20Zone.md) |
| AI | [GoldSrc](../AI/GoldSrc%20AI.md) · [Perception](../AI/ai-perception.md) |
| Design | [Project notes](../Design/PROJECT_NOTES.md) |
| Systems | [Systems](../Systems/Index.md) |
| Content | [Content](../Content/Index.md) |
| Assets | [Assets](../Assets/Index.md) · [Neural textures / preview.12](../Assets/neural-textures-round2-20261019.md) |
| Archive | [Archive](Index.md) |

Shipped **v0.7.2-preview.11** (2026-10-18): seven cached neural texture
reconstructions; EXE **24.29 MiB**, **943 KiB smaller than preview.10**, with
**7.71 MiB** free. Matched lab comparison **315.28 vs 318.69 FPS** (1.07% slower
for the size reduction). Decoder/resource checks, Vulkan smoke and 28 visibility
views passed — [neural-textures-expanded-20261018](../Assets/neural-textures-expanded-20261018.md). Prior lab round: **308.4 to 314.2 FPS**,
1% lows **187.8 to 199.9**; 330 FPS remains unmet —
[Competitive Round 10 20261018](../Performance/Competitive%20Round%2010%2020261018.md).

Ultrakill bar (2026-10-16 night): median lab ~**110 FPS** vs ~**500 FPS** Unity play on the same GPU — [Ultrakill Bar](../Performance/Ultrakill%20Bar.md). Prior route/instance batch **103 → 114 FPS** → [Low FPS Sections](../Performance/Low%20FPS%20Sections.md). Hub → [Exclusion Zone](../Performance/Exclusion%20Zone.md).
