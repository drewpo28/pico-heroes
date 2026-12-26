#!/bin/bash
# Puts the built images on the board through the debug probe, starts it:
#   tools/run.sh [BOARD] [both|heroes3|heroes2|heroes4|heroes1|heroes3-test]    (both: the whole firmware)
# tools/report.sh reads what the test said.
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")/.."
B=$(echo "${1:-DV}" | tr A-Z a-z)
case ${2:-both} in
    both) ELFS="build-$B/heroes2/${B}_heroes2.elf build-$B/${B}_heroes4_image.elf build-$B/${B}_heroes1_image.elf build-$B/${B}_heroes3.elf" ;;
    heroes2) ELFS="build-$B/heroes2/${B}_heroes2.elf" ;;
    *) ELFS="build-$B/${B}_$2.elf" ;;
esac
for f in $ELFS; do [ -f "$f" ] || { echo "no $f: ./build.sh $B" >&2; exit 1; }; C+=(-c "program $f verify"); done
O=$(ls -d "$HOME"/.pico-sdk/openocd/* | sort -V | tail -1)
"$O"/openocd -s "$O"/scripts -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" "${C[@]}" -c "reset run" -c shutdown 2>&1 | /usr/bin/grep -E "\*\*|Error"
