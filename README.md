# PKSM-NX

A Pokémon save manager for the Nintendo Switch, and a port in progress of [PKSM](https://github.com/FlagBrew/PKSM), the 3DS save manager by FlagBrew. It reads saves with FlagBrew's own [PKSM-Core](https://github.com/FlagBrew/PKSM-Core) and lays PKSM's two screens out as one.

**This is an unofficial, modified version.** It is not made or endorsed by FlagBrew, Nintendo, Creatures, GAME FREAK or The Pokémon Company. Please don't report its problems to FlagBrew.

**It can change saves, and that part is new.** Nothing is written until you choose Save. PKSM then:

1. checks that it can rewrite your untouched save byte for byte, and stops if it can't
2. opens the new save and compares it with what is on screen
3. stops if the game's save has changed since you opened it
4. backs up the old save to `/switch/pksm/backups` and checks the backup
5. writes the save, reads it back and compares, and puts the original back if anything differs

Keep a backup from a save manager such as JKSV too. Going online with edited Pokémon can get a console banned.

## What works (0.14)

- Getting the Pokémon pictures, and new versions of itself, over Wi-Fi
- Finding saves for every user on the console, and saves from older games copied to `/switch/pksm/saves`
- Adding a save from anywhere on the SD card with Y on the first screen, such as an emulator's. It is edited where it is, and X takes it off the screen again
- Each game's HOME Menu icon, or your own picture from `/switch/pksm/icons`, named after the save, such as `Black 2.png`
- Storage: your party and boxes beside a bank. Move, copy, release, swap boxes, select several at once (ZL) to move, copy, release or save to files, filter (ZR), search every box of the game and the bank, sort, and save a Pokémon to a file
- Banks: as many as you like, up to 500 boxes each, with names for banks and their boxes
- Bringing Pokémon from one game into another, where PKSM-Core knows the way. PKSM asks first
- New Pokémon in any empty slot, under the open save's own trainer name, ID, secret ID, gender and language
- Editor: species, form, nickname, level, gender, shiny, nature, ability, item, ball, IVs, EVs or effort levels, moves, trainer, language, where and when it was met, origin game, egg details, who it was traded to, Pokérus, Hidden Power, Tera types, Gigantamax and Dynamax level, alpha, size, mints, markings, contest stats, ribbons and marks, and the raw data
- Bag: add, remove and change amounts. Key items and similar are view only
- A Pokémon from another trainer is marked as traded when it goes into a game, as the games do it
- Tools: money, Battle Points, League Points or coins, trainer name and IDs, every TM, one of every Pokémon, complete the Pokédex, change many Pokémon at once, and add Pokémon files from `/switch/pksm/inject`
- Scarlet and Violet: unlock fly locations, TM recipes, clothing, ride upgrades and more
- Naming the game's own boxes
- Starting the game straight from PKSM, after saving (Y in the menu). Not yet tried on a console
- Scripts: FlagBrew's 990 scripts for older games, from Tools. Add your own `.c` or `.pksm` files to `/switch/pksm/scripts`. A script that fails or is stopped changes nothing
- Events: PKHeX's collection of event Pokémon for the open game
- Legality checks for one Pokémon or a whole box, by PKHeX's rules. PKHeX runs inside the app
- Make legal: finds a legal version and lists every change before you accept it
- Settings: restoring backups, names in six languages, and music from .mp3 files in `/switch/pksm/music`
- Controller and touch

Writing has worked on a console with real Violet, Shining Pearl, Legends: Arceus and Legends: Z-A saves. Every other game still needs someone to try it on a console, so keep a backup from your save manager too.

| Games | Tested with |
| --- | --- |
| Scarlet, Violet | A real Violet save, read and written on a Switch |
| Brilliant Diamond, Shining Pearl | A real Shining Pearl save, read and written on a Switch. A real Brilliant Diamond save on a computer, where thousands of random edits come out the same as in PKHeX |
| FireRed, LeafGreen, Sword, Shield | Made-up saves |
| Legends: Arceus, Legends: Z-A | Real saves, read and written on a Switch |
| Let's Go, Pikachu! and Eevee! | A real Eevee save on a computer. After 10,000 random moves no Pokémon is lost, and PKHeX finds nothing to tidy. Not yet written on a Switch |
| Older saves as files: Black, Black 2, X, Omega Ruby, Sun, Ultra Sun | Made-up saves |
| Other Gen 3, 4, 5, 6 and 7 saves as files | Not tested |
| Gen 1 and 2 | Made-up saves, looking only |

Limits for now:

- Gen 1 and 2 saves can be viewed and copied from.
- Let's Go keeps its Pokémon in one list without gaps, so they close up after a move. Party members also show in their box, with a P. Your partner can't leave your party or the game.
- A converted Pokémon has no Pokémon HOME record, so PKHeX may not call it legal.
- Pokémon from Legends: Arceus can go to Brilliant Diamond and Shining Pearl, but not the other way round yet.
- Eggs can be checked but not fixed.

Left out from the 3DS version: QR codes (the Switch has no camera), GPSS sharing, the four scripts that need a 3DS or a server, and menus in other languages.

## Legality checker

PKHeX itself runs inside the app, with mono-nx, so no computer is needed. The first check after opening PKSM-NX takes a few seconds longer. GitHub looks for a new PKHeX every day, and when one passes the tests it makes a new PKSM-NX with it on the Releases page. Games that PKSM-Core doesn't know yet still need work by hand. It needs the memory of a real game: open the Homebrew Menu by holding R while you start a game, not from the Album.

A computer on the same Wi-Fi can do it instead, which is also how versions without PKHeX inside work. Choose that in Settings. On a Mac, double-click `Legality Checker.command` and leave its window open. PKSM finds it by itself, or you can type its address in Settings. It answers only devices on the home network, and Pokémon never leave it.

Elsewhere, install .NET 10, put PKHeX 26.12.02 in `checker/pkhex`, and run `dotnet run -c Release --project checker`.

**Make legal** tries small repairs first. If those aren't enough, [Auto Legality Mod](https://github.com/santacrab2/PKHeX-Plugins) rebuilds the Pokémon from a real encounter with the same trainer. PKHeX has to call the result legal, or it isn't offered. Legal by PKHeX's rules doesn't mean safe online.

## Updates

When it opens, PKSM-NX looks on this repository's Releases page for a newer version, and offers to download it. The new one goes in when you close the app. The one before it is kept as `previous.nro.bak` in `/switch/pksm`; to go back, rename it to `pksm.nro` and put it in place of the new one. In Settings you can look by hand, or turn looking off. The app accepts an update only from GitHub, with its certificate checked, and only if the whole file matches its SHA-256 sum.

## Build it

You need a Switch running custom firmware to use the result.

**Ready made:** GitHub builds `pksm.nro` for every version. Download it from this repository's Releases page, and copy it into the `switch` folder of the SD card.

**Pokémon pictures** aren't included, because they belong to Nintendo and its partners. The first time it opens, PKSM-NX offers to download them over Wi-Fi: about 375 MB, once, straight from PokeAPI and PKHeX on GitHub. They take about 62 MB on the SD card. That screen shows how long it takes. You can choose to do it later, and it goes on from where it was. New versions of the app keep using them. Until they are there, the app shows initials.

The app knows each picture by the name git gives its contents, and keeps nothing that doesn't match, even if the console can't check GitHub's certificate. Without Wi-Fi on the Switch, make `art.pak` on a computer instead: double-click `Get Pokemon Pictures.command` on a Mac, or run `./tools/get_art.sh` elsewhere, and copy it into `/switch/pksm` on the SD card.

**On a Mac:** double-click `Build for Switch.command`. It walks you through installing [devkitPro](https://devkitpro.org), then makes `pksm.nro`.

**Anywhere else:** install devkitPro with the `switch-dev`, `switch-sdl2` and `switch-curl` packages, then:

    make

Copy `pksm.nro` into the `switch` folder on the SD card, and open it from the Homebrew Menu.

## Try it on a computer

On a Mac, double-click `Preview on Mac.command`. Elsewhere, install CMake and SDL2, then:

    cmake -B build-pc && cmake --build build-pc -j8 --target pksm
    cd build-pc/run && mkdir -p saves   # put copies of saves here, because Save changes them
    ./pksm

Arrows move, Return is A, Esc is B, X and Y are themselves, Q and W are L and R, minus and equals are ZL and ZR, and clicks work as taps.

## Credits and licence

PKSM-NX is free software under the GPLv3, see [LICENSE](LICENSE). PKSM-Core adds terms under section 7 of the GPL, stated at the top of its files, and they still apply to it. The other licences are in [romfs/licenses](romfs/licenses/NOTICES.txt), and are packed into the app. The app shows these credits under Settings.

**PKSM-NX**

- [technicalferdy](https://github.com/technicalferdy) started the project and leads it: what it does, how it looks, and testing it on a real Switch
- Claude, an AI assistant by Anthropic, wrote the code for it

**PKSM and PKSM-Core**, by [FlagBrew](https://github.com/FlagBrew)

- [Bernardo Giordano](https://github.com/BernardoGiordano), who created PKSM, with [piepie62](https://github.com/piepie62) and [Admiral-Fish](https://github.com/Admiral-Fish)
- Pk11 ([Epicpkmn11](https://github.com/Epicpkmn11)) for Gen 3 support, and [SNBeast](https://github.com/SNBeast) for Gen 1 and 2
- dsoldier for PKSM's graphics, which these screens are based on, and Subject21_J and everyone who submitted ideas for its icon
- FlagBrew's translators, contributors and supporters. PKSM's own [credits](https://github.com/FlagBrew/PKSM#credits) name many more

`core/` is PKSM-Core at `d9bca6fcdf` with these fixes, found by comparing it with PKHeX (`tests/compare_pkhex.cpp`) in December 2026:

- Scarlet, Violet and Z-A: species numbers from 917 up, gender, hyper training, and species data for regional forms
- Legends: Arceus: ball, level met, places and trainer gender positions, ribbons, and its own species data
- Sword and Shield: hyper training in stats. Let's Go: species data for forms
- Battle Points and coins in Gen 4 and 5: two bytes instead of four, so nothing beside them is overwritten
- Porygon in Sword and Shield, and the abilities and balls of Scarlet, Violet and Z-A

**Scripts**

- **[PKSM-Scripts](https://github.com/FlagBrew/PKSM-Scripts)** by SpiredMoth, trainboy2019, FM1337 and everyone who sent in scripts. `tools/import_scripts.py` copies them with the 3DS folders changed to the Switch's, and fixes the clock script for Ruby, Sapphire and Emerald
- **[picoc](https://gitlab.com/zsaleeba/picoc)** (BSD) by Zik Saleeba, Joseph Poirier and FlagBrew: runs the scripts. Changed here so a script can be stopped and can't write outside the save
- **[bzip2](https://sourceware.org/bzip2/)** by Julian Seward

**Legality, events and game data**

- **[mono-nx](https://github.com/exelix11/mono-nx)** (MIT) by [exelix11](https://github.com/exelix11): .NET for the Switch. It is what lets PKHeX run inside this app at all. Parts of it are adapted in `pkhex-app`. Built on [.NET and Mono](https://github.com/dotnet/runtime) (MIT) by the .NET Foundation and contributors, and [ICU](https://icu.unicode.org) by the Unicode Consortium
- **[PKHeX](https://github.com/kwsch/PKHeX)** (GPLv3) by [kwsch](https://github.com/kwsch) and contributors: the legality rules, the events, the Brilliant Diamond and Shining Pearl save layout, the Legends: Arceus stats, move PP, place names, how a trade is recorded, what Scarlet and Violet can unlock, which forms each game has, and the box sprite naming rules. Most of PKSM-Core is translated from it too
- **[Auto Legality Mod](https://github.com/santacrab2/PKHeX-Plugins)** 26.12.02 (MIT) by [Archit Date](https://github.com/architdate), kwsch, [santacrab2](https://github.com/santacrab2) and contributors: an unmodified copy is in `checker/automod`

**Inside PKSM-Core**

- **[memecrypto](https://github.com/FlagBrew/memecrypto)** (GPLv3) by [SciresM](https://github.com/SciresM), who also did much of the format research. It includes SHA-1 by Dr Brian Gladman, by way of [libsha1](https://github.com/dottedmag/libsha1), [tiny-AES](https://github.com/kokke/tiny-AES-c) by kokke, and [mini-gmp](https://gmplib.org) by Niels Möller and the GNU project
- **[PCG](https://github.com/imneme/pcg-cpp)** (MIT or Apache 2.0) by Melissa O'Neill and contributors

**Switch work and libraries**

- **[MonHex](https://github.com/9cs/MonHex)** (GPLv3) by 9cs: the Switch Makefile is adapted from it
- **[pkHouse](https://github.com/Insektaure/pkHouse)** (GPLv2) by Insektaure: used to check game IDs. None of its code is here
- **[devkitPro](https://devkitpro.org)** and **[libnx](https://github.com/switchbrew/libnx)** (ISC) by the devkitPro and switchbrew teams
- **[SDL2](https://libsdl.org)** (zlib) by Sam Lantinga and contributors, with Mesa and nouveau for graphics
- **[curl](https://curl.se)** (curl licence) by Daniel Stenberg and contributors, for downloading pictures and updates, with [zlib](https://zlib.net) by Jean-loup Gailly and Mark Adler
- **[stb_image, stb_image_write and stb_truetype](https://github.com/nothings/stb)** (public domain / MIT) by Sean Barrett and contributors
- **[dr_mp3](https://github.com/mackron/dr_libs)** (public domain / MIT-0) by David Reid
- **M PLUS Rounded 1c** (SIL OFL) by the Rounded M+ Project Authors

**Pictures**

Pokémon images are not in this repository. The build downloads them, and they end up inside the `pksm.nro` you build:

- The 3D pictures in the boxes and on the details panel are from Pokémon HOME, collected by [PokeAPI](https://github.com/PokeAPI/sprites) and contributors. `tools/forms.txt` matches them to each form
- Poké Balls, eggs, and sprites for the few forms with no 3D picture, from PKHeX. Its shiny sprites come from [pokesprite](https://github.com/msikma/pokesprite) (MIT) by msikma and contributors, and its Legends: Arceus sprites from the [National Pokédex Icon Dex](https://www.deviantart.com/pikafan2000/art/National-Pokedex-Version-Delta-Icon-Dex-824897934) by pikafan2000 and contributors

The Pokémon themselves, their names and their pictures belong to Nintendo, Creatures Inc., GAME FREAK inc. and The Pokémon Company.
