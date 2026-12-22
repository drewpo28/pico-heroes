#!/bin/bash
# Puts the built image on the board through the debug probe, starts it: tools/run.sh [BOARD]
# tools/report.sh reads what the test said.
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")/.."
ELF=$(ls build-$(echo "${1:-DV}" | tr A-Z a-z)/*.elf | head -1)
O=$(ls -d "$HOME"/.pico-sdk/openocd/* | sort -V | tail -1)
"$O"/openocd -s "$O"/scripts -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" -c "program $ELF verify reset exit" 2>&1 | /usr/bin/grep -E "\*\*|Error"
