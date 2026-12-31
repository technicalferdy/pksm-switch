# PKSM for Switch (unofficial preview)

A Pokémon save viewer for the Nintendo Switch, and the start of a port of [PKSM](https://github.com/FlagBrew/PKSM), the 3DS save manager by FlagBrew. It reads saves with FlagBrew's own [PKSM-Core](https://github.com/FlagBrew/PKSM-Core) and lays PKSM's two screens out as one.

**This is an unofficial, modified version.** It is not made or endorsed by FlagBrew, Nintendo, Creatures, GAME FREAK or The Pokémon Company. Please don't report its problems to FlagBrew.

**It is read-only.** It opens saves through the Switch's read-only mount and has no code that writes one. Back up your saves anyway.

## What works (0.3)

- Finding saves for every user on the console
- Trainer details and all boxes, with Pokémon artwork, stats, natures and IVs
- Controller and touch

| Games | Tested with |
| --- | --- |
| Scarlet, Violet | A real Violet save on a Switch |
| Let's Go Pikachu, Let's Go Eevee | Made-up saves only |
| Brilliant Diamond, Shining Pearl | Made-up saves only |
| FireRed, LeafGreen (2026 Switch releases, all six languages) | Made-up saves only |
| Sword, Shield, Legends: Arceus, Legends: Z-A | Not tested yet |

Not built yet: the bank, editing, bag, events, scripts and settings.

## Build it

You need a Switch running custom firmware to use the result.

**On a Mac:** double-click `Build for Switch.command`. It walks you through installing [devkitPro](https://devkitpro.org), then makes `pksm.nro`.

**Anywhere else:** install devkitPro with the `switch-dev` and `switch-sdl2` packages, then:

    ./tools/get_art.sh   # optional: Pokémon artwork, about 400 MB to download
    make

Copy `pksm.nro` into the `switch` folder on the SD card, and open it from the Homebrew Menu.

## Try it on a computer

On a Mac, double-click `Preview on Mac.command`. Elsewhere, install CMake and SDL2, then:

    cmake -B build-pc && cmake --build build-pc -j8 --target pksm
    cd build-pc/run && mkdir -p saves   # put copies of saves here
    ./pksm

Arrows move, Return is A, Esc is B, Q and W are L and R, and clicks work as taps.

## Credits and licence

GPLv3, see [LICENSE](LICENSE). PKSM-Core adds terms under section 7 of the GPL, stated at the top of its files, and they still apply to it.

- **PKSM and PKSM-Core** by FlagBrew. `core/` is an unmodified copy of PKSM-Core at `d9bca6fcdf`. The layouts and icon are based on PKSM.
- **[PKHeX](https://github.com/kwsch/PKHeX)** (GPLv3): the Brilliant Diamond and Shining Pearl save layout, and the box sprite naming rules.
- **[MonHex](https://github.com/9cs/MonHex)** (GPLv3): the Switch Makefile is adapted from it.
- **[pkHouse](https://github.com/Insektaure/pkHouse)**: used to check game IDs.
- **M PLUS Rounded 1c** (SIL OFL), and **stb_truetype** and **stb_image** (public domain / MIT).

Pokémon images are not in this repository. The build downloads them from PKHeX and [PokeAPI](https://github.com/PokeAPI/sprites). They belong to Nintendo, Creatures and GAME FREAK, and end up inside the `pksm.nro` you build.
