#!/bin/bash
# Compiles PKHeX ahead of time for the Switch with mono-nx (github.com/exelix11/mono-nx). Runs on GitHub: see .github/workflows/pkhex.yml.
# Usage: build.sh <folder to work in>. Leaves pkhex-test-mixed.nro and pkhex-test-full.nro there.
set -eo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); W=$(mkdir -p "$1" && cd "$1" && pwd); cd "$W"
PKHEX=${PKHEX:-26.12.02}; MONO=285b277
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 DEVKITPRO=/opt/devkitpro
git clone -q https://github.com/exelix11/mono-nx.git mono-nx && git -C mono-nx checkout -q $MONO
curl -sfL "$(curl -sf https://api.github.com/repos/exelix11/mono-nx/releases | python3 -c 'import json,sys; print([a["browser_download_url"] for r in json.load(sys.stdin) for a in r["assets"] if "sdk" in a["name"].lower()][0])')" -o sdk.zip
(cd mono-nx && python3 -m zipfile -e ../sdk.zip . && chmod -R u+x dotnet_runtime/artifacts/bin/mono/linux.x64.Debug); rm sdk.zip
cd mono-nx && export MONO_NX_ROOT=$PWD/dotnet_runtime ICU_NX_INSTALL_DIR=$PWD/icu/libnx && cd ..

mkdir -p app && cp -R "$HERE/managed" app/ && git clone -q --depth 1 -b "$PKHEX" https://github.com/kwsch/PKHeX.git app/PKHeX
sed -i 's/net10\.0/net9.0/' app/PKHeX/PKHeX.Core/PKHeX.Core.csproj # the Switch runtime is .NET 9
cp "$HERE/Net9.cs" app/PKHeX/PKHeX.Core/
echo "== Building PKHeX $PKHEX"
dotnet build -c Release app/managed/program.csproj -v q 2>&1 | grep -E "error|Warn|Error|Elapsed" | sort -u | head -60; test -f app/managed/bin/Release/net9.0/program.dll
echo "== The same test on this computer"
dotnet app/managed/bin/Release/net9.0/program.dll | tee pc-result.txt

cd mono-nx/native/aot; rm -rf output managed/bin
R=$MONO_NX_ROOT; X=$R/src/mono/System.Private.CoreLib/src/ILLink
echo "== Trimming"
# Everything the program doesn't use is cut away, except from PKHeX itself.
dotnet "$R/artifacts/bin/Mono.Linker/Debug/net9.0/illink.dll" -x "$X/ILLink.Descriptors.xml" -x "$X/ILLink.LinkAttributes.xml" --feature System.Resources.UseSystemResourceKeys true \
  -d "$W/app/managed/bin/Release/net9.0/" -d "$R/artifacts/bin/mono/libnx.arm64.Debug/" -d "$R/artifacts/bin/runtime/net9.0-libnx-Debug-arm64/" --trim-mode link -a "$W/app/managed/bin/Release/net9.0/program.dll" -a "$W/app/managed/bin/Release/net9.0/PKHeX.Core.dll" > trim.log 2>&1 || { tail -40 trim.log; exit 1; }
grep -v "warning IL" trim.log | tail -5 || true
ls -la output; test -f output/PKHeX.Core.dll
sed -i 's/^;force_full_application/force_full_application/' romfs/aot_config.ini
cp "$HERE/source/pk.c" source/; cp source/main.c main.original; cp output/*.dll romfs/; cp "$ICU_NX_INSTALL_DIR/share/icu/77.1/icudt77l.dat" romfs/
export PATH=$PATH:$DEVKITPRO/devkitA64/bin
# "mixed" can interpret the odd method the compiler left out; "full" can't, but is simpler.
for KIND in mixed full; do
  echo "== Compiling for the Switch: $KIND"
  OPT=full,static; MODE=MONO_AOT_MODE_FULL; [ $KIND = mixed ] && { OPT=full,interp,static; MODE=MONO_AOT_MODE_INTERP; }
  rm -rf build output/*.o mono_aot.log
  for f in output/*.dll; do
    "$R/artifacts/bin/mono/linux.x64.Debug/cross/linux-x64/libnx-arm64/mono-aot-cross" --path=output/ --aot=$OPT,direct-icalls,direct-pinvoke,tool-prefix=aarch64-none-elf- "$f" > one.log 2>&1 || { tail -30 one.log; exit 1; }
    cat one.log >> mono_aot.log; echo "$(basename "$f"): $(grep -E '^Compiled' one.log)"
  done
  grep "Linking symbol:" mono_aot.log | sed "s/.*Linking symbol: '\([^']*\)'.*/STATIC_MONO_SYM(\1);/" > source/mono_symbols.h
  sed "s/MONO_AOT_MODE_FULL/$MODE/" main.original > source/main.c
  build() { make -j"$(nproc)" DEFINES="-DKIND='\"$KIND\"'" TARGET=pkhex-test-$KIND APP_TITLE="PKHeX test ($KIND)" APP_AUTHOR="PKSM-NX" APP_VERSION=3 > make.log 2>&1; }
  # The Switch runtime has no OpenSSL. PKHeX only needs it for whole saves and the internet, which PKSM-NX does by itself,
  # so those functions are filled in with ones that write down that they were called and do nothing.
  rm -f source/missing.c
  if ! build; then
    grep -oE "undefined reference to .[A-Za-z0-9_]+" make.log | sed 's/.* to .//' | sort -u > missing.txt || true
    [ -s missing.txt ] || { grep -E "error|rror:" make.log | head -20; tail -20 make.log; exit 1; }
    echo "Filled in: $(wc -l < missing.txt), $(sed 's/_.*//' missing.txt | sort | uniq -c | tr '\n' ' ')"; grep -v "^CryptoNative_" missing.txt || true
    { echo 'void pk_missing(const char*);'; while read -r n; do echo "long $n(void) { pk_missing(\"$n\"); return 0; }"; done < missing.txt; } > source/missing.c
    build || { grep -E "rror|undefined" make.log | head -30; tail -10 make.log; exit 1; }
  fi
  cp pkhex-test-$KIND.nro "$W/"
done
ls -l "$W"/*.nro
