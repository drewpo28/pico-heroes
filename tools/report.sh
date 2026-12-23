#!/bin/bash
# What the test said, read from the board's memory: tools/report.sh [BOARD]
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")/.."
ELF=$(ls build-$(echo "${1:-DV}" | tr A-Z a-z)/*_heroes3-test.elf)
P=$HOME/.pico-sdk; T=$(ls -d "$P"/toolchain/14_3* | tail -1)/bin; O=$(ls -d "$P"/openocd/* | sort -V | tail -1)
A=0x$("$T"/arm-none-eabi-nm -C "$ELF" | awk '/\(anonymous namespace\)::report$/ {print $1; exit}')
F=$(mktemp); trap 'rm -f "$F"' EXIT
"$O"/openocd -s "$O"/scripts -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" -c "init; targets rp2350.cm0; dump_image $F $A 6000; shutdown" > /dev/null 2>&1
tr -d '\0\r' < "$F"
