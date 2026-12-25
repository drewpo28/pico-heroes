#!/bin/bash
# pico-heroes3 - put the image on a board in BOOTSEL: ./flash.sh [BOARD] [image.uf2]
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")"
IMG=${2:-$(ls -t build-$(echo "${1:-DV}" | tr A-Z a-z)/*-pico-heroes.uf2 2>/dev/null | head -1)}
[ -f "$IMG" ] || { echo "no image: ./build.sh ${1:-DV}" >&2; exit 1; }
T=$(command -v picotool || ls -d "$HOME"/.pico-sdk/picotool/*/picotool/picotool | sort -V | tail -1)
exec "$T" load -v -x "$IMG"
