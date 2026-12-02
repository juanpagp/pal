#!/bin/sh
# Exercise a relocated SDK in a clean external source tree.
set -eu
sdk=$(cd "$1" && pwd)
graphics=$2
platform_sdl=$3
mode=$4
source_dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp -R "$sdk" "$work/sdk"
export PAL_SDK="$work/sdk"
mkdir "$work/app"
cp "$source_dir"/scene.cpp "$source_dir"/main.cpp "$source_dir"/xmake.lua "$source_dir"/CMakeLists.txt "$work/app/"
cd "$work/app"
if [ "$graphics" = y ]; then export CXX=clang++; fi
cmake -S . -B out -G Ninja -DCMAKE_PREFIX_PATH="$PAL_SDK" -DCMAKE_BUILD_TYPE="$mode"
if [ "$graphics" = y ]; then expected=ON; else expected=OFF; fi
if [ "$platform_sdl" = y ]; then expected_sdl=ON; else expected_sdl=OFF; fi
grep -Fqx "set(PAL_GRAPHICS $expected)" "$PAL_SDK/lib/cmake/PAL/PALFeatures.cmake"
grep -Fqx "set(PAL_PLATFORM_SDL $expected_sdl)" "$PAL_SDK/lib/cmake/PAL/PALFeatures.cmake"
cmake --build out
./out/scene-only
./out/consumer
xmake f -P . -y -m "$mode" --graphics="$graphics" --platform_sdl="$platform_sdl"
xmake -P . -y
xmake run -P . consumer
if [ "$graphics" = n ] && [ "$platform_sdl" = n ]; then
    if ldd out/consumer | grep -Ei 'SDL|filament|libGL|libvulkan|X11'; then exit 1; fi
    if nm -C "$PAL_SDK"/lib/*.a | grep -E 'filament::|SDL_(Init|Create)|vkCreateInstance'; then exit 1; fi
    if nm --defined-only "$PAL_SDK"/lib/*.a | grep -E ' [TW] main$'; then exit 1; fi
fi
