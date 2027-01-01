#!/bin/bash
# Compiles PKHeX ahead of time for the Switch with mono-nx (github.com/exelix11/mono-nx). Runs on GitHub: see .github/workflows/pkhex.yml.
# Usage: build.sh <folder to work in> test    only tests PKHeX on this computer, with the rules of the version in VERSION
#        build.sh <folder to work in>         makes the test apps there
#        build.sh <folder to work in> engine  makes what PKSM-NX needs to have PKHeX built in: engine/ (for the Makefile's PKHEX_NX) and romfs/pkhex
set -eo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); W=$(mkdir -p "$1" && cd "$1" && pwd); cd "$W"
PKHEX=${PKHEX:-$(cat "$HERE/VERSION")}; MONO=285b277
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 DEVKITPRO=/opt/devkitpro
mkdir -p app && cp -R "$HERE/managed" "$HERE/../checker" "$HERE/Net9.cs" app/ && git clone -q --depth 1 -b "$PKHEX" https://github.com/kwsch/PKHeX.git app/PKHeX
sed -i 's/net10\.0/net9.0/' app/PKHeX/PKHeX.Core/PKHeX.Core.csproj # the Switch runtime is .NET 9
cp "$HERE/Net9.cs" app/PKHeX/PKHeX.Core/
echo "== Building PKHeX $PKHEX"
dotnet build -c Release app/managed/program.csproj -v q 2>&1 | grep -E "error|Warn|Error|Elapsed" | sort -u | head -60; test -f app/managed/bin/Release/net9.0/program.dll
echo "== The same test on this computer"
dotnet app/managed/bin/Release/net9.0/program.dll | tee pc-result.txt

[ "$2" = test ] && exit 0

git clone -q https://github.com/exelix11/mono-nx.git mono-nx && git -C mono-nx checkout -q $MONO
curl -sfL "$(curl -sf https://api.github.com/repos/exelix11/mono-nx/releases | python3 -c 'import json,sys; print([a["browser_download_url"] for r in json.load(sys.stdin) for a in r["assets"] if "sdk" in a["name"].lower()][0])')" -o sdk.zip
(cd mono-nx && python3 -m zipfile -e ../sdk.zip . && chmod -R u+x dotnet_runtime/artifacts/bin/mono/linux.x64.Debug); rm sdk.zip
cd mono-nx && export MONO_NX_ROOT=$PWD/dotnet_runtime ICU_NX_INSTALL_DIR=$PWD/icu/libnx && cd ..
R=$MONO_NX_ROOT; X=$R/src/mono/System.Private.CoreLib/src/ILLink; export PATH=$PATH:$DEVKITPRO/devkitA64/bin
trim() { # folder of the program, folder for the result, more programs to keep whole
  local from=$1 to=$2; shift 2; local keep=(); for a in "$@"; do keep+=(-a "$from/$a"); done
  # Everything the program doesn't use is cut away, except from PKHeX itself.
  dotnet "$R/artifacts/bin/Mono.Linker/Debug/net9.0/illink.dll" -x "$X/ILLink.Descriptors.xml" -x "$X/ILLink.LinkAttributes.xml" --feature System.Resources.UseSystemResourceKeys true \
    -d "$from" -d "$R/artifacts/bin/mono/libnx.arm64.Debug/" -d "$R/artifacts/bin/runtime/net9.0-libnx-Debug-arm64/" --trim-mode link "${keep[@]}" -out "$to" > trim.log 2>&1 || { tail -40 trim.log; exit 1; }
  ls "$to" | wc -l
}
if [ "$2" = engine ]; then
  echo "== Building the engine"
  cp -R "$HERE/engine" app/ && dotnet build -c Release app/engine/program.csproj -v q 2>&1 | grep -E "error|Elapsed" | sort -u
  trim "$W/app/engine/bin/Release/net9.0" "$W/dll" program.dll PKHeX.Core.dll; test -f "$W/dll/PKHeX.Core.dll"
  N=mono-nx/native/shared; O=$W/engine; mkdir -p "$O"
  sed -i 's|return(void \*)console_update;|&\n    PK(pk_asked) PK(pk_answer)|; s|^void\* getsym_Internal|#define PK(f) else if (strcmp(name, #f) == 0) { extern void f(void); return (void*)f; }\n&|' $N/dl_shim.c; grep -q "PK(pk_asked)" $N/dl_shim.c
  for f in $N/core.c $N/dl_shim.c $N/dl_shim_dotnet.c $N/dl_shim_libnx.c $N/io_shims.c $N/io_util.c $N/third_party/ini/ini.c "$HERE/engine/engine.c"; do
    aarch64-none-elf-gcc -c -g -O2 -ffunction-sections -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -D__SWITCH__ -DU_DISABLE_RENAMING=1 -I$N -I$DEVKITPRO/libnx/include -I$DEVKITPRO/portlibs/switch/include \
      -I"$R/artifacts/bin/mono/libnx.arm64.Debug/include/mono-2.0" -I"$ICU_NX_INSTALL_DIR/include" "$f" -o "$O/$(basename "$f" .c).o"
  done
  rm -f "$O/libpkhexnx.a"; aarch64-none-elf-ar rcs "$O/libpkhexnx.a" "$O"/*.o
  L=$R/artifacts/obj/mono/libnx.arm64.Debug; M=$R/artifacts/bin/native/net9.0-libnx-Debug-arm64
  echo "-Wl,--whole-archive $O/libpkhexnx.a -Wl,--no-whole-archive $M/libSystem.IO.Compression.Native.a $M/libSystem.Globalization.Native.a $M/libSystem.Native.a $ICU_NX_INSTALL_DIR/lib/libicui18n.a $ICU_NX_INSTALL_DIR/lib/libicuuc.a $ICU_NX_INSTALL_DIR/lib/libicudata.a $L/out/lib/libmonosgen-2.0.a $L/out/lib/libmono-component-debugger-static.a $L/out/lib/libmono-component-diagnostics_tracing-stub-static.a $L/out/lib/libmono-component-hot_reload-stub-static.a $L/out/lib/libmono-component-marshal-ilgen-static.a $L/_deps/fetchzlibng-build/libz.a -pthread" > "$O/libs.txt"
  rm -rf "$HERE/../romfs/pkhex"; mkdir -p "$HERE/../romfs/pkhex"; cp "$W"/dll/*.dll "$ICU_NX_INSTALL_DIR/share/icu/77.1/icudt77l.dat" "$HERE/../romfs/pkhex/"; du -sh "$HERE/../romfs/pkhex"; exit 0
fi
echo "== Building the small one"
cp -R "$HERE/hello" app/ && dotnet build -c Release app/hello/program.csproj -v q 2>&1 | grep -E "error|Elapsed" | sort -u
echo "== Trimming"
trim "$W/app/hello/bin/Release/net9.0" "$W/dll-hello" program.dll
trim "$W/app/managed/bin/Release/net9.0" "$W/dll-pkhex" program.dll PKHeX.Core.dll; test -f "$W/dll-pkhex/PKHeX.Core.dll"

cd mono-nx/native; cp aot/romfs/aot_config.ini "$W/config.ini"; sed -i 's/^;force_full_application/force_full_application/' "$W/config.ini"
FLAG=; aarch64-none-elf-nm "$R/artifacts/obj/mono/libnx.arm64.Debug/out/lib/libmonosgen-2.0.a" 2>/dev/null | grep "T __libnx_exception_handler" && FLAG=-DNO_HANDLER
sed -i 's|return(void \*)console_update;|&\n    PK(pk_save) PK(pk_wait) PK(pk_kind) PK(pk_mark)|; s|^void\* getsym_Internal|#define PK(f) else if (strcmp(name, #f) == 0) { extern void f(void); return (void*)f; }\n&|' shared/dl_shim.c; grep -n "PK(" shared/dl_shim.c

one() { # kind, trimmed dlls, title
  local KIND=$1 DLL=$2 DIR=aot DEF="$FLAG -DKIND='\"$1\"'" EXTRA=(); echo "== For the Switch: $KIND"
  [ $KIND = 4-interpreter ] && { DIR=interpreter; DEF="$DEF -DPK_INTERP"; EXTRA=(ROMFS=romfs MONO_NX_USE_CIMGUI=0 MONO_NX_USE_SDL2=0); }
  cd $DIR; rm -rf build output romfs managed; mkdir -p output romfs; cp "$DLL"/*.dll output/; cp output/*.dll "$ICU_NX_INSTALL_DIR/share/icu/77.1/icudt77l.dat" romfs/; cp "$W/config.ini" romfs/aot_config.ini
  rm -f source/*.c source/mono_symbols.h; cp "$HERE"/source/*.c source/; : > mono_aot.log
  if [ $DIR = aot ]; then
    for f in output/*.dll; do
      "$R/artifacts/bin/mono/linux.x64.Debug/cross/linux-x64/libnx-arm64/mono-aot-cross" --path=output/ --aot=full,static,direct-icalls,direct-pinvoke,tool-prefix=aarch64-none-elf- "$f" > one.log 2>&1 || { tail -30 one.log; exit 1; }
      cat one.log >> mono_aot.log
    done
    grep "Linking symbol:" mono_aot.log | sed "s/.*Linking symbol: '\([^']*\)'.*/STATIC_MONO_SYM(\1);/" > source/mono_symbols.h; echo "$(wc -l < source/mono_symbols.h) parts compiled"
  fi
  build() { make -j"$(nproc)" DEFINES="$DEF" TARGET=pkhex-test-$KIND APP_TITLE="$3" APP_AUTHOR="PKSM-NX" APP_VERSION=4 "${EXTRA[@]}" > make.log 2>&1; }
  # The Switch runtime has no OpenSSL. PKHeX only needs it for whole saves and the internet, which PKSM-NX does by itself,
  # so those functions are filled in with ones that write down that they were called and do nothing.
  if ! build "$@"; then
    grep -oE "undefined reference to .[A-Za-z0-9_]+" make.log | sed 's/.* to .//' | sort -u > missing.txt || true
    [ -s missing.txt ] || { grep -E "rror" make.log | head -20; tail -20 make.log; exit 1; }
    echo "Filled in: $(wc -l < missing.txt), $(sed 's/_.*//' missing.txt | sort | uniq -c | tr '\n' ' ')"
    grep -vE "^(CryptoNative|NetSecurityNative)_" missing.txt && { echo "Those shouldn't be missing"; exit 1; }
    { echo 'void pk_missing(const char*);'; while read -r n; do echo "long $n(void) { pk_missing(\"$n\"); return 0; }"; done < missing.txt; } > source/missing.c
    build "$@" || { grep -E "rror|undefined" make.log | head -30; tail -10 make.log; exit 1; }
  fi
  cp pkhex-test-$KIND.nro "$W/"; aarch64-none-elf-nm -n -C pkhex-test-$KIND.elf | gzip -9 > "$W/symbols-$KIND.txt.gz"; cd ..
}
one 4-interpreter "$W/dll-pkhex" "PKHeX test 4"
ls -l "$W"/*.nro "$W"/symbols*
