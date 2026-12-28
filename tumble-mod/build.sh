#!/bin/sh
# Builds the DLL and lays out Tumble, Netherite and the starter mod in OUT; pack.py zips it. Needs the SDK folder
# made from the game you play (PcGameBuild.h, libpcgame.a) and headers of the same source.
#   SDK=<native-sdk folder> SRC=<matching repo root> [OUT=dist/game] [EXTRA=-DTUMBLE_TEST] sh build.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)
REPO=$(cd "$HERE/.." && pwd -W 2>/dev/null || pwd)
B=$(cd "$SDK/.." && pwd -W 2>/dev/null || pwd)
A=${ANDROID_SDK:-$(cygpath -m "$LOCALAPPDATA")/Android/Sdk}
N=$A/ndk/30.0.16248370/toolchains/llvm/prebuilt/windows-x86_64/bin
CM=$A/cmake/3.31.6/bin
M=${MINGW:-C:/devkitPro/msys2/opt}
G=$M/lib/gcc/x86_64-w64-mingw32/16.1.0
OUT=${OUT:-$HERE/dist/game}
MODS=$OUT/Windows64/mods
T="--target=x86_64-w64-mingw32 --sysroot=$M/x86_64-w64-mingw32 -B$G -L$G -fuse-ld=lld"
FLAGS=$(grep -o 'DFLAGS=[0-9a-f]*' "$B/build.ninja" | head -1 | cut -d= -f2)
printf 'cmake_minimum_required(VERSION 3.20)\ninclude(%s/tools/pc/native-abi.cmake)\n' "$SRC" > "$B/abi.cmake"
"$CM/cmake.exe" -DROOT="$SRC/source" -DMODDIR="$HERE" -DSOURCES="$HERE/Tumble.cpp" -DFLAGS=$FLAGS \
    -DOUT="$B/tumble-abi.cpp" -P "$B/abi.cmake"
mkdir -p "$MODS/tumble/native" "$MODS/netherite" "$MODS/starter"
"$N/clang++.exe" $T -stdlib++-isystem $G/include/c++ -stdlib++-isystem $G/include/c++/x86_64-w64-mingw32 \
    -DBOOST_ENABLE_ASSERT_HANDLER -DBOOST_NO_EXCEPTIONS -DBOOST_SP_NO_SYNC -DMINECRAFT_PC -DNDEBUG \
    -D__BASE__=__FILE_NAME__ $EXTRA \
    -I"$SDK" -I"$SRC/source/platform/pc/overlay" -I"$SRC/source" -I"$SRC/build/deps/curl/include" \
    -I"$SRC/build/deps/stb" -I"$SRC/tools/build/third_party/rapidxml" -isystem "$SRC/build/deps/boost" \
    -isystem "$SRC/build/deps/lua" -isystem "$SRC/build/deps/zlib" -isystem "$SRC/source/platform/pc/compat/win32" -isystem "$B/wut-types" \
    -O2 -std=gnu++11 -fsigned-char -ffunction-sections -fdata-sections -fno-omit-frame-pointer -fshort-wchar \
    -frtti -fno-exceptions -fno-threadsafe-statics -Wno-c++11-narrowing -fno-delete-null-pointer-checks -w \
    -ffile-prefix-map="$SRC"=. -ffile-prefix-map="$HERE"=. -ffile-prefix-map="$B"=. -ffile-prefix-map="$M"=. \
    -static -shared -Wl,--image-base=0x30000000 -Wl,--disable-high-entropy-va \
    "$HERE/Tumble.cpp" "$B/tumble-abi.cpp" "$SDK/libpcgame.a" -o "$MODS/tumble/native/win64.dll"
rm -f "$MODS/tumble/native/win64.lib"
cp "$HERE/mod.json" "$MODS/tumble/"
cp -r "$REPO/netherite-mod/mod.json" "$REPO/netherite-mod/scripts" "$MODS/netherite/"
# the pictures are not in git
[ -d "$REPO/netherite-mod/textures" ] && cp -r "$REPO/netherite-mod/textures" "$MODS/netherite/" && for d in armor 1_2_2/armor; do
    mkdir -p "$MODS/netherite/assets/Common/res/$d"
    for n in 1 2; do
        cp "$REPO/netherite-mod/textures/netherite_layer_$n.png" "$MODS/netherite/assets/Common/res/$d/netherite_$n.png"
    done
done
cp -r "$REPO/tools/pc/lua-example/starter/." "$MODS/starter/"
echo "built $OUT"
