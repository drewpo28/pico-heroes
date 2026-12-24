#!/bin/bash
# The test driven from the PC through the debug probe, while it runs:
#   tools/remote.sh ELF move X Y | click X Y | hold X Y | key HID | wait MS | shot FILE.png
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
ELF=$1; shift
P=$HOME/.pico-sdk; T=$(ls -d "$P"/toolchain/14_3* | tail -1)/bin; O=$(ls -d "$P"/openocd/* | sort -V | tail -1)
sym() { "$T"/arm-none-eabi-nm "$ELF" | awk -v n="$1" '$3 ~ n {print "0x" $1; exit}'; }
R=$(sym '^h3remote$')
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
put() { echo "write_memory $R 32 [list $1 $2 $3 $4 [expr {[read_memory [expr {$R + 16}] 32 1] + 1}]]"; }
{
    echo "init"; echo "targets rp2350.cm0"
    while [ $# -gt 0 ]; do
        case $1 in
            move) put "$2" "$3" 0 0; shift 3 ;;
            click) put "$2" "$3" 0 0; echo "sleep 150"; put "$2" "$3" 1 0; echo "sleep 150"; put "$2" "$3" 0 0; echo "sleep 150"; shift 3 ;;
            hold) put "$2" "$3" 2 0; shift 3 ;; # the right button; move lets it go
            key) echo "set k [read_memory $R 32 2]"; put "[lindex \$k 0]" "[lindex \$k 1]" 0 "$2"; echo "sleep 100"; shift 2 ;;
            wait) echo "sleep $2"; shift 2 ;;
            shot) echo "dump_image $D/f $(sym '^h3screen$') 307200"; echo "dump_image $D/p $(sym '^h3rgb$') 768"; OUT=$2; shift 2 ;;
            *) echo "what is $1?" >&2; exit 1 ;;
        esac
    done
    echo "shutdown"
} > "$D/cmd.tcl"
timeout 50 "$O"/openocd -s "$O"/scripts -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" -f "$D/cmd.tcl" > "$D/log" 2>&1 || { tail -4 "$D/log" >&2; exit 1; }
[ -z "$OUT" ] || python3 - "$D" "$OUT" <<'PY'
import sys, zlib, struct
d, out = sys.argv[1:]
f, p = open(d + '/f', 'rb').read(), open(d + '/p', 'rb').read()
raw = b''.join(b'\0' + f[y * 640:y * 640 + 640] for y in range(480))
c = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', 640, 480, 8, 3, 0, 0, 0)) + c(b'PLTE', p) + c(b'IDAT', zlib.compress(raw)) + c(b'IEND', b''))
PY
