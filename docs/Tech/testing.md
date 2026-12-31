---
tags: [tech, testing]
aliases: [Testing]
---

# Testing

Three kinds of test: one rule checked in a second, one feature in a small room, and a whole chapter played by a player made of code. The full list, with what each one checks, is the [test catalogue](test-catalogue.md).

![One feature's sheet from the lab: four ways to break a window](images/test-sheet.jpg)

## Which one to run

```mermaid
flowchart TD
    A["You changed something"] --> B["Build the lab<br/>about 4 minutes, or seconds for one file"]
    B --> C["Run the tests of that feature"]
    C --> D{"Pass?"}
    D -- no --> A
    D -- yes --> E["Look at the pictures yourself"]
    E --> F["Build the game and the Builder"]
    F --> G["The suite, and the Builder's tests"]
    G --> H["Release"]
```

| Test | Good for | Takes |
| --- | --- | --- |
| A lab tube | One feature, with pictures | 5 seconds to a few minutes |
| The suite | Everything the game promises | About 25 minutes, six at a time |
| Builder `--editing-test` | Every tool, by its own clicks | About 6 minutes |
| `chapter-play-*` | Can the chapter be finished? | Minutes to an hour |
| Release check | Is the zip what was tested? | Part of the release |

## Running them

One feature in the lab:

```powershell
python tools/dev/lab.py run --feature=glass,breach
```

What the lab can do:

```powershell
python tools/dev/lab.py run --list
```

The whole suite, six at a time:

```powershell
python tools/dev/suite.py RawMetal.exe --lanes 6 --extras
```

Only what your change can have broken:

```powershell
python tools/dev/suite.py RawMetal.exe --lanes 6 --affected
```

## How a tube works

```mermaid
flowchart TB
    F["Fixture<br/>a tiny map in lab/fixtures"] --> T["Tube<br/>plays, checks, takes pictures"]
    T --> R1["Run 1"]
    T --> R2["Run 2, from nothing"]
    R1 --> C{"The same<br/>to the last pixel?"}
    R2 --> C
    C --> P["Report: checks, numbers, pictures"]
```

Every tube runs twice. If the last picture differs, it fails, because something in it depends on luck. `report.html` in the output folder shows it all.

The lab uses the game's own source, reads pictures from loose files instead of the packed exe, and so builds in minutes. It also stutters where the game does not. Judge speed in the game.

## Players made of code

`noob`, `pro` and `god` differ in how fast they react and how well they aim. They use the real keys, spend real ammunition and can die. `chapter-play-1` to `-5` do the jobs in different orders. A finished run means the chapter can be finished. It does not mean it is fun: that takes a person.

## What needs a person

- Whether it feels good.
- A headset on a real head. The `vr-` tests use made-up hands.
- Two real computers on a real line.
- Whether the picture is any good. Tests catch what changed, not what is ugly.

## Known failures

These fail today, and the reason is known:

| Test | Why |
| --- | --- |
| `engine.map-audit-1` to `-4` | What is left is meant that way in the maps |
| `flush-1` to `-8` | Tiny faces in one place. A list to work from, not a gate |
| `prop-walls`, map 79 | A chair goes 1.5 cm into a desk while you push it |
| `water-ripples`, the repeat | Shadow noise where two lamps meet, not the water |
| `open-walk-8` | Two slow frames at a map's edge, in the lab |
| `--campaign-export-test` | Needs a changed map to look at |

## Adding one

1. Put a file in `src/lab/tubes`, and a small map in `lab/fixtures` if it needs one.
2. Say in one line what it checks. That line is what the catalogue prints.
3. Make it fail once, on purpose, before you trust it.
4. Run `python tools/dev/doc_tests.py`.

More: [lab/README.md](../../lab/README.md) and [Shipping](../Systems/shipping.md).
