#!/bin/bash
# The port's changes to the engine: tools/engine-diff.sh [path to a fheroes2 clone]
# Without a clone it fetches upstream into build-upstream/.
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")/.."
COMMIT=6d8fbcea2a26b9960540ed03034206b42e20bfb7
SRC=${1:-build-upstream/git}
if [ ! -e "$SRC" ]; then
    git init -q "$SRC"
    git -C "$SRC" fetch -q --depth 1 https://github.com/ihhub/fheroes2.git $COMMIT
fi
rm -rf build-upstream/tree; mkdir -p build-upstream/tree
git -C "$SRC" archive $COMMIT src | tar x -C build-upstream/tree
diff -ru build-upstream/tree/src fheroes2/src | grep -v '^Only in ' || true
