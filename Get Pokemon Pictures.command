#!/bin/bash
# Double-click to make art.pak, the Pokémon pictures for PKSM-NX. Copy it into the switch/pksm folder on the SD card.
cd "$(dirname "$0")" || exit 1
./tools/get_art.sh && cp romfs/art.pak art.pak && echo "Done. Copy art.pak into the switch/pksm folder on your SD card." || echo "THE PICTURES DIDN'T DOWNLOAD. Check your internet connection and try again."
echo "You can close this window."
