# pico-heroes3

Heroes of Might and Magic III on RP2350 boards with 8 MB of PSRAM, a microSD card and HDMI,
on top of [murr-sdk](https://github.com/rh1tech/murr).

A scenario can be played against the computer: the map, towns, heroes, battles with spells and sieges, the sea, saved games,
victory and defeat. The right mouse button (a pad's West), held, tells what is under the pointer. The original's sounds and music come through
HDMI or the board's own output (System Options, Esc); what is missing is in the plan. A second firmware measures how fast the original's pictures are drawn from a swap file on the card.

- `src/heroes3/core`: the formats (LOD, DEF, PCX, FNT, H3M), the palette, the sprite swap and cache,
  the rules, the screens. Portable.
- `src/heroes3/app`: the firmware with the game. `src/heroes3/test`: the test firmware. `host/`: the same core on the PC.

The plan and the measurements are in [docs/plan.md](docs/plan.md).

You need the original game's files (tried with GOG's Complete edition). They are not in this
repository and must not be added to it.

## Build

```
git submodule update --init
./build.sh DV            # both games -> build-dv/DVp2-pico-heroes.uf2, at 252 MHz, flash and PSRAM at 63
./build.sh DV test       # the test -> build-dv/dv_heroes3-test.uf2
./build.sh DV -fast      # starts at the board's 504 MHz
./build.sh all
./flash.sh DV            # onto a board in BOOTSEL
```

The USB port takes a mouse and a keyboard (a hub too). The console is on the debug UART of `DV` and `OL`;
the others have none, its pins are PS/2's.

Boards: `DV` (Pimoroni Pico DV Demo Base with a Pico Plus 2), `M1`, `M2` (Murmulator 1.x, 2.0),
`Z0` (Waveshare RP2350-PiZero), `OL` (Olimex RP2350pc).

The version is `PORT_VERSION` in `CMakeLists.txt`, HoMM2's in `src/heroes2/CMakeLists.txt`.

In VS Code the default build task (Ctrl+Shift+B, or F7 if bound to
`workbench.action.tasks.build`) asks for the board and builds both games; the "Flash both games"
task puts both on the board through a CMSIS-DAP probe. F5 flashes the chosen ELF and debugs it
(Cortex-Debug): `<board>_heroes.elf` is both games with HoMM3's symbols. To debug HoMM2 flash that
once, then take `<board>_heroes2.elf` and choose HoMM2 on the start screen.

## The test

Copy from the game's folder to the card:

| From | To |
|---|---|
| `Data/H3sprite.lod`, `Data/H3bitmap.lod` (171 MB) | `/heroes3/data/` |
| `Maps/*.h3m`, and `Maps/Tutorial.tut` for the tutorial | `/heroes3/maps/` |
| `Data/Heroes3.snd` (42 MB), and `Data/H3ab_ahd.snd` if there is one: the sounds; the game goes without | `/heroes3/data/` |
| `Data/H3ab_bmp.lod` (42 MB): the campaigns of Armageddon's Blade; the others are in `H3bitmap.lod` | `/heroes3/data/` |
| `Mp3/*.mp3`: the music; the game goes without | `/heroes3/mp3/` |
| `Data/VIDEO.VID` (629 MB; only for the films, at the end of a game and in the campaigns; it goes without) | `/heroes3/data/` |

Instead of `VIDEO.VID` single films out of it will do: `HSANIM.SMK`, `HSLOOP.SMK`, `LOSEGAME.SMK` (11 MB) for the end of a game. In a
campaign the voice and the text come without a film too.

Saved games are in `/pico-heroes3/saves/`: Esc on the map opens the menu to save and load, `Autosave` is written
every day. In the list Del deletes a game. `D` on the map digs for the grail: a whole day of the hero.
`V` on the map shows the world from above, `K` the kingdom, `Q` the quest log, `P` the puzzle; `H` in a town opens its shipyard.
The high scores are in `/pico-heroes3/scores.bin`, those of campaigns in `triumphs.bin`.

Campaigns: New Game, Campaign, one of the three games, one of its campaigns. A click on the map there or the up and down arrows choose the
scenario, left and right the bonus. How far a campaign has come is kept with each victory in `/pico-heroes3/campaigns/`, where the
scenarios' maps come too; the game can be saved within a scenario as always. Campaigns by other authors are not played yet.

Random maps: "Random Map" on the screen where a scenario is chosen, then BEGIN. The map is made from the game's own templates and
written to `/heroes3/maps/random/`; "Show Random Maps" has those made before, Del deletes the chosen one (games saved on it are lost with it).

"Advanced Options" on the screen of scenarios sets each player's town, hero and bonus and the length of a turn.
Several persons can play by turns at one board: New Game, Multiplayer, their names, then a click on a player's flag in the
options says who plays it.

Or through the debug probe, with the test running (350 KB/s; what is there already is skipped):
`tools/put.py build-dv/dv_heroes3-test.elf /heroes3/data H3sprite.lod H3bitmap.lod`.

The test runs by itself at the start. The figures are on the screen, on the console
(`~C run~` repeats it) and in `/pico-heroes3/test-<board>.txt`. After 30 seconds, or at once with
a key, the screens follow by turns; with the first input they stop changing.

| Key | |
|---|---|
| `1` `2` `3` `4`, Tab (pad: Start) | adventure map, town, battle, hero; the next one |
| `V` (pad: Select) | how 800x600 goes into 640x480: a window that follows the pointer, a window that moves at its edge, scaled 0.8 |
| `C` | the sprite cache: 512 KB, 1, 2, 4 MB |
| `N`, `U` | the next map; the underground |
| `F`, `R` | the figures at the top; the test again |
| mouse, arrows, pad | the pointer; the map scrolls at the screen's edges |

On the PC: `host/build.sh`, then `build-host/h3maps FILE.h3m...` and
`build-host/h3host DATA-DIR FILE.h3m OUT-DIR`; the list of scenarios: `build-host/h3choose DATA-DIR MAPS-DIR OUT-DIR`;
heroes, tavern and garrison: `build-host/h3heroes DATA-DIR FILE.h3m OUT-DIR`;
guilds of magic and the book: `build-host/h3magic DATA-DIR FILE.h3m OUT-DIR`;
battles: `build-host/h3battle DATA-DIR FILE.h3m OUT-DIR [FROM TO]`;
levels, skills and the hero's screen: `build-host/h3levels DATA-DIR FILE.h3m OUT-DIR`;
saved games: `build-host/h3save DATA-DIR MAPS-DIR FILE.h3m OUT-DIR`;
artifacts: `build-host/h3arts DATA-DIR FILE.h3m OUT-DIR`;
what is not seen yet: `build-host/h3fog DATA-DIR FILE.h3m OUT-DIR`;
places without a fight and their windows: `build-host/h3places DATA-DIR FILE.h3m OUT-DIR`;
places with a fight and with a key, events, the grail: `build-host/h3deeds DATA-DIR FILE.h3m OUT-DIR`;
boats, the sea and the spells for the map: `build-host/h3sea DATA-DIR FILE.h3m OUT-DIR`;
victories and defeats: `build-host/h3ends DATA-DIR FILE.h3m OUT-DIR`;
the computer players: `build-host/h3rivals DATA-DIR MAPS-DIR FILE.h3m OUT-DIR [DAYS]`;
wild creatures' tempers: `build-host/h3moods DATA-DIR FILE.h3m OUT-DIR`;
weeks, the towns' special buildings, specialties, the native ground: `build-host/h3rules DATA-DIR FILE.h3m OUT-DIR`;
the high scores and the films: `build-host/h3scores DATA-DIR OUT-DIR`;
the overview of the kingdom, quest log, puzzle, thieves' guild: `build-host/h3realm DATA-DIR FILE.h3m OUT-DIR`;
several persons at one board: `build-host/h3seats DATA-DIR MAPS-DIR FILE.h3m OUT-DIR [DAYS [PERSONS]]`;
the campaigns' screens: `build-host/h3camp DATA-DIR OUT-DIR`, and one campaign (0..19) from its beginning to its end, films too: `build-host/h3camp DATA-DIR OUT-DIR NUMBER [WAY]`;
sounds, music and the films' sound: `build-host/h3sound DATA-DIR MUSIC-DIR [OUT-DIR [FILE.h3m]]`;
random maps: `build-host/h3random DATA-DIR OUT-DIR [FIRST [COUNT [SIZE]]]`, each with a picture from above.

## Licence

GPL-2.0-or-later ([LICENSE](LICENSE)). murr-sdk is MIT, zlib has its own.
Heroes of Might and Magic is a trademark of Ubisoft; this project has nothing to do with them.
