# pico-heroes

Heroes of Might and Magic II, III and the beginnings of I and IV in one firmware for RP2350 boards with 8 MB of PSRAM, a microSD card
and HDMI, on top of [murr-sdk](https://github.com/rh1tech/murr). The start screen asks which one to play.

- **Heroes III** is an engine of our own: scenarios, campaigns, random maps, the tutorial; against the computer or
  several persons by turns at one board; towns, battles with spells and sieges, the sea, saved games, high scores.
- **Heroes II** is [fheroes2](https://github.com/ihhub/fheroes2) 1.1.18 with the port's changes.
- **Heroes IV** is an engine of our own too: a map with armies that walk, the fog, what is taken and visited, towns
  where one builds and hires, battles with spells and sieges, heroes who learn skills, who wear artifacts, against the computer's players or several persons by turns at one board, the campaigns, saved games, sounds, music and films. It needs 16 MB of flash.
- **Heroes I**, our own engine as well, plays its scenarios and campaigns: against the computer or several persons by turns at one board, with towns, battles, spells,
  sieges, ships, saved games and high scores. It needs 16 MB of flash too.

Sounds and music come through HDMI or the board's own output. What is missing, and what was seen on which board, is in the plans:
[Heroes I, III and IV](docs/plan.md), [Heroes II](src/heroes2/docs/plan.md).

**The original games' files are needed** (tried with GOG's editions: Heroes III Complete, Heroes II Gold, Heroes IV Complete, and with the Russian edition of Heroes IV; Heroes I from its CD of 1995). They are not in this
repository and must not be added to it. [Which ones, and where they go](#files-on-the-sd-card).

## Boards and firmware

| Board | | Firmware |
|---|---|---|
| `DV` | Pimoroni Pico DV Demo Base with a Pico Plus 2 | `build-dv/DVp2-pico-heroes.uf2` |
| `M1` | Murmulator 1.x | `build-m1/m1p2-pico-heroes.uf2` |
| `M2` | Murmulator 2.0 | `build-m2/m2p2-pico-heroes.uf2` |
| `Z0` | Waveshare RP2350-PiZero | `build-z0/z0p2-pico-heroes.uf2` |
| `OL` | Olimex RP2350pc | `build-ol/PCp2-pico-heroes.uf2` |

The games were played on `DV`; for the other boards the firmware is built.

To put it on a board: hold BOOTSEL while it is plugged in and copy the `.uf2` to the drive that appears, or `./flash.sh DV`.

The module on the board may have 4 MB of flash or 16. For **16 MB** take the file in the table. For **4 MB** take the one beside it that ends in
`-4mb.uf2`: it is the same without Heroes I and IV, which have no room there. With 16 MB Heroes II also keeps its unpacked pictures in the flash, so it waits
for the card less, and the clocks chosen in the board's settings are kept.

The USB port takes a mouse and a keyboard (a hub too).

## Files on the SD card

The card is FAT32 or exFAT. Each game needs only its own files; the others are then not to be chosen. Capital and
small letters in names are the same. Leave some 200 MB free: each game makes a swap file of 96 MB on the card; Heroes IV takes 350 MB.

```
/heroes1/
    data/                 HEROES.AGG
    maps/                 *.MAP
    sound/                *.82M
/heroes2/
    data/                 HEROES2.AGG, HEROES2X.AGG
    maps/                 *.MP2, *.MX2, *.H2C, *.HXC
    anim/                 *.SMK
    files/data/           resurrection.h2d
/heroes3/
    data/                 H3sprite.lod, H3bitmap.lod, H3ab_bmp.lod, Heroes3.snd, H3ab_ahd.snd, VIDEO.VID
    maps/                 *.h3m, Tutorial.tut
    mp3/                  *.mp3
/heroes4/
    data/                 *.h4r
    maps/                 *.h4c
```

### Heroes I

| | From the game's folder | To the card | |
|---|---|---|---|
| **needed** | `DATA/HEROES.AGG` (20 MB) | `/heroes1/data/` | pictures, texts |
| **needed** | `MAPS/*.MAP` (1.3 MB) | `/heroes1/maps/` | the maps |
| | `MAPS/CAMP1.CMP` to `CAMP9.CMP` | `/heroes1/maps/` | the campaigns |
| | `SOUND/*.82M`, on some CDs only | `/heroes1/sound/` | the music; the sounds are in `HEROES.AGG` |

### Heroes II

| | From the game's folder | To the card | |
|---|---|---|---|
| **needed** | `DATA/HEROES2.AGG` (41 MB) | `/heroes2/data/` | pictures, sounds, music |
| **needed** | `resurrection.h2d`, **not in the original game** | `/heroes2/files/data/` | fheroes2's own pictures. Take [`files/data/resurrection.h2d`](https://github.com/ihhub/fheroes2/tree/1.1.18/files/data) of fheroes2 **1.1.18**: one of another version may be refused. Without it the game does not start |
| **needed** | `MAPS/*.MP2` | `/heroes2/maps/` | the scenarios |
| | `DATA/HEROES2X.AGG` (2.5 MB), `MAPS/*.MX2` | `/heroes2/data/`, `/heroes2/maps/` | The Price of Loyalty and its scenarios |
| | `MAPS/*.H2C`, `MAPS/*.HXC` | `/heroes2/maps/` | the campaigns, of the game and of The Price of Loyalty |
| | `DATA/*.SMK`; on the CD also `HEROES2/ANIM/*.SMK` | `/heroes2/anim/` | the films |

The music is the MIDI in `HEROES2.AGG`; the `MUSIC/*.ogg` of GOG's edition are not played and need not be copied.

### Heroes III

| | From the game's folder | To the card | |
|---|---|---|---|
| **needed** | `Data/H3sprite.lod` (62 MB), `Data/H3bitmap.lod` (101 MB) | `/heroes3/data/` | pictures, texts, the campaigns of The Restoration of Erathia and Shadow of Death |
| **needed** | `Maps/*.h3m` (5 MB) | `/heroes3/maps/` | the scenarios |
| | `Maps/Tutorial.tut` | `/heroes3/maps/` | the tutorial |
| | `Data/Heroes3.snd` (42 MB), `Data/H3ab_ahd.snd` (1.5 MB) | `/heroes3/data/` | the sounds |
| | `Mp3/*.mp3` (76 MB) | `/heroes3/mp3/` | the music |
| | `Data/H3ab_bmp.lod` (42 MB) | `/heroes3/data/` | the campaigns of Armageddon's Blade |
| | `Data/VIDEO.VID` (600 MB) | `/heroes3/data/` | the films at the end of a game and in the campaigns |

Without the files that are not marked as needed the game goes on, only without what they give. Instead of the whole `VIDEO.VID` three films out of it
will do for the end of a game: `HSANIM.SMK`, `HSLOOP.SMK`, `LOSEGAME.SMK` (11 MB). `H3ab_spr.lod` and `H3ab_ahd.vid` are not used.

### Heroes IV

| | From the game's folder | To the card | |
|---|---|---|---|
| **needed** | `Data/*.h4r` but the two below (806 MB) | `/heroes4/data/` | pictures, texts, sounds |
| | `Data/music.h4r` (76 MB) | `/heroes4/data/` | the music |
| | `Data/movies.h4r` (58 MB; 88 in the Russian edition) | `/heroes4/data/` | the films |
| **needed** | `Maps/*.h4c` | `/heroes4/maps/` | the maps |

The first start unpacks the towns' pictures, which takes about a minute, and counts the films' colours, about two; that is done once more when `movies.h4r` is another one, or after a firmware that counts them differently.

### What the games write

| | |
|---|---|
| `/heroes2/files/save/`, `/heroes2/fheroes2.cfg` | Heroes II: saved games, settings |
| `/pico-heroes/saves/` | Heroes III: saved games; `Autosave` is written every day |
| `/pico-heroes/campaigns/` | how far each campaign has come |
| `/pico-heroes/scores.bin`, `triumphs.bin` | high scores, those of campaigns |
| `/heroes3/maps/random/` | random maps |
| `/pico-heroes/heroes1/` | Heroes I: saved games (`*.h1s`, `AUTOSAVE` each day, `SCENWNnn` before each next mission of a campaign), the options, the high scores |
| `/pico-heroes/heroes4.bin` | the unpacked pictures of Heroes IV, 256 MB; made again if deleted |
| `/pico-heroes/heroes4b.bin` | the same for the figures of its battles, 96 MB |
| `/pico-heroes/heroes4/` | Heroes IV: saved games (`*.h4s`); `Autosave This Turn` and `Autosave Last Turn` are written each morning; `best.bin` is the high scores, `won-NN.bin` the heroes of a won campaign, `films.bin` the colours of the films (made again if deleted). The PC's game cannot read them, nor we its |
| `/pico-heroes/start.page` | the start screen as it was the last time, 1 MB; made again if deleted |
| `/heroes2/swap.bin`, `/pico-heroes/swap.bin` | the swap files, 96 MB each; made again if deleted |

## Playing Heroes III

The right mouse button (a pad's West), held, tells what is under the pointer. Esc on the map opens System Options: speeds, sound, save, load. Short messages of places are shown in the box at the lower right for some seconds, a click on it ends one; "Messages in the corner" there brings their windows back.

| Key | |
|---|---|
| `V` `K` `Q` `P` | on the map: the world from above, the kingdom, the quest log, the puzzle |
| `C` | the hero's spells |
| `D` | dig for the grail: a whole day of the hero |
| Tab | on the map, in a town, in a battle: a line to type a code, Enter does it, Esc closes it |
| `T` `B` `G` `S` `H` | in a town: tavern, market, guild of magic, blacksmith, shipyard |
| Del | in the lists of saved games and of random maps: deletes the chosen one |
| `F` | figures: frames a second, memory |

Codes, the original's and VCMI's (all of them: `src/heroes3/core/cheats.inc`). A game with a code has no place among the high scores; with several players at one board there are none.

| Code | |
|---|---|
| `nwctheconstruct` | 100000 gold, 100 of each resource |
| `nwcwhatisthematrix`, `nwcignoranceisbliss` | the map is seen, is hidden |
| `nwczion` | all the buildings of the chosen town |
| `nwcthereisnospoon`, `nwclotsofguns` | all spells and 999 spell points; the war machines |
| `nwcnebuchadnezzar`, `nwcneo` | movement without end; the next level (`vcmilevel 3`, `vcmiexp 5000`) |
| `nwcfollowthewhiterabbit`, `nwcmorpheus` | luck, morale |
| `nwctrinity`, `nwcagents` | 5 archangels, 10 black knights in each empty slot |
| `vcmiarmy blackdragon 7` | any creature, by its name in one word or its number |
| `vcmiteleport 10 20` | the hero goes there; without numbers, to the pointer |
| `nwcoracle`, `nwcarchitect` | the obelisks, the Grail |
| `nwcredpill`, `nwcbluepill`, `vcmideathpunch` | the game is won, is lost; the battle is won |

- **Several persons at one board**: New Game, Multiplayer, their names; then a click on a player's flag in the
  options says who plays it. "Advanced Options" also sets each player's town, hero and bonus and the length of a turn.
- **Campaigns**: New Game, Campaign, one of the three games, one of its campaigns. A click on the map there or the up and down arrows
  choose the scenario, left and right the bonus. The game can be saved within a scenario as always.
  Campaigns by other authors are not played yet.
- **Random maps**: "Random Map" where a scenario is chosen, then BEGIN. "Show Random Maps" has those made before; games saved on
  a map that is deleted are lost with it.

## Playing Heroes IV

A click or a key ends a film: the logos at the start, the introduction (Options, Replay Cinematic shows it again).
The game opens with its main menu: New Game, then Scenarios, leads to the list of the card's maps; below are the campaigns of Winds of War, of The Gathering Storm and of the game itself, and the tutorial; Quit leads back to the start screen. What is grey is not there yet. In the list a click chooses one and tells of it, "Next" leads to who plays: the tick is on your colour, a click on the name beside it lets you type your own, the arrows beside a flag choose its towns, the two arrows below how hard
the game is, the picture beside them whether guarding creatures may leave their place. With more than one tick several persons play by turns: the screen is black until the next one clicks, and each sees only what is theirs. "Begin" begins it; the very first start takes a while longer, as pictures are unpacked onto the card.
A campaign tells its story before each map; its heroes go on to the next one with all they have learnt. The arrows there choose the difficulty, for each map anew.
A click chooses an army, another shows its way, a second one there sends it; the hourglass ends the day; the pointer tells what a click would do, and the number beside it how many days that takes; a click on a
town in the panel goes to it, one more into it, Esc comes back. The panel's top button, or Esc with no army chosen, opens the menu: load, save, restart,
or back to the main menu. `L` and `S` open the windows of saved games at once: a click chooses one, a second one right after it takes it; a name can be typed, and one is proposed.
In a town the scroll button, or a building, opens the game's windows: building, hiring, the tavern. The upper row is the garrison, the lower one the army at the gate: a click takes a
troop, another puts it down, Shift divides it, the two buttons move all. Enter and Esc answer a window; `1` to `9` open your towns.
A battle begins with an army one goes to, and with guards when one says yes. In it a click walks, strikes from the side of the pointer or shoots; `D` defends, `W` waits, `M` strikes hand to hand instead of shooting,
`A` lets the computer lead on (it may propose to surrender when all seems lost), `R` retreats to a town with the heroes alone, `S` surrenders: that costs gold, but the army keeps what is left of it. The buttons on the right do the same. `C` opens the spell book of the hero or the creature whose turn it is: a click on a spell, then on whom it is for; Esc takes it back.
A town or a garrison is stormed: a click on the gate strikes it, one on a tower of your own castle sends the creature up, where it is twice as strong. Your own creatures open the gate for themselves.
On the map `C`, or the button with the book, shows what the army's hero knows; a click on a spell for the map casts it: healing (it asks whom), Summon Ship, Town Gate, Pathfinding,
Visions, and Mire, which then wants an army near you (the right button takes it back). A click on another hero's ring in the panel opens that hero's book.
The right button on an army, on the map or in the panel, tells what is known of it: a hero's Scouting or Visions tells more. A click on a town's guild shows what it teaches: heroes learn it when they come in, as far as their skills allow.
Shrines teach one spell each. The arrows turn the pages.
`A` opens the army's window: choose a hero, take an artifact with a click and put it where it is worn, or into the pack; the right button tells what it does. Potions are drunk and scrolls read there or in battle, from the spell book. When one of your armies
goes to another one, both are shown, and troops and artifacts go from one to the other. Smithies, in towns and on the map, sell artifacts: click one, then `B` or the button with the coins buys it for the chosen hero.
With enough experience a hero reaches a new level and is offered up to three skills: a click, the arrows or `1` to `3` choose one, the tick or Enter takes it, the right button tells what a skill does. What it leads to, a new class or spells, is told.
Schools, universities, altars and huts teach skills, a town's seminary or university too (click the building): choose the hero and the skill, `B` or the button with the cap buys the lesson, the right button tells what the skill does.
Before a battle with a much weaker army a hero with Charm or Diplomacy may win some of it over: the window tells who would come and for how much.
What the map tells is shown when it happens; a long text has more than one page, OK turns it. Seer's huts and quest guards say what they want, and take it when an army brings it; whoever sits in a prison joins the army that opens it.
At the end of the day the computer's players have their turns; what you can see of them is shown, and when one attacks you, you command the right side of the field. When two persons meet, each leads their own side at the same screen. Who has neither a town nor an army left has lost;
the last one left has won, or who alone has held towns for three days: each morning tells how many are left. Then the film of the victory, the score and the table of the best.
`K` shows your kingdom: the land with your income a day, the towns, the heroes, the armies, by the tabs at its side; a click chooses one, a second one right after it opens the town or takes the army. The right button on
the income tells where it comes from. `Q` opens the quest log: what seers and guards have asked for, and the tents whose keys you have; a click on the small map shows the place.
`I` tells of the scenario: its description, how it is won and lost, the teams, the difficulty; `G` opens the thieves' guild, which compares the towns, armies and incomes of all players. All four are in the game's menu too.
A won game is given a score; type a name, and if it is among the best it stands in the table, which the main menu shows too (Options, High Scores). Who has lifted the fog gets no score.
`M` opens the market, `P` the oracles' map, `O` the settings (how fast armies go, sounds and music, a reminder before the day ends), `D` digs for the grail where the chosen army stands; the panel's second button opens the game's menu. Lairs are fought for what they have gathered, dwellings and taverns on the map sell whom
they have, a vein becomes a mine for gold and materials; an army hides in a sanctuary until you click it there.
In a town with the caravans' building, caravans bring troops from another town of yours or from a dwelling you own on the map; `W` shows all that are on their way. The portrait in the town chooses the hero who governs it: he need not be there. An army that enters an ally's town can send its troops from there by caravan.
An army that comes to a mine or a pass of yours can leave troops there as guards, and fetch them again.
Who wins a battle is shown the artifacts of the beaten heroes and gives them to heroes of the army. Heroes who are beaten and do not flee sit in a town's prison until their player takes that town; the prison's building shows who is there, and lets your own out if there was no room before.
In a battle the button with the screen, or `O`, sets how fast it goes and what is told, also that battles are only decided and not shown.
`V` opens the view of the world: the buttons at its right, or `1`, `2` and `4`, choose how large it is, the mouse drags it, a click on the small map goes there, `U` shows the other level. `R` gives resources to an ally, `T` shows once more
what the others did in their last turn, as far as you saw it; Esc ends that. All three are in the game's menu too.
The settings have a button "Board": the line with frames per second, processor and memory at the top (`F` or `F12` switches it for a while), the brightness, the mouse, the sound's output, the clocks, the date.
`N` leads back to the main menu, Tab shows the map on the whole screen, Shift and `V` lifts the fog.

## Heroes I, as far as it is

The game opens with its main menu: a new game with difficulty, opponents, colour and map, for one or for two to four persons by turns; a saved game; the high scores; `QUIT` leads back to the start screen.
On the map the mouse at the sides or the arrows scroll it, a click on the small map goes there.

- A click on the map shows the way there, green as far as today's movement goes; a second click on the same place sends the hero. A click while he walks stops him.
- The lists on the right choose a hero or show a town; a second click on the town, or a hero who comes there, leads into it. The arrows beside a list scroll it. A click on the chosen hero, or Enter, opens his screen: skills, army, artifacts, spell book.
- A click on another hero of yours leads to him, and they exchange creatures and artifacts; Shift held divides a troop. The button with the head, or `H`: the next hero that can go; the horse, or Space: the hero goes on.
- The hourglass, or `E`: the other players' turns and the next day; it asks first while a hero can still move. The window below shows whose turn it is. If one of them attacks, you command the right side of the field.
  Who has no town for seven days loses his heroes; the last player left has won. A click on the window below: the army, the resources, the date.
- The right button held tells what a place, a hero, a town or a button is.
- The button with the flag, or `O`: the options, with the view of the world (`M`) and the hero's spells for the map (`C`). A click on a spell casts it, the right button tells what it does; Dimension Door then asks where to.
- An obelisk uncovers a part of the map of the ultimate artifact's place: `P`, or the options. A hero who has not walked today digs where he stands: `D`, or the options. The button with the castle, or `K`: a summary of your kingdom.
- The disk, or Esc: new game, load, save, quit, and the options for speed, path, autosave and the others' moves. The game saves itself each day as `AUTOSAVE`.
- `V` lifts the fog.

In a town a click on a building enters it. In the castle one building a day is built, and heroes are hired when nobody stands at the gate; a tent becomes a castle first. Creatures are hired in their dwellings and
come to the garrison, the upper row; the lower one is the hero at the gate. Creatures are moved between them as in the meeting, Shift divides them. The mages' guild sells the spell book and teaches its spells,
the well shows how all dwellings grow, the thieves' guild compares the players. The right button held tells about a building or a creature, Esc leads out.

A monster, another player's hero beside the way or a foreign town's garrison means a battle; some monsters offer to join instead.

- In a battle a click moves the creature whose turn it is, strikes or shoots; the pointer shows which. The right button held on a creature tells about it.
- `AUTO`, or `A`, lets the computer play on; `SKIP` passes the turn. A click on the hero's tent opens the options with the retreat and the spells.
- `C` opens the book at once: a click on a spell, then on whom it is for; the right button or Esc takes it back. A hero casts once a round, and each spell only as many times as the book says; the mages' guild of a town of yours fills it up again.

- A castle is stormed: its garrison stands behind a wall, a hero in the gate leads it. The attacker's catapult throws at the wall each round; who does not fly goes through the holes. The tower shoots once a
  round, harder the more is built in the town, and the wall covers those behind it from arrows. A town that is still a tent has no walls and fights in the open field.

In a town by the sea the dock builds ships, for 1000 gold and 10 wood each; a new one lies before the gate. A hero goes aboard and ashore as he goes anywhere else, by two clicks, and either ends his day. A lighthouse
of yours lets your ships go further; a whirlpool leads to another one and may cost some creatures.

A hero who loses is gone; one who retreats waits in the towns to be hired again. He can also surrender to another hero: for half of what his army cost he keeps it, till the week is over.
In a town of your own there is no retreat.

## Build

```
git submodule update --init
./build.sh DV            # all the games, starts at 252 MHz, flash and PSRAM at 63
./build.sh DV -fast      # starts at the board's 504 MHz
./build.sh DV test       # the test -> build-dv/dv_heroes3-test.uf2
./build.sh all           # every board
./flash.sh DV            # onto a board in BOOTSEL
```

The Pico SDK and the toolchain come from `PICO_SDK_PATH` / `PICO_TOOLCHAIN_PATH`, else from `~/.pico-sdk`, where the VS Code
extension puts them. The clocks can be changed in the board's settings on the start screen.

The console is on the debug UART of `DV` and `OL`; the others have none, its pins are PS/2's.

The version is `PORT_VERSION` in `CMakeLists.txt`, Heroes II's in `src/heroes2/CMakeLists.txt`.

In VS Code the default build task (Ctrl+Shift+B, or F7 if bound to
`workbench.action.tasks.build`) asks for the board and builds the games; the "Flash both games"
task puts them all on the board through a CMSIS-DAP probe. F5 flashes the chosen ELF and debugs it
(Cortex-Debug): `<board>_heroes.elf` is all of them with HoMM3's symbols. To debug HoMM2 flash that
once, then take `<board>_heroes2.elf` and choose HoMM2 on the start screen.

## Sources

- `src/heroes3/core`: Heroes III, portable: the formats (LOD, DEF, PCX, FNT, H3M), the palette, the sprite swap and cache, the rules, the screens.
- `src/heroes3/app`: the firmware with the start screen and Heroes III. `src/heroes3/board`: the core's platform on the board.
  `src/heroes3/two`: the jump to the other games. `src/heroes3/test`: the test firmware.
- `src/heroes2`: Heroes II: the engine (`fheroes2/`) and the port (`src/port/`).
- `src/heroes1`, `src/heroes4`: Heroes I and IV, each with a portable `core` and an `app`.
- `host/`: the cores and their tests on the PC. `tools/`: flashing, files to the card, tables.

## The test

A second firmware measures how fast the original's pictures are drawn from a swap file on the card. It needs `H3sprite.lod`,
`H3bitmap.lod` and the maps of Heroes III on the card. With the test running they can be put there through the debug probe (350 KB/s; what is there already is skipped):
`tools/put.py build-dv/dv_heroes3-test.elf /heroes3/data H3sprite.lod H3bitmap.lod`.

The test runs by itself at the start. The figures are on the screen, on the console
(`~C run~` repeats it) and in `/pico-heroes/test-<board>.txt`. After 30 seconds, or at once with
a key, the screens follow by turns; with the first input they stop changing.

| Key | |
|---|---|
| `1` `2` `3` `4`, Tab (pad: Start) | adventure map, town, battle, hero; the next one |
| `V` (pad: Select) | how 800x600 goes into 640x480: a window that follows the pointer, a window that moves at its edge, scaled 0.8 |
| `C` | the sprite cache: 512 KB, 1, 2, 4 MB |
| `N`, `U` | the next map; the underground |
| `F`, `R` | the figures at the top; the test again |
| mouse, arrows, pad | the pointer; the map scrolls at the screen's edges |

## Tests on the PC

`host/build.sh`, then `build-host/h3maps FILE.h3m...` and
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
random maps: `build-host/h3random DATA-DIR OUT-DIR [FIRST [COUNT [SIZE]]]`, each with a picture from above;
Heroes I: `build-host/h1map HEROES.AGG FILE.MAP...`, with `-walk` after one map its screen, with `-army` (then days, how many times larger the armies, a seed) its heroes at large, the places and the battles, with `-papers` the hero's screen and the meeting, with `-town` the towns, with `-magic` the spells of the map, with `-rivals` (then days, a seed, `1` for a first player who only sits there) the computer's players, with `-save` (then days, a seed) the saved games; `HEROES.AGG MAPS-FOLDER -menu` the menus, `HEROES.AGG FOLDER -sound` the sounds (it writes four test songs there);
`-rules` and `-arena` in the map's place after a `-` are battles by themselves, without and with the screen;
Heroes IV: `build-host/h4map DATA-DIR FILE.h4c... [MODE [NUMBERS]]`, with the modes that `CLAUDE.md` lists (`-visit`, `-rivals`, `-seat`, `-arena`, `-save` and the others; `DATA-DIR - -films SEED` the films, `DATA-DIR FILE.h4c -all OUT.ppm` the whole map as a picture); each ends with how many things were wrong. `PACK=FILE` and `OWN=FILE` name the files of unpacked pictures (some 220 MB each: runs at the same time need their own), `FILMS=FILE` keeps the films' colours as the board does, `PHRASE=KEY` prints the game's words for a key, `GIFTS=1` who carries artifacts when the map begins, `LIFT=1` paints without the fog.

## Licence

GPL-2.0-or-later ([LICENSE](LICENSE)). murr-sdk is MIT, zlib has its own.
What the files of Heroes I mean and some numbers of its rules come from [OpenHeroes1](https://github.com/sonchau-dev/openheroes1), MIT (`src/heroes1/LICENSE.openheroes1`).
The films' format of Heroes IV and the numbers of its tables (`src/heroes4/core/filmdata.h`) come from [FFmpeg](https://ffmpeg.org), LGPL-2.1-or-later.
Heroes of Might and Magic is a trademark of Ubisoft; this project has nothing to do with them.
