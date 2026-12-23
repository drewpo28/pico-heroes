#!/bin/bash
# Build the memory bench: host/build.sh -> build-host/h2 (needs g++, SDL2 headers; host/README.md)
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")/.."
O=build-host; R=${H2_ROOT32:-$PWD/$O/root}; export H2_ROOT32=$R
V=$(g++ -dumpversion | cut -d. -f1)
[ -d "$R/usr/lib32" ] || host/toolchain32.sh
make -j"$(nproc)" -f host/Makefile O=$O > $O/make.log 2>&1 || { grep -E "error|Error" $O/make.log; exit 1; }
mapfile -t OBJ < <(find $O/fheroes2 $O/host -name '*.o')
# every SDL call that h2sdl.cpp does not answer returns 0
nm --undefined-only "${OBJ[@]}" | awk '/ U SDL_/{print $2}' | sort -u > $O/und
nm --defined-only $O/host/h2sdl.cpp.o | awk '/ T SDL_/{print $3}' | sort > $O/def
comm -23 $O/und $O/def | awk '{print "int " $1 "(){return 0;}"}' > $O/auto.c
host/cxx32.sh -x c -w -c $O/auto.c -o $O/auto.o
L=$(realpath "$R")
host/cxx32.sh -g -rdynamic "${OBJ[@]}" $O/auto.o -o $O/h2 -L"$R/usr/lib/gcc/x86_64-linux-gnu/$V/32" -L"$R/usr/lib32" \
    -Wl,--disable-new-dtags,-rpath,"$L/usr/lib32" -Wl,--dynamic-linker="$L/usr/lib32/ld-linux.so.2" -lz -lpthread
ls -l $O/h2
