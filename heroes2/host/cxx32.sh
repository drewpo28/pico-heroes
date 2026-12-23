#!/bin/sh
# g++ -m32 with the 32-bit libraries unpacked by toolchain32.sh (no root needed)
# SPDX-License-Identifier: GPL-2.0-or-later
R=${H2_ROOT32:-$(dirname "$0")/../build-host/root}
V=$(g++ -dumpversion | cut -d. -f1)
exec g++ -m32 -B"$R/usr/lib/gcc/x86_64-linux-gnu/$V/32/" -B"$R/usr/lib32/" \
    -isystem "$R/usr/include/x86_64-linux-gnu/c++/$V/32" -isystem "/usr/include/c++/$V" \
    -idirafter "$R/usr/include" -idirafter /usr/include/x86_64-linux-gnu "$@"
