#!/bin/bash
# The 32-bit C++ libraries (pointers of the chip's size) for the bench, from the
# distribution's packages (Debian, Ubuntu), unpacked into build-host/root: nothing is installed.
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")/.."
V=$(g++ -dumpversion | cut -d. -f1)
mkdir -p build-host/deb build-host/root
(cd build-host/deb && apt-get download "lib32gcc-$V-dev" "lib32stdc++-$V-dev" lib32gcc-s1 lib32stdc++6 lib32atomic1 \
    lib32gomp1 lib32ubsan1 lib32z1 lib32z1-dev libc6-dev-i386 libc6-i386)
for d in build-host/deb/*.deb; do dpkg -x "$d" build-host/root; done
