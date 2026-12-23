#!/bin/bash
# Builds the PC checks into build-host/: h3maps (reads maps) and h3host (draws the screens).
set -e
cd "$(dirname "$0")/.."
mkdir -p build-host/z
for f in adler32 crc32 inffast inflate inftrees zutil; do
    [ -f build-host/z/$f.o ] || cc -O2 -w -c third_party/zlib/$f.c -o build-host/z/$f.o
done
CXX="c++ -std=c++17 -O2 -g -Wall -Wextra $H3_CXXFLAGS -Ithird_party/zlib"
$CXX host/maps.cpp host/platform.cpp src/core/{lod,map,sprite,palette}.cpp build-host/z/*.o -o build-host/h3maps &
[ ! -f host/h3host.cpp ] || $CXX host/h3host.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3host &
$CXX host/town.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3town &
$CXX host/start.cpp host/platform.cpp src/core/{start,mainmenu,paint,dialog,lod,palette,sprite}.cpp build-host/z/*.o -o build-host/h3start &
$CXX host/choose.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3choose &
$CXX host/heroes.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3heroes &
$CXX host/magic.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3magic &
$CXX host/battle.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3battle &
$CXX host/levels.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3levels &
$CXX host/save.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3save &
$CXX host/arts.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3arts &
$CXX host/fog.cpp host/platform.cpp src/core/*.cpp build-host/z/*.o -o build-host/h3fog &
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do wait -n; done
