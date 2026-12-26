#!/bin/bash
# pico-heroes - build for one board: ./build.sh [BOARD|all] [-clean] [-fast] [TARGET]
#   BOARD: DV M1 M2 Z0 OL (default DV); -fast: starts at the board's 504 MHz instead of 252
#   TARGET: heroes (default: all the games), test (the measurements), heroes3, heroes2, heroes4 (a map and the towns),
#     heroes1 (the maps)
# The USB port is for a mouse and a keyboard; the console is on UART pins where PS/2 does not need them (DV, OL).
# Output: build-<board>/<name>-pico-heroes.uf2 (all the games, for 16 MB of flash) and <name>-pico-heroes-4mb.uf2 (without
#   HoMM4 and HoMM1; the name: DVp2 m1p2 m2p2 z0p2 PCp2), <board>_heroes3-test.uf2
# PICO_SDK_PATH and PICO_TOOLCHAIN_PATH win over what is found in ~/.pico-sdk.
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")"
BOARDS="DV M1 M2 Z0 OL"
BOARD=DV; CLEAN=0; FAST=0; TARGET=heroes
for a in "$@"; do
    case $a in
        -clean) CLEAN=1 ;;
        -fast) FAST=1 ;;
        heroes|heroes1|heroes2|heroes3|heroes4|test) TARGET=$a ;;
        -h|--help) sed -n 2,9p "$0"; exit 0 ;;
        -*) echo "no such option: $a" >&2; exit 1 ;;
        *) BOARD=$(echo "$a" | tr a-z A-Z) ;;
    esac
done

P=$HOME/.pico-sdk
newest() { ls -d "$@" 2>/dev/null | sort -V | tail -1; }
export PICO_SDK_PATH=${PICO_SDK_PATH:-$(newest "$P"/sdk/*)}
export PICO_TOOLCHAIN_PATH=${PICO_TOOLCHAIN_PATH:-$(newest "$P"/toolchain/14_3*)}
[ -f "$PICO_SDK_PATH/pico_sdk_init.cmake" ] || { echo "no pico-sdk: set PICO_SDK_PATH" >&2; exit 1; }
command -v cmake > /dev/null || PATH=$(newest "$P"/cmake/v3*/bin):$PATH
command -v ninja > /dev/null || PATH=$(newest "$P"/ninja/v*):$PATH
T=$(newest "$P"/picotool/*/picotool)
[ -n "$T" ] && PT="-Dpicotool_DIR=$T"
[ -f murr-sdk/cmake/board.cmake ] || git submodule update --init murr-sdk

[ "$BOARD" = ALL ] || BOARDS=$BOARD
for b in $BOARDS; do
    B=build-$(echo "$b" | tr A-Z a-z)
    [ $CLEAN = 1 ] && rm -rf "$B"
    case $b in
        DV|OL) IO="-DFRANK_CONSOLE=uart -DFRANK_USB_HOST=native" ;;
        Z0) IO="-DFRANK_CONSOLE=none -DFRANK_USB_HOST=both" ;;
        *) IO="-DFRANK_CONSOLE=none -DFRANK_USB_HOST=native" ;;
    esac
    cmake -S . -B "$B" -G Ninja -DFRANK_BOARD="$b" -UH3_SLOW -DH3_FASTEST=$FAST $PT $IO ${MURR_SDK:+-DMURR_SDK=$MURR_SDK}
    cmake --build "$B" --target $TARGET
    ls -1 "$B"/*.uf2
done
