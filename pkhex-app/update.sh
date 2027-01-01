#!/bin/bash
# Run by GitHub every day (.github/workflows/update.yml). Looks for a newer PKHeX, and moves PKSM-NX to it if the computer test passes with it.
# Changes the version numbers and nothing else. Writes version=... to $GITHUB_OUTPUT when there is something to build.
set -eo pipefail
cd "$(dirname "$0")/.."; OUT=${GITHUB_OUTPUT:-/dev/stdout}
tags() { git ls-remote --tags "https://github.com/$1.git" | sed 's|.*refs/tags/||; s/\^{}//' | grep -E '^[0-9]{2}\.[0-9]{2}\.[0-9]{2}$' | sort -uV; }
NOW=$(cat pkhex-app/VERSION); NEW=$(tags kwsch/PKHeX | tail -1)
if [ -z "$NEW" ] || [ "$(printf '%s\n%s\n' "$NOW" "$NEW" | sort -V | tail -1)" = "$NOW" ]; then echo "PKHeX $NOW is the newest."; exit 0; fi
echo "PKHeX $NEW is out. PKSM-NX has $NOW."
echo "$NEW" > pkhex-app/VERSION
# Auto Legality Mod has to fit PKHeX, so it moves along when it has a release of the same name.
if tags santacrab2/PKHeX-Plugins | grep -qx "$NEW"; then
  T=$(mktemp -d); git -c advice.detachedHead=false clone -q --depth 1 -b "$NEW" https://github.com/santacrab2/PKHeX-Plugins.git "$T/a"
  git rm -rq checker/automod/PKHeX.Core.AutoMod; cp -R "$T/a/PKHeX.Core.AutoMod" checker/automod/
  rm -f checker/automod/PKHeX.Core.AutoMod/PKHeX.Core.AutoMod.csproj # built as part of the checker instead
fi
./pkhex-app/build.sh "${1:-/work}" test
V=$(sed -n 's/.*"PKSM-NX \([0-9.]*\)".*/\1/p' src/app.hpp | head -1); W=${V%.*}.$((${V##*.} + 1))
sed -i "s/${V//./\\.}/$W/g" src/app.hpp src/screens.cpp src/main.cpp Makefile
sed -i "s/${NOW//./\\.}/$NEW/g" README.md
git add -A; git commit -qm "$W: PKHeX $NEW"; git push -q origin HEAD:main
echo "version=$W" >> "$OUT"; echo "PKSM-NX $W has PKHeX $NEW."
