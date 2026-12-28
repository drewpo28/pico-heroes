# pico-heroes

Heroes of Might and Magic III (our own engine), II (fheroes2, `src/heroes2`), and the beginnings of IV and I (our own engines) as one RP2350 firmware on murr-sdk.
Read `docs/plan.md` first: the state, the numbers, the memory design, the stages.

- `src/heroes3/core` is portable and knows nothing of the board: the platform's part is at the top of
  `src/heroes3/core/h3.h`, done in `src/heroes3/board/platform.cpp` and `host/platform.cpp`.
- After a change in the core: `host/build.sh`, `h3maps` over all the maps, `h3host`, `h3town`, `h3start`, `h3choose`, `h3heroes`, `h3magic`, `h3battle`, `h3levels`, `h3save`, `h3arts`, `h3fog`, `h3places`, `h3deeds`, `h3sea`, `h3rivals`, `h3moods`, `h3rules`, `h3realm`, `h3seats`, `h3camp` (the screens, and each of the 20 campaigns), `h3ends`, `h3scores`, `h3sound`, `h3random`, `h3cheats`, `h3room` on the largest maps (Myth and Legend) and a look at
  their pictures; then `./build.sh all`. SRAM is nearly full: look at the RAM line.
- `src/heroes4` is Heroes IV, a map with armies that walk, fight, cast spells and storm castles, heroes who learn skills and cast on the map, the fog, the panel, towns, the computer's players and saved games, the maps' scripts, creature banks and the other places, artifacts, governors and caravans, a new game with difficulty and allies, settings, prisons, armies that roam, sound and music so far: after a change `h4map` over all its maps (`-walk`, `-army`, `-visit`, `-events 2`, `-towns 16`, `-seat 60`, `-rivals 28` with an odd and an even seed, `-save 8`), the six towns (`-town`), `-battle 100`, `-arena 8` (`WALLS=5`: only sieges; `OWN` and `PACK`: files of its own for each run at the same time), `-spells`, `-book 60` and `-files 100` on some maps, `-skills 20`, `-lessons 100`, `-joins 60`, `-charms 45`, `-muster 30`, `-shops 20`, `-shade 40`, `-caravans 60`, `-yield 40` over all, `-sounds 0` and `-options 300` on some, `MAPS-DIR -begin 700` with some seeds (`LEVEL`, `ROAMS`: how a game begins), then `./build.sh all heroes4` (`docs/plan.md`, "Heroes IV").
- `src/heroes1` is Heroes I, heroes that walk its maps, visit places, fight, cast spells, storm castles, sail, towns, the computer's players, the menu, saved games and sound so far: after a change `h1map` over all its maps, `-walk`, `-army - 28`, `-army - 28 15`, `-papers 100`, `-town 25`, `-magic 100` (the obelisks and digging too) and `-rivals 112` (then a seed, and `1` for a first player who only sits there) and `-save 40` over each, `MAPS-DIR -menu 1500`, `EMPTY-DIR -sound`, `-sprites`, `-rules 20000` and `-arena`, then `./build.sh all heroes1`.
- `src/heroes3/app` is the firmware (start page, HoMM3), `src/heroes3/two` the jump to the other images: HoMM2 (`src/heroes2/`), HoMM4 (target `heroes4_image`), HoMM1 (`heroes1_image`), `src/heroes3/test` the speed test.
- Licence GPL-2.0-or-later. Do not copy code from GPL-3.0 projects (frank-diablo). Game data
  (LOD, H4R, maps, music, sounds, video) never enters the repository.
- No DMA to or from PSRAM while the picture runs. What core 1 calls from the scanout is in SRAM.
- Every finding is marked `hw-confirmed <date>` (and on what board) or `NOT hw-tested`.
