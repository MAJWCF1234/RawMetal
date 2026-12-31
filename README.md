# DepthWorks

A first-person horror game about a facility that went on working after everybody stopped. It runs on **RawMetal**, our own C++ and Vulkan engine, and comes with a **Campaign Builder** for making your own maps.

![A broken wall, a beam of light, and what has grown in](docs/Tech/images/light-atrium.jpg)

**[Download the latest version](https://github.com/MAJWCF1234/RawMetal/releases/latest)** · [itch.io](https://majwcf1234.itch.io/depthworks) · [What changed](RELEASE_NOTES.md) · [How the engine works, with pictures](docs/Tech/Index.md)

## What is in it

- **Two chapters**, from the first lift down to Engineering, with stealth, shooting and things best left alone.
- **People who look for you.** Guards see, hear, remember, search and call each other. Creatures have their own rules.
- **A place that reacts.** Glass breaks where you hit it, fire spreads and fills a room with smoke, water carries waves and floats what you drop in it, and nearly everything loose can be picked up.
- **Multiplayer**: deathmatch and co-op over the internet, with nobody opening a port. Eight players by default, up to sixteen. Computer players fill the gaps.
- **VR** through SteamVR, with your own hands and body.
- **The Campaign Builder**, the same tool our maps are made with.

| | |
| --- | --- |
| ![A cage lift in a hall of odd lifts](docs/Tech/images/lift-birdcage.jpg) | ![A garden with a pool, a sunken stair and a tower](docs/Tech/images/land-over.jpg) |
| ![Fire in a store room](docs/Tech/images/fire-yard.jpg) | ![Three workers who are not workers any more](docs/Tech/images/mind-changed.jpg) |

## Play

1. Download `DepthWorks-….zip` from [Releases](https://github.com/MAJWCF1234/RawMetal/releases/latest) and unzip it anywhere.
2. Run `DepthWorks.exe`. Nothing is installed.

You need Windows 10 or 11 (64-bit), a graphics card with a Vulkan driver, and the [Microsoft Visual C++ x64 runtime](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist). Without a suitable card, `DepthWorks.exe --software` draws on the processor, slowly. Everybody in a multiplayer game needs the same version.

VR needs SteamVR and a headset. See [VR](docs/Systems/vr.md).

### Keys

| Key | What it does |
| --- | --- |
| W A S D, mouse | Move, look |
| Shift · Space · C or Ctrl · Z | Sprint · jump, climb over · crouch · lie down |
| Left click · right click · R | Fire, punch or throw · guard or aim · reload |
| Wheel | Change weapon. With something in your hands: nearer, farther |
| E | Use, open, pick up, put down |
| Hold middle mouse | Turn what you are holding |
| G | Physgloves: pull a loose thing to your hand |
| Hold Q or E, with nothing to use | Lean round a corner |
| Behind a guard who has not noticed: E · Q | Grab him · knock him out |
| F · I · Esc | Flashlight · inventory · pause, saves, settings, photo mode |
| T · Tab | Chat · scores, in multiplayer |

A controller works too, and has its own settings page. Saves are in `%LOCALAPPDATA%\RawMetal\saves`.

## Make a map

![The Campaign Builder: tools, plan, live picture, settings](docs/Tech/images/builder-window.jpg)

Get `DepthWorks-CampaignEditor-….zip` from the same page. Draw a room and it is there in the real game's picture beside you. Finished maps are single `.rmc` files that go in `custom maps`.

[Making and installing maps](MAP_SYSTEM.md) · [The Builder's manual](tools/Level%20Editor/EDITOR.md) · [Every map record](docs/Systems/map-format.md)

## The engine

Written from scratch in C++20: renderer, physics, AI, sound, networking rules and tools. The game is one file, about 110 MB, with everything inside.

![One frame, and three things the graphics card knows about it](docs/Tech/images/renderer-passes.jpg)

| Page | |
| --- | --- |
| [How it fits together](docs/Tech/overview.md) | From the map file to the screen |
| [Renderer](docs/Tech/renderer.md) · [light](docs/Tech/light.md) · [glass](docs/Tech/glass.md) · [water](docs/Tech/water.md) · [fire](docs/Tech/fire.md) | What you see |
| [Land](docs/Tech/land.md) · [surfaces and growth](docs/Tech/surfaces.md) · [machines and lifts](docs/Tech/machines.md) | What places are made of |
| [Physics](docs/Tech/physics.md) · [bodies](docs/Tech/bodies.md) · [minds](docs/Tech/minds.md) · [sound](docs/Tech/sound.md) | What moves and thinks |
| [Playing together](docs/Tech/together.md) · [the Builder](docs/Tech/builder.md) · [testing](docs/Tech/testing.md) | How it is shared, made and checked |

## The source

| Folder | What is there |
| --- | --- |
| `src/game`, `src/world` | Rules, people, maps |
| `src/game/physics`, `src/game/ai` | Physics and minds |
| `src/renderer`, `src/audio`, `src/net`, `src/vr` | Picture, sound, network, headset |
| `src/lab`, `lab` | Small rooms that test one thing each |
| `src/assets/campaigns/maps` | The chapters, as map files |
| `tools/Level Editor` | The Campaign Builder |
| `tools` | Importing, testing and releasing |
| `docs` | [Everything written down](docs/README.md) |

**A fresh clone does not build the game.** Many models and sounds are bought, and their licences do not let us publish them; some of our own are kept back too. To play, use the release. To read, everything else is here.

With the assets in place, `Build.cmd` builds it. It needs Visual Studio 2022 with C++, CMake 3.20 or later and the Vulkan SDK. See [building, testing and shipping](docs/Systems/shipping.md).

## Credits and reuse

Credits are in [CREDITS.txt](docs/Assets/CREDITS.txt) and travel with every download. Leon is based on "Boykisser Custom Low Poly Avatar" by [NEGATIVEMARE](https://skfb.ly/pO6ZD), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Third-party code is listed in [the notices](docs/Assets/THIRD-PARTY-NOTICES.txt).

This repository has no open-source licence. Please ask before reusing code or art from it.

Something broken? [Open an issue](https://github.com/MAJWCF1234/RawMetal/issues) and say which version you have; it is in the corner of the title screen.
