# Making and installing maps

A map is one text file ending in `.rmc`. Put it in the `custom maps` folder beside the game and it appears under **CUSTOM MAPS**. Nothing is installed or compiled, and one file can hold a whole campaign.

## Playing somebody else's map

1. Drop the `.rmc` in `custom maps`.
2. Start the game and choose **CUSTOM MAPS**.
3. If it is not there, open `RawMetal-custom-maps.txt` beside the game. It says OK or what is wrong, file by file.

Map files are data. They cannot run programs.

## Making your own

Download the [Campaign Builder](https://github.com/MAJWCF1234/RawMetal/releases/latest) (`DepthWorks-CampaignEditor`), unzip it anywhere and run `RawMetal.exe`. You draw rooms, drop furniture and people in, and see the real game's picture beside the plan. **F6** sets the room going without leaving the Builder; **F5** plays it.

![The Campaign Builder](docs/Tech/images/builder-window.jpg)

Good places to start:

- **Starter Map** comes with the game and the Builder: a museum with a room for nearly every feature. Open it and take it apart.
- **`custom maps/GUIDE.html`**, in the same folder, explains the file from the first line, with pictures.
- [The Builder and the live picture](docs/Tech/builder.md) shows how it works.
- [The Builder's manual](tools/Level%20Editor/EDITOR.md) has every tool.
- [Map format 2](docs/Systems/map-format.md) has every record and field.

## Older map files

The first maps were `.txt` files. They still load from `custom maps`, and their page is [in the archive](docs/Archive/map-system-txt-2026-10.md). The game's own chapters are `.rmc` files too: see [the chapters' map files](docs/Systems/campaign-files.md).
