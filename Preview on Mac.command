#!/bin/bash
# Double-click to run PKSM in a window on this Mac. The log is saved to preview-log.txt.
# It opens saves from the "saves" folder. Put copies there, because choosing Save changes them.
cd "$(dirname "$0")" || exit 1
if [ "$(id -u)" = 0 ]; then echo "Please double-click this file instead of using sudo."; exit 1; fi
exec > >(tee preview-log.txt) 2>&1
finish() { echo; echo "$1"; echo "You can close this window."; sleep 1; exit "$2"; }
echo "PKSM preview: started $(date)"; sw_vers 2>/dev/null; uname -m
if ! xcode-select -p >/dev/null 2>&1; then
  xcode-select --install
  finish "Apple's command line tools are missing. Finish the installer that just opened, then double-click this file again." 1
fi
BREW=$(command -v brew || true)
for p in /opt/homebrew/bin/brew /usr/local/bin/brew "$HOME/.homebrew/bin/brew"; do [ -z "$BREW" ] && [ -x "$p" ] && BREW=$p; done
[ -n "$BREW" ] && export PATH="$(dirname "$BREW"):$PATH"
if ! command -v cmake >/dev/null || ! command -v sdl2-config >/dev/null; then
  [ -z "$BREW" ] && finish "This needs Homebrew, a free Mac tool installer, from https://brew.sh. Install it, then double-click this file again." 1
  echo "Installing CMake and SDL2 with Homebrew"
  command -v cmake >/dev/null || "$BREW" install cmake || finish "CMake didn't install. Tell Claude, and it can read preview-log.txt." 1
  command -v sdl2-config >/dev/null || "$BREW" install sdl2 || finish "SDL2 didn't install. Tell Claude, and it can read preview-log.txt." 1
fi
./tools/get_art.sh || echo "The artwork did not download, so Pokemon will show as lettered discs for now."
P=(); [ -n "$BREW" ] && P=(-DCMAKE_PREFIX_PATH="$("$BREW" --prefix)")
cmake -S . -B build-mac "${P[@]}" && cmake --build build-mac --target pksm -j "$(sysctl -n hw.ncpu 2>/dev/null || echo 4)" \
  || finish "PREVIEW DIDN'T BUILD. Tell Claude, and it can read preview-log.txt." 1
mkdir -p saves; ln -sfn ../../saves build-mac/run/saves
echo; echo "Opening PKSM. Arrows move, Return is A, Esc is B, X and Y are X and Y, Q and W are L and R. Clicks work as taps."
(cd build-mac/run && ./pksm); finish "PKSM closed (code $?)." 0
