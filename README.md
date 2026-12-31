# PKSM for Switch (unofficial preview)

A Pokémon save manager for the Nintendo Switch, and a port in progress of [PKSM](https://github.com/FlagBrew/PKSM), the 3DS save manager by FlagBrew. It reads saves with FlagBrew's own [PKSM-Core](https://github.com/FlagBrew/PKSM-Core) and lays PKSM's two screens out as one.

**This is an unofficial, modified version.** It is not made or endorsed by FlagBrew, Nintendo, Creatures, GAME FREAK or The Pokémon Company. Please don't report its problems to FlagBrew.

**It can change saves, and that part is new.** Nothing is written until you choose Save. PKSM then:

1. checks that it can rewrite your untouched save byte for byte, and stops if it can't
2. opens the new save and compares it with what is on screen
3. stops if the game's save has changed since you opened it
4. backs up the old save to `/switch/pksm/backups` and checks the backup
5. writes the save, reads it back and compares, and puts the original back if anything differs

Keep a backup from a save manager such as JKSV too. Going online with edited Pokémon can get a console banned.

## What works (0.4)

- Finding saves for every user on the console
- Storage: a 40-box bank beside the game's boxes. Move, copy, release, swap boxes, save a Pokémon to a file
- Editor: species, form, nickname, level, gender, shiny, nature, ability, item, ball, IVs, EVs, moves, trainer and Tera type
- Bag: add, remove and change amounts. Key items and similar are view only
- Settings: money, and restoring backups
- Controller and touch

Writing has only been tested on made-up FireRed, Let's Go and Violet saves so far, never on a real one.

| Games | Reading tested with |
| --- | --- |
| Scarlet, Violet | A real Violet save on a Switch |
| Let's Go Pikachu, Let's Go Eevee | Made-up saves only |
| Brilliant Diamond, Shining Pearl | Made-up saves only |
| FireRed, LeafGreen (2026 Switch releases, all six languages) | Made-up saves only |
| Sword, Shield, Legends: Arceus, Legends: Z-A | Not tested yet |

Limits for now:

- Brilliant Diamond and Shining Pearl can only be viewed.
- Let's Go Pokémon can be edited and copied to the bank, but not moved, because that game keeps the party inside the boxes.
- Pokémon can't move between different games. The bank holds them all, but each goes back only to the kind of game it came from.
- Edits aren't checked for legality.

Not built yet: events and scripts.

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
    cd build-pc/run && mkdir -p saves   # put copies of saves here, because Save changes them
    ./pksm

Arrows move, Return is A, Esc is B, X and Y are themselves, Q and W are L and R, minus and equals are ZL and ZR, and clicks work as taps.

## Credits and licence

GPLv3, see [LICENSE](LICENSE). PKSM-Core adds terms under section 7 of the GPL, stated at the top of its files, and they still apply to it.

- **PKSM and PKSM-Core** by FlagBrew. `core/` is an unmodified copy of PKSM-Core at `d9bca6fcdf`. The layouts and icon are based on PKSM.
- **[PKHeX](https://github.com/kwsch/PKHeX)** (GPLv3): the Brilliant Diamond and Shining Pearl save layout, and the box sprite naming rules.
- **[MonHex](https://github.com/9cs/MonHex)** (GPLv3): the Switch Makefile is adapted from it.
- **[pkHouse](https://github.com/Insektaure/pkHouse)**: used to check game IDs.
- **M PLUS Rounded 1c** (SIL OFL), and **stb_truetype** and **stb_image** (public domain / MIT).

Pokémon images are not in this repository. The build downloads them from PKHeX and [PokeAPI](https://github.com/PokeAPI/sprites). They belong to Nintendo, Creatures and GAME FREAK, and end up inside the `pksm.nro` you build.
