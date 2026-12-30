#!/bin/bash
# Builds the PC checks into build-host/: h3maps (reads maps) and h3host (draws the screens).
set -e
cd "$(dirname "$0")/.."
mkdir -p build-host/z
for f in adler32 crc32 inffast inflate inftrees zutil; do
    [ -f build-host/z/$f.o ] || cc -O2 -w -c third_party/zlib/$f.c -o build-host/z/$f.o
done
[ -f build-host/z/dlmalloc.o ] || cc -O2 -w -include stddef.h -c murr-sdk/platform/dlmalloc_frank.c -o build-host/z/dlmalloc.o
CXX="c++ -std=c++17 -O2 -g -Wall -Wextra $H3_CXXFLAGS -Ithird_party/zlib"
# the core once, only what changed; other flags have a place of their own
O=build-host/o$(echo "$CXX" | cksum | cut -d' ' -f1)
mkdir -p $O
newest=$(ls -t src/heroes3/core/*.h src/heroes3/core/*.inc src/heroes3/board/*.h host/*.h 2>/dev/null | head -1)
todo=
for f in src/heroes3/core/*.cpp host/platform.cpp; do
    o=$O/$(basename "$f" .cpp).o
    [ "$o" -nt "$f" ] && [ "$o" -nt "$newest" ] || todo="$todo $f"
done
[ -z "$todo" ] || echo $todo | tr ' ' '\n' | xargs -P "$(nproc)" -I{} sh -c "$CXX -c {} -o $O/\$(basename {} .cpp).o"
all=
for f in src/heroes3/core/*.cpp host/platform.cpp; do all="$all $O/$(basename "$f" .cpp).o"; done
# source:program
for p in maps:h3maps h3host:h3host town:h3town start:h3start choose:h3choose heroes:h3heroes magic:h3magic battle:h3battle levels:h3levels save:h3save arts:h3arts fog:h3fog \
         places:h3places deeds:h3deeds ends:h3ends scores:h3scores sea:h3sea rivals:h3rivals moods:h3moods rules:h3rules realm:h3realm seats:h3seats camp:h3camp sound:h3sound random:h3random cheats:h3cheats room:h3room; do
    [ -f host/${p%:*}.cpp ] || continue
    echo "$CXX host/${p%:*}.cpp $all build-host/z/*.o -o build-host/${p#*:}"
done | xargs -P "$(nproc)" -I{} sh -c "{}"
# Heroes IV: reads and draws maps
if [ -d src/heroes4/core ]; then
    ls src/heroes4/core/*.cpp | xargs -P "$(nproc)" -I{} sh -c "o=$O/h4-\$(basename {} .cpp).o; [ \$o -nt {} ] && [ \$o -nt src/heroes4/core/h4.h ] && [ \$o -nt src/heroes4/core/battle.h ] && [ \$o -nt src/heroes4/core/arena.h ] && [ \$o -nt src/heroes4/core/table.h ] && [ \$o -nt src/heroes4/core/magic.h ] && [ \$o -nt src/heroes4/core/book.h ] && [ \$o -nt src/heroes4/core/save.h ] && [ \$o -nt src/heroes4/core/campaign.h ] && [ \$o -nt src/heroes4/core/trail.h ] && [ \$o -nt src/heroes4/core/files.h ] && [ \$o -nt src/heroes4/core/window.h ] && [ \$o -nt src/heroes4/core/skills.h ] && [ \$o -nt src/heroes4/core/lesson.h ] && [ \$o -nt src/heroes4/core/sheet.h ] && [ \$o -nt src/heroes4/core/script.h ] && [ \$o -nt src/heroes4/core/muster.h src/heroes4/core/figure.h src/heroes4/core/first.h src/heroes4/core/board.h src/heroes4/core/loading.h src/heroes4/core/hint.h src/heroes4/core/detail.h ] && [ \$o -nt src/heroes4/core/smith.h ] && [ \$o -nt src/heroes4/core/yard.h src/heroes4/core/begin.h ] && [ \$o -nt src/heroes4/core/front.h ] && [ \$o -nt src/heroes4/core/realm.h src/heroes4/core/renown.h src/heroes4/core/atlas.h ] && [ \$o -nt src/heroes4/core/numbers.h ] && [ \$o -nt src/heroes4/core/options.h ] && [ \$o -nt src/heroes4/core/sound.h ] && [ \$o -nt $newest ] || $CXX -c {} -o \$o"
    $CXX host/h4map.cpp $O/h4-*.o $all build-host/z/*.o -o build-host/h4map
fi
# Heroes I
if [ -d src/heroes1/core ]; then
    ls src/heroes1/core/*.cpp | xargs -P "$(nproc)" -I{} sh -c "o=$O/h1-\$(basename {} .cpp).o; [ \$o -nt {} ] && [ \$o -nt src/heroes1/core/h1.h ] && [ \$o -nt src/heroes1/core/battle.h ] && [ \$o -nt $newest ] || $CXX -c {} -o \$o"
    $CXX host/h1map.cpp $O/h1-*.o $all build-host/z/*.o -o build-host/h1map
fi
