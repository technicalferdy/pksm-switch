#!/bin/bash
# Double-click to run the legality checker for PKSM. Leave the window open while you use it. Log: checker-log.txt
cd "$(dirname "$0")" || exit 1
if [ "$(id -u)" = 0 ]; then echo "Please double-click this file instead of using sudo."; exit 1; fi
exec > >(tee checker-log.txt) 2>&1
finish() { echo; echo "$1"; echo "You can close this window."; sleep 1; exit "$2"; }
VERSION=$(cat pkhex-app/VERSION 2>/dev/null || echo 26.12.02)   # the PKHeX release whose rules are used
BREW=$(command -v brew || true)
for p in /opt/homebrew/bin/brew /usr/local/bin/brew "$HOME/.homebrew/bin/brew"; do [ -z "$BREW" ] && [ -x "$p" ] && BREW=$p; done
[ -n "$BREW" ] && export PATH="$(dirname "$BREW"):$PATH"
[ -x /usr/local/share/dotnet/dotnet ] && export PATH="$PATH:/usr/local/share/dotnet"
export DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
new_enough() { command -v dotnet >/dev/null && dotnet --list-sdks 2>/dev/null | awk -F. '$1 >= 10 { ok = 1 } END { exit !ok }'; }
if ! new_enough; then
  [ -z "$BREW" ] && finish "This needs .NET 10, free from https://dotnet.microsoft.com/download. Install it, then double-click this file again." 1
  echo "Installing .NET with Homebrew. This happens once."
  "$BREW" install dotnet || "$BREW" upgrade dotnet
  new_enough || finish ".NET 10 didn't install. Tell Claude, and it can read checker-log.txt." 1
fi
if [ "$(cat checker/pkhex/.version 2>/dev/null)" != "$VERSION" ]; then
  echo "Getting PKHeX $VERSION's rules. This happens once."
  T=checker/pkhex-new; rm -rf "$T"
  git -c advice.detachedHead=false clone -q --depth 1 --branch "$VERSION" --filter=blob:none --sparse https://github.com/kwsch/PKHeX.git "$T" && git -C "$T" sparse-checkout set PKHeX.Core \
    || finish "PKHeX didn't download. Check your internet connection and try again." 1
  echo "$VERSION" > "$T/.version"; rm -rf checker/pkhex checker/obj checker/bin; mv "$T" checker/pkhex || finish "PKHeX could not be put in place." 1
fi
echo "Preparing the checker"
dotnet build checker/checker.csproj -c Release -o checker/bin -v quiet --nologo || finish "THE CHECKER DIDN'T BUILD. Tell Claude, and it can read checker-log.txt." 1
echo; dotnet checker/bin/checker.dll; finish "The checker has stopped." 0
