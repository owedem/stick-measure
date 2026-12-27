# Stick Measure

A Dirt Town mod that measures between your grade sticks and shows how far to raise or lower each one for a smooth road. It only measures and advises: it never moves a stick or changes your save.

Download the finished mod from [Nexus Mods](https://www.nexusmods.com/dirttown/mods/765). This is its source code.

## Build it

You need [Python 3](https://www.python.org/downloads/) and [git](https://git-scm.com/downloads). It builds on Windows or Linux.

```
pip install ziglang==0.17.1
python build.py
```

That downloads the Dirt Town Mod Loader's SDK and Dear ImGui (at a fixed version), then makes `mod/stick_measure.dll`. The finished mod is everything in the `mod` folder.

## What the DLL does

- Loads through the [Dirt Town Mod Loader](https://github.com/veilednet/DirtTownModLoader) and draws its panel and labels with the game's own Dear ImGui.
- Reads grade stick positions from the game it is loaded in, using `ReadProcessMemory` on its own process only, so a bad address fails safely instead of crashing the game.
- Never writes to the game's memory, and makes no network connections.
- Writes only its own settings, through the loader, and `mod_configs\stick_measure_pairs.txt`.
- Turns itself off on any game build it wasn't made for.

## What's in here

| Folder | What it holds |
|---|---|
| `src` | The mod. `stick_measure.cpp` is the main file, the rest is the maths |
| `test` | Tests for the maths. Each one is a single file, for example `g++ -std=c++20 test/geom_test.cpp` |
| `mod` | The mod's settings file and licences. The built DLL goes here |

## Credits

Written by Claude (Anthropic) for Owen, who came up with the mod, decided how it should work and tested it in the game. Third-party licences are in `mod/stick_measure_licences.txt`.
