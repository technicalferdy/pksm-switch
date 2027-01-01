#!/bin/bash
# Double-click to build pksm.nro. Everything shown here is also saved to build-log.txt.
cd "$(dirname "$0")" || exit 1
# Started with sudo? Carry on as the normal user, so files don't end up belonging to the administrator.
if [ "$(id -u)" = 0 ] && [ -n "$SUDO_USER" ]; then
  chown -R "$SUDO_USER" . && exec sudo -u "$SUDO_USER" "./$(basename "$0")"
fi
# Take back anything an earlier sudo run left behind in this folder.
if [ -n "$(find . ! -user "$(id -un)" -print 2>/dev/null | head -1)" ]; then
  echo "Some files here belong to the administrator. macOS will ask for your password once to fix that."
  sudo chown -R "$(id -un)" . || { echo "Could not fix the file ownership. Tell Claude."; exit 1; }
fi
exec > >(tee build-log.txt) 2>&1
finish() { echo; echo "$1"; echo "You can close this window."; sleep 1; exit "$2"; }
export DEVKITPRO=/opt/devkitpro
echo "PKSM-NX: build started $(date)"; sw_vers 2>/dev/null; uname -m
if ! xcode-select -p >/dev/null 2>&1; then
  xcode-select --install
  finish "Apple's command line tools are missing. Finish the installer that just opened, then double-click this file again." 1
fi
PAC=$(command -v dkp-pacman || true)
for p in /usr/local/bin/dkp-pacman $DEVKITPRO/pacman/bin/dkp-pacman $DEVKITPRO/pacman/bin/pacman; do [ -z "$PAC" ] && [ -x "$p" ] && PAC=$p; done
if [ -z "$PAC" ]; then
  open "https://github.com/devkitPro/pacman/releases/latest"
  finish "devkitPro isn't installed yet. On the page that just opened, download devkitpro-pacman-installer.pkg, right-click it and choose Open. Then double-click this file again." 1
fi
echo "Using $PAC"
ready() { [ -x $DEVKITPRO/devkitA64/bin/aarch64-none-elf-g++ ] && [ -f $DEVKITPRO/devkitA64/base_rules ] && [ -f $DEVKITPRO/libnx/switch_rules ] && [ -f $DEVKITPRO/portlibs/switch/lib/libSDL2.a ]; }
if ! ready; then
  echo "Installing the Switch tools and SDL2. macOS will ask for your Mac password; nothing shows as you type it."
  sudo "$PAC" -Sy || finish "Could not reach devkitPro's download server. Tell Claude, and it can read build-log.txt." 1
  echo "Versions on offer for this Mac:"; "$PAC" -Ss 2>/dev/null | grep -iE '/(devkita64|libnx |switch-sdl2 |switch-curl |switch-tools )'
  if ! sudo "$PAC" -S --needed --noconfirm switch-dev switch-sdl2 switch-curl; then
    # "devkitA64" is only a list of parts. When it asks for parts newer than the Mac ones on
    # offer, install the parts by name and tell pacman not to insist on the list itself.
    echo; echo "The usual install didn't work. Installing the parts that are available for Mac instead."
    sudo "$PAC" -S --needed --noconfirm --assume-installed devkitA64=999 \
      devkita64-binutils devkita64-gcc devkita64-newlib devkita64-rules devkita64-cmake \
      general-tools switch-tools switch-cmake switch-pkg-config libnx switch-sdl2 switch-curl \
      || finish "The tools didn't install. Tell Claude, and it can read build-log.txt." 1
  fi
  ready || finish "The tools installed, but a file the build needs is missing. Tell Claude, and it can read build-log.txt." 1
fi
"$PAC" -Q 2>/dev/null | grep -iE '^(devkita64|libnx |switch-sdl2 |switch-curl )'
# Clear locked leftovers from an earlier build. Only the compiler's own .d and .o files in build/.
for f in build/*.d build/*.o; do [ -e "$f" ] && [ ! -w "$f" ] && rm -f "$f"; done
./tools/get_art.sh || echo "The new artwork did not download, so this build keeps the old pictures, or lettered discs if there are none. Run this again to retry."
[ romfs/art.pak -nt pksm.nro ] && rm -f pksm.nro # so new artwork gets packed in
mkdir -p romfs/i18n && for l in fre ger ita jpn spa; do cp -R "core/strings/$l" romfs/i18n/; done # names in other languages
# The name and version shown in the Homebrew Menu. The version comes from the app itself.
VERSION=$(sed -n 's/.*"PKSM-NX \([0-9.]*\)".*/\1/p' src/app.hpp | head -1)
rm -f pksm.nacp # so a new name or version is always packed in
make -k -j"$(sysctl -n hw.ncpu 2>/dev/null || echo 4)" APP_TITLE="PKSM-NX" APP_VERSION="${VERSION:-0}"
if [ $? -eq 0 ] && [ -f pksm.nro ]; then ls -l pksm.nro; finish "BUILD FINISHED. pksm.nro is ready in this folder." 0; fi
finish "BUILD FAILED. Tell Claude, and it can read build-log.txt." 1
