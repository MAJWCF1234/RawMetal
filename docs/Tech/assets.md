---
tags: [tech, assets]
aliases: [Assets and size]
---

# Assets and size

Everything ships inside one exe. It is allowed 200 MB and used 110 MB at v1.10.14. The source files behind it are about 1.4 GB.

## The way in

```mermaid
flowchart TB
    A["Model, picture or sound"] --> B["Import<br/>tools/library, headless Blender"]
    B --> C["Registered<br/>a number, a name, a size"]
    C --> D["assets.rc"]
    D --> E["Packer<br/>src/tools/pack_assets.cpp"]
    E --> F["The exe"]
    F --> G["Unpacked when first needed"]
```

## Packing

| Kind | How | Loses anything? |
| --- | --- | --- |
| Pictures | Predicted from their neighbours, then packed | No |
| Some release pictures | Colour packed, edges exact | A little, checked by eye |
| A few more | A small picture and a tiny learned model that redraws the large one | A little, checked by eye |
| Movement | Differences from the frame before | Under a millimetre |
| Sound | Prepared so that it packs better | No |

## What may go where

| Source | In the game | In the public repository |
| --- | --- | --- |
| Our own models and pictures | Yes | Only when we decide so |
| Bought packs | Yes, within their licence | Never |
| CC0 and CC BY | Yes, with credit | Yes, with credit |

`src/assets/library` is not in the repository for this reason. Credits are in [Third party](../Assets/THIRD_PARTY.md) and [Asset sources](../Assets/ASSET_SOURCES.md).

## Keeping it small

A model costs about 60 KB packed. Pictures are 256 pixels or less unless the thing is a hero piece. The build prints the size, and stops over the limit.

## The build folder

`.build` holds builds, test runs and experiments. It once reached 114 GB, 69 of them copies of the game that tests had made for themselves.

```powershell
python tools/dev/clean_build.py
```

This lists what can be made again and how big it is, and deletes nothing. `--delete` removes it: old test runs, spare programs, compiler leftovers, raw frames, and release packages that GitHub already has. It keeps films, sound, scripts, Blender files, loose pictures, the live build and the newest two releases.
