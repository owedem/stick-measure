# Stick Measure

A Dirt Town mod that measures between your grade sticks and shows how far to raise or lower each one for a smooth road. It only measures and advises: it never moves a stick or changes your save.

**[Download the beta](https://github.com/owedem/stick-measure/releases)** (get `Stick_Measure.zip`, not "Source code")

> **Beta.** Not tested in co-op. On [Nexus Mods](https://www.nexusmods.com/dirttown/mods/765) this zip has passed the automatic file checks. An earlier upload, which also had the source code in it, is still waiting for Nexus's manual review.

## Install

You need the [Dirt Town Mod Loader](https://github.com/veilednet/DirtTownModLoader) (tested with 4.1.6) and Dirt Town build `8bc760ee0dcf` (20 December 2026). On any other build the mod turns itself off.

1. Close the game and back up your save.
2. Copy the `stick_measure` folder from the zip's `mods` folder into the game's `mods` folder.
3. In game, take out your grade sticks and press **F4**.

## Build it

You need [Python 3](https://www.python.org/downloads/) and [git](https://git-scm.com/downloads). It builds on Windows or Linux.

```
pip install ziglang==0.17.1
python build.py
```

That downloads the Dirt Town Mod Loader's SDK and Dear ImGui (at a fixed version), then makes `mod/stick_measure.dll`. The finished mod is everything in the `mod` folder.

## Check the download

```
python verify.py
```

Run it after `build.py`. It compares the DLL in `release/Stick_Measure.zip` with the one you just built, byte for byte apart from the build time and checksum in the header. GitHub runs the same check before each release.

The released DLL was built on Linux, so run the check there for an exact match. Built on Windows, the DLL works the same but 4 bytes come out different: a constant in the compiler's own maths library, rounded to fewer digits on Windows.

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
| `release` | The zip players download, and its release notes |

## Credits

Written by Claude (Anthropic) for Owen, who came up with the mod, decided how it should work and tested it in the game. Third-party licences are in `mod/stick_measure_licences.txt`.
