#!/bin/bash
# pico-heroes3 - build for one board: ./build.sh [BOARD|all] [-clean] [-uart|-usb]
#   BOARD: DV M1 M2 Z0 OL (default DV); -slow: 252 MHz instead of the board's 504
# Output: build-<board>/<board>_heroes3-test.uf2
# PICO_SDK_PATH and PICO_TOOLCHAIN_PATH win over what is found in ~/.pico-sdk.
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")"
BOARDS="DV M1 M2 Z0 OL"
BOARD=DV; CLEAN=0; CONSOLE=""; SLOW=0
for a in "$@"; do
    case $a in
        -clean) CLEAN=1 ;;
        -uart) CONSOLE="-DFRANK_CONSOLE=uart" ;;
        -usb) CONSOLE="-DFRANK_CONSOLE=usb" ;;
        -slow) SLOW=1 ;;
        -h|--help) sed -n 2,5p "$0"; exit 0 ;;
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
    cmake -S . -B "$B" -G Ninja -UFRANK_USB_HOST -DFRANK_BOARD="$b" -DH3_SLOW=$SLOW $PT $CONSOLE ${MURR_SDK:+-DMURR_SDK=$MURR_SDK}
    cmake --build "$B" --target test
    ls -1 "$B"/*.uf2
done
