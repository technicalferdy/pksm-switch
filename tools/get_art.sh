#!/bin/bash
# Downloads the Pokemon artwork from PKHeX and PokeAPI, and packs it into romfs/art.pak.
# The images belong to Nintendo and its partners, so they are never part of this project's own files.
cd "$(dirname "$0")/.." || exit 1
# The number goes up when the pictures change, so an older set is replaced once.
SET=2; [ -f romfs/art.pak ] && [ "$(cat .art-version 2>/dev/null)" = "$SET" ] && [ "$1" != again ] && exit 0
T=art-download; mkdir -p $T
echo "Getting the Pokemon artwork: about 400 MB, once. It is shrunk to a much smaller file."
fetch() { # folder, address, then the parts to download
  local d=$T/$1 url=$2; shift 2
  [ -d "$d/.git" ] || git clone --depth 1 --filter=blob:none --sparse "$url" "$d" || return 1
  git -C "$d" sparse-checkout set --no-cone "$@"
}
I='/PKHeX.Drawing.PokeSprite/Resources/img'; H='/sprites/pokemon/other/home'
fetch pkhex https://github.com/kwsch/PKHeX.git "$I/Big Pokemon Sprites/" "$I/Big Shiny Sprites/" "$I/Artwork Pokemon Sprites/" "$I/Artwork Shiny Sprites/" "$I/ball/" || exit 1
fetch pokeapi https://github.com/PokeAPI/sprites.git "$H/*.png" "$H/shiny/*.png" "$H/female/*.png" "$H/shiny/female/*.png" || exit 1
[ -x $T/python/bin/python3 ] || python3 -m venv $T/python || exit 1
$T/python/bin/python3 -c 'import PIL' 2>/dev/null || $T/python/bin/python3 -m pip install -q --disable-pip-version-check pillow || exit 1
$T/python/bin/python3 tools/pack_art.py $T/pkhex $T/pokeapi romfs/art.pak || exit 1
echo "$SET" > .art-version
rm -rf "$T"   # only the downloads made above
