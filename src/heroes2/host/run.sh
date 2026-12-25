#!/bin/bash
# One map at one or more heap sizes: H2_DATA=<game folder> host/run.sh MAP DAYS [BYTES...]
#   the game folder holds data/, maps/ and fheroes2's files/; BYTES 0 = no limit
# Logs and screenshots: build-host/run/<map>-<bytes>/
# SPDX-License-Identifier: GPL-2.0-or-later
cd "$(dirname "$0")/.." || exit 1
[ $# -ge 2 ] && [ -d "$H2_DATA/maps" ] || { sed -n 2,4p host/run.sh; exit 1; }
MAP=$1; DAYS=$2; shift 2; [ $# = 0 ] && set -- 7864320
BIN=$PWD/build-host/h2
one() {
    local d=$PWD/build-host/run/${MAP%.*}-$1
    rm -rf "$d"; mkdir -p "$d"
    [ "$1" != 0 ] && export H2_HEAP=$1
    export HOME=$d H2_SHOTS=$d H2_EVERY=${H2_EVERY:-400} FHEROES2_DATA=$H2_DATA
    cd "$H2_DATA" && timeout "${H2_TIMEOUT:-600}" "$BIN" "maps/$MAP" "$DAYS" > "$d/log" 2>&1
    echo "rc $?" >> "$d/log"
}
for b in "$@"; do one "$b" & done; wait
for b in "$@"; do
    L=build-host/run/${MAP%.*}-$b/log
    if grep -q "^DONE" "$L"; then echo "$b: passed"; else echo "$b: FAILED"; grep -A14 OOM "$L" | c++filt | cut -c1-140; tail -1 "$L"; fi
    grep "^days" "$L" | cut -c1-200
done
