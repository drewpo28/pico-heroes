# Plan

State on 2026-12-24: the formats, the four screens and the swap work on DV (hw-confirmed 2026-12-23,
seen as dumps of the picture's memory, not judged on a monitor). The builds for M1 M2 Z0 OL and the
252 MHz one are NOT hw-tested.

## Memory

SRAM, DV build: 446 of 480 KB, the screen being 300, the scaled picture's way back from colours to the
palette 32 (`blendTo`), the PIO video's tables 27, a band of the picture 16.

An 800x600 picture (469 KB) does not fit, so none exists: the screen is drawn in bands of 20 rows.

PSRAM holds the map, the sprites' tables (sizes, offsets) and a cache of frames. The pixels are in
**a swap file on the card**: on loading, each DEF is unpacked, its frames packed as rows of runs
and written there; drawing takes a frame from the cache or reads it, 2.5 KB on average.

One palette of 256 colours per screen is made from all that is on it (32-37 dB). Frames keep their
own palette's indices in the swap and get the screen's colours on the way into the cache.

### On the PC (NOT hw-tested)

All 159 maps of GOG's Complete are read to the end: at most 7009 objects, 841 kinds, 351 KB in
memory. The archives' directories take 305 KB.

| Screen | Sprites | Swap | PSRAM without the cache | While loading |
|---|---|---|---|---|
| Adventure, Myth and Legend | 564 | 5.4 MB | 2.0 MB | 2.5 MB |
| Adventure, Pandora's Box | 647 | 5.6 MB | 2.1 MB | 2.6 MB |
| Town | 2 | 0.6 MB | 0.9 MB | 2.6 MB |
| Battle, 14 stacks | 15 | 2.5 MB | 1.0 MB | 1.9 MB |
| Hero | 4 | 0.8 MB | 1.3 MB | 2.4 MB |

Scrolling over Myth and Legend. The card's time is a **model**: 0.9 ms a read and 3.8 MB/s.

| Cache | 8 px a frame: mean, worst | 32 px a frame: mean, worst |
|---|---|---|
| 4 MB | 0.4, 20 ms | 1.1, 56 ms |
| 2 MB | 0.5, 35 ms | 2.0, 60 ms |
| 1 MB | 2.2, 37 ms | 5.0, 77 ms |
| 512 KB | 8.9, 87 ms | 11.0, 95 ms |

So by the model 1-2 MB of cache are enough and 4 MB or more are left for the game itself.

### Known from pico-heroes2

DV at 504 MHz, hw-confirmed 2026-12-22 there: PSRAM reads 55 MB/s, writes 16 through the cache and
46 past it; the card reads 3.6-4.0 MB/s, a random 8 KB takes 2.9 ms. The test is built for the
same clocks; pico-heroes2 itself now starts at 252 MHz (`./build.sh DV -slow`).

### On the board (DV, 504 MHz, hw-confirmed 2026-12-23)

Myth and Legend, 16 px a frame; the card: 3.92 MB/s, a sprite of 2.5 KB in 1.04 ms. "Before" drew all
of the screen in every frame.

| | Scaled before: mean, worst | Scaled now: mean, worst | of it the card | Window |
|---|---|---|---|---|
| Adventure, cache 4 MB | 49.5, 76 ms | 15.5, 34 ms | 2.8 ms | |
| Adventure, cache 2 MB | 49.6, 74 ms | 15.5, 33 ms | 2.7 ms | 24.3, 42 ms |
| Adventure, cache 1 MB | 51.5, 78 ms | 16.9, 34 ms | 4.0 ms | |
| Adventure, 5 px a frame (a walking hero) | | 14.7, 27 ms | 2.6 ms | |
| Adventure, standing | | 3.5, 13 ms | 0.6 ms | |
| Adventure, all drawn anew | | 29.0, 45 ms | 0.1 ms | |
| Town, hero | 20.2, 27.9 ms | 0 when nothing changes | 0 | 8.0, 13.7 ms |
| Battle (all of it each time) | 23.3 ms | 23.5, 24 ms | 0 | 11.6, 26 ms |

How: the picture is kept. A scroll moves it (the view stands at multiples of 5 pixels, which are whole
pixels when scaled) and draws what came in; things whose frame changed mark 20x20 blocks to draw.
`h3host` checks 600 random steps against pictures drawn anew.

The swap file until 2026-12-23 had its table written before its end, without a flush: a reset between them
let the next sprites be written over others (seen on DV: red stripes for a hero). Now the end goes first
and each step is flushed; the format's mark is new, so an old file is packed anew once. The rebuilt file draws right (hw-confirmed 2026-12-23, DV); a reset that
surely hits the writing itself is NOT hw-tested.

The swap keeps what was packed (96 MB of file: all 2565 DEFs of the archive packed are 86):

| Loading | First time | Afterwards |
|---|---|---|
| Adventure map | 9.9 s | 2.1 s |
| Town | 1.8 s | 1.4 s |
| Battle | 3.4 s | 0.9 s |

Of the 2.1 s making the palette is 1.0. PSRAM free with the adventure map loaded and no cache: 6.2 MB.
Two DEFs do not go into the swap's format (a frame over 64 KB): OVSLOT and TPMrkS.

### HoMM2's sprite store in the flash

It is at 0x600000 here (until 2026-12-26 at 0x400000, then at 0x500000: HoMM4's and HoMM1's images are there now) and at 0x380000 in pico-heroes2 by itself: whichever runs writes over the
other's. Taken from pico-heroes2 (5f26611) on 2026-12-23: a sprite found is compared whole, the start
looks at one in every 64 KB and begins the store anew if it is wrong; the input starts after the
store. hw-confirmed there for the store (DV), in this firmware hw-confirmed 2026-12-26 on DV that it is begun anew at its new place
(173 blocks erased in 37 s, once) and found whole at the next start.

## 800x600 on a 640x480 screen

1. The game's own layout, a 640x480 window that follows the pointer. Nothing is
   moved, nothing is redrawn.
2. The same scaled by 0.8. **Chosen by drew 2026-12-23.** It stays readable in the PC pictures; it costs drawing all 800x600 and
   a 32 KB table.
3. A new layout for 640x480: every dialog has to be done by hand. The bugs seen in the other port
   (a button out of place, artefacts on the hero screen) look like this way's.

The test has 1 and 2 (`V`).

How it is scaled (`scaleFive` in `scene.cpp`; hw-confirmed 2026-12-23, DV, 252 MHz): five pixels into four, both
ways, in colours and not by pairs of palette entries, with a wide cubic's weights in eighths (7 2 -1 and
5 4 -1). It never looks out of the five, so a block drawn alone and a scrolled picture give the same.
Until then two pixels of four were copied and two were halves of their neighbours: a pattern of sharp and
blurred columns, seen as moire. Against an exact (Lanczos) scaling, in PC pictures without the texts put in: the map 23.3 -> 30.2 dB,
a town 25.9 -> 32.2, a battle 28.2 -> 33.2. Dithering was tried and gave nothing. Its price in the test at 252 MHz:

| Adventure, Myth and Legend | Before | Now |
|---|---|---|
| 16 px a frame, cache 2 MB | 34.8, 72 ms | 38.9, 77 ms |
| 5 px a frame | 35.0, 64 ms | 38.2, 72 ms |
| standing | 7.5, 17 ms | 9.2, 22 ms |
| all drawn anew | 69.0, 89 ms | 93.8, 115 ms |

`./build.sh DV` does not build the test: `./build.sh DV test` does.

Texts are not scaled (hw-confirmed 2026-12-23, DV): they are put into the scaled picture after, in the
next smaller of the game's fonts (big -> medium -> small -> tiny), whose pixels stay whole. It takes
0.72-0.77 of the width, the scaled letters took 0.8, so nothing had to be moved (`Later` in `scene.cpp`).
What is drawn over a text later has to say so: `textCover()`. Words in the game's own pictures are scaled.

## The engine

VCMI (GPL-2.0-or-later) has all the rules and the AI. Measured on the PC 2026-12-23, Debian's 1.7.3,
its server alone, live heap (64 bits; pointers of 32 bits would take perhaps 40-50% off, an estimate):

| | MB |
|---|---|
| The rules (creatures, spells, objects..., no map) | 30 |
| With a small map started (Dead and Buried) | 34 |
| With Myth and Legend started | 43-51, peak 52 |

The AI, the client and its pictures are not in it: the client aborted when the game started, before
a turn was played. The rules alone are two times all the PSRAM even at 32 bits: **VCMI as it is does
not fit.** So there is **an engine of our own** (drew, 2026-12-23) on `src/heroes3/core`, with compact tables made from
the game's own text files, and VCMI as the reference for the rules (its licence allows taking code).

## Stages

1. The test firmware, its figures from DV. **Done.**
2. Faster scaled adventure map; the sprites packed into the swap once. **Done.**
3. A hero walks the adventure map, the panel, towns: building and hiring. **Done, hw-confirmed 2026-12-23
   (DV, 504 MHz)**: `src/heroes3/app`, `src/heroes3/core/world`, `panel`, `town`. `build-host/h3town` checks a town on the PC.
   HoMM3's own main menu (`mainmenu`) and the pointer that shows what a click does, with the days of the
   way (`pointerFrame`): hw-confirmed 2026-12-23 (DV, 252 MHz, 125 FPS). The way is counted 200 tiles a
   frame while the pointer rests; `h3host` checks it against the click. Load game and high scores
   came with their stages.
   The game's own screen to choose a scenario (`scenario`): the list with its sizes and orders, the card,
   the difficulty, which sets the resources at the start. hw-confirmed 2026-12-23 (DV, 252 MHz): 1.8 s to
   open. The beginnings of the 159 maps are read once, 2.5 s, and kept in `/pico-heroes/maps.bin`
   (11 ms) till the files change. `build-host/h3choose` checks it on the PC. Seen on the board: a size,
   an order, a difficulty, a letter, End, a row, a double click, the list's slider (its arrow and a click
   on its way), Begin, Back, and there from a game; dragging the slider NOT hw-tested. The advanced options
   and the random maps came with stage 13. The special victory and loss conditions are shown; the game
   knows them since stage 8.
   Several heroes and the tavern (`world`, `meet`, `town`): hw-confirmed 2026-12-23 (DV, 252 MHz): the
   tavern, hiring, a hero into the garrison and out of it, two on the map, their meeting and a stack given
   over. Up to 8 on the map, 16 in all; each keeps his way. The map's own heroes are all the player's from
   the start; one in a prison joins who comes to him (NOT hw-tested). Without a hero on the map only towns
   can be entered. `build-host/h3heroes` checks it on the PC: no creature is lost, two never stand on one tile.
   NOT hw-tested either: scrolling the list of heroes, the next week's offers, the limits of 8 and 16.
   Not there: artifacts, the thieves' guild, the map's own
   rumours; the tavern's film is the house itself.
   The market (`town`): the marketplace's building or B in the town. hw-confirmed 2026-12-23 (DV, 252 MHz): all of
   one resource sold, the slider's arrows, the deal, the tavern and the market by turns (one of the two
   pictures is in the memory at a time). The rates are the original's table, by the player's markets;
   `h3town` checks all nine columns and trades each resource for each. NOT hw-tested: dragging the slider,
   several markets. Not there: giving to other players, artifacts, the trading posts on the map.
   The guild of magic (`guild`, with a palette of its own over the town; G in the town), the book of spells
   (`book`, in the map's palette; C on the map): hw-confirmed 2026-12-23 (DV, 252 MHz): the guild opens in 1.6 s,
   the book in 0.5; a spell's text, the question about the book with both answers, learning at the gate, the
   bookmarks. NOT hw-tested: levels above the first, the library, spell points after a night, turning pages.
   `build-host/h3magic` checks these on the PC.
   Spells come to the guilds by the chances of `sptraits.txt`, the map's own lists first. Who stands at the
   gate or in the garrison learns them if he has a book (500 gold) and enough wisdom: levels 1 and 2 without it.
   A night there gives all spell points. The heroes' first spells and wisdom are `heroes.inc`, made by
   `tools/heroes.py` out of VCMI's files. The guild's picture is 24-bit: 2 MB while it loads, 7.6 MB in all at
   most on 42 maps. Not there: casting on the map, the Conflux's Aurora, shrines, the settings a SoD
   map has for heroes that do not stand on it.
   Battles: the rules (`fight`, without a picture) and the field (`battle`, a palette of its own over the map).
   hw-confirmed 2026-12-23 (DV, 252 MHz, 125 FPS, 1.4 ms a frame, worst 7): opens in 2.5 s with 3.0 MB left; a stack's
   move, a blow, the computer playing for both, the result with a victory and with a retreat, the losses on the map, the
   hero who fled in the tavern. A screenshot through the probe takes about a second: what flies is smeared in it, not on
   the screen. NOT hw-tested: shots, a defeat to the end, fourteen kinds of creatures at once,
   more than one hero.
   There are: the order by speed, waiting and defending, answers, wide and flying ones, shots and what the distance takes,
   morale and luck of the creatures, home ground, stones and cliffs, 22 of the creatures' abilities (`tools/battle.py`
   makes `battle.inc` out of VCMI's files). Wild creatures fight always, in 2-7 stacks by the hero's strength, and grow
   by a tenth a week. Guards attack before the hero takes what they guard; one can go straight at the creatures (until
   2026-12-23 the way ended beside them). `build-host/h3battle`: 3000 battles by the rules, the screen after steps, all
   creatures in turn, the map's part.
   Spells in battles (`cast` the rules, the field's part in `battle`): C or the book's button, then a target; Esc: not
   now. All the spells of battle, Earthquake in a siege only. Once a round; the price, the strength and whether one
   or all are touched go by the hero's school of magic; sorcery, resistance, immunities, protections, the mirror. What
   lies on a stack shows by the colour of its number and in its window. The risen (but by those spells that raise for
   good), the clones and the elementals are not in the army afterwards. hw-confirmed 2026-12-23 (DV, 252 MHz, 125 FPS): the
   book opens in 0.2 s, Meteor Shower over two stacks, Fortune on an own one, Esc, the second spell of a round refused,
   the spell points on the map afterwards. The worst frame while Fortune was cast was 63 ms (probably its pictures read
   from the card). All other spells NOT hw-tested; on the PC `h3battle` does each of the 60 at the basic and the expert
   level, compares numbers, and mixes them into every other of the 3000 battles.
   Sieges (`fight` and `battle` too; `tools/siege.py` makes `siege.inc` out of VCMI's files): a town with a fort is stormed.
   Walls in four parts, the gate, two towers and the keep, each whole, damaged or broken; a citadel adds the keep's shooter
   and the moat, a castle both towers and stronger walls. The towers and then the catapult act at the start of a round. The moat
   stops, hurts and takes 3 of defense; the Tower has mines in its place. The gate opens for the defenders only. Shots over
   the walls do half (not those of mages, enchanters and sharpshooters); cyclopes throw at the walls by a click on them.
   hw-confirmed 2026-12-23 (DV, 252 MHz, 125 FPS, 1.5 ms a frame, once 53 ms): opens in 1.7-2.4 s with 3.0 MB left; the forts of the Fortress and
   the Stronghold, the catapult, a breach and the way through it, the victory, the town taken. The towers' shots, the moat's picture and
   the cyclopes were seen in a build where each fort was a castle and the hero had cyclopes: no map has such a town near
   the start. NOT hw-tested: the harm of the moat, mines, the gate opening, Earthquake, the other seven towns' walls, a defeat.
   On the PC `h3battle` plays 3000 sieges by the rules besides the battles; its numbers from 500 are sieges on the screen: the
   town's type is (n - 500) % 9, by nines a castle, a citadel, a fort.
   Garrisons: neutral towns grow weekly by VCMI's rule. Towns of the other colours put the creatures they have for hire into the
   garrison, at the start and weekly: a stand-in until there is a computer player.
   Not there: the computer casts nothing (nor does it for the player), Bloodlust has no picture, what creatures cast (stone
   gaze, curse, poison, blindness, the phoenix...), heroes' specialities and artifacts in the numbers,
   surrender, creatures that join or flee (all since stages 4, 10 and 11), sound (12).
   Levels and secondary skills (`world`; the hero's screen and the level's window are `hero`, in the map's palette): the experience of
   battles and places, the levels by the original's table up to 74, a primary skill and two secondary ones to choose from by the
   chances of the hero's class (`heroes.inc`), wisdom and a school of magic at the latest after so many levels. The map's own skills,
   experience and banned skills count. A click on the chosen hero's box shows the screen: skills, specialty, morale, luck, the army, the other heroes
   (up, down, H), dismissing (D).
   Skills that work: Pathfinding, Logistics, Mysticism, Estates, Scholar, Learning, Intelligence, Wisdom, the four schools, Sorcery,
   Offense, Archery, Armorer, Resistance, Leadership, Luck, Necromancy, Ballistics (from it on the player aims the catapult). Those with nothing to
   work on yet are offered as in the original, and the
   hero's screen says so of them: Diplomacy, Navigation, Eagle Eye.
   Places: Arena, Marletto Tower, Garden, Library, Schools of Magic and War, Mercenary Camp, Star Axis, Learning Stone, Tree of
   Knowledge, Witch Hut; a chest asks: gold or experience. What a place says and asks is in the
   game's own window (`ask`): pictures to choose from (left, right), the tick (Enter), the refusal (Esc).
   hw-confirmed 2026-12-23 (DV, 252 MHz, 125 FPS): the chest with both answers, the level's window and a skill chosen in it, the hero's screen
   (opens in 0.45 s) with the new skill, the question about dismissing, the Mercenary Camp, the catapult aimed in a siege that was won.
   NOT hw-tested: the other places and skills, a hero dismissed, the other heroes on the screen, several levels at once.
   On the PC `build-host/h3levels` checks the table, the offers, the skills, the places and both pictures (40 maps, nothing wrong).
   Not there: heroes' specialties in the numbers, artifacts on the hero's screen, moving stacks there, formations, the University (all there since stages 4, 6 and 11).
   War machines (`fight`, `battle`): ballista, first aid tent, ammo cart, and the catapult in a siege are stacks of one that do not move or
   answer, and can be hit. Those lost in a battle are gone. The ballista (its blow times the hero's attack + 1) and the tent act by
   themselves until the hero has Artillery or First Aid; the cart keeps the shots of all. Bought in a town's blacksmith (S; a visiting
   hero only, each town its own machine), in the Stronghold's ballista yard and in the War Machine Factory on the map. Heroes start with
   those of the original's table. They are seen on the hero's screen beside the doll.
   Tactics: who has more of it places his stacks before the first round, in 3, 5 or 7 columns by the difference: a click on a stack
   or N chooses it, a click on a hex places it, Enter or the button begins.
   The computer's defenders leave the walls after 15 rounds: a cart and a tent could keep a siege going for ever.
   hw-confirmed 2026-12-23 (DV, 252 MHz, 125 FPS, 1.5 ms a frame): the blacksmith built and a ballista bought, the hero's screen with it, a
   siege won with its bolts, the chest's window with a picture chosen by the mouse (opens in 0.18 s). Seen in a build that gave every hero
   Tactics and all the machines: the stacks placed, both buttons, the battle begun; the machines on the field. NOT hw-tested: the tent
   healing, a machine lost, the factory, the yard, two bolts, the enemy's tactics.
   On the PC `h3battle` puts machines and tactics into its battles and sieges, `h3town` buys at the smith's, `h3levels` opens the window of
   every kind of place and the factory (39 maps, nothing wrong).
   Not there: machines handed from hero to hero, the ammo cart's and the tent's own sounds (12).
   Saved games (`save.h`, the end of `world.cpp`): a head (the map's own head, day, difficulty, player, time), then pieces named STAT HERO OFFR
   TOWN THNG BEEN KIND, each with the size of one element, and a CRC-32 of it all. Hero, Town, Thing and State may only grow at the end: then
   old files still load, the new fields are zero. The map itself is not in the file, it must be on the card. 32-66 KB.
   Not saved: a battle, a walking hero, an open question (`worldCalm()`).
   On the card: `/pico-heroes/saves/NAME.h3s`, at most 200 in the list. Written beside the old one and then renamed. "Autosave" is written at
   the beginning of every day. Without a clock set the order of the list is still right, the time is not.
   Screens: System Options (`options`, Esc), the lists to load and to save (`scenario`: `savesOpen`, `saveOpen`), Load Game of the main
   menu; Restart, Main Menu and Quit ask first. Windows over the map share `box`.
   hw-confirmed 2026-12-23 (DV): saved with a typed name (66 KB, 65-181 ms), loaded in the game and from the main menu (2.7 s), the list
   (1.7-1.8 s), written over, deleted, begun anew, back to the choice of games. NOT hw-tested: other boards, a full card, the power cut
   while it writes, a game saved with several heroes and towns after battles (on the PC it is).
   On the PC `h3save` saves, loads, saves again and plays on both ways, and offers it 60 spoiled files (40 maps, nothing wrong).
   Not there: the original's settings of speed and sound in System Options (12, done).
   The boards' consoles are UART ones or none at all: the USB port is always for the mouse and keys (`-usb` and `-uart` of build.sh are gone).
4. **Artifacts** (`arts` the table and the rules, `arts.inc` made by `tools/arts.py` out of VCMI's files; `doll` the figure with the backpack,
   shared by the hero's screen and the meeting). **Done.** On the ground, guarded, for a price and with a monster's treasure, the map's own on its heroes;
   random ones by their class, without repeats and the banned; the text of each when it is found. A click takes one, the next puts it down; the parts
   of a combined one ask whether to put them together, and it can be taken apart. Their numbers work: skills, movement, spell points, income,
   creatures' growth, spells and schools, morale, luck, speed, life, shots, resistance, immunities, spells at a battle's beginning, necromancy, no retreat.
   hw-confirmed 2026-12-23 (DV, 252 MHz): one picked up, its window (48 ms), it on the doll, taken in the hand, put into the backpack; the Bow of
   the Sharpshooter put together (its parts written into the memory by the debugger). NOT hw-tested: guarded ones, a hero's to another, scrolls, the numbers
   in a battle. On the PC `h3arts` checks the moves, the sets, the numbers, the map and the screens (40 maps, nothing wrong).
   Not there: artifacts' merchants, the black market, the altar (with the other markets, stage 6), those that work on the sea.
   Windows open faster (the same day; ms on DV): the map's sprites stay in the cache if there is memory without them (`cacheLend`), only the
   window's part is drawn and nothing under it (`sceneWindow`). The hero's screen: loaded in 450 before, in 215 now, drawn in 75;
   the menu, both together: 350 to 91; the book 514 to 266; a window goes away in 27-63, it was 267. A palette, for each screen with one of its own, 1.1 s to 0.27: the nearest colour is looked for among those that can be it, by parts
   of the colour cube. The lists of maps and games 1.75 s to 1.17, a loaded game 2.7 to 1.9; what is left there is mostly the 24-bit background read and unpacked.
   The first image outgrew its 512 KB of the flash: HoMM2 begins at 1 MB now (`HEROES2_AT`), with 0.2 MB to spare below its store.
5. **The unseen map** (fog of war). **Done.** A bit a tile in `world.cpp`, once seen it stays so; a tile's edge is chosen by its eight neighbours (`EDGE` in
   `scene.cpp`, after VCMI's table), drawn over the things and under the path. A hero sees 5 tiles and one more for each level of Scouting and what his artifacts
   add, a town 5 (the Tower's lookout 20, its grail everything), a mine 3; the observatory and the pillar of fire 20, the eyes of the magi 10 each, and the
   view goes round them. The cartographers sell the sea (both levels), the land, what is below, each once for 1000 gold. In the dark the pointer
   and the small map show nothing, its name is "Uncharted Territory", no way leads there; a monster not seen is not told of by the way, and the hero stops
   when he comes beside one that he has just found. Beside the map all is black now, over what hangs out of it.
   In the saves the piece SEEN; a game saved before gets what is seen from its heroes, towns and mines.
   hw-confirmed 2026-12-23 (DV, 252 MHz, 125 FPS, the worst frame 2.9 ms while walking): the start of a new game, tiles opening at the hero's steps, the small map,
   the dark's name, saved by the end of a day (38 KB) and loaded. NOT hw-tested: other boards, the places that show more, the lower level, a game of the older format.
   On the PC `h3fog` checks how far each sees, the places, the dark for the pointer, the saves (80 maps, nothing wrong), `h3host` the picture kept while walking.
   Not there: what other players see, so the cover of darkness only told its text (it does since stage 10; the Necropolis' cover: 11, done).
6. **Places without a fight**. **Done**, but for what is named at the end. What a place has is counted from a seed of the game, the week and its number (`mix` in
   `world.cpp`), what was taken lies in its `amount`; numbers and texts are VCMI's and the game's own files. Luck and morale of the swan pond, faerie ring,
   fountains, idol, oasis, rally flag, temple and watering hole last until the next battle (the tomb takes 3 of morale), stables until the week's end; windmill,
   water wheel, garden and magic spring fill each week, the well works once a day. Shrines, scholar, corpse, wagon, lean-to, signs, sanctuary, one-way monoliths.
   Dwellings, of four kinds too, and random ones (after a town of the map, if it says so): the first level joins for nothing, the others are hired; from the fifth
   level on there are guards; an owned one adds one creature a week to the growth in the player's towns. Refugee camps have others each week.
   Windows of their own (`stall.cpp`, the game's pictures): trading post, black market (seven artifacts, others each 28 days), freelancers' guild,
   altar (creatures or artifacts), university, hill fort, hiring, tavern (the new hero comes beside the one there). A question without pictures is just yes or no.
   In the saves `placeSeed` at the end of STAT; an older game gets the places as at its beginning.
   hw-confirmed 2026-12-23 (DV): a game saved before this stage goes on, a shrine, a windmill, joining and hiring at dwellings, a tavern and its hero (a window opens
   in 46 to 138 ms, 125 FPS). NOT hw-tested: the markets', the altar's, the university's and the fort's windows, the other places, other boards.
   On the PC `h3places` puts the hero before each place three times and clicks about in the windows (79 maps, nothing wrong).
   Not there: the den of thieves (13, done), the artifact merchants in the towns and selling artifacts (11, done).
7. **Places with a fight and with a key**. **Done**, but for what is named at the end. The seven banks, crypt, dragon utopia and pyramid have their guards and their
   treasure by the game's own `crbanks.txt` (the nagas' bank gives sulfur there; gems are the HD mod's), in a battle of theirs: the hero's army in the middle, the
   guards around, no obstacles, no tactics. Who is left after a lost battle waits for the next hero (`Post` in `world.cpp`), so do the troglodytes of an
   abandoned mine; an empty crypt costs morale, an empty pyramid luck. Garrisons are fought for, held and gone through, their window is the original's,
   the same one leaves guards in a mine; the anti-magic ones let no spell be cast. Tents, guards and gates of the border; seers and quest guards with all nine
   errands of the maps, their words, their pay, what they give and until when; events of the map (for whom, once or each time, guarded), Pandora's box; the map's
   dated events for the player and for his towns. Obelisks are counted; the hero digs with `D` for a whole day; the grail is brought to a town and its building
   gives 5000 gold a day and half as many creatures more. Several things said at once wait their turn, a long text has the original's slider.
   In the saves: the keys, the grail, POST and HOLE at stage 7, and which artifacts came out already: these were missing before, so a loaded game had other treasures.
   On the PC `h3deeds` goes to each of them, loses and wins, counts what they give, digs, plays 60 days (all 159 maps, nothing wrong); `h3battle` from 800 on fights in
   the banks' order.
   hw-confirmed 2026-12-23 (DV, 252 MHz, 125 FPS): the first day's event, a guard of the border, an imp cache lost and won, with its treasure (a window in 48-51 ms,
   the battle in 735), digging where one cannot. NOT hw-tested: the other places of this stage, other boards.
   Not there: the puzzle and the list of quests (13, done), what else a grail does in some towns (11, done).
   With it: a new building appears in the town as in the original (after VCMI: it fades in for half a second, its line glows from white to dark and back, a second more;
   one that takes another's place has the line only), hw-confirmed 2026-12-23 (DV); harpies strike where they flew to and then go home (they were drawn at home for the
   blow; hw-confirmed 2026-12-23, DV); the panel's skills follow the artifacts; the field's lines were written two rows past its picture's memory.
8. **The end of a game**. **Done** (`world`, `film`, `scores`). The usual rule: no enemy has a town or a hero; the player has neither, or no town for seven days (the
   original's words each day). The map's own eleven victories and three defeats, for whom the map says so and with or without the usual one. For that the heroes of the
   other players who stand on the map can be fought: an army, skills and artifacts the same each time, their figure, flag and portrait in the battle, their artifacts go to
   the winner; a quest for such a hero can be done too (by the code, NOT tested apart). They cast nothing till stage 10. Who has lost everything is told of once.
   The points are counted as VCMI does. Then the original's film: the dragon and its round with the figures over it, a name, the table; at a defeat the guillotine.
   `film.cpp` reads Smacker (after libsmacker), pictures only: loose `HSANIM.SMK`, `HSLOOP.SMK`, `LOSEGAME.SMK` or all of `VIDEO.VID` in `/heroes3/data`; on the PC every
   frame is the same as ffmpeg's. Without the films a victory has its figures on black, a defeat goes to the menu. The table, 100 lines, is in `/pico-heroes/scores.bin`;
   the page for campaigns came with stage 13. In the saves STAT is at stage 8: who is out, days without a town, the hero not to be lost; older games go on.
   On the PC: `h3ends` wins and loses each map in each way it knows (all 159, nothing wrong; 40 under the sanitizers), `h3scores` the table, the films, the screens.
   hw-confirmed 2026-12-23 (DV, 252 MHz): time run out, a treasure of gold (the day and the gold were written into the memory by the probe), both films, 10 frames a
   second (a frame takes 70-105 ms, so there is little to spare; once 0.43 s, where the round begins), the ending without films, a name, the table (0.7 s to open) after a
   restart, its reset, a battle with an enemy hero played by the computer for both, a new and an older saved game. NOT hw-tested: `VIDEO.VID` itself, the other
   conditions, other boards.
   Not there: the sound of the films (12, done).
9. **The sea**. **Done** (`world`, `stall`, `town`). Boats of the three kinds of heroes, boarding and landing for all of the day's points, ways at sea; shipyards on the
   map and in towns (1000 gold, 10 wood; `H` in a town), whirlpools (half of the weakest stack is lost), what floats, survivors, mermaids, sirens, buoys, lighthouses, wrecks
   with their guards, battles on ships, Navigation and the artifacts for the sea.
   **Spells on the map**. **Done** (`world`, `book`, `gate`, `atlas`): all ten, chosen in the book, by VCMI's numbers for each level of the school. Town Portal has the
   original's list of towns, View Earth and Air the world from above, which is also there without a spell (`V`): three scales, both levels, the map drawn small by
   averaging it. Magic plains, cursed ground and the other special grounds, on the map and in battle, with the field's own pictures and obstacles.
   In the saves the piece BOAT; older games go on.
   Found on the way and mended: the special grounds never worked, their masks were looked for in the wrong archive; free boats were not drawn; a way through the air could
   loop for ever; a day could end over water; battles of one against one with a first aid tent never ended (after round 100 it heals nothing: ours, not the original's).
   On the PC `h3sea` goes by land, sea, air and water and counts the days against the plan, visits what floats, buys boats, casts all ten, clicks about in the windows
   (all 159 maps, nothing wrong; 7 under the sanitizers).
   hw-confirmed 2026-12-24 (DV, 252 MHz, 125 FPS): the book, View Earth (opens in 983 ms, the worst frame while scrolling 35 ms), Dimension Door, Summon Boat, boarding,
   sailing, Disguise, a game saved before this stage loaded, another loaded and its day ended. The points, the spells and the skill were written into the memory by the probe.
   NOT hw-tested: the shipyards' windows, Town Portal's list, whirlpools and what floats, battles on ships, a game saved with a boat, the other spells, other boards.
   Not there: the puzzle's button in the world view (13, done). Known: with an artifact for flying or walking on water a crossing longer than
   what is left of the day may show no way until the next day.
10. **The computer players** (done). The first part (`rivals.inc`, `world`, `scene`, `battle`): each colour has its turn after the person's: resources and mines,
    towns that are built up (after a list of wishes) and hire each week, two to five heroes with armies, levels, artifacts and a sight of their own; allies share
    what they see. A hero's way after VCMI's Nullkiller in small: everything he can come to is worth something (as if in gold), over the way to it; what he does not
    know yet is worth something too; he attacks what he can beat, monsters, other players and the person. Their battles are fought by the rules without a picture,
    against the person on the battlefield, where the person is on the right, with the book, the retreat, and the walls of a town. One sees them walk, where it is
    not dark, with the original's line and hourglass. Whom Disguise deceives, what a cover of darkness hides.
    Only one player's heroes are in full in the memory (`World`), the others' are kept without their ways (`Kept`, 48 at most, 8 a player); a turn is done in shares of
    6 ms a frame. In the saves the pieces SEAT, KEPT and EYE0 to 7; older games go on, the others begin to play then.
    Found on the way and mended: a hero going up was for one step drawn over what should hide him; `host/build.sh` did not see changes in `*.inc`.
    On the PC `h3rivals` plays 4 to 8 weeks (all 159 maps, nothing wrong; 27 under the sanitizers): what stands where, garrisons, resources, the picture while they
    walk, a game saved in the middle and loaded is the same; the person is attacked on 45 maps of 159 in eight weeks if he only waits. `h3battle` from 1000 on: the person defends.
    hw-confirmed 2026-12-24 (DV, 252 MHz): a turn of three to five others takes 0.1 to 1.1 s on small and middle maps, 2 to 8 s on an XL map with eight players (the longest
    share 0.3 s, the picture stands still for it), 2 s where an ally is seen walking; the view after him and back, the hourglass; a town besieged and lost, the defeat;
    games saved before this stage loaded and gone on with, a new one of 149 KB saved and loaded; a town entered on the XL map (6.5 MB of 8 in use).
    NOT hw-tested: retreat and the book in defence, a victory in defence, other boards.
    The second part (`wits.cpp`, `rivals.inc`, `world`, `tip`): **the computer's hero casts** in battle, after VCMI's BattleAI in small: each spell is glanced at on a copy
    of the battle, the best ten are fought on with for a while and compared with the battle without a spell; in shares, the picture goes on. He retreats from what is lost.
    **Surrender**, for the ransom, with Diplomacy's reduction; who fled or surrendered waits in the tavern. **Wild creatures** fight, flee, join, or ask gold for it, by
    their temper, the strength before them and Diplomacy, whose third part (fewer levels for the library) is there too.
    **The sea**: who has nothing left to do on his shore takes a boat that lies there, buys one at a shipyard, or has a shipyard built in a town; at sea he takes what floats
    and goes ashore near what is worth the most (`Shores`: tiles that one walks between without a fight; 81 KB of PSRAM for the moment only). A player whom the sea was no use stays ashore till the week's end.
    **The right button** (`tip`; a pad's West): held, it tells of what is under the pointer, on the map, in the panel, the town, battle, book, guild, the hero's and all the trading windows,
    in the original's own windows for heroes, towns and creatures; let go, it is gone. A building under the pointer in a town has its yellow outline. The body of a building, trees and mountains have their names, as in VCMI.
    Found on the way and mended: another's hero in a boat was drawn on foot in the person's turn; texts beside a window hid each other.
    On the PC: `h3moods` (all 159 maps), `h3rivals` 28 days on all 159 maps: nothing wrong, 32 of them sail; on the 29 with the most of it, against the same without the sea, 173 towns
    instead of 169 and 16.6 % of the map seen instead of 14.3 %. The sanitizers: 4 of these maps, a town, magic, the lists.
    hw-confirmed 2026-12-24 (DV, 504 MHz): the right button's windows on the map, in a town and in battle in 27 to 63 ms; the outline; a siege defended to the defeat with
    the computer's play for both, the worst frame 15 ms; a turn of the others 0.2 to 0.3 s on a middle map, 2 to 6 s on Thousand Islands (XL, six of them; the longest share 0.28 s).
    NOT hw-tested: the real mouse's right button and the pad's (held through the debug probe only), surrender, a spell of the computer's seen on the screen, the creatures' offers, retreat and the book in defence,
    a computer player's boat seen sailing, other boards.
    Not there: the computer never surrenders, does not guard its towns on purpose but through a Town Portal (13); giving to allies (13); the right button in the main menu,
    the world view, the high scores and the question at a gate.
11. **The rest of the rules** (done). **What creatures do** (`beasts.cpp`): the gazes, curses, poison, disease, blinding, binding, ageing, acid, the death stare, rebirth, fire shields, drained life and mana,
    fear, hate, regeneration; casters by themselves or told to (genies, ogre magi, faerie dragons with F between a spell and a blow, pit lords raising demons that stay with the army).
    **Specialties** of all 156 heroes in the numbers (`heroes.inc`), Eagle Eye, Dracon's enchanters and Gelu's sharpshooters, crystals of the dragons, rogues who look, nomads on the sand, no
    dearer steps on the ground all the creatures come from (an army of neutrals only is at home nowhere, as in VCMI).
    **Stacks** (`split`): moved, joined, changed and divided with the original's window on the hero's screen, in a town, a garrison and between two heroes; the stack's window with dismissing and
    upgrading; loose or tight formation, tactics that he can do without.
    **The towns' special buildings** (`yards.inc`): merchants of artifacts, who buy them too, Magic University, freelancers, Skeleton Transformer, Portal of Summoning in windows over the town;
    Castle Gate; Mana Vortex, stables, Academy and the four that teach, once for each hero; treasury, Mystic Pond, amplifier, lighthouse, Cover of Darkness each day; in a siege the Brotherhood, the fountain, the clouds,
    glyphs, obelisk and what a grail adds, the escape tunnel. **Weeks and months** of a creature, the plague, the imps' week, told by the astrologers.
    Found on the way and mended: over a town a window could find too little memory (the cache of the pictures' pages now waits, and it is tried again).
    On the PC: `h3rules` (new: weeks, buildings, every hero, ways over all the grounds; 80 maps), `h3town` clicks all the special buildings of all nine towns, also those the map does not have; `h3battle` each creature that does something;
    all the others as before, nothing wrong; under the sanitizers the new parts, saves and battles.
    hw-confirmed 2026-12-24 (DV, 504 MHz): a game saved before this stage loaded; the stack's window, the window to divide one (58 ms; closed without dividing), the buttons of the formations seen; with the buildings and the hero put there by the debugger the vortex and the
    academy with the level after it, the merchants with both sides (0.23 s), the empty portal. RAM 94.24 % on DV.
    hw-confirmed 2026-12-25 (DV; a test build gave whole towns of all nine kinds): what the buildings say and give (stables, Order of Fire, Mana Vortex), the castle gate to another town, the transformer's deal
    (seven stacks, a dragon into bone dragons), six archangels sold to the freelancers, an artifact bought, the university's window; the words of a creature's week and month, the plague and the imps' week;
    in a battle Ice Bolt of the faerie dragons, Bloodlust of the ogre magi, the enchanters by themselves. A town opens in 1.6 to 2.8 s, 4.6 and 7.7 s when its pictures come to the swap for the first time.
    hw-confirmed 2026-12-25 (DV; a test build): a genies' spell on a friend, 4 Pit Lords raised by the archangels, a demon raised by the pit lords, a lesson at the university (2000 gold), 9 pegasi through the
    Portal of Summoning, the grail's building in towns of all nine kinds. NOT hw-tested: other boards (they build).
    Found there and mended: the level's window came before the academy's own words; Enter did nothing in the university's window of the purchase.
    What was not there is done since: the creatures of a "month of" (13), and the level a hero gains in a town (the Dungeon's academy) is told over the town, at once after the building's words, not when one
    leaves it (`hero.cpp`: the window lies over whatever is there). On the PC `h3town` opens it in towns of all nine kinds, with a choice and without one: nothing wrong.
    hw-confirmed 2026-12-25 (DV; a test build gave the experience): the window over a Rampart's town in 114 ms, a skill chosen, the town whole after it.
    Found on the way and mended: a guarded dwelling where a hero was beaten and the first of its guards fell crashed the game when the next hero came, a person's or the computer's (the name of nobody was read);
    now those who are left are told, as in VCMI. It showed as a rare crash of `h3camp`, whose worlds differ each time. `h3deeds` now loses at every such dwelling and comes again (53 maps; the old code crashes
    there); `h3camp` 110 times, nothing wrong.
    hw-confirmed 2026-12-25 (DV; a test build emptied the first cells): the Dragon Vault told of the 2 Bone Dragons left, and the battle with them began. NOT hw-tested: both on the other boards (they build).
12. **Sound and music**. **Done** (`sound`, `mp3`, `cues`, `prefs`, `film`; `speaker` on the board). All is 22050 Hz: the sounds out of
    `Heroes3.snd` and `H3ab_ahd.snd` (PCM and ADPCM), the music out of `/heroes3/mp3` by a decoder of our own that makes half the rate at once. Core 0 reads the card
    (`soundFeed`: 320 KB for the sounds, 64 KB for the music's file), core 1 decodes and mixes when the picture leaves it time (`speakerPump`). The output is the board's own (I2S) or HDMI
    (44100 Hz), chosen in System Options or in the board's settings, without a restart. Without the files the game goes on in silence.
    When what sounds (`cues.cpp`, the names by VCMI: `tools/sounds.py` makes `sounds.inc`): a tune for each ground, the others' turn, each town, battles with their openings and ends,
    the menu; steps, what stands within three tiles of the hero, the sea; places, treasures, windows' buttons, the day's beginning, a new building, digging; in battles all creatures, spells,
    machines, walls and the gate. The films have their own sound now.
    **System Options** are the original's window: speeds of the heroes and of the map, music, sounds, the reminder at the day's end, buildings outlined; beside them the output and the board's settings.
    **Water, lava and rivers flow**: the colours that the original turns in its palette (`Flow` in `scene.cpp`). In a scaled picture of mixed colours a palette cannot do that, so the tiles'
    tables turn and what is seen of them is drawn anew, two rows of tiles at a time, all in 180 ms.
    On the PC: `h3sound` (new) plays all 978 sounds and a tune left and gone on with, names what is missing; the films' sound is the same as ffmpeg's; `h3sea` compares what flows with a whole new picture;
    all the others as before (`h3town` 10 maps, `h3sea` 32, 74 battles), nothing wrong; the new parts, saves and battles under the sanitizers too.
    hw-confirmed 2026-12-24 (DV, 504 MHz, by the counters and pictures, nobody has listened yet): music on the map, in a town and in a battle with its sounds and its end, through I2S and HDMI,
    changed over in System Options while it plays and kept over a restart; 14-15 % of core 1 with I2S, 18-19 % with HDMI on the map, late at most once in 10 s and only at a change or a load,
    the music never; the longest reading 35 ms; 124 FPS, 2.5 ms a frame with the water flowing (2.0 before it).
    NOT hw-tested: 252 MHz, the films' sound, the other settings of the window, the steps and the enemies' turns by ear, other boards (they build; Z0 is the tightest, 96.42 % of the SRAM).
    **All windows are the original's** (drew, 2026-12-24): what was painted by `core/dialog.cpp` (questions, messages, the board's settings, the loading notice) now has the game's leather
    `diboxbck.pcx`, the frame `dialgbox.def`, the tick and the cross, the letters of the other windows; a button works when it is let go. Read once at the start (`skinLoad`, 70 KB). Without HoMM3's files
    on the card the painted ones stay.
    **The main menu's second page** (drew): New Game and Load Game lead to Single Scenario, Multiplayer, Campaign, Tutorial, Back, under the page's title (`mainmenu`, places by VCMI); the right button tells the
    game's `help.txt`. Tutorial plays `Maps/Tutorial.tut`; Campaign says that it is not there yet (13), Multiplayer too till 13's second part. The menu opens in 3.3 s (2.2 before: twice as many buttons).
    hw-confirmed 2026-12-24 (DV, 504 MHz): both pages, the help, the tutorial begun, the questions of Restart, Quit and Main Menu, the board's settings with a question over them. On the PC `h3start` draws them all and
    compares what is kept with what is new. NOT hw-tested: the questions about clocks and the date, other boards (they build).
13. Overview of the kingdom, puzzle, quest log, thieves' guild; advanced options, several persons by turns at one board; campaigns; random maps.
    - The first part, done: the four windows, all with the game's own pictures (`kingdom`, `quests`, `puzzle`, `thieves`; what they show comes from `realm.inc`).
      The overview: heroes with their artifacts, towns with both armies, what else he owns, the income; stacks and artifacts move there, a click on a hero or a town goes there
      and comes back. The quest log is of the seers and guards he met; a click shows the place. The puzzle's pieces go with the obelisks (of allies too), also from the world view.
      The thieves tell more with each tavern he has; a den on the map tells all. Panels, frames and bars wear the player's colour (`liveryOf`).
    - A frame of more than 64 KB (`ovslot.def`) is packed now: its rows' numbers keep their lower halves only (`rowAt` in sprite.cpp).
    - On the PC: `h3realm` (new; some 40 maps, 6 of them with the sanitizers), also the puzzle with as little memory as the board has.
    - hw-confirmed 2026-12-24 on DV: overview 0.6 s (1.5 the first time), quest log 0.1, puzzle 1.1, thieves 0.6-0.8; hero and town out of the overview and back; the puzzle out of
      the world view; the thieves out of a town's tavern. The puzzle's map was stripes there at first: the sprites' cache had been given away before it was drawn.
      NOT hw-tested: a den and a tavern on the map, a filled quest log, moving artifacts and stacks in the overview, other boards.
    - Known: "Personality" of a computer player is empty where the map leaves it to chance.
    - The second part, done: the advanced options and several persons by turns at one board (`seats.inc`, the tab and the names in `scenario`).
      The options: each player's flag, town, hero and bonus, as far as the map leaves them open, and how long a turn may be; pictures and texts are the game's. What was chosen is a `Setup`;
      without one a game begins as before.
      Several persons: Multiplayer asks for their names, a flag in the options gives a player to a person. "X's turn." stands over a black screen when the board changes hands.
      Each has his own seen map, place on it, messages and tavern (`INNS` in the save, only then). Attacked by another person, he fights from the same screen; by a computer player, too,
      the notice comes first. Who is beaten leaves, the others go on. STAT in the saves is at stage 11; older games go on.
    - On the PC: `h3seats` (new) on all 159 maps, 3 or 4 persons, 8 to 24 days, 32 of the maps with the duels drawn; one map with 6 persons to a victory; 18 maps with the sanitizers. `h3choose` checks the options
      and the names. The five boards build; Z0 is the tightest, 96.61 % of the SRAM.
    - hw-confirmed 2026-12-25 on DV: the names (kept for the next time), the options, two persons and four computers on Elbow Room; the board changes hands in 1.1 s, the four computers' turns 0.4 s,
      the autosave (103 KB, 0.1-0.2 s) and that game loaded with "X's turn." before it, a turn of one minute that runs out. NOT hw-tested: a duel, somebody beaten, other boards.
    - Known: Multiplayer goes to the names at once, there is no choice of a network; all saved games are in one list; the handicap is shown and cannot be changed;
      the computer players' turns between two persons are shown as the last person sees the map.
    - The third part, done: the campaigns, all 20 of the three games (`campaign`: the files, what goes on, the bonuses; `march.inc`: what is another in the world; `journey`: the screens).
      The sets' page of the main menu, the set's wall with the campaigns that are open, the land with its regions, the bonuses, the difficulty where the campaign leaves it open, the film with its voice
      and text before a scenario and after it, the epilogue, the campaigns' high scores. Heroes go on with what the campaign lets them keep; those that a later scenario wants by name wait for it.
      A scenario's map is written to `/pico-heroes/campaigns/NAME-N.h3m` when it is first wanted, how far one has come to `NAME.bin` there after each victory, what is won to `won.bin`.
      A saved game of a campaign knows its campaign. Rules by VCMI: Yog without magic, Gem as a witch, the level's limit, heroes' names and faces of the map.
    - Armageddon's Blade's campaigns need `Data/H3ab_bmp.lod` on the card, the films their `.SMK` in `/heroes3/data`, else they are left out; the music is the usual `Mp3`.
    - The portraits of the heroes 144-162 were mixed up before; found and corrected with this.
    - On the PC: `h3camp` (new) plays all 20 campaigns to the end in five ways of choosing, looks at the screens of all 101 scenarios with their 253 bonuses, and plays the films;
      all 20 with the sanitizers. The others as before, nothing wrong. The five boards build; Z0 is the tightest, 96.70 % of the SRAM.
    - hw-confirmed 2026-12-25 on DV: "Long Live the Queen" from the first scenario to the high scores (the victories written into the memory by the debugger), its hero going on, an interrupted campaign gone on with
      after a restart, a saved game, Restart, a defeat; all three walls. The wall opens in 1.4 s, the land in 1.3-1.9, a map is written in 0.04-0.17 and loaded in 1.2-1.8;
      a film with voice is ready in 0.65 s and runs at 52 turns a second. The main menu opens in 4.4 s now (3.3 before: a third page of buttons).
      NOT hw-tested: a scenario won by playing, the other 19 campaigns, the music by ear, other boards.
    - Known: Back stays on the land's screen after a victory (the original hides it; nothing is lost by it here). The moving pictures (BIK) under the mouse on the wall are left out.
      Campaigns by other authors cannot be played.
    - The fourth and last part, done: random maps (`maker`: the map; `ground`: which picture each tile gets; `scenario`: the original's window for them). The game's own files say what is possible:
      `rmg.txt` the 52 templates, zones with their towns, mines and treasures and the ways between them, `objects.txt` how each object lies and on which ground. What a thing is worth and how strong
      a guard is for it is VCMI's (`spoils.inc` by `tools/spoils.py`, `ground.inc` by `tools/ground.py`); the layout is our own: zones pushed apart as soft discs, rims that nobody passes but
      through a guarded gap, a gate below the ground, two monoliths, a border guard with his tent, or docks at one sea; a net of ways nothing is far from; treasures behind their guards; roads; obstacles in the rest.
    - The window: size, underground, players, teams, water, monsters, each may be left to chance; numbers that cannot be are not shown. The advanced options work as with any map: a town chosen there is the
      one on the map, a hero chosen there sits in no prison. "Show Random Maps" lists those made before; Del deletes one. The map is made at BEGIN and written to `/heroes3/maps/random/SEED.h3m`,
      a usual map of The Shadow of Death: saved games and Restart find it there. A game whose random map was deleted cannot be loaded.
    - On the PC: `h3random` (new) makes maps by their numbers, reads each back and looks whether every tile has a picture, nothing lies on anything, a hero gets to everything, and to another
      player only past a guard (but where the template itself leaves the way open: Ring and some others). 2424 maps of all sizes, nothing wrong; one number is always the same map.
      A small one takes 45 ms on the PC, an extra large one with two levels 0.45 s, 1.2 at most; 1.4 MB of memory for it. The largest had 11 991 things (the game's own maps: 7009). Whole games of a
      week or two by the computer, saves and several persons on maps of all four sizes: nothing wrong.
    - Known: the pictures of the ground differ from the hand-made maps' on 4 % of the tiles, mostly another one of equal right (`groundDraw` against the 159 maps). No quests of random maps but for artifacts, no
      heroes' placeholders, no rivers.
    - hw-confirmed 2026-12-25 on DV (504 MHz): the window with its choices; a medium map with the underground (8SM0f, 2254 things) made in 1.9 s and loaded in 1.7, an XL one with the
      underground, islands and eight players (8MM6, 8909 things, the second try) in 9.8 s and 2.8. In play on the XL one: 7.0 MB of the 8 taken, 124 FPS, a town opens in 1.8 s, the seven others'
      turn 7.6 s, the autosave 0.17 s (250 KB) and loaded again in 2.9 s; Restart; the list of random maps and their deletion.
    - NOT hw-tested: random maps on the other boards, sailing between a random map's islands, more than two days on the XL one.
    - `h3fog` over "Knee Deep in the Dead" said that the next day 328 tiles are seen, not 531: no fault of the game. An enemy's Necropolis has its cover of darkness there and hides 20 tiles around it
      each night, as in VCMI. The check knows the rule now; all 159 maps: nothing wrong.
    - The fifth part, done: Quick Combat and resources for other players.
      The third box of System Options (`prefs.quick`, kept on the card): the computer plays for both sides, only the result is seen, over the map and in its palette (`quickOpen` in `battle.cpp`). The rules
      are those by which computer players fight each other (`fightOut` in `wits.cpp`, used by both). The person's hero casts his spells, and does not flee. Two persons against each other always fight
      themselves; a battle that finds no end, or no memory for its window, is shown as usual.
      The market of a town and the trading post have their other side, the original's window for giving (`STALL_GIVE`): all players still in the game, any resource. The computer has it at once, a person at the
      same board is told by whom and how much at the beginning of his turn; it is kept in saved games (`GIFT`), older ones load as before. The computer gives nothing to anybody.
      On the PC: `h3battle` fights each battle quickly first, `h3town ... gifts` gives and clicks about, `h3seats` gives to each of the others every turn and compares what is told: nothing wrong; those also under
      the sanitizers. A quick battle takes 20 to 100 ms there.
    - hw-confirmed 2026-12-25 on DV (504 MHz): the third box; a quick battle with 29 skeletons in 0.46 s with its window, the losses and the mana are the hero's; the market's other side (7.1 MB of the 8 taken
      over the town), all the gold given to a computer player; the others' turn after it 1.3 s for six of them on a large map.
    - NOT hw-tested: a quick battle of large armies, of a siege or with two heroes who cast; a gift told to another person; the trading post; other boards (they build).
    - The sixth part, done: the computer players' spells on the map (`rivals.inc`, "the spells for the map"), after what VCMI's Nullkiller casts there, and Dimension Door, which it does not.
      Town Portal: to creatures that wait for the strongest hero, to a town that a stronger enemy is near to and he could beat, or, when there is nothing left to do, to where there is more. Summon Boat: when
      there is something behind the sea and no boat to walk to; he goes to the water for it. With nothing left on foot or by boat: Dimension Door past a guard or water to what he sees within the screen, then
      Fly or Water Walk, asked first with the ways as they would be, and cast only when it is worth it that day. Far away he goes only with mana for the way back, or for something great.
      He never casts Scuttle Boat, Visions, Disguise and the two views: he would have no use for what they show.
      Found with it: a portal could put the person's hero on top of a friend's who stands at that gate.
      On the PC: `h3rivals` over all 159 maps for two weeks as usual (10 boats called, one portal: few of them know the spells so early), and for ten days with `H3_MAGES` (all their heroes know the spells and
      have the mana: 655 portals, 124 doors, 42 flights, 43 boats; Water Walk with it as the only spell): nothing wrong, the turns take no longer; a few of those under the sanitizers.
    - hw-confirmed 2026-12-25 on DV (504 MHz), with a build whose computer heroes know the spells: a week on Thousand Islands (Allies), XL: 20 boats called, 10 doors, 4 portals; the others' turn 4.8 to 9.0 s,
      the longest share 0.37 s; 6.8 of 8 MB; saved and loaded. Found there and mended: a hero with a boat beside him, too tired to board it that day, called it again and again.
    - hw-confirmed 2026-12-25 on DV (504 MHz; a test build gave the spells and showed the person the whole map): a week on Myth and Legend (XL, 8 players): Fly 4 times, Water Walk twice, the caster followed on the screen.
      With everything in sight the others' turn takes 43 to 56 s, for all their ways are shown; 11 to 26 FPS then (the longest share 0.45 s); 6.8 of 8 MB.
    - NOT hw-tested: the other boards (they build).
    - The seventh part, done: the creatures of a "month of" (`newcomers` in `yards.inc`), after VCMI: with such a month (or one of imps, when somebody has the Deity of Fire) a group for each 200 free tiles
      of land comes to the map, aggressive, as many in each as in the map's random ones, none beside others. The month is of one of the twelve that the original has for it; before, it could be any.
      They are things behind those of the map and the heroes' (`NEWCOMERS`, 256; who is beaten leaves his place to the next one); saved games of both kinds load. A creature's picture that was not on the
      map is loaded when it comes. On the PC: `h3rules` over 90 weeks (on 40 maps 9 groups a month, 36 at most), with a look at them and a saved game; `h3rivals` over all maps for five weeks, seven maps for 60 days,
      `h3seats` for 30: nothing wrong; a few under the sanitizers.
    - hw-confirmed 2026-12-25 on DV (504 MHz), with a build that has such a month every week: on Reclamation (XL) 17 groups in 30 ms, on Arrogance (S) 3 griffins' groups in 8 ms and their picture, new to the
      map, in 2 ms; the words, the hint and the sword over them, saved and loaded again; an older saved game loads.
    - hw-confirmed 2026-12-25 on DV: two such months in a game (imps, then wolf riders), a group of 37 imps asked about, fought (the battle in 1.4 s) and gone from the map after it.
    - NOT hw-tested: a picture that is not in the swap yet, the other boards (they build).
    - The eighth part, done (drew, 2026-12-25: there should be next to no windows of our own): all windows and words gone through against the original's files and VCMI.
      The stack's window in a battle is the original's (`CrStkPu.pcx`), not a text. The words come from the game's own text files (`words`: a line by its number, with names and numbers put in): questions,
      refusals, the status lines and hints of the map, the hero's screen, the towns, the tavern and the market. `{...}` in them is yellow; the events' windows have no title of ours.
      The scenario's information (the original's screen, read only), the menu "Adventure Options" (`advopts.pcx`), the loading picture with its bar and the credits (`loading`) are new.
      Now as in the original: a guarded artifact asks with the original's words, a guarded resource or scroll without a message of its own fights at once, the last hero cannot be dismissed.
      Still our own, for the original has nothing for it: the board's settings, what is wrong with the card, the memory or a file, "Preparing the card", "Reading the maps", "Entering" a town, the
      question between a campaign's scenarios, campaigns by other authors, the castle gate without a second town, a word at the war machines' factory, the catapult's hints, some lines of the battle's log
      and some hints of the overview and of the map's bottom line.
      A second click on a chosen hero in a town opens his screen over the town, for the one in the garrison too; with two
      heroes there the two meet instead, both as in VCMI (its Shift, which gives the screen then too, is not there). A hero may be
      dismissed there, and the map's chosen hero stays chosen. `h3town` tests it in every kind of town. hw-confirmed 2026-12-25 (DV): his screen 0.25 s, the meeting 0.49 s, one in the garrison dismissed.
      "Replay Opponent Turn" (`src/heroes3/core/past.inc`; VCMI's button only closes the menu): the others' heroes walk once more what they walked since the player's own turn, where he knows the map; what they took or
      won is there again till they come to it. Only a picture: `h3seats` compares the game before and after. As in the original it is for several persons at the board; against the computer alone it is
      grey. Any key or click ends it. It is not in the saved games: grey after a loading. A 34 KB record in PSRAM, 4096 steps. hw-confirmed 2026-12-25 (DV): grey till another one has moved, two computers seen walking, ended by Esc and seen again; another person's steps and a thing turned back were not caught in a picture.
      Mended after the user's play on DV, 2026-12-25, all three hw-confirmed 2026-12-25 (DV, by the user): from one town to another the old picture lost its palette for a frame (now both change at once); a guild above the
      first level said "no memory", for `tpmage.pcx` lay packed and unpacked at once, 2.5 MB (a picture is inflated in pieces of 24 KB now, a deep one kept in 15 bits a pixel; all 4809 pictures are
      byte for byte the same on the PC); a hero's way was wiped at the turn's end (now it stays and is counted anew next day; where the board changes hands or a game with several persons is loaded, the waiting heroes keep only
      where they go, in 8 bytes that lay idle, so the saved games are the same; `host/ways.h` tests it in `h3rivals` and `h3seats`).
      "No memory" at the guild was told of again, 2026-12-26 (the board, the build and the map not known; not seen on the PC: 0 of 24 large maps, English and Russian files). The guild asks for 1150 KB
      now instead of 1900: its scrolls are read before the large picture, and a picture gets its colours in its own place (`Image::remap`, for all windows). NOT hw-tested.
      Seen at last on very large maps (drew, 2026-12-26): "bad PCX" at the guild (in truth no memory: the text was wrong), "no memory" at a town entered for the first time, and windows without
      their sprites and with a smearing pointer: the sprites' cache had been lent to a loading and there was no room to give it back. The PC tests had not seen it, for they had 8128 KB without holes; the board's
      heap is 7512 KB, 432 of them the sound's. Now they have just that, with the board's own allocator (`memoryBoard()` in `host/platform.cpp`; `H3_LESS=700` takes so many KB more). A sprite new
      to the swap file takes up to 2 MB for a moment, so a town and the kingdom read the sprites first; a town gives back what is not seen of it (hall, fort, windows: 1.4 MB) when the memory is
      short and reads it again when it is wanted; any loading without room takes the texts, that, and the cache, one after another (`roomAlloc`), and the cache is made again before the next sprite
      is drawn. `h3room` (new): days of the computers, then all nine towns, new and known to the swap file, their guilds, and hero, book, kingdom, thieves, level, question over them; 0 wrong on all 19 XL
      maps, on Myth and Legend also with 700 KB less. hw-confirmed 2026-12-27 (DV, 504/126/126 MHz): Myth and Legend, Pandora's Box, Viking We Shall Go: all nine kinds of town with their guilds, seven of
      them new to the swap file (6 to 9 s, later 2.4), the Academy's message and the level after it in a Dungeon, a battle, the others' turn; 2.2 MB left in a town.
      A town taken loses its capitol if its new master has one already, as in the original (until now only the building of a second one was forbidden): `h3battle` with -1, `h3rivals` on all maps. NOT hw-tested.
      Found then: the second click of a double one on a town worked inside it and opened the guild; what is pressed
      while the game is busy for more than 0.15 s is dropped now (`inputPoll`): hw-confirmed 2026-12-25 (DV, by the user).
      Without `resurrection.h2d` (fheroes2's own file) HoMM2 ended at once without a word: the start screen now tells which file is missing and where to take it, and so does the page shown without any game. NOT hw-tested.
      The board's settings are one for both games, 2026-12-25: HoMM2 went by its own `fheroes2.cfg`, so the figures' line, the card's icon, the brightness, the mouse's speed and the sound's way out set on
      the start screen were HoMM3's only. Now both keep them in `/pico-heroes/settings.cfg` (`src/heroes2/src/port/shared.cpp`: each game writes its own lines and leaves the other's, beside the old file
      first). The time is there too, written with each saved game, and goes before the files' dates: a date put back comes to stay. "Sound Output" on a board without sound over HDMI tells so. The file's
      reading and writing tried on the PC; NOT hw-tested.
      "No room in this board's flash" for the clocks on an M2 with 16 MB (drew, 2026-12-25): the one sector the choice was kept in counted as taken when anything was in it. By the code that is what other
      firmware had left there; not looked at on that board. Now the first of 12 sectors that is ours, else a blank one, else the first is taken over. Under 16 MB the choice is still not kept, and the
      message says so. NOT hw-tested.
      Told of an M2 with Russian files, 2026-12-26. What a town's new lookout tower shows was put on the small map in the town's palette, snow in yellow: the map's own colours are kept now (`h3fog` tests it).
      Of one row the trees and the mountains are drawn first now, then the places to come to: the snow sawmill has its flag on the roof, and at 12 of the 88 on the game's maps nothing of it was seen; the
      things' order in memory, which the saved games go by, is as it was. A magic well's window was empty: the likely reason, not seen in the file itself, is a stray quote in the translation; a quote counts
      only where a cell begins now (`cellRead` in `words.h`; all cells of the English texts read as before), and a window without its text is told of in the log. NOT hw-tested.
      It was not that, or not only: with the Russian files System Options had the words of battles, each six rows too early (drew's photo, 2026-12-26). There a text of several lines seems to stand without
      quotes; a row ends with CR LF only now, an LF alone is of the text, as VCMI reads it. `h3host` reads the game's texts also without quotes, with odd ones, and with LF only. The file itself was not seen; NOT hw-tested.
    - The small map (2026-12-26): where nobody can go is darker, and towns, mines and heroes have the colour of their owner, as in the original; before it was the ground alone. Made anew before a picture when
      something of it changed, while the others play four times a second at most. NOT hw-tested: what it takes on a big map.
    - What a place says goes into the box at the lower right (2026-12-26, `panelNews`): as VCMI's info panel does with its setting on, and the original with what one picks up. Only what wants no answer, has two pictures
      at most and finds room there; the rest has its window as before. 4.5 s, up to four one after another, a click on the box ends one. Resources and campfires are told there with their pictures. "Messages in the
      corner" in System Options, on at first, `messages in the corner` in the settings. `h3places` tries it. NOT hw-tested: how long the first picture of a kind takes to load.
    - The Russian files themselves (2026-12-26, tests on the PC): bare LFs stand inside the cells of their texts (121 in `genrltxt.txt`), as was supposed above. Found with them and mended: the window that divides a
      stack said "no memory" (`splitOpen` now takes the cache of the pages when it must, as `tipOpen` does); their medium font is as high as the small one that stands for it at 640x480, so letters stand out of
      their line and lost a row where two pieces of the picture meet (`beside` in `scene.cpp`). `h3heroes` and `h3town` have 0 wrong with them; `h3fog` and `h3magic` find one each, seemingly for their English words.
      Our own English words gave way to the lines of the game's tables (2026-12-27, `phrase()` in `words.h`): the hero's screen, the level, the creatures' values, the kingdom, the thieves' table, the fort, what
      battles and spells tell, the date, the ransomed prisoner, the scenario's conditions, the high scores. Only what the original has no line for is still ours: the board's settings, the codes, a wall that is hit,
      what guards of the map intend. Where the fort's "Damage" is too long in a translation, its short form stands. hw-confirmed 2026-12-27
      (DV, the English files): the hero's screen, the level window with its pictures, the date. NOT hw-tested with the Russian files.
    - The small map kept the other level's picture when the level changed there and back before the next picture (found by `h3host`, now and then). Mended 2026-12-27.
    - A translation may mark the schools of `sptraits.txt` with the Cyrillic letter that looks like an x: no spell had a school then, so Town Portal went to the nearest town and every spell worked
      as if not learnt, at any skill. Any such letter counts now (`marked` in `words.h`), also in `artraits.txt` for the places and the class; a scroll's text may have other words in its brackets.
      Checked on the PC with tables changed that way; the client's own file was not seen.
    - A town on the map kept the map maker's picture for ever. It follows its buildings now, as in VCMI: a village, with a fort, with a capitol (`face` in `world.cpp`), also in games saved before.
      `h3rules` builds all three in all nine kinds of towns. NOT hw-tested.
    - Some translations have a third form of the names in `crtraits.txt` ("Plural2"), and every number stood one column off: creatures cost nothing, had no health and grew by
      their value for the computer (a user's photos of 2026-12-26, numbers match). The third column is now noticed by itself; tried on a file made so: all numbers and texts of
      the 149 creatures are the same with it and without. NOT hw-tested.
    - The view goes beyond the map as in the original (2026-12-27): any tile can be in the middle, and around the map is the frame of stone (`edg.def`). `h3fog` goes to the four corners. hw-confirmed 2026-12-27 (DV): two corners of an XL map.
      The flag on the top of a high picture in the topmost rows, 13 of the 5973 mines of the original's maps (Titans Winter, 87,1), is drawn at the edge, over its mine; `h3fog` tries it, all are
      seen. hw-confirmed 2026-12-26 (DV).
      A tree in a lower row stands before a mine, as in the original, and hid the flags of 105 of the 2821 mines tried (the gem pond of Buried Treasure, 21,65). The flags are drawn over the
      trees and the mountains now, still under the heroes: other than the original on purpose. `h3fog` tries every mine of a map. hw-confirmed 2026-12-27 on DV (that pond).
      The gates to the underground lead in pairs (2026-12-27, told by drew of Buried Treasure). Each time the nearest gate where nobody stood was taken, so that with somebody at the other end one came out
      at quite another place, there in the middle of the map. Now as in VCMI: the upper ones in their order take each the nearest lower one that is free, for good; at an exit that is taken nobody comes through:
      his own two heroes meet, an enemy is fought; a gate without a pair has rubble in it. 18 of the 598 gates of the game's maps (8 maps) led elsewhere even with nobody there. `h3places ... gates` tries every
      gate of a map: 597 gone through (before the last one stands a sign), 596 with a hero at the other end, 46 with an enemy. NOT hw-tested.
      Who is out has nothing any more (2026-12-27): the mines, dwellings, garrisons and lighthouses of a beaten player kept his colour. Now they are nobody's, as in VCMI, and whoever guards them stays; also in games that
      were saved before, once they are loaded. `h3ends` looks at it after each defeat. NOT hw-tested.
    - Codes (2026-12-26, `cheats.inc`): Tab, a line instead of the one under the map, Enter; the list is in the README. The game is marked (`cheated`, saved from stage 13 on; `Crusade::spare` for a campaign) and
      its result is not among the high scores; none with several persons at the board. `h3cheats` tries them, 0 wrong on all maps of the original. NOT hw-tested.
      Found by the sanitizers and mended: the hint over a hero's face in a town could read a hero who is not there.
      On the PC: every window of a question is opened, drawn, answered and compared (`asks` in `host/hold.h`); samples of 7 to 18 maps for each program, 30 battles, `h3rivals` a week on all 159 maps:
      nothing wrong; the programs with the new windows under the sanitizers. The loading picture takes 3.5 MB at most while it is made.
    - hw-confirmed 2026-12-25 on DV (504 MHz): the credits, the loading picture with its bar, Adventure Options (187 ms), the scenario's information, the question before a restart, a stack's window on the hero's
      screen (69 ms) and in a battle (69 ms), a war machine's words, what the right button tells of creatures, the status lines of the map and the town.
      Found there and mended: the loading picture took 1.5 to 1.7 s of a black screen, longer than a small map; now it is made once and kept in the swap file (`swapKeep`), 0.16 s and 0.4 MB
      the next time (on the PC `h3start` compares both). A window with pictures and nothing to choose did not close by Esc.
    - The scenario's information tells which town, hero and bonus came out of "Random" for each player, as VCMI does (`worldCame`); it is in the saved games. Those saved before this
      still say "Random". A restart draws anew. On the PC: `h3seats` compares it with the towns and heroes that are there (32 maps), `h3save` keeps it.
      hw-confirmed 2026-12-25 (DV): a new game on Arrogance, the same after saving and a reset; a game saved before it loads.
    - hw-confirmed 2026-12-25 on DV (the hero put there by the debugger): a guarded artifact's question, its battle and what was found, an event's words, the tavern and the market.
      Found there and mended: the tavern told "Equipped" instead of who the hero is (a wrong line; all the others were gone through then); the scenario's information did not mark the difficulty;
      an artifact's name was cut at 27 letters; events were seen on the map as the editor's blue balls, since the first stage.
      Found on the PC (`h3save`, one game of ten on Adventures of Jared Haret): the creatures of a "month of" could be walked through and watched nobody till the next change on the map.
    - NOT hw-tested: the other boards (they build; Z0 is the tightest, 96.8 % of the SRAM).
### Against VCMI, point by point

Compared 2026-12-23 with VCMI 1.7.3 (`lib/constants/EntityIdentifiers.h`, `config/`, `lib/mapObjects`, `lib/spells`, `client/windows`), and counted by our own
`Map` over the game's 159 maps. The first plan was made without this, so the unseen map and the dwellings were not in it at all.

What a hero can come to and only reads "nothing happens yet", or that does not work, as *maps / objects*:

| Stage | |
|---|---|
| 4 | spell scroll 21/100 (done) |
| 5 | observatory 94/284, cartographer 65/104, cover of darkness 50/105, eye 46/173 and hut 44/106 of the magi, pillar of fire 37/70 (done) |
| 6 (done) | black market 105/154, altar of sacrifice 88/177, freelancers' guild 40/86, dwellings 115/1980 (four kinds at once 38/80, random ones 75/1326 and 22/276), well 145/915, windmill 145/780, idol 133/563, scholar 131/694, shrines 126/530 + 113/375 + 109/338, water wheel 118/430, temple 117/409, fountain of fortune 115/385, den of thieves 107/227, mystical garden 103/286, faerie ring 102/255, refugee camp 101/321, fountain of youth 100/271, rally flag 91/331, trading post 87/204 (snow 27/33), corpse 82/321, warrior's tomb 82/261, university 75/143, wagon 74/163, swan pond 73/183, sanctuary 71/127, hill fort 69/146, stables 65/143, sign 65/327, lean-to 57/101, tavern 47/93, watering hole 43/55, magic spring 39/70, oasis 37/55 |
| 7 (done) | creature bank 143/1215, obelisk 126/1050, crypt 97/277, keymaster 87/280, border guard 73/217, event 67/484, seer 66/265, dragon utopia 55/74, garrison 53/168 + 25/70, pyramid 41/60, border gate 32/72, abandoned mine 32/94, quest guard 31/114, Pandora's box 20/46, grail 20/20 |
| 9 (done) | flotsam 90/2019, shipyard 81/330, sea chest 80/826, survivor 72/362, shipwreck 69/401, whirlpool 62/224, mermaid 59/133, one-way monoliths 59/193 (on land, with stage 6), derelict ship 58/170, sirens 57/107, buoy 56/209, lighthouse 54/83, boat 41/118, bottle 15/29, cursed ground 53/382, magic plains 41/413 |

A tenth or more of the first level is water on 99 maps. 51 maps have a victory of their own (a town taken 14, creatures killed 7, a grail's building 6, a hero defeated 5,
an artifact 5, all dwellings 5, all mines 4, an army 2, resources, a town built up and an artifact brought 1 each), 19 a defeat of their own (a day 15, a town 2, a hero 2).

The rules:

| | There is | There is not (stage) |
|---|---|---|
| Hero | levels, all skills, specialties, artifacts | |
| Movement | ground, roads, the slowest creature, the native ground, sea, flying and walking on water | |
| Magic | all of battle, all ten of the map, special grounds, the computer's in battle and on the map | |
| Creatures | their qualities, wards against magic, what they do with a blow, casters, crystals of the dragons | |
| Battle | walls, towers, moat, machines, tactics, the enemy hero's spells, retreat, surrender, Quick Combat | |
| Towns | the grail's building, halls, dwellings, hordes, guild, market, smith, silo, library, tavern, lookout tower, shipyard, all the special ones, weeks and months with the creatures that come to the map | |
| Players | one person, the others' turns by the computer, their ships, allies, giving resources | |
| Screens | high scores, world view, kingdom, puzzle, quests, thieves' guild, options, campaigns, random maps | |

A town of a kind not seen yet is packed into the swap: 5-7.5 s, later 2.1-2.2 s (DV). The heaviest maps
leave little PSRAM while a town loads: 8125 KB on the PC with The Mandate of Heaven (NOT hw-tested),
8123 KB with Back For Revenge (its town opens on DV).

In a town a building's first frame is all of it, the others often hold only what moves: they go over the first
(until 2026-12-23 they were shown in turn, and buildings vanished; seen right on DV with a Stronghold only).

Known to be wrong: the Stronghold's hall has four boxes in its second row where its picture has room for
three, black shows between them; in 5 maps a kept picture differs in h3host's 1000 steps
(Middletown, The Mandate of Heaven, Noahs Ark, Rebellion, one more), and in some more at the hero himself after
thousands of steps (Fort Noxis, Island of Fire, The Newcomers).

## Saved games shared with the PC

Wanted for all parts, both ways (2026-12-27); not begun, no date. A game begun on the board is to go on in the PC version, and the other way round.

- **Heroes II**: the file is fheroes2's own (version 1190), so it ought to be so already with fheroes2 on the PC; carrying one over is NOT tried. The game of 1996 has another format, which fheroes2 does not read either.
- **Heroes I**: our own format so far. The original's are `GAMES/*.GM1` and, for campaigns, `*.CGM`; the CD has one of each to learn from.
- **Heroes III**: our own format (`src/heroes3/core/save.h`). The original's are `Games/*.GM1`; a folder of an installed game has some to learn from. By far the largest of these. VCMI has a third one, which changes with its versions.
- **Heroes IV**: our own format so far (`src/heroes4/core/save.cpp`).
- What this asks of our formats: nothing may be left out that the original's file holds; so reading theirs first, then writing.

## Heroes IV

Our own engine in `src/heroes4`, over the same platform as HoMM3's (`h3.h`); on the board it is the third image of the firmware, as HoMM2 is the second.
The layouts of the files come from the descriptions in homm4-decomp (reconstructed source of the original): it is read, no code is
taken from it, nor from the GPL-3.0 engines (h4r, free-heroes4). The licence stays GPL-2.0-or-later.

| Stage | |
|---|---|
| 1 (done on the PC, 2026-12-26) | the archives, all of a map, the picture of the map with its heights, light, roads and objects |
| 2 (done, hw-confirmed 2026-12-26 on DV) | the same on the board, scrolled with the mouse, and the six towns' screens: whether 8 MB of PSRAM, the card's speed and the colours will do |
| 3.1 (done, hw-confirmed 2026-12-26 on DV) | armies and heroes on the map, their ways, ships, days |
| 3.2 | what is taken and visited, the player's resources |
| 3.3 (done, hw-confirmed 2026-12-26 on DV) | the fog, the game's own panel around the map |
| 3.4 (done, hw-confirmed 2026-12-27 on DV) | towns: building, hiring, the garrison, the tavern, ships |
| 3.5 (done, hw-confirmed 2026-12-27 on DV) | battles: with armies, guards, garrisons and towns, but without magic and walls |
| 3.6 (done, hw-confirmed 2026-12-27 on DV) | magic: spells in battle, the spell book, the guilds, shrines |
| 3.7 (done, hw-confirmed 2026-12-27 on DV) | sieges: walls, the gate, towers, the moat |
| 3.8 (done, hw-confirmed 2026-12-27 on DV) | the computer's players, how the game is won and lost |
| 3.9 (done, hw-confirmed 2026-12-27 on DV) | saved games, the menu of the panel's first button |
| 3.10 (done, hw-confirmed 2026-12-27 on DV) | skills: what is offered at a new level, what they do in battle, on the map and in towns |
| 3.11 (done; the places that teach hw-confirmed 2026-12-27 on DV) | Diplomacy and Charm, places that teach |
| 3.12 (done, hw-confirmed 2026-12-27 on DV but a ship that comes) | spells on the map, what is known of an army |
| 3.13 (done on the PC, 2026-12-27) | the maps' scripts: events, quests, Pandora's boxes, prisons |
| 3.14 (done on the PC, 2026-12-27) | creature banks and the other places, hiring on the map, the market, the oracles' map |
| 3.15 (done on the PC, 2026-12-28) | artifacts that are worn, scrolls and potions, the army's window, two armies meet, smithies and conservatories |
| 3.16 (done on the PC, 2026-12-28) | sound and music |
| 3.17 (done on the PC, 2026-12-28) | Stealth, the gifts of the higher classes, what is told of towns and garrisons, governors, caravans |
| 3.18 (done on the PC, 2026-12-28) | a new game: the list of maps and who plays, difficulty, allies; the settings, quick battles |
| 3.19 (done on the PC, 2026-12-28) | surrender, prisoners, armies of nobody's that roam |
| 3.20 (done, 2026-12-28) | the main menu, pointers that tell what a click does |
| 3.21 (done, 2026-12-28) | the quest log, the overview of the kingdom |
| 3.22 (done, 2026-12-28) | the scenario's information, the thieves' guild, the score of a won game, the high scores |
| 3.23 (done, 2026-12-28) | the campaigns of the game and its two additions, the tutorial |
| 3.24 (done, 2026-12-28) | several persons by turns at one board |
| 3.25 (done, 2026-12-28) | the view of the world, resources for allies, the others' last turn once more, the last pointers |
| 3.26 (done, 2026-12-28) | what a film of the original showed: hints, books of creatures, the battle's panel; pictures while it loads, neutral heroes, the computer's caravans, allies' towns, garrisons in mines |
| 3.27 (done, 2026-12-28) | screens and windows appear at once instead of being painted before the eyes |
| 3.28 (done, 2026-12-28) | the films: logos, the introduction, the results of battles, a game won or lost |
| 3.29 (done, 2026-12-29) | compared with a second film of the original (the tutorial): the enemy who would run, faces and numbers in the windows, what a scout knows |
| 3.30 (done, 2026-12-29) | the Russian version, the board's settings, the line of figures, films in time |
| 3.31 (in work) | windows of the game's own for places (sanctuary, gem, coliseum, vortex, temple), held against a film of the original |

What there is: `store.cpp` (seven archives as one, names kept as hashes; music and movies are read by `sound.cpp` and `film.cpp`), `map.cpp`, `picture.cpp`, `view.cpp`; `host/h4map.cpp` reads and
draws. Checks: `build-host/h4map DATA MAP...` reads every map to its last byte, `h4map DATA MAP -all OUT.ppm 4 LEVEL` draws one whole.

Measured on the PC with the 105 maps of the Complete edition, all NOT hw-tested:

- 105 of 105 are read to the last byte, all 2798 map objects too; both levels of each are drawn with nothing missing.
- 19928 files in the archives, no two hashes alike; the list takes 333 KB.
- A map takes at most 1031 KB, 3232 KB while it is read (its file, unpacked and in our form at once).
- Pictures of the objects in a window of 640 x 480, each once: 0.9 MB on the average, 3.4 MB at the worst; 0.5 and 1.6 MB if only the
  first frame of each is kept. A ground is 106 KB more for each of its two pictures.

### Stage 2

`./build.sh DV heroes4` makes `dv_heroes4.elf` / `.uf2`, a firmware of its own (`src/heroes4/app/main.cpp`; its keys are at the top of the file).
On the card: `/heroes4/data/*.h4r` (806 MB without music and movies, which may be left out), `/heroes4/maps/*.h4c`.

- `pack.cpp`: a picture is unpacked once into `/pico-heroes/heroes4.bin` (96 MB are taken at once), each layer by itself with its colours ready; its
  frame, size and commonest colours stay in memory, so what an object covers is known without reading it. All 105 maps together fill 56 MB.
- `view.cpp`: two caches, 3.3 MB for grounds (31 of 107 KB) and 1.5 MB for objects. Grounds need the larger one: with 1.7 MB some maps read
  1.1 MB for each step of scrolling.
- `show.cpp`: the screen's picture is kept in 256 colours, a scrolled one is moved and only its edge is drawn; one palette for a screen, what
  lies between two colours is a pattern of both.
- `town.cpp`: the six towns with all their buildings, at half size over a panel at 4/5; what moves, the building under the pointer is lit and
  named. The map lends its caches to the town and gets them back. The buildings can not be clicked yet, the figures on the panel are zeros.

Measured on the PC with a limit of 7.75 MB, all NOT hw-tested:

- 105 maps, 200 random steps of scrolling each (and all that moves by itself): the picture is the same as one drawn anew, nothing missing;
  at most 7.1 MB of memory; 46 KB from the card a step on the average, 162 KB on the worst map. A step is up to 24 pixels aside and 16 down.
- The palette: 37 dB on the average for a map, 34 to 36 dB for a town. A town takes at most 3.8 MB while it is unpacked, 2.7 MB after.
- SRAM: OL 93.0 %, M2 93.1, M1 96.4, DV 96.5, Z0 98.7.

On DV at 504 MHz, the flash and the PSRAM at 126 (`./build.sh DV -fast heroes4`), hw-confirmed 2026-12-26 with A Land Without a King (152x152, 594
pictures); the other boards are NOT hw-tested:

- All of the picture is drawn in 243 ms; a step of 16 pixels aside takes 15 ms on the average (71 at the worst), down 18 (195), aslant 24 (72), with 4 to 6
  reads from the card in each. What moves by itself takes 16 ms a step.
- That was 569, 27, 62 and 87 ms before the drawing loops went to SRAM, cells began to be made only as wide as they are seen, and only what two frames
  cover was drawn anew.
- A map with its pictures unpacked is there in about 2 to 5 s, the 594 pictures were unpacked in 47 s at 252 MHz; a town in 0.6 s, its picture in 94 ms.
- 1.8 MB of PSRAM are free with this map. At 252 MHz with the PSRAM at 63 everything took about twice as long.

Simplified: which picture of a ground lies where is our own chance, not the original's; there is no fog, so in caves
strips of ground are seen behind the walls that the game never shows.

### Stage 3.1: armies, ways, days

- `world.cpp`: the armies of the map with their figures and flags, monsters the map leaves open, random towns by their owner's kind and their walls; an army is chosen,
  its way is shown (green: today, red: later), it walks with the game's own steps, boards a ship and lands. `way.cpp`: what is barred, bridges and ramps, by which
  sides an object is entered, the cells enemies keep, the cheapest way. `picture.cpp` reads what an object covers for that.
- The cells of the map were drawn 32 pixels too far to the right of what stands on them, since stage 1 and also on DV; found with the first armies and corrected.
- `/pico-heroes/heroes4.bin` of before is made anew: the first start unpacks the pictures again.
- In the firmware (keys at the top of `app/main.cpp`): a click chooses an army, one shows the way, a second one there sends it; H or space the next army, E the
  end of the day, Esc no army; one's own town is entered by an army or, with none chosen, by a click.
- Check: `h4map DATA MAP -army DAYS SEED`: armies sent about at random, each picture against one drawn anew, then into a town and back.

Measured on the PC with a limit of 7.75 MB: 105 maps with 6 days each, 0 wrong and no picture missing; a way takes 13 ms at the worst.
SRAM: OL 93.2 %, M2 93.4, M1 96.7, DV 96.8, Z0 99.0.

On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26 with A Land Without a King (86 armies) and A Tale of Two Enemies: the way to a fountain
and to the town's gate, the walk, the end of the day, into the town and back. A way takes 11 ms, 33 ms when there is none (4606 cells); a step of 16 pixels aside
15 ms, down 20, aslant 23, as before the armies; with the lines of figures (F) shown 28 to 35. 1.4 MB of PSRAM are free. A town takes 0.7 s, 6.9 s the first time,
when its pictures are unpacked. NOT hw-tested: ships, the level under the ground with armies, the heaviest maps, the other boards.

Simplified: nobody fights, an army only stops there; one player moves, the others stand; heroes have no skills that make them faster; a hero
looks as the class does; a line of text in the corner stands for the game's panel.

### Stage 3.2: what is taken and visited

- `places.cpp`: the places of a map by the game's own words for them. Taken: piles, campfires, chests (gold or experience), sea chests, flotsam, corpses, survivors, wagons, artifacts, potions,
  bottles, gems. Visited: mines, dwellings and mills (they get the player's flag and give every day or week), stables and lodges, fountains, luck and morale, temples, wells, arenas, training grounds,
  learning stones, trees, portals, whirlpools, tunnels, keymasters' tents, their gates and guards. What the map leaves open is chosen at the start and has its real picture.
- The words come from the player's own archives: `table.adventure object`, `table.artifacts`, `strings.text`; `table.heroes` names the heroes that the map gives no name (410 of 445 have none).
- `notice.cpp`: the game's window, put together from its own parts at 4/5: title, sheet of paper, pictures with captions, buttons; the chest has its own. Enter, Esc or a click answer it.
- The map keeps 512 KB free for it: on Diaspora, the largest map, there was no memory for a window.
- Check: `h4map DATA MAP -visit SEED [FOLDER]` visits every place, compares each window with one drawn anew and saves one picture of each kind.

On the PC with a limit of 7.75 MB: 105 maps, 0 wrong, about 28000 windows; 355 of 42504 places have no side to enter them from; seven maps under the sanitizers.
SRAM: OL 93.5 %, M2 93.6, M1 97.0, DV 97.0, Z0 99.2.

On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26 with A Land Without a King: a chest (the gold taken), the Sacred Fountain, into the town and back, the
day's income. A window is on the screen after 0.23 s, 0.9 MB of PSRAM are free with it. NOT hw-tested: the other places, the heaviest maps, the other boards.

Simplified: a guarded mine or dwelling only says so; banks, schools, shrines, teachers, shops, quests, prisons and the like say that nothing happens yet; scrolls and parchments have no
spell; nobody can be hired; artifacts are kept and do nothing; the purse is that of the middle difficulty.

### Stage 3.3: the fog and the game's own panel

- `fog.cpp`: a cell is dark, known or seen now. One looks in a circle: a hero 10 cells, creatures 9, a ship at least 3, what the player owns half its size + 3. In known cells others' armies are not shown and
  nothing moves. No way leads through the dark. Towers show 24 cells, cartographers 24 of land and 36 of water, the windows of the magi 9 around each eye of their colour.
- `View::veil` darkens the finished picture: the near cells first, each pixel once; the edge fades over one cell; the stars are those of the game's `layers.shroud`. Dark cells are not drawn at all. After a
  step only the changed blocks of 128 x 80 are painted.
- `panel.cpp`: the game's panel for 800 x 600 at 4/5, which is the whole screen; its layers say where things are. The small map (a click goes there), armies and towns with their lists, the seven places of the
  chosen army, resources, the date, the hourglass, the other level. Two buttons for menus and the one for spells are grey: there is nothing behind them yet.
- Tab: the map on the whole screen; Shift+V (V until stage 3.17): without the fog.
- The map keeps no panel while a town is open. All towns are unpacked once, at the first start: that takes up to 4.2 MB, and beside the largest map there is less.
- `/pico-heroes/heroes4.bin` was lost when the power went after a picture had been added and before the next sync: its header was cleared at the first one. It is cleared only while the table is written now.
- Checks: `-walk`, `-army` and `-visit` draw the panel, half of it all with the fog; `-army` also looks that nobody is seen in it. `LIFT=1` and `BARE=1` before `-view`: without the fog, without the panel.

On the PC with a limit of 7.75 MB: 105 maps, 0 wrong in each of the three, six towns; seven maps under the sanitizers without a wrong access.
SRAM: OL 93.8 %, M2 94.0, M1 97.3, DV 97.4, Z0 99.6.

On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26 with A Land Without a King: the fog, the panel, a click on the small map, the Sacred Fountain, the hourglass, Tab, into the town by the
panel and back, the file kept over a restart. A picture 56 ms, scrolling 6 to 6.5 ms a frame, 0.7 MB of PSRAM free, 0.4 with a window. NOT hw-tested: the largest maps, two levels, long lists, the other boards.

Simplified: a scouting skill and artifacts do not widen the sight; the portrait that a map chooses by its number (81 of 711 heroes) is that of the hero of the same name, or one of the class and sex.

### Stage 3.4: towns that work

- `towns.cpp`, the rules: what is built at the start (as the map says, or by chance), what a building needs and costs, one a day; of the two dwellings of the levels 2 to 4 one shuts out the other for ever.
  Creatures grow every day by a seventh of the week's number, the garrison and the army at the gate change places in any way, a hero a week in the tavern, ships, income of the halls and treasuries.
  Prices, names, texts and creatures come from the player's own archives (`table.buildings`, `table.creatures`, `table.random_names`, `strings.text`); the numbers of the buildings are those of the maps' bits.
- `deal.cpp`, the game's own windows from `layers.dialog.*` at 4/5: the list of buildings, a purchase, the castle with all creatures, hiring, the portal, the tavern, dividing a troop.
- `town.cpp`: only what is built is seen; the two rows of rings, the list of one's own towns with the map about each, the buttons, the menu. A town stands on the ground of its place on the map.
  The backgrounds a map needs are unpacked before its pictures take the memory: later there is too little on seven of the largest maps.
- An army at the gate that comes out of the garrison is a new one; who came out has no more movement than was left. An empty town of somebody else is taken by an army with a hero, a held one only says that it is guarded.
- Checks: `h4map DATA MAP -towns DAYS SEED` (the rules at random), `h4map DATA MAP -seat CLICKS SEED [FOLDER]` (screens and windows clicked at random, each against a picture drawn anew; `TOWNS=1` once for a new pack, as the
  board does at its first start).

On the PC with a limit of 7.75 MB: 105 maps, 0 wrong in each of `-towns 16`, `-seat 60`, `-walk`, `-army`, `-visit`, and the six towns. On Zanfas' Challenge there was no memory for a window beside the towns: there the
objects' memory gives way now (`View::wake`).
SRAM of the fullest image: OL 94.1 %, M2 94.2, M1 97.5, DV 97.6, Z0 99.8.

On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27 with A Land Without a King: into the town, the list, the City Hall bought and seen, all creatures hired, a hero hired, the garrison sent before the gate, back to
the map with the new army, the next day's income. A town opens in 0.56 s, a picture of it takes 0.09 s, 4.1 MB of PSRAM are free in it. NOT hw-tested: the other five kinds, a list of several towns, dividing with Shift,
ships, a captured town, the portal, the largest maps, the other boards.

Not there yet: governors, caravans, the prison, the creatures' transformer, the blacksmith's goods, the spells of guilds and libraries, the seminary, the university, the mana vortex; what a building does for an army that comes is done
without a word about it. A portrait stands where the game shows the moving creature, words where it shows the abilities' icons.

### Stage 3.5: battles

- `battle.cpp`, the rules, which know nothing of pictures: a field of 102 x 102 cells, creatures of several cells, the order by speed and morale, waiting and defending, walking, flying and jumping, blows by the side they come from,
  answers, shots shortened by distance and by what stands in the way, luck, 54 abilities of the creatures and ten ills, and how the computer decides. What is done comes out as a list of Acts, played one after another.
- `arena.cpp`: the field on the map's own ground at 15/32 of the game's figures, obstacles by the game's table, figures, missiles, the labels, the cells within reach, the panel, the game's own pointers.
  `results.cpp`: the game's window at the end; the field is seen where the game shows its film.
- `wars.cpp`, the map's part: an army that is met, a garrison and a held town are fought at once; the guards of dwellings (level 2 and up), mines and abandoned mines are asked about first in the game's words. Then the losses, the experience
  shared by the heroes, wounds till the next day, a dead hero who comes to life again in a town, artifacts of the beaten, blessings that end, the flight to the nearest town. An army that stands beside an enemy it walked to can only fight it.
- Memory: the panel and the map's grounds go while there is a battle; 3.9 MB at most is needed. The figures have a file of their own, `/pico-heroes/heroes4b.bin`, for a pack holds 8192 pictures and there are 8100 sequences of battle.
  The pointer's two pictures lie in the fast memory that the map's ground is mixed in: Z0 has nothing else free.
- Checks: `h4map DATA MAP -battle BATTLES SEED` (the rules, half of the deeds at random), `-arena BATTLES SEED [FOLDER]` (seen, half of them clicked at random, each 97th picture against one drawn anew); `-visit` and `-army` fight what they meet.

On the PC with a limit of 7.75 MB: 105 maps, 0 wrong in each of `-visit` (516 battles), `-army 30` (238 battles, 28 of them left by flight), `-seat 60`, `-towns 16`, `-walk`, and the six towns; 63 battles of `-arena` on eleven maps, 460 of `-battle`; four of these ways
under the sanitizers.
SRAM of the fullest image: OL 94.2 %, M2 94.4, M1 97.7, DV 97.8, Z0 99.9.

On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27 with A Land Without a King: a battle lost, three won, one left by retreat, with the keys and the mouse, and the way back to the map each time. A battle opens in 3.5 s when its
figures are unpacked for the first time, in 2.2 later; 0.5 to 2.1 ms for a picture on the average, up to 0.5 s once when a figure does something for the first time ever; 1 s before the window at the end; the computer thinks
14 ms at most; 3.6 MB of PSRAM stay free. NOT hw-tested: the guards of a place and their question, a garrison, a town, a battle at sea, large armies, the other boards.

Not there yet: prisoners (heroes who lose are gone), who joins or runs away, creature banks, the options and the surrender in the panel, the creature's window on the right button, words when a hero's level rises, the
difficulty, one's own two armies that meet.

### Stage 3.6: magic

- `magic.cpp`: the game's own table of 194 spells, what a hero can do with his skills and how strong he is in it, points by day and level, guilds of 27 spells with the two libraries, what the maps demand and allow.
- `casting.cpp`: who may cast what on whom, what comes of it and what stays on somebody; 57 ills and blessings, summoned creatures, the raised and the copied, and how the computer chooses. Creatures cast too. Not there: quicksand,
  the town gate in a battle.
- `book.cpp`: the game's spell book with its 13 chapters, and the other book, of the guilds. Both take the whole screen and 0.9 to 1.4 MB, and the palette is counted for them.
- The five kinds of shrines teach a spell, as do guilds when a hero comes in. The points left after a battle go back to the hero.
- The abilities of creatures are the bits of 64: the wards of this stage made them 65, and the phoenix's rebirth fell on the first one. The compiler watches it now.
- Checks: `h4map DATA MAP -spells`, `-book CLICKS SEED [FOLDER]` (the books of heroes who know all, every guild with all built); `-battle` and `-arena` cast at random.

On the PC with a limit of 7.75 MB, 105 maps: 0 wrong in each of `-visit` (510 battles), `-army 30` (232), `-seat 60`, `-towns 16`, `-walk`, and the six towns; 96 battles of `-arena` on twelve maps,
400 of `-battle` on four; `-book`, `-battle`, `-arena` and `-visit` on some maps under the sanitizers. Found by `-arena`: the window at the end
counted summoned creatures as losses and crashed with more than seven of them.
SRAM of the fullest image: OL 94.2 %, M2 94.4, M1 97.7, DV 97.8, Z0 99.9.

On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27 with A Land Without a King: the book on the map and in a battle (0.9 s to open, 0.7 back to the battle, 2.4 MB of PSRAM left), Fortune cast by a leprechaun, a guild's
book over its town (0.6 s, 3.2 MB left). NOT hw-tested: the shrines, all other spells and how they look, the other boards.

Not there yet: spells for the map, scrolls and potions, a spell's own page with its description.

### Stage 3.7: sieges

- `siege.cpp`: the castles are the game's own lists (`castle.*`), 19 of them: a fort, a citadel and a castle for each of the six kinds of towns, and one for garrisons. The rules and the
  layout of the files were learned from homm4-decomp, no code or list is taken from there. A town fights behind what it has built, a garrison on the map behind a citadel; armies on the map have no walls.
- The gate holds 50, 100 or 150 points, by level, and loses 50 at most by a blow. Only the defenders open it, and it shuts when nobody stands in it. It cannot be shot at. Who flies goes over the wall.
- A castle has three towers. Who stands on one has twice the offence and defence, shoots over the wall, and shoots on beside an enemy; who is shot at there has half the harm. Else a shot goes over the wall only to within four cells behind it, or from there.
- The moat of a citadel and a castle: offence x 0.75, defence x 0.8 for who stands in it. In melee the wall's level helps the defenders.
- The computer puts shooters on the towers and at the wall, stays inside while the others are not three times weaker, and breaks the gate when it attacks, by the real way there: straight on it stood behind a bush for ever.
- On the screen a wall goes in strips as deep as two cells, so that who stands before it hides it and who is behind is hidden; before the one whose turn it is the walls are seen through. The floor is painted into the land.
  A click on a tower climbs it, one on the gate strikes it.
- Checks: `-battle` reads all the castles and fights two battles of three as sieges, with towers climbed and gates broken at random; `-arena` every second one (`WALLS=5`: all; from either side); `-visit` fights by the rules behind walls, and goes to every town of the map.
- Found on the board: no town of the map could be stormed. Towns the map leaves open are none of its places, and the visit gave up there; for the others the name `A_TOWN` was the battle's and not the thing's within `World`. `-visit` had only been to places.

On the PC with a limit of 7.75 MB, 105 maps: 0 wrong in each of `-visit` (769 battles, 45 sieges; 120 battles for towns, 124 towns taken), `-army 30` (226), `-seat 60`, `-towns 16`, `-walk`, and the six towns; 600 of `-battle` on six maps (395 sieges); 36 sieges
of `-arena` on six maps, 21 more under the sanitizers. At most 4.2 MB for a battle.
SRAM of the fullest image: DV 97.75 %, M2 94.36, M1 97.65, Z0 99.90, OL 94.17.

hw-confirmed 2026-12-27 on DV at 504 MHz (A Land Without a King; its own town was given to another player by the debugger): the battle begins at the gate and is loaded in 4.1 s, a picture takes 0.6 ms on average, 353 ms at worst, the results come
after 1.0 s, 3.6 MB of PSRAM stay free. Seen: the walls, the towers, the moat, blows at the gate, the flight and its results. NOT hw-tested: a gate broken, a tower climbed, a town taken after a won siege, the other boards.

Not there yet: a town's garrison is not helped by the army at its gate, the buildings that help the defence, spells against walls.

### Stage 3.8: the computer's players

- `rivals.cpp`. A computer's player has its turn by the orders a person has: the same ways, movement, funds, visits, buildings. It knows of the map what it has seen: a bit for each player, one for four cells
  in a row (a byte for each cell was too much for Zanfas' Challenge). How it decides is our own; the rules were learned from homm4-decomp, no code is taken from there.
- In the morning each of its towns builds one thing, hires a hero when there are too few, then creatures, and sends an army out unless a stronger enemy is near. An army goes where the most is to be had for the way
  there: one search over the map, then every place, town, army and the edge of what is known is weighed by its worth in gold. A battle is reckoned before it is begun.
- A battle no person takes part in is decided without a field (`World::reckon`): the same strengths, rounds and answers, but no places. Against 162 battles by the full rules on 53 maps: the same winner in 154, and
  about the same losses. One against the person is fought on the field, the person has the right side.
- `World::yield()`, then `rival()` again and again until it is `DONE`: a turn goes in small steps, so that the picture and the pointer go on. A walk is shown where the person sees it, another one is done at once.
- Border gates and garrisons are open for one player and shut for another: `passes()` at the beginning of each turn.
- The end, as in the original: who has neither a town nor an army is out, and what was his is nobody's; the last one left wins; a person who alone has towns wins after three days. A map can say that only its own events decide
  (`Map::usual`): then there is only the defeat. The computer does not win by towns alone.
- An army that a map puts on a barred cell may leave it now (one map has such).
- Checks: `h4map DATA MAP -rivals DAYS SEED`. Odd seed: one player is a person who only defends himself; even: computers only. After each day: funds, armies, gates, who is out, nothing left of the others' turns; every
  fourth day the picture against one drawn anew. `RECKON=1` with `-visit`: each battle both ways.

On the PC with a limit of 7.75 MB, 105 maps, 28 days: 0 wrong with either seed (with a person 1877 battles, 53 of them the person's, 61 towns taken, 15416 visits, 3292 buildings, 449 heroes hired, 7 defeats; the computers alone 2504
battles, 90 towns, one victory); eight maps for 14 days under the sanitizers. A day of all takes 0.8 s on the PC at worst. 0 wrong in `-visit`, `-army 30`, `-seat 60`, `-towns 16`, `-walk`, the six towns, 600 of `-battle`, 60 of `-arena`.
Two older things were found on the way: a siege in which neither side came to the other went on for ever (after 40 turns the besieged go out now), and a spell could be chosen while a question was open (only in the check).
SRAM of the fullest image: DV 97.71 %, M2 94.32, M1 97.71, Z0 99.86, OL 94.14.

hw-confirmed 2026-12-27 on DV at 504 MHz: A Land Without a King, two computers, 0.3 to 0.8 s for their turns, 0.15 s the longest step; Three Queens, 0.2 to 1.0 s, 3.7 s when one of them was seen on its way. On the sixth day one of
them attacked: the battle was loaded in 2.7 s and fought by the computer for both, its results, the town taken, the window of the defeat and the way back to the start page. NOT hw-tested: the largest maps, a victory, a siege of the person's
town with a garrison, the other boards.

Not there yet: allies (teams on a map are ignored), levels of difficulty, spells for the map, two armies that meet, caravans, prisoners, neutral armies that move, hiring in dwellings on the map; ships are bought but seldom used;
the films of the end: a window of the game's says who won.

### Stage 3.9: saved games

- `save.cpp`: our own format (`.h4s`), not the PC's. A head (map file, day, the order of saving, for there is no clock), then lists with a sign, the size of one entry and their number; what is in them goes as it lies
  in memory, the same on the board and the PC (`static_assert` on the sizes). A sum over all is looked at before the running game is given up; another version or a damaged file is refused.
- Loading: the map file is opened as for a new game, then everything that can change is put over it (`gameLoad()` between `World::open()` and `View::open()`); `World::dress()` leaves out what a new game begins with.
  Written and read through 16 KB, for a whole copy has no room beside a large map. On the card first beside the old one (`file.new`), then renamed.
- `files.cpp`: the game's own windows, `layers.dialog.save_game` and `load_game` with its bar, and the menu that rolls out of the panel's first button (`layers.dialog.scroll_menu`): load, save, restart, main menu. Where the original
  has the file's time stands the day of the game. The name of the map, or the last one used, is proposed, so the mouse alone is enough.
- Each morning after the others' turns the game is saved by itself under the original's names, "Autosave This Turn", the one before it is kept as "Autosave Last Turn". Not on the first day: opening a map would push out both.
- Not saved: a battle or a question that is open (the windows cannot be opened then), and how far things in the fog were with their movement.
- Checks: `h4map DATA MAP -save DAYS SEED`: every other day saved, played a day on, a damaged and a cut file refused, loaded, saved again (the same bytes), the picture compared, the same day played again (the same bytes).
  `-files CLICKS SEED [FOLDER]`: the menu and both windows with 0 to 100 games clicked and typed at random against pictures drawn anew.

On the PC with a limit of 7.75 MB, 105 maps: 0 wrong in `-save 8` with two seeds (62 to 371 KB a file) and in `-files 100`; ten maps under the sanitizers. 0 wrong in `-rivals 28` with either seed, `-seat 60`, `-towns 16`, `-walk`,
`-army 30`, `-visit`, the six towns; on some maps `-battle 100`, `-book 60`, `-spells`, `-arena 8`. SRAM of the fullest image: DV 97.71 %, M2 94.32, M1 97.72, Z0 99.87, OL 94.14.

hw-confirmed 2026-12-27 on DV at 504 MHz, A Land Without a King (152 x 152) and Three Queens: the menu; saved under the proposed name, a typed one and over an old one after the question, 36 and 80 KB in 0.06 to 0.1 s; the window is
there after 1.0 s; saved by itself on two mornings, 0.08 s each; an autosave loaded by the button and by a double click, a game of another map loaded, about 3 s; restart; main menu. NOT hw-tested: the largest maps, a list longer than the
window, a card that is full or pulled out while it writes, the other boards.

### Stage 3.10: skills

- `skills.cpp`: the 36 skills, what each step of one needs of the others, at most five families; the 48 classes, by the families a hero knows best. Up to three are offered: more of what is known first, and of the
  class's own families, then what is new, weighed by the game's own `table.skill_weights`; a map may forbid some. The computer's heroes choose for themselves, so does every hero that comes with a level already.
- `choice.cpp`: the game's own window, `layers.dialog.choose_skill`, over the map or a town, for each new level of the person's heroes one after another (`World::ripe()`). It takes 1.7 MB at most, so the map rests meanwhile.
  What came with a skill (spells of a school that is begun, the fallen who live again, the dead who are raised) is told on the map afterwards (`World::tidings()`).
- In battle: Tactics, Offense, Defense and Leadership for the army; Combat, Melee, Archery and Magic Resistance for the hero (two blows or shots from the third or fourth step on, shots at all only with Archery), the schools' own
  skills for spells and spell points. On the map: Scouting, Pathfinding, Seamanship, Estates, Mining, Summoning, faster spell points; after a battle Resurrection and Necromancy; Nobility makes the creatures of the town the hero
  governs grow faster (the one who comes to it first, or who is better at it).
- Corrected on the way: from the third level on each asks for 20 % more experience than the one before, not 12 %.
- Saved games have version 2: those of stage 3.9 are refused.
- Missing: Diplomacy and Charm (who joins), Stealth, the gifts of the higher classes, the places and the university that teach skills, the governor shown and chosen in a town.
- Checks: `h4map DATA MAP -skills HEROES SEED [FOLDER]`: heroes of any class rise up to level 70; what is offered can be learned, no two alike, never less than there is; the window clicked at random against pictures drawn anew.
  In the other ways the person's heroes learn after each battle and visit.
- Old mistakes found by the checks: the ring under a large figure was not wiped whole; a figure for which there was no room to be unpacked lost that movement (now the battle's cache gives way); on the largest map,
  Zanfas's Challenge, no battle could be opened in the test (now the map's and the battle's caches are smaller there).

On the PC with a limit of 7.75 MB, 105 maps: 0 wrong in `-skills 20`, `-rivals 28` and `-save 8` with several seeds, `-seat 60`, `-towns 16`, `-walk`, `-army 30`, `-visit`; the six towns; on some maps `-battle 100`, `-book 60`,
`-files 100`, `-spells`, `-arena` with and without walls; six runs under the sanitizers. Known: on Zanfas's Challenge one battle of five still lacked the memory for one movement of a figure. SRAM of the fullest image: DV 97.66 %,
M2 94.27, M1 97.56, Z0 99.82, OL 94.09.

hw-confirmed 2026-12-27 on DV at 504 MHz: on A Land Without a King the window over the map and over a town for several levels one after another (the experience was written into the memory by the probe), there after 1.1 s, a picture 80 ms,
2.9 MB of PSRAM free over a town; choosing by mouse and keys, the help by the right button. Zanfas's Challenge opens (48 s the first time, when 726 pictures are unpacked), a battle there with a hero who shoots, won, and the map again.
NOT hw-tested: a level reached by a battle or a visit, what is told of spells, the fallen and the raised, the other boards.

### Stage 3.11: Diplomacy, Charm and places that teach

- `teach.cpp`: universities (four courses), schools (two), the library and the guild of the veterans (one step more of what a hero knows), the huts (one skill, for nothing), the altars, the town's seminary and
  university. What each teaches is drawn when the game begins, of what the map allows (`Map::course`, `World::campus()`); a lesson costs 2000 gold but in a hut. The computer's heroes study too.
- `joins.cpp`: before a battle with an army only a third as strong some of it may join: by Charm for nothing (15 to 35 % of each kind), by Diplomacy twice as many for half the price. The same skills of the
  other side work against it; how many there can be is limited by the skill and the hero's level; Diplomacy does not move those of an opposed alignment, Charm neither the undead nor machines.
- `lesson.cpp`: the game's own five windows for lessons and the one for those who would join; the map rests meanwhile.
- Saved games have version 3 (who learned what where): those before are refused.
- The file of the unpacked pictures was full at 96 MB on DV after many maps, and HoMM4 did not start any more. Now it has 256 MB (an old one grows and keeps what it has; if the card has no room for that it stays as it
  is), and before a map or a battle for which there may not be room it begins anew (`Pack::room()`); so does that of the figures, still 96 MB.
- Corrected on the way: the marks of the map editor ("Event 1x2") were seen on the maps; the numbers of the army's upper row in the panel lay under the rings of the lower one, and the fourth ring was cut;
  a window with a large picture had no memory on Nature's Revenge (`View::yield()`: the map's grounds give way); a click on a gap in the picture of a building, on a tree before it, or on a side one cannot come to, now leads to its entry.
- Missing: the governor shown and chosen in a town, Stealth, the gifts of the higher classes.
- Checks: `h4map DATA MAP -lessons VISITS SEED [FOLDER]` and `-joins MEETINGS SEED [FOLDER]`: the rules, the money, the windows clicked at random against pictures drawn anew. `OWNMB=40` with `-arena`: a file that is soon full.

- Old mistakes in battles found by the checks: vampires and a phoenix that rises again counted dead of whom nothing was left twice; a movement of a figure had no memory to be unpacked in sieges on Sanral's Charge.

On the PC with a limit of 7.75 MB, 105 maps: 0 wrong in `-lessons 100`, `-joins 60`, `-army`, `-walk 30`, `-visit`, `-towns 16`, `-seat 60`, `-skills 20`, `-save 8`, `-rivals 28` with an odd and an even seed (the last six before the
corrections of the clicks and of the battles); the six towns, `-battle 100` on six maps, `-book 60` and `-files 100` on three, `-spells`; the HoMM3 list, for the platform's `fileOpen()` has changed: 0 wrong but `h3town`, where some windows of the right button "keep memory" (2 to 7 of them, and as many before this stage: no leak, but the cache of pictures comes back smaller after such a window, 512 KB for 1280). Six runs
under the sanitizers. SRAM of the fullest image as before.

hw-confirmed 2026-12-27 on DV at 504 MHz: the School of War on Unhappy Times: the window is there after 1 s, a picture 46 ms, 4.5 MB of PSRAM free; the help by the right button, Basic Tactics learned for 2000 gold, and the map again;
the file of the pictures has grown from 96 MB and goes on; the marks of events are gone, the panel's numbers are seen. NOT hw-tested: the other windows, those who join before a battle, a file that begins anew, the other boards.

### Stage 3.12: spells on the map

- `charms.cpp`: the ten spells for the map that can be learned. Bind Wound, Heal, Regeneration (one hero of the army), Mass Healing, Divine Intervention (all who live; the dead rise only in a battle); Summon Ship (the nearest empty ship the
  player has sailed); Town Gate (the nearest town of one's own that is free to enter); Mire (an army within 15 cells, half its movement at its next turn; it may be resisted); Pathfinding and Visions, till the day ends.
  The rest of the book's page for the map belongs to potions and scrolls and stays grey.
- An army without a ship may be led over the water when its hero can call one: it comes on the way. The computer's armies do so too; it casts no other spell on the map yet.
- `sheet.cpp`: two of the game's own windows: whom to heal, and what is known of an army (the right button). How much is told goes by Scouting, 0 to 5: a word for the number, the number, how a battle would end,
  the figures and a hero's skills. Visions counts as 4.
- Saved games have version 4 (whose a ship is, the spells of the day): those before are refused.
- Other than in the original: Visions a second time on the same day is refused and costs nothing.
- Missing: the map spells of scrolls and potions (Mana, Speed, Morale, Luck, Strength, Health, Endurance, Precognition, the freezing ones), Water Walk, which nobody teaches; the same window for towns and garrisons.
- Checks: `h4map DATA MAP -charms SPELLS SEED [FOLDER]`: spells at random by heroes made up at random, the points, the wounds, the ships, the place of the army, the windows clicked at random against pictures drawn anew.

On the PC with a limit of 7.75 MB: `-charms 45` over 105 maps, 0 wrong. Afterwards the other checks of the list, 0 wrong too.

hw-confirmed 2026-12-27 on DV at 504 MHz, with a hero who was given all spells through the probe: the book on the map's page (loaded in 0.43 s, 4.7 MB of PSRAM free), Heal with one and with two wounded heroes, Visions, Mire with
its web over the imps, Town Gate into the town and the map again, Pathfinding, Summon Ship refused in the game's window (no ship); the window about a neutral army (there after 0.6 s, 5.4 MB free). NOT hw-tested: a ship that comes, a spell that is resisted, the other boards.

### Stage 3.13: the maps' scripts

- `script.h` is the grammar (what an action, a condition and a number are made of), `map.cpp` keeps the scripts of a map as bytes (16 KB at most), `events.cpp` runs them: a row of frames, so that a window, a question or a
  battle may stand between two steps, and `World::stir()` goes on where it stopped. 105 maps have 936 events and 174 quests.
- When: on a day, again and again while a player's turn goes on, when a script calls, where an army steps on a mark, before a battle, after it is won or lost, at a visit. An army stops at a mark and goes on by itself if there was nothing to see.
- Seer's huts, quest gates and quest guards; a Pandora's box runs the placed events of its name; a prison's hero joins the army or stands beside it. The marks of the map editor are not drawn.
- The computer's players run their scripts too; a text is shown to the person only in the person's own turn, as in the original. A script may end the game: its own text is told then.
- A text that is too long for the screen (1918 letters are the longest) is shown page after page: OK, or a click on the paper, turns it. The original has a bar to scroll there.
- Saved games have version 5: those before are refused.
- Checks: `h4map DATA MAP...` walks all scripts to their last byte; `h4map DATA MAP -events ROUNDS SEED [FOLDER]` makes every event of a map happen, visits all huts, gates, boxes and prisons and walks onto the marks.

On the PC with a limit of 7.75 MB: `-events 2` over 105 maps, 0 wrong. The firmware is built for the five boards (SRAM of the fullest image: OL 94.1 %, M2 94.3, M1 97.6, DV 97.7, Z0 99.8). NOT hw-tested. The rest of the list found two faults, both mended with 3.14: see there.

### Stage 3.14: creature banks and the other places

- `sites.cpp`: the lairs of `table.creature_banks` (who is there, how they grow, what they have gathered, what the winner gets), veins that become mines for gold and materials, the sanctuary an army hides in (200 gold a day),
  the coliseum where one hero fights alone, the sphinx's gifts, campfires, lighthouses (more movement at sea), shipyards, ports and ferries, oracles and the map of the buried grail (`D` digs where the army stands).
- Hiring on the map: dwellings (one's own grow each week) and taverns; `deal.cpp` has the windows of the towns for them, and two more: the market (rate 3 from the menu, 2 at a trading post) and the oracles' map.
- The panel's second button opens the game's own menu.
- Other than in the original: the hole that digging leaves is not drawn. The computer's players do not go into the coliseum. Missing: the grail in a town, the smithy and the conservatory on the map (3.15).
- Two faults of 3.13 mended: the scripts' artifacts have numbers of their own, not the rows of the table, and a script could give another one; the computer's memory of the places it has seen could differ after a game was loaded.
- When there is no memory for a window's pictures, the map gives way (`View::yield()`): the market and the tavern had lost some of theirs.
- Saved games have version 6: those before are refused.
- Checks: `h4map DATA MAP -visit SEED [FOLDER]` visits all of this, clicks the windows at random and compares them with pictures drawn anew.

As it was committed it had faults, found when the whole list was run afterwards and mended with 3.15: visits ended the program on 11 of the 105 maps, and the numbers by which the map's files name artifacts were wrong, so that a place gave another
artifact than the map's maker meant. NOT hw-tested.

### Stage 3.15: artifacts

- `muster.cpp` is the army's window: its troops, the chosen hero's figure with what is worn, the pack, the skills; when two armies of one player meet, both, and troops and artifacts go from one to the other. `relics.cpp` is what each artifact does,
  in battle and on the map; potions are drunk, scrolls and wands cast. `smith.cpp` and `shops.cpp`: the smithies of the towns and on the map, the conservatories.
- Artifacts are taken up, given by places and scripts, won from a beaten hero, and saved. Saved games have version 7: those before are refused.
- Left out: the boots of levitation (the original's effect does nothing either); the blowgun and the moccasins are names in the data files only, the original's program does not know them; what a fallen hero's artifacts gave the army stays until the battle ends; shackles do hinder a retreat, but the button does not say why; the
  computer's players do not buy in shops; the list of a visited shop's wares under the right button.
- One picture is not drawn anew quite as it was: 17 pixels of a wood pile's window on the map The Dragon's Wrath, seen by the check only.
- Checks: `-muster ROUNDS` and `-shops ROUNDS` open the windows, click at random, and compare what is there before and after.

### Stage 3.16: sound and music

- `sound.cpp` plays the archives' sounds (packed, 22050 or 44100 Hz, one or two channels) over the loudspeaker code of Heroes III; the MP3 of `music.h4r`, and those among the sounds, go through Heroes III's decoder. The second core mixes. 104 bytes of SRAM
  more than before.
- `around.cpp` says what is heard where: the loops of the map near the chosen army, five at once, softer with each cell; the steps of the leader by what he is; what a place plays. Battles: each creature's walking, blow, shot, pain and death, spells, the gate, the winner's and
  the loser's tune. Grounds, towns, battles and the others' turns have their music; a window's tune comes once, then the ground's goes on from its beginning, as in the original.
- The memory: 410 KB of PSRAM for good, 256 KB of them for the sounds last heard, 64 KB for the music. On the largest map (304x304, two levels) that was too much for a battle. So the files are unpacked by pieces when there is little room, and a big figure
  goes into the file of the pictures while it is made; the ring of the pictures and, if need be, the sounds lend their memory for that moment. What still finds no room, a movement of a very big creature seen for the first time, is left out: the creature stands still. The check counts these as `cramped`.
- Of the names the game asks for only the might heroes of Order (`hero.might_mage`) have no sounds: those of the fighter stand for them. 35 spells have none of their own and sound like a curse, as in the original.
- Checks: every mode of `h4map` asks for the sounds and counts what is not there; `-sounds 0` walks over a map and through all names, `-sounds SONG OUT.raw SECONDS` writes what is heard. One song was compared with ffmpeg's: the same.

### Stage 3.17: Stealth, class gifts, governors, caravans

- `shade.cpp`: an army is hidden as well as the worst of it, and found by the best Scouting among those who look, one step better right beside them. Who slips by a neutral army learns something of it, once.
- What the 37 higher classes have of their own is a table in `relics.cpp`, beside what the artifacts do.
- The right button on a town, on a pass or on a mine that somebody holds opens the same window as on an army (`sheet.cpp`): how much it tells goes by the Scouting there and by whose it is.
- `caravans.cpp`: from town to town and from dwellings on the map to a town, 3000 of movement a day, on land, not past an enemy. Who finds the garrison full camps before the town as an army, or waits with the master of the caravans; who takes
  the town finds those who wait. `yard.cpp` is the four windows of it and the one that chooses the governor. In the town: the building, the menu, the governor's portrait; on the map V shows all caravans.
- A town beside the largest maps borrows the sounds' 256 KB while it is open (map 105 found no memory for it), and gives way itself to these windows if they find none.
- Saved games have version 8: those before are refused.
- Left out then, there since 3.26: the computer's caravans, garrisons in mines, caravans out of an ally's town.
- Checks: `-shade ROUNDS`, `-caravans WINDOWS` (both with a seed; the second clicks at random, counts every creature and lets days go by), `-save` has caravans on their way, `-seat` has governors, `-charms` opens the windows of towns.

Checked on the PC: the whole list over all 105 maps, 210 games of 28 days, 80 battles as they are seen (40 of them sieges), sounds. Three findings, all of the checks themselves or of memory: `-seat` asked for a governor who stood elsewhere too, `-charms` took an army that was
partly in the mire already for a free one, and the town of map 105 is mended with 3.18. NOT hw-tested.

### Stage 3.18: a new game, difficulty, allies, settings

- `head.cpp` reads of a map only what a list needs. `begin.cpp` is the game's own window for a new game: the maps of the card with their size, players and how they are won, what the author says of the chosen one, the five levels of difficulty, whether guards
  may move, and who plays which colour with which towns. Heroes IV begins with it, and `N` in the game leads back to it. The last map and choice are there when it opens again.
- Difficulty, as in the original: how many creatures neutral armies have, what the computer's players get in a day, how well they fight against neutral armies, what a hero learns; at the first level the computer does not think of what comes back for a blow, and takes heroes lightly.
- Allies, where a map has them: they do not fight each other, share what they see, pass each other's garrisons, and win and lose together. Places and towns stay with who has them.
- `options.cpp`: the game's two windows of settings, for the map (`O`, and in the menu) and for battles (the button there, `O`): how fast armies and battles are, sounds and music, whether the others' turns are shown, a reminder before the day ends, the grid,
  the words over the field, battles decided at once. What the board can not do is not lit. They are kept in `/pico-heroes/settings.cfg`.
- The keys are the original's now: `O` settings, `P` the oracles' map, `Q` nothing yet, `V` caravans; Shift and `V` lifts the fog, `N` asks and leads to the list of maps.
- The computer casts no spells on the map: neither does the original's, whose `adventure_ai` has none. That point of the plan is dropped.
- Saved games have version 9: those before are refused.
- Left out: a time limit for a turn (the original has it in the network game only); random maps (the original makes none). Several people, the kingdom and the quests came with 3.21 and 3.24, allies' towns with 3.26.
- Checks: `MAPS-DIR -begin CLICKS SEED` clicks the new game's window at random over all maps, `-options CLICKS SEED` the settings; `LEVEL` (0 to 4), `MAN`, `KINDS` and `ROAMS` in the environment set how the other checks begin their game; `-arena` has random settings and every fourth
  battle is a quick one; `-rivals` sees to it that nobody takes from an ally.

Checked on the PC, at the third level of difficulty: the whole list over all 105 maps, 210 games of 28 days, 90 more on the 18 maps with allies at all five levels, 80 battles as they are seen (40 of them sieges) and 32 with random settings, 1800 clicks on the settings, 5600 on the new game's
window: 0 wrong but the 17 pixels of map 90, and four checks that expected a battle with an ally (the checks are mended). All five boards build. NOT hw-tested.

### Stage 3.19: surrender, prisons, armies that roam

- Surrender (`S` in a battle, or its button) costs what the creatures left cost in gold and 500 for a hero and each of its levels, less by Charm or Diplomacy; the army keeps everything it still has and goes to the nearest town of its side. Not against neutral armies,
  not without a town ten cells away or more, not with shackles in the battle. From inside a town one cannot retreat, but its garrison may surrender and comes out as an army beside another town. The game says why something cannot be.
- The computer gives up, too, in battles with a person: once, when it is less than half as strong and would not live through the next turn. It asks to surrender if it has the gold, else its heroes retreat; a hero with a better tongue than anybody on the other side
  is not refused. Never at the first level of difficulty, half as often at the second.
- `captives.cpp`: the heroes of a player who is beaten and has not fled live on in the prison of the town that was fought for, or of the winner's town that is the nearest; if he has none they are dead, and so it is after a neutral army's victory. They are let out when their player
  takes the town, or when he looks into the prison and there is room now. The prison has the original's window (`yard.cpp`), from its building or the town's menu.
- `wild.cpp`: the armies of nobody have a turn after all the players. A map says which of them wander, and how far: they go up to six cells a day and attack who is near and less than twice as strong. Guards do so only if the game was begun with "guards move", within half a
  day's way, and go back to their place then.
- Saved games have version 10: those before are refused.
- Left out: neutral heroes do not take mines and towns; the game does not propose to surrender by itself; where nobody is a person (a check) neutral armies stay.
- Checks: `-yield ROUNDS SEED` fights with armies and towns where one side retreats, pays or is taken prisoner, and counts every creature and coin; `-rivals` with `ROAMS=1` watches how far the armies go from their places; `-save` has prisoners, `-caravans` opens the prison, `-arena`
  answers what the computer asks.

Results (PC): with guards that move and difficulty 3, 1680 runs over the 105 maps (walks, armies, visits, musters, shops, towns, places, scripts, caravans, shadows, charms, yields, saved games, skills, lessons, joins), 210 games of the computer's players, 80 battles,
6 towns, books, files, sounds, settings and the pages before a game: 0 wrong, but for a few pixels of the map under a window on maps 81 (10) and 90 (17): it is another picture there when all is drawn anew, and the picture that stays is a good one; not found yet why.

A mistake that was there since stage 3.8, found by drew on the board: an army that walked was not seen in four frames of six. `World::WALKS`, a computer's turn, hid the figure's `WALKS`, so the few frames of setting off were shown for the whole way. `Doing` is an `enum class` now, and `-army`
looks whether who walks has a picture in each frame (the series above ran before that; `-army` was run anew on 5 maps: 0 wrong).

hw-confirmed 2026-12-28 (DV, 504 MHz): only that it starts, unpacks the new windows (40 s, once), lists the maps and begins a game. All the rest of this stage is NOT hw-tested; the sanitizers were not run on it yet.

### Stage 3.20: the main menu, the pointers

Drew missed both on the board: the game began with the list of maps, and the mouse was the same arrow everywhere on the map.

- `front.cpp`: `Front`, the main menu: `layers.menu.main.0800` over `bitmap_raw.menu.main.0800`, the newest addition's picture (three bytes a pixel, blue first; four pixels of five, 600 KB while it is open). New Game and Options roll out the scroll that the panel's menu has
  (`Scroll` has more items now, and grey ones). Credits run as in the game. Grey, for there is nothing behind them: campaigns, tutorial, multiplayer, high scores. Replay Cinematic was left out till 3.28. Quit asks, then leads to the start page. The list of maps, a game that is left and
  one that has ended come back here.
- `pointer.cpp`: `Pointers`: the game's glove, and on the map a horse (go), a rearing horse (visit), swords (attack), two arrows (one's own army), a ship, a ship that lights up, an anchor (ashore), each with 2, 3 or 4+ for the days it takes; arrows at the edges of the screen. `World::points()` has the
  original's rules. The way is looked for when the mouse has rested for 40 ms; a search that went everywhere in vain is remembered. A battle has its own as before, but with cleaner edges.
- What core 1 shows has to lie in SRAM: 1.3 KB for the pointer, taken from the canvas (`CANVAS` 9600 pixels instead of 10240). Two places had the old size written out (the panel's colours, 320 x 32, and a battlefield's ground, 160 x 64) and wrote over what lies behind it: a crash on the board, nothing to be seen on the PC.
  Both follow `CANVAS` now. The sanitizers would have told: run them after such a change.
- Not there: the pointers for waiting, for splitting a troop and for the spells on the map.
- Checks: `h4map ... -front CLICKS SEED [FOLDER]` (the menu at random, and a picture of all pointers), `-points TIMES SEED` (what the pointer tells is what a click then does).

- Found by the checks with other seeds: on maps larger than 256 the fog that a mine or a tower clears stayed on the screen in the south and east until one scrolled. The table of changed blocks (`View::_block`, 64 x 52) was too small for 304 x 304 (77 x 62), and what lay outside was dropped.
  Its places go round now, and the part of the map that is seen tells which one is meant: no more SRAM. (`-visit` with an even seed goes through the fog, with an odd one without it: run both.)
- Left as it is: on the largest map the objects beside an open hire window may be missing, there is no memory for both; they are back when it is shut. On map 90 a few pixels at a shadow's edge differ when all is drawn anew.
- On the PC, all 105 maps: `-points 300`, `-army`, `-walk 40`, `-visit` (three seeds), `-rivals 28`, `-towns 16`, `-events 2`, `-caravans 60`, `-save 8`: 0 wrong but for the two above; battles, files, `-front` with five seeds, settings, `-begin 700` with three seeds: 0 wrong. The sanitizers find nothing (parts of 3.12 to 3.20, before the fog's repair).
  They had not been linked with the sound till now, and found two faults of the tests. All five boards build; Z0 has 572 bytes of SRAM left.
- hw-confirmed 2026-12-28 on DV at 504 MHz: the main menu (open in 1.7 s), scenarios, credits, settings and back, Quit; the pointers over a fountain, a guarded chest and the screen's edges; the walking hero is seen in every frame. NOT hw-tested: the fog's repair on the largest maps.

### Stage 3.21: the quest log, the overview of the kingdom

- `realm.cpp`: `Realm`, both windows from the game's own layouts (`layers.dialog.quest_log`, `layers.dialog.kingdom_overview.*`). Keys `Q` and `K`, and the first two rows of the game's menu. `wealth.cpp`: what they tell (`World::income`, `roll`, `errands`).
- The log has the quests of visited places that are not done, and the tents whose keys one has. A click on the small map closes it and shows the place. 42 of the 174 quests on the 105 maps have no words for the log: then the quest's name stands there, or its place's.
- The overview: towns (income, garrison, creatures for hire and how many), heroes (skills, the primary numbers, biography, spell book), armies (place, movement, strength), and what one has and earns of each material. A click chooses, a second one right after it enters the town or takes the army;
  the right button tells where the income comes from.
- The income is what the next morning brings, heroes in towns and the treasuries' interest too; the mills, which pay once a week, are left out. The test found that heroes who hold a mine or a pass got no morning of their own (`World::newDay`): mended.
- Differs from the original: troops are not moved between the rings here.
- The menu's letters get smaller when its longest row does not fit ("Kingdom Overview").
- Checks: `h4map ... -realm CLICKS SEED [FOLDER]`: a kingdom made at random, clicks at random, each window drawn anew must be the same, and the income must be what the next nine mornings bring.
- Found by the checks: in the window of a new level the last three rows of some skills' icons were missing when it was drawn anew. `CANVAS` is smaller since 3.20, so the strips a window is drawn in end elsewhere, and a picture that reaches a little out of its place was left out of the next strip.
  `reaches()` in `window.h` is asked now wherever something is skipped. After a change of `CANVAS` run the tests of all windows, `-skills` too.
- On the PC, all 105 maps: `-realm 60`, `-skills 20`, `-shops 20`, `-lessons 100`, `-joins 60`, `-muster 30`, `-caravans 60`, `-charms 45`, `-visit`, `-army`, `-save 8`: 0 wrong but for map 90's 17 pixels; before the last change of the windows also `-walk 40`, `-towns 16`, `-seat 60`, `-events 2`, `-shade 40`, `-yield 40`, `-rivals 28`, battles,
  sieges, books, sounds: 0 wrong. Settings, menu, files, `-begin 700` with six seeds: 0 wrong. The sanitizers find nothing. All five boards build; no more SRAM than before.
- hw-confirmed 2026-12-28 on DV at 504 MHz: the overview (0.8 s) with its three lists, from the key and the menu, into the town by a double click, the hero's book and back; an empty quest log (0.6 s). NOT hw-tested: a filled log, long lists.

### Stage 3.22: the scenario's information, the thieves' guild, the high scores

- `renown.cpp`: `Renown`, four windows from the game's own layouts (`layers.dialog.scenario_information`, `.thieves_guild`, `.win`, `.high_score`). `score.cpp`: what they tell. Keys `I` and `G`, two more rows in the game's menu, `High Scores` in the main menu's options.
- The scenario's information: the description, how one wins and loses (the words of the map's own scripts where it has some), the teams, both difficulties. A description that is too long is shown whole by the right button.
- The thieves' guild: towns, armies' strength and income of all players as columns.
- The score (`World::score`): eleven parts, the time by the two difficulties, the other nine as points, each with a limit. `World::fame` counts battles and quests while one plays; only a battle against somebody not much weaker gives points. After a victory the window asks for a name, and who is among the best sees the table.
- The table is `/pico-heroes/heroes4/best.bin`, with a sum over it; a damaged one begins anew. `Reset` asks first.
- Saved games are version 11 now; those of version 10 are still read, with no battles counted before.
- Differs from the original: the numbers in the first table are ours; the campaigns' tab has only that first table; who lifts the fog (Shift and `V`) gets no points; materials count in the guild's income as they are worth in gold.
- The flash: HoMM4's image grew over its 1 MB. HoMM1, which needs 0.55 MB, begins at 0x560000 now, and HoMM4 has 1.375 MB, of which 1.01 are used; HoMM2's sprite store has not moved. The limits: `src/heroes*/ld`, `two.h`, `__frank_flash_reserve` in `CMakeLists.txt`.
  All images must be flashed together once: an older start page would look for HoMM1 in the old place.
- Checks: `h4map ... -renown CLICKS SEED [FOLDER]` (a game some time later, all windows clicked at random and drawn anew, the parts of the score within their limits); `OLD=FILE h4map ... -save` reads a game that an earlier version saved.
- On the PC, all 105 maps: `-renown 60`, `-save 8`, `-realm 60`, `-events 2`, `-muster 30`, `-towns 16`, `-army`, `-visit` (an odd and an even seed), `-caravans 60`, `-yield 40`, `-rivals 28` (two seeds): 0 wrong but for map 90's 17 pixels. `-front`, settings, `-begin 700` with three seeds, files, battles and sieges on some maps: 0 wrong.
  Two saved games of version 10 are read whole. The sanitizers find nothing. All five boards build; no more SRAM than before.
- hw-confirmed 2026-12-28 on DV at 504 MHz: the information (0.9 s) and the guild (0.7 s) by their keys, the menu's rows, the table from the main menu (2.1 s the first time, 0.9 later) with both tabs and `Reset`; the score after a victory (brought about through the probe), a name typed, the new line marked in the table and still there after a restart;
  HoMM1 starts from its new place. NOT hw-tested: a victory that was played for, a saved game of version 10 on the board.

### Stage 3.23: the campaigns, the tutorial

- All 18 campaigns with their 70 maps, and the tutorial, lie in the archives the card has already: no new files. A map of theirs is called `*NN.M` (campaign, map; `*18.0` is the tutorial) wherever a map's file is named, also in `h4map`.
- `campaign.cpp`: what the campaigns' files say, and what goes on from one map to the next. A map names the heroes and artifacts it wants; those named come first, for the others the strongest of the person's heroes take the places. `World::departs()` gathers all heroes, those in prisons too, and the artifacts the map lets go;
  `boards()` chooses who comes, `lands()` puts them there with skills, spells, experience and what they wear. A map has a highest level: more experience is not given there.
- Two campaigns take up heroes of others. Who has won a campaign leaves them in `/pico-heroes/heroes4/won-NN.bin`; without such a file the heroes are those the map brings itself.
- `trail.cpp`: `Trail`, the game's own windows: the choice of six pictures (a tick on those that are won), the story before a map with its voice, which can be begun again or halted, three tabs, the difficulty, the guards; the story after a map where there is one; the results with their average, five times as much for the table.
  In the table one types the name into the new line, as in the original.
- The main menu's `New Game` has five rows now; long ones take two lines, as in the original. Without an addition's archives its row is grey.
- Saved games are version 12, with the campaign in them; versions 10 and 11 are still read. In a campaign the first day is saved too.
- Messages may have 5200 bytes now, before they were cut at 2000: the longest one of all maps, in "Bloody Cove", has 5083.
- Checks: `h4map DATA -tours` wins all maps at once and compares who comes with who was asked for; `h4map DATA - -trail CLICKS TOUR [FOLDER]` clicks through the windows; every other mode takes `*NN.M`, with the heroes of the maps before.
- On the PC: `-tours`: 101 places, 91 of them for somebody by name, 89 came, 69 artifacts, 57 limits of level: 0 wrong (who is missing is freed or joins while the map is played). `-trail 60` over all campaigns: 0 wrong.
  The 71 maps with `-realm 60`, `-events 2`, `-army`, `-visit` (an odd and an even seed), `-towns 16`, `-caravans 60`, `-yield 40`, `-muster 30`, `-renown 60`, `-rivals 28`, `-seat 60`, `-save 8`: 0 wrong.
  The 105 usual maps with the whole list of CLAUDE.md: 0 wrong but for map 90's 17 pixels. Eight games of versions 10 and 11 are read whole. The sanitizers find nothing in the engine (`-tours`, `-trail`, campaign maps and the usual list). All five boards build; no more SRAM than before: DV 97.7 %, Z0 has 564 bytes left.
- hw-confirmed 2026-12-28 on DV at 504 MHz: "A Pirate's Daughter" (5 maps) and "Another Bard's Tale" (3) from the choice to the table, the tutorial, a saved game of a campaign map loaded. The victories were brought about through the probe. The story's window takes 2.1 s; 440 KB of PSRAM are free on the largest map.
  NOT hw-tested: how the voices sound, a map that was played for, campaigns that take up others' heroes, the other boards.

### Stage 3.24: several persons by turns

- As in the original, several colours can be ticked before a game (`Begin::turnMan`); one always stays ticked. `Setup::persons` has their bits, 0 is one person as before; campaigns have one.
- `World::eye` is who looks at the screen, `me` stays who began. `Fog` keeps for each cell which person has seen it, only when there are several. The chosen army, the news, the caravans' news and who has been told of their fall are kept for each person.
- Before a turn the map and the panel are hidden and "It is Red's turn now." is shown, in the game's own words; also when a game is loaded, and when a person is attacked in another's turn. Who falls is told so, and the others go on; the game is lost only when no person is left.
- Two persons on one field: each commands their own side, and the button with the computer's lead counts for the side whose turn it is.
- Found on the way, older than this stage: the arena's table of 90 pictures could be full, then a pointer was missing. The pointers alone take up to 72; battles of the test need up to 92. It has 144 now.
- Saved games are version 13; 10 to 12 are still read.
- Checks: `h4map -persons TURNS SEED` (with `PERSONS=63`, a bit for each colour): the order of turns and days, each person's own fog, battles between persons, players who fall. `PERSONS` counts for every other mode too, with `-arena` both sides are persons. `-begin` compares who was ticked with who plays.
- On the PC: `-persons 45` over the 105 maps with two seeds: 545 battles between persons, 27 by others against one who did not have the turn, 97 persons out: 0 wrong. The usual list over the 105 maps: 0 wrong but for map 90's 17 pixels; six games of version 12 are read whole.
  The 71 maps of the campaigns with `-army`, `-events 2`, `-save 8`, `-rivals 28`, `-caravans 60`, `-visit`, `-yield 40`: 0 wrong. In 3.23 `-army` had been called there with no days, which checks nothing; with days it needs to know that an empty ship sees nothing.
  The sanitizers find nothing (`-persons`, `-arena` with two persons, `-save`). All five boards build; no more SRAM than before: DV 97.7 %, Z0 has 564 bytes left.
- hw-confirmed 2026-12-28 on DV at 504 MHz, "Beyond the Lake" with two persons: the black screen between the turns, each one's own map and panel, a battle in which both lead their sides, the computer's lead for one of them, the results, the prisoners told to both, the second day saved and loaded.
  The battle was brought about through the probe. The board showed what the PC could not: `main.cpp` had let the computer lead the person who was attacked. A saved campaign of version 12 was read too. NOT hw-tested: more than two persons, one who falls, a siege between persons, the other boards.

### Stage 3.25: the view of the world, trade, the last turn once more

- The game's menu has all its rows now, in the original's order. Keys as there: `V` the view of the world, `R` trade; `L` is taken by loading and `A` by the army, so the last turn is `T` and the caravans are `W`.
- The view of the world (`atlas.cpp`): the map at a half, a quarter or an eighth, with a sign and a flag for each place, army and heap that the person sees. All of it does not fit beside the map, so it opens in steps: the small maps while the map is awake,
  the frame while it rests, then the map is woken and drawn part by part, the middle first; until then the small map stands there. What stays when one scrolls is moved. `World::marks()` says what is where.
- Trade (`Deal::GIVE`): the original's window; resources are given to an ally, nothing comes back. Without allies the game's own words say so.
- The last turn once more (`past.cpp`), as the original does it, also against the computer alone: each change of an army's place and look, of a thing's owner and picture is written down, 2000 at most, with who saw it. To show it the things are turned back and
  the armies are drawn from the list; the game's own armies are not touched. Esc, Enter or a click ends it. It takes about 80 KB of PSRAM and gives them up when a picture has no room: on the largest map with six persons there may be nothing to show. It is not in the saved games.
- Pointers: the hourglass while others play, the divided troop while Shift is held in the army's, the town's and the caravans' windows, the wand over whom Mire can reach.
- Found on the way, all older than this stage: at the map's left edge the stars of the dark were read from in front of their list (`View::veil`, a negative remainder), a few pixels of any colour; on the largest maps a walking army could be unseen, as there was no
  memory for its picture (`World::head` now takes a ground from the map); the small map in windows used owners that were not counted yet when the panel had not been drawn.
- Checks: `h4map -atlas CLICKS SEED [FOLDER]`: what was scrolled is the same as when drawn anew, no memory is kept. `-rivals` with an odd seed and `-persons` show the last turn again: the game's state and the picture are the same afterwards; `PAST=FOLDER` keeps pictures. `-visit` gives to allies: the sum of all stays.
- On the PC: `-atlas 40` and `-visit` over the 105 maps, `-persons 45` with `PERSONS=63`: 0 wrong but map 90's 17 pixels; `-rivals 28` with seeds 7, 8 and 9: 953 days shown again with 1430 walks (another 125 turns with several persons), 0 wrong. The usual list over the 105 maps and the 71 maps of the campaigns
  (`-army 14`, `-events 2`, `-save 8`, `-rivals 27`, `-caravans 60`, `-visit`, `-yield 40`, `-atlas 40`): 0 wrong. The sanitizers find nothing. All five boards build, no more SRAM than before: DV 97.7 %, Z0 has 564 bytes left.
- hw-confirmed 2026-12-28 on DV at 504 MHz: the menu with its new rows; the view of the world of "Witch Hunt" in 1.8 s, 209 signs, some seconds more until all of the map is drawn, three sizes, back to the map; 15 wood given to an ally on "Wheel of Mis-Fortune (Allied)"; the others' turn
  shown again to its end in 28 s and ended by Esc, with the fog lifted through the probe. After a game without fog the next one had none either: `Fog::close()` puts it back. NOT hw-tested: the new pointers (the probe's pictures do not show them), the other level in the view, several persons with the last turn, the other boards.

### Stage 3.26: compared with a film of the original, garrisons

- **Creatures, spells and heroes' faces were wrong on all maps till now**: the numbers in the maps were taken for places in another list. Games saved before keep the wrong troops.
- Hints in the bar and under the right button (`hint.cpp`, `tips.cpp`), the yellow arrows, the creatures' own books, the battle's panel, the rising words as the film shows them.
- While it loads (`loading.cpp`) the menu's picture stands there (the start, the unpacking, the list of maps), and over a map one of the 75 pictures of the campaigns, a campaign's map with its own, with its name and size. The menu's picture is kept for the menu.
- Neutral armies with a living hero take mines, dwellings and towns that somebody owns.
- The computer's players send caravans every fifth day: from their dwellings to the nearest town with the building, as long as 2500 gold are left, and garrisons to where their armies are.
- An army that enters an ally's town sees it as a guest (`World::guests()`): it learns, buys at the smith's and a ship, moves its own row, and sends caravans to towns of its own. The garrison, the houses and hiring are the ally's.
- Garrisons (`World::lodges()`, `Yard::POST`, the original's window): an army that comes to an own mine or stays in the gate of an own pass leaves troops there and takes them; without an army chosen a click on it opens the window, and who comes out is a new army.
  To an ally creatures may only be given, no heroes. Guards that the map makes swear (`Place::stays`) never leave, nor does who joins them. Who has walked today does not walk again out of the mine. The computer leaves nobody there.
- Auto combat: when the player's side is lost the game asks whether to surrender, and when that is refused whether to retreat (`Arena::offers()`).
- The largest maps: the search for ways gives up its room (about 800 KB) while a window is open (`World::lean()`); a town, the army's window and the caravans' had no memory there, the last one once without its words.
- Checks: `-posts WINDOWS SEED [FOLDER]` (mines and passes, clicked at random: nobody is lost, nothing comes from an ally or the sworn), `GUEST=1` with `-caravans` and `-seat` (an ally's town), `GIVEUP=1` with `-arena` (few against many), `-loading 0 SEED`, `LED=1 ROAMS=1` with `-rivals` and an odd seed (neutral heroes).
  `-visit` now and then said on map 14 that a window was another when drawn anew: with little memory the objects around a window are given up till it is closed, and the check drew all of it; the game never does.
- Not there: the network game (GameSpy is gone; the original uses WinSock) with its time limit (the films came with 3.28). The kingdom's overview does not list the garrisons.
- hw-confirmed 2026-12-28 on DV at 504 MHz: the pictures while it loads (1.2 s the first time, 0.46 later). NOT hw-tested: the ally's town, the garrisons, the question in auto combat, neutral heroes and the computer's caravans.

### Stage 3.27: nobody sees how a screen is painted

- `curtain.cpp`: all painting goes through `toPalette()`, and there it is caught. A screen with other colours (`curtainFalls`, `curtainRises`) is made in 300 KB of PSRAM while the old one stays; then the
  colours and the copy come right after the beam has left the picture (`h3::nextFrame()`), the copy runs ahead of the beam. With less than 400 KB free it is black for a while as before, and the log says so.
- A part of 12000 pixels and more that is painted with the same colours (`Change`; a town and a battle from 60000) keeps only the words that differ, in 320 KB or as little as there is, and shows them at once.
  Not while the map scrolls or a battle moves: each would wait for the beam.
- What was seen stays while a window's pictures are read: text and black come only when there is something to say (`blanks()`).
- Faster: `toPaletteFast()` takes four pixels at a time with `uqadd8`, `skinDraw()` whole runs that are solid or empty, `Notice::solid()` keeps the map from being drawn under a message. A message window of
  600 x 280: 84 ms of painting instead of 121 (measured with timers that are taken out again).
- The first unpacking had no memory while the loading picture was there: `Loading::lighter()` keeps only the strip with the words. No host test of its own.
- The town's object is in PSRAM now, 1.4 KB of SRAM: Z0 has 888 bytes left.
- Checks: `curtain.cpp` is in all of `h4map`'s modes, the pictures are drawn anew and compared as before; once with a buffer of only 8 KB, too. `curtainFalls()` is the firmware's only.
- hw-confirmed 2026-12-28 on DV at 504 MHz: the unpacking, the menu, saved games, the list of maps, two maps, messages, the game's menu, the kingdom, the army's window and a town: right pictures, never black in
  the log. The user looked at it there on 2026-12-29: definitely better. Still slow is reading: 0.6 to 0.8 s for a town, 1.5 for the army's window.

### Stage 3.28: the films

- `film.cpp`: Bink ("BIKi") written after FFmpeg's description of the format, the numbers of its tables in `filmdata.h` (LGPL-2.1-or-later, named there). `Film` is the decoder, `Reel` a first film and one that goes
  round after it, in time and with sound, `Cinema` one over the whole screen in the game's frame. All 20 films of `movies.h4r` come out as with ffmpeg: the pictures byte for byte, the sound within 1.
- Where: the two logos at each start (a key or a click ends them), the introduction the first time and with Options, Replay Cinematic; `win_game` and `lose_game` before the score and the menu; in the window after
  a battle those of a victory, a defeat, a retreat, a surrender, a town taken or held. `prison_*` and `lose_siege_intro` are not shown: `prison_*` is not used by the original.
- Without `movies.h4r`, or without memory for one, the game goes on as before. `Film::open()` wants 0.5 MB for a small film, 2.3 for `win_game`.
- The palettes: the colours of 18 films are counted once, about two minutes, and kept in `/pico-heroes/films4.bin`; that is done with the first unpacking.
- The sound: a ring of 65536 frames in PSRAM that `soundMix()` adds at the music's level (`soundFilm`, `soundFilmPut`); music waits meanwhile.
- PSRAM: a cached write runs at 16.5 MB/s, one past the cache at 60. `h3::bigPut()` forgets the cache's lines and writes past it; the decoder and the curtain use it. Blocks that are the same in both pictures are
  not written at all.
- `Film::paint()` goes from the film to the palette's colours in one pass, two pixels at a time (`smlad`, `sadd16`, `usat16`), not through `pieces()`: that waits for the beam. 27 ms for a picture of the introduction, 80 before.
  Neither `-O3` nor the code in SRAM made it faster, so both were taken out again; the decoder's code in SRAM gains 14 %, which is not worth 7 KB.
- What comes too late is decoded and not shown. DV, 504 MHz: the introduction (15 a second) loses 22 % of its pictures, `lose_game` 40 %, `nwc_logo` (30 a second, 30 ms to decode one) two of three; the small ones are not measured in the window.
- Checks: `h4map DATA - -films SEED [NAME [EVERY]]`: every film to its end in time, what is painted by parts is the same as the whole, loops go round, 24 times with bytes that are wrong, all memory comes back.
  Four seeds: 0 wrong; two of them under the sanitizers, too.
- hw-confirmed 2026-12-28 on DV at 504 MHz: the logos, the introduction and its end by a key, the film after a victory in battle, `lose_game` (the end was written into the memory by the probe) and the menu after it: right
  pictures and colours. NOT hw-tested: the sound by ear, the other results of a battle, `win_game`, other boards.

### Stage 3.29: compared with the tutorial

The tutorial (`*18.0`) as a player of the original goes through it, 45 minutes, against ours. What was different and is now as there:

- Wild creatures that are worth no more than a fifth of the army ask to run: "The enemy turns to flee at your approach", with Let Them Run (they are gone, nobody learns anything), Fight, Use Quick Combat (this battle
  only). `World::shies()`, `Say::RUNS`, the window `layers.dialog.enemy_runs`. After the map's scripts, Charm and Diplomacy, as there; not with Quick Combat in the settings, and no key answers it.
- Creatures and heroes stand in windows as faces in rings, 52 pixels wide, with their number or "Dozens" below, not as square pictures with their names; skills are 52 wide, too, with the mark of how well they are known.
  A spell and a skill of a shrine have a rim.
- A shrine names the skill with its level ("Advanced Life Magic", it was "Life Magic") and shows it; who learns the spell is there with a face. So is who learns spells with a new skill.
- Guards of banks, dwellings and old mines: with Advanced Scouting near by they are counted ("70 bandits"), with Expert the window tells how the battle would end. Of a mine's garrison nobody knows the number.
- The right button on a place tells what is known of it: who guards a bank, that it is empty, how many can be hired, the shrine's spell, that somebody was there already. It was always the same general text.
- Between two armies: who has walked too far is told so ("The titans do not have enough movement to make this transfer"), before nothing happened. Going on board or ashore takes the rest of the day.

The same already: the numbers of the creatures, what their spells do (12 magi: Magic Fist 57, Poison 28, 19 skeletons), the market, the smith's prices, the level window, the texts of the schools and the War University,
every number of the final score and the rank (210: Wolf), the question at the end of the day.

- Known: the window of the experience of several heroes has no faces with a small star; the windows of the mana vortex and the temple have no faces.
- An old mistake found by the address sanitizer: smaller pictures with a scale beyond 1/6 took their number in the pack from behind the end of a text (`smaller()` in `pack.cpp`). The numbers of the others are as before,
  packs on cards stay good.
- Checks: the whole list over the 105 maps, the towns, battles, sieges and books: 0 wrong. The 71 campaign maps in ten modes, 710 runs: `-lessons` complained on 13 of them of a hero without a face, which was the
  test's own fault (it taught heroes who come from the map before); corrected, 0 wrong. `-joins 300` on three maps. After the correction in `pack.cpp` only the modes with such pictures again (`-muster`, `-shops`,
  `-caravans`, `-charms`, `-visit`, `-skills`, `-towns`, `-persons`, `-realm`, on one or two maps each): 0 wrong. The address and undefined sanitizers on some maps: 0 wrong.
- Sizes: the flash 84 to 86 % of HoMM4's 1408 KB on the five boards; SRAM 94.2 % on OL, 94.4 on M2, 97.8 on DV and M1, 99.9 on Z0 (464 bytes are free there).
- hw-confirmed 2026-12-29 on DV at 504/126/126: the tutorial begun, a walk, the end of the day, a shrine's window with the spell in its rim and the hero's face, the right button on the shrine. The image with the
  correction in `pack.cpp`: only the start, the film and the main menu. NOT hw-tested: the question about the enemy who runs, the counted guards, the other boards.

### Stage 3.30: the Russian version, the board's settings, films in time

- The first start with other archives ended with "No memory to unpack a picture": the window of a campaign's maps has 11 large layers, and all of them stayed in memory till the last was done. `Pack::group()` gives each
  to the file as soon as it is there (`leave()`). `h4map DATA - -first 0` makes a pack from nothing as the board does, `H3_LESS=KB` with less memory. The files are the same byte for byte.
- The Russian version (Buka) runs: the archives have other sizes, the texts are cp1251, the maps are the English ones. Words that were ours are the game's own now: he, his, him, the colours of the players, the
  alignments, "Scroll of ..." (`World::spoken()`, `speaks()`, `colour()`, `side()`, `nameOf()`).
- The settings of the game have a button "Board" where the original has the larger sizes of the screen. Behind it are the settings of the start page (`src/heroes4/app/board.cpp`): the FPS line, the card's sign, the
  brightness, the mouse, the sound's output, the clocks, the date, information, restart, USB update. `Board` (`core/board.cpp`) shows any list of names and values in the game's window for loading; English, or Russian
  with the Russian files. They are the same lines of `settings.cfg` as in the other three games. HoMM4 goes by the date, too: its files bore the day the firmware was built, and with its settings it wrote a date that made the others lose theirs.
- The line of figures (FPS, processor, picture, memory, card, time) is in the first 16 rows over the map and the towns, where the frame has nothing to tell (`Strip`); F and F12 switch it for a while.
- Films: `nwc_logo` has 30 pictures a second, and its sound stopped again and again, for it came with pictures that were late. A film is read a second ahead now and its sound is there long before its pictures
  (`Film::ahead()`, `Reel::hears()`); after a silence the pictures go with the sound. There is one frame, not two: what is new is put there two rows of blocks later, when nothing can be moved from below it any more
  (no vector is longer than 15). It is read and written past the cache (`bigPast()`), in rows of blocks that moved the same way. Only what changed is painted (`paintNew()`). The pictures are the same byte for byte.
  On DV at 504/126/126 the logo took 15.2 s with 70 pictures seen, now 13.0 (its own time) with 127; making its pictures 11.4 s, now 7.3. A film needs 440 KB less.
- HoMM3: "Settings of the board" did not open during a game on a large map: there was no memory for the window over the settings' window. The caches give way now, as for all others (`dialog.cpp`, `h3room`).
- Saved games with Russian names, the morning's own too, were not written: the card's names are UTF-8, the game's texts cp1251. `fileName()` and `nameOfFile()` (`save.cpp`) turn one into the other; `-files` tries 2000 names.
- What was built in a town comes out of the air with its shadow in 0.9 s, once the window is closed, and moves only then (`TownScreen::grows()`), as in the original.
- Battles: a movement was unpacked and read while its clock went on, so its first pictures were left out. The clock goes on by 60 ms at most in one turn now, and all pictures of a movement and of the turns on its way are read
  before it begins (`Arena::ready()`). The first steps of all who are there are unpacked when the battle opens, what may come next while the player thinks (`readies()`).
- The map after a jump (a town or an army of the panel, the small map) is painted behind the screen and seen at once (`Show::go()`).
- The castle's window: grey places for dwellings that are not built, the number with the name ("27 squires"), what each creature can do instead of a line with the number, half the attack hand to hand for
  those who shoot, "N/A" or "Inf" shots, the closing button with a tick. The window of a purchase begins with all that can be paid.
- With an army chosen a click on another one of one's own leads to it, the second click goes, and the window for exchange opens, as in the original; only when there is no way there the other one is chosen.
- Hints: every window was held against the game's table of help (`table.interface`). Yellow hints and the paper on the right button are now also in the window about an army, the castle's, the purchases', the market's, the
  tavern's, the oracles' and the allies' windows, those for loading and saving, levels, schools and universities, the smithy, the overview, the thieves' guild, the score, the scenario, the campaigns, a new game, the
  caravans and in all small windows; what a creature can do and a hero's skills tell of themselves everywhere (`Deal::tells()`, `Sheet::hint()`, `tips.cpp`). Only the windows of our own (the board's) have none.
- The right button on somebody in a battle opens the game's window about them (`Detail`, `detail.cpp`): what they are worth now, wounds, shots, morale and luck, what they can do, what good and bad magic lies on them. Nobody
  moves meanwhile. More than four spells of a kind go with the wheel or the arrows.
- A hero whose map gives them the face of another school had none in the panel, in the town and in battles: `faceIn()`.
- The window about a mine (and any other that only tells something) came again each time an army stopped somewhere: what was told is forgotten now (`answer()`, `hear()` in `app/main.cpp`).
- Checks: `-first 0`, `-seat` (now also what is built, picture by picture), `-files`, `-walk` with and without `STRIP=1`, `-arena`, `-army`, `-visit`, `-towns`, `-muster`, `-options` on some maps in English and Russian, `-films` with 8 seeds and the
  sanitizers: 0 wrong. Battles that run at the same time need an `OWN` file each: a shared one is spoiled and they crash.
- hw-confirmed 2026-12-29 on DV at 504/126/126: the films, the Russian version's menu and a game of two days. NOT hw-tested: the board's window, the line of figures, HoMM3's settings in a game, and all from "Saved games with Russian names" on.
### Stage 3.31 (in work): the windows of the game's own, against a film of the original

- A film of the original (44 minutes at 1024x768: the tutorial, then the first map of "The True Blade") was held against ours window by window: which window comes when, what is in it, the hints. Not by pixels:
  ours is 640x480, the layers at 4/5. The same already: the menus, the settings, the new game, the chest, shrines, stones, mines, the level and the class, schools, hiring, the army's window, the overview, hints.
- Windows that are layers of the game's own (`layers.dialog.*`) and were plain messages with us: `Say::Layout` says which, `Notice::laidRead()`, `laidPlace()`, `laidDraw()`, `laidAt()` (`notice.cpp`) lay them out
  by the layer's named parts. Buttons, rings and words are only places there.
  - a sanctuary (`sanctuary`): the door is the button, "Enter Sanctuary" under it, the cross closes;
  - a magic gem (`pick_hero`): what it gives with "+6", and the heroes in the game's rings (`layers.control.creature_select`, the seats `hero_I_of_N`), also when there is only one, who may leave it there;
  - a coliseum (`coliseum`): the prize ("+1 Level") and who may fight. What the original shows in its picture's place was not seen in the film: a guess;
  - a tree of knowledge (`tree_of_knowledge`): the cost in its frame, "+1 Level", the button of a purchase (`layers.button.buy`, dim when it cannot be paid), the heroes who have not been there, the cross;
  - a mana vortex (`mana_vortex`): one hero steps in, once a week, and under the picture is what the chosen one gains ("+N spell points"); the heroes sit in the army's seven places, which are painted there.
    Before, every hero of the army had the double points at once. Then "Your normal spell points have been doubled."
  - a gateway with several other ends (`teleporter`): the words on a scroll, the ends three at a time with a small map of each (`Notice::charts()`: the panel draws them, `Panel::near()`) and its name,
    the chosen one's name dark red, the game's two buttons. With one other end there is no window, as before;
  - after a battle, the dead who rise by resurrection and the skeletons of necromancy (`necromancy`, the standard frame): the skill's and the creature's large pictures (`.82`), `World::tidings()`
    says which; `TIDINGS=FOLDER` of `h4map -battle` gives every hero both skills and saves these windows;
  - the price of leaving a battle (`surrender`): the gold in its frame, the side's heroes, the button of a purchase.
  - a magic lamp (`magic_lamp`; a creature bank): when its genies are beaten one wish is granted, as its words say, where every bank gave all at once: the whole hoard in one of the seven
    materials (the small pictures, `layers.icons.materials.32`) or its best artifact; the chosen one's number is dark red, and one has to be taken. How much the original offers is not known: a guess.
    `Say` has eight pictures, so one artifact of the layer's two. No map of the game's (86, the contest's, the campaigns' 71) has a lamp: `LAMPS=1` of `h4map` makes every bank one;
  - the undead transformer of a Necropolis (`skeleton_transformer`), from the town's menu ("View Undead Transformer") and from the building: those of the garrison and of the army at the gate
    who live, each where he stands in the town's two rows, several are chosen (`Say::TRANSFORM`: the answer is 1 + a bit for each), "Select All", the layer's own button. `World::transforms()`:
    levels 1 and 2 become skeletons, 3 ghosts, 4 vampires, as the building's words say (the window's own words say ghosts for 3 and 4); how many is said nowhere: by experience, as necromancy
    counts, never more than there were, and with none "You don't have enough experience." (a guess). `UNDEAD=1` of `h4map -seat` gives every town the building and changes every other stack.
  - the artifacts of the beaten (`booty`, "Spoils of War"; `Tiding::SPOILS`, made in `World::spoils()`): up to five in the layer's places, their names in the text. In the original one hands them
    out there by dragging; here they are with the army's first hero already, which is what its button does with the rest, so only the first words of its text are shown and the seats stay empty.
  A window forgets on opening which row was chosen and how far it was scrolled the time before (it never did).
- A temple shows everyone of the army with the small picture of morale and "+N" over each, the name below (`Say::above`, `gained`). The rule is as it was: one gain for the whole army.
- A message is as wide as the original's: about 180 points of text up to three rows, about 300 up to five, 520 for longer ones (`tier()` in `notice.cpp`); before always up to 520, over the panel.
- The menu of a game has the original's eight lines: New Scenario (the list of maps), New Campaign (the main menu with its menu of a new game rolled out, `Front::plays()`) and Quit (the start page,
  after "Do you really want to quit?") are new; each asks first, as Main Menu does.
- The question whether the day shall end though armies may still move stands in the lower right corner, by the hourglass, as in the original.
- The chest's two pictures: the chosen one has the light rim, the other the dark one, as the layer has them; nothing to change.
- `h4map DATA - -layer GROUP NAME...` prints a layer's parts and where they are at 4/5. `h4map DATA MAP -near KIND[:SORT] FILE NAME` saves a game with the first army beside such a place.
- The layers that stay unused, and why (the game's own data, 2026-12-31): `kingdom_overview.dwelling_list` and the hint `creature_dwelling_list` are there, but `kingdom_overview.layout` has three
  buttons of lists and no fourth; the hints `transfer` and `free` of the prison are there, but `prison` has only its cross, so `prison_transport` is never opened; `resurrect` (a price in gold) has no
  hint and no words but "Which heroes do you want to resurrect?"; `password` and `multiplayer.*` belong to games over a network. So the list of dwellings and the prison's transport were left out of the released game, as far as its data tell, and nothing
  is made up for them. `new_game_details` (ticks for size, difficulty, players, allies), `caravan` (another form of the caravans' window) and `puzzle_screen.*` were seen in no film and have no
  hints of their own: whether the game opens them is not known.
- The spoils of war as the film has them at 31:19 (full frames now, not the sheets): the artifacts stand in the layer's gold frames (its part `ignore`), the army's heroes in the seven places of the
  background where they stand in the army, and an artifact is given to a hero: a click takes it up (a red line), a click on a hero gives it, or it is dragged there (`Notice::lets()`: the button is let
  go); what is given leaves the row. They are with the first heroes already (`spoils()`), `World::allots()` moves what the person chose when the window closes, Esc too. A window has eight pictures:
  five artifacts and three heroes, fewer artifacts at a time with more heroes. The army's creatures are not shown there (the original shows them, they cannot take anything); no arrows for more than five.
  `-visit` hands the first artifact to the last hero and drags the last one to the first, and looks who has them: 0 wrong on Cross Island, A Land without a King, Gold Rush (but the old "deal 4" there).
- Held against full frames of the film, the same: the results of a battle (16:33), the resurrection's narrow window (40:45, after the results and before the level), the order prison - spoils - "You have
  captured" after a town is taken. Seen and left as it is: the original's window of saved games stands over the map, has "[Parent Folder]" and the file's date and hour; ours fills the screen and has the day of the game.
- A saved game that cannot be loaded (DV's `w_*.h4s`: "this campaign is not in the archives") left a black screen with plain letters that only Esc could leave, so with a mouse alone until a reset:
  `gameOpen()` said it had loaded. Now the list of the maps comes with the reason in a window (and a click leaves any such plain message for the main menu). The window said "Version 3.0 strings":
  `Begin::tells()` looked for an empty key and found the table's own first row. hw-confirmed 2026-12-31 on DV.
- `h4map DATA - -layer GROUP NAME...` with `DUMP=FOLDER` writes the named parts as pictures.
- More windows against full frames of the film: the town hall and the blacksmith are the same. The purchase of a building that stands has no button of a purchase in the original (2:17, only its
  cross; the one that can be bought has it, 2:27, and both windows close after it): ours showed a dim one, now none (`Deal::structure()`). Whether the original shows one for a building that cannot
  be bought for another reason was not seen: ours stays dim there.
- The old finding of Cross Island's `-seat` ("a click of Mayhem, 11 pixels, the first at 608,302") is gone: a piece of the town's picture that ended one or two rows above the panel's border was
  drawn without the panel, and something of the panel stands above that border (`TownScreen::draw()`: the panel from four rows higher). `-seat 900 5`, `-seat 900 3`, `-seat 60 3` there: 0 wrong;
  `-seat` (and `GUEST`, `UNDEAD`), `-towns 16`, `-caravans 60`, `-posts 40` on A Land without a King and Gold Rush: 0 wrong. NOT hw-tested.
- The market (25:20), the book of spells (25:17) and the kingdom's window (19:24, 25:23) are the same as the film's full frames: with nothing chosen the market's right side has no rates,
  the two boxes are empty and the buttons of the most and of the purchase are dim.
- The game's menu (25:14): the original has "View Caravans" before "Replay Turn", ours had them the other way round (`Scroll::Item`). hw-confirmed 2026-12-31 on DV (the Russian edition): the
  eleven lines in the film's order.
- The battle's panel (26:40-27:06): while something is shown, of mine or of the foe, the original has every button dim but the automatic battle (the crossed swords); ours kept the settings
  (the computer) alive too. Now they are dim then and do nothing (`Arena::dead()`). A first try had the two the other way round, a misreading of the film, seen on DV and put right.
  The original's panel has spell points and shots under the hit points; ours has only the hit points, there is no room at 480 rows (the right button tells the rest). The foe's deed under its
  portrait ("Cast Mirth") is as ours. `-arena 8` (and `WALLS=5`, `GIVEUP=1`, `PERSONS=3`), `-battle 100`, `-options 300` (seeds 3, 4) on Cross Island, A Land without a King, Gold Rush:
  0 wrong. hw-confirmed 2026-12-31 on DV (the tutorial's first battle, fighting by itself): every button dim but the crossed swords while somebody walks.
- Found by `-points 300 3` on A Land without a King: the right button on a dwelling told "%Creature_name can be recruited from here." `World::useful()` puts the name now. `-points 300` with
  seeds 3 and 4 on the three maps: 0 wrong. hw-confirmed 2026-12-31 on DV (the Russian edition, the tutorial's factory of golems): the name stands in the words.
- The campaign's windows (11:56-12:08, 42:46-42:56), the final score (11:41) and the table of the best (11:44) are the same as the film's full frames: the three tabs, the picture, the two
  buttons under the story, the guards and the difficulty with its arrows, the story's words that rise from below with the voice, the proposed name. The original draws them in the middle of a
  marble frame or over the menu; ours fill 640x480. Nothing changed.
- A game played on DV, 2026-12-31 (the Russian edition; "Владения предков", S, the easiest level, five days: a town with its hall, tavern, dwellings and purchases, a chest, a new level,
  a wagon, a campfire, two battles fought by themselves, a hero who fell and rose again in the town, a mine that an army without a hero may not take, a sawmill and a crystal mine, a game saved
  with a typed name and loaded after a new firmware). What was wrong, and is put right:
  - the town's hints of the heaps: gems and mercury were told as sulfur. The layer of sulfur is 201 pixels wide and lay over them; the place is now that of the number and what stands above
    it (`TownScreen::hint()`). hw-confirmed 2026-12-31 on DV. Ore is told as "Ртуть" still: these are the edition's own words for `shared`/`ore`;
  - after the town was left the panel's seven places were empty until the army was clicked: the chosen army had gone into the garrison (nobody chosen then) and the garrison had come out as
    a new one. `townLeave()` chooses who stands at the gate when nobody is chosen. hw-confirmed 2026-12-31 on DV;
  - before a game the words under the guards' button were cut ("Стражи остаются на", of "Стражи остаются на месте."): they have as many rows as they need now and begin higher
    (`Begin::guardsBox()`). hw-confirmed 2026-12-31 on DV: three rows;
  - the menu of a new game had the campaigns from the oldest to the newest; the original (the film, 11:56) has Winds of War first, then The Gathering Storm, then Heroes IV (`Scroll::Item`,
    `Front::Did`). hw-confirmed 2026-12-31 on DV: the order, and the second line opens the six campaigns of Winds of War.
  Checks: `-begin 700` (seeds 3, 4, 5), `-front 200` (3, 4), `- -trail 60 0`, `-tours`, `-seat 60` (and `GUEST=1`), `-towns 16`, `-points 300` on Cross Island and A Land without a King: 0 wrong.
  Seen and left: our own notes are English in every edition ("There is no way", "Day 4. NAME: movement 962 of 1816"); a priest's army walks few squares a day (not counted).
- The same game played to its end on DV, 2026-12-31 (day 51: the orange player's town taken from the sea, the own town lost to a siege and taken back, a garrison that surrendered for gold,
  heroes in prison, trophies, the red player's town stormed, "Победа близка!" and three days held, the film of the victory, the final score, third in the table of scores). What was wrong,
  and is put right:
  - a patch of wrong colours where the pointer had rested, in the window of a new level that came after "you have captured the town": a hint that is shown keeps what is below it in the
    old colours, and behind a curtain it does not hear of the new picture. `darkens()` closes the hint first. The patch was seen once and not made to happen again; the same row of windows
    was clean on DV afterwards (2026-12-31), no more than that;
  - "%name (цвет - %color) уходит из этого мира!" was shown as it stands (the user's finding): the words of a player who is out were looked for as the English "%name (%color)" in one piece.
    Now the two are filled in apart: a person's name, or the colour alone and then nothing in brackets (`World::news()`). hw-confirmed 2026-12-31 on DV, the Russian edition: "Оранжевый уходит
    из этого мира!", "Красный уходит из этого мира!"; the English words through `PHRASE=` on the host only;
  - the film of the victory in black and white (the user's finding): the colours of a film that begins dark come from `films.bin`, and that file was read with none of eleven files free
    (eight archives, two of pictures, the film), silently, and on DV's card its `win_game` had 10 colours of 256 besides: why it was learnt so is not found. `H3_FILES` is 13 for HoMM4
    (in PSRAM), `fileOpen()` says "too many files are open", and the file's mark is 2: every card learns the films' colours once more (125 s on DV). hw-confirmed 2026-12-31 on DV: 252
    colours, the film as on the host;
  - an enemy's ship kept cells that a ship reaches only over a corner of the land, where none sails: from such a cell there was no way at all, not even to that enemy. `Ways::around()` goes
    over water as a ship does. NOT hw-tested (the two ships are gone from that game); `-rivals 28` (3, 4), `-shade 40`, `-points 300`, `-seat 60 3`, `-save 8` over the 85 maps: nothing
    new wrong.
  `h4map`: `PHRASE=KEY` prints the game's words for a key, `LIFT=1` with `-all` paints the map without the fog, `FILMS=FILE` with `-films` learns the films' colours first as the board does
  (without it `win_game` is black and white on the host, too). The Russian edition's `movies.h4r` (88 MB, "Бука" for the first logo: 256 pictures) and the English one (58 MB, 81
  pictures): `-films` with both, 0 wrong.
  What was seen then and left was gone through afterwards (2026-12-31):
  - a click on a place that somebody guards (a mine, a pile of wood) said "There is no way". `Ways::search()` says only that it looked, not that it came there, and `World::searches()`
    took that for a way: what it did when there was none never ran (another side of the object, too). It asks `costTo()` now; when nothing leads to the place or to another side of
    it, the cells beside it are asked who keeps them, and the way ends at that one (the nearest, if several), the pointer is the sword (`_pointedFights`); not for a rock or for the
    sea under an army on foot, where the pointer is an arrow. `World::points()` kept "the search went everywhere" after a search that had stopped where it came to, and then told
    an arrow for cells one can walk to (`-points 300` on Beebee and the Three Pigs showed it once the searches were told apart): it holds that only after a search that failed.
    hw-confirmed 2026-12-31 on DV (Ancestral Home: a pile of wood behind 51 skeletons, the way and the battle);
  - a battle on grass had the shore's field: `Arena::open()` moved the whole field into the map, and on a small map (72) that left the map's very middle for nearly every battle. The
    field is the land around the place now; beyond the map's edge `View::land()` goes on with the nearest ground, as it did. hw-confirmed 2026-12-31 on DV (the same battle: grass, the
    shore far at the top); `-arena 8` (and `WALLS=5`): 0 wrong;
  - the window of an army (the right button) stood on black. What was seen is kept with its colours (`Below` in `main.cpp`, 308 KB of PSRAM while the window is open; none: black as
    before), counted with the window's own colours and painted around it (`Sheet::under`). hw-confirmed 2026-12-31 on DV: the map and the panel around the window, palette 35.7 dB,
    PSRAM free 4816 KB. The picture below stands still while the window is open;
  - after a battle the note of the heroes in prison came before who rose again. `World::tidings()`: who rose and what was learnt, then the news, then the spoils (the film has the
    prison before the spoils; that the resurrection comes before the prison is taken from its place right after the results, not seen in one row). The windows after a battle and
    the morning's news stand over the middle of what is seen of the map, not of the screen (`mapMiddle()`): they lay over the panel's edge. `-visit` (3, 4; `TIDINGS`): 0 wrong.
    On DV the red town Kisan was stormed from the saved game of day 43, and "You have captured" came first of all: the place's words were told at once after the results. They wait
    now (`owed` in `main.cpp`) till the tidings are through, and a tiding that is closed does not wipe them; the tidings come before a new level, too. hw-confirmed 2026-12-31 on
    DV: the results, the resurrection, the three heroes in the prison of Kisan, "Вы захватили город Кисан", the town; the two windows over the middle of the map's part. No spoils
    in that battle (seen later, below). Behind the tall window of the resurrection the map is coarse (the grounds give way: PSRAM free 302 KB);
  - found on the way: after the view of the world the map had no objects and no army, and the ground of the other level, when the view of the world was left at another level or
    scale: nobody told the view to look at the map again. `Show::again()`. hw-confirmed 2026-12-31 on DV (underground and the smallest scale, then closed: the map as it was);
    `-atlas 40`, `-walk 60 3`, `-visit 4`, `-seat 60 3` on Ancestral Home, Cross Island, A Land without a King: 0 wrong;
  - the spoils' window on DV (Demonary of Doom; a build of that hour only gave the army crossbowmen and the neutral armies seven artifacts each, and lifted the fog; the map's own
    spoils, the bandits' potion, stand behind mountains): after the results "Трофеи" with five artifacts in the gold frames, the hero and the six empty places, over the middle of
    the map's part (with the panel it reaches from the screen's left edge over the panel's edge, as it is 480 wide; without the panel in the middle); a click takes an artifact up
    (red frame), a click on the hero gives it and it leaves the row; OK, and the second window has the two that are left; then the map. hw-confirmed 2026-12-31 on DV;
  - it had no hint for what is in it; the original tells of an artifact with the right button. Now the name of an artifact or of a hero under the pointer, and with the right
    button the artifact's name and what it does (`Notice::spoil()`, `World::tellRelic()`, `hintText()`; the window's words are its own, not `world.say`). hw-confirmed 2026-12-31
    on DV ("Арбалет" with its text, "Метательная дубина", "Тальбот"). `h4map` asks for the hint of every picture of the window;
  - a hint of the map ("Река") stood beside the spoils' window: it had opened between the results and the window. `noticeOpen()` closes a hint first. Seen once on DV, not seen
    again with the change (2026-12-31); this may be the hint under an open window that was not found before;
  - when a held hint does not open, the log says why ("h4: no hint: ..., PSRAM free");
  - `h4map`: `GIFTS=1` prints who carries artifacts when a map begins (five of the 85 maps have a neutral army with some: Demonary of Doom, Dungeon Crawl, Head of the Dragon,
    Rock and a Hard Place, Skull and Crossbones);
  - resurrection and necromancy on DV (the same map; a build of that hour gave the hero both skills, crossbowmen and forty centaurs to fight): 5 crossbowmen lost, 40 centaurs
    slain; after the results "Воскрешение" with the skill's picture, the 2 crossbowmen who live again and "Тальбот воскрешает часть ваших павших воинов.", then "Некромантия"
    with 4 ghosts and "Пользуясь темным искусством Некромантии, Тальбот оживляет существ: 4 Призраки.", then the new level, then the new class; both over the middle of the map's
    part, the panel has the 97 crossbowmen and the ghosts. hw-confirmed 2026-12-31 on DV. Their pictures have no hints (not known what the original tells there);
  - the window of the new class after it (archmage) had the ground and no figure: "no memory for 18528 bytes of a picture". The view had all the memory again, the figure's first
    sequence found none, and nobody asked the view for some: `Figures::set()` said yes to a figure with nothing to show, and `Notice::open()` did not look at what it said. Now
    such a figure is not set, a window whose figure is not there is not opened while `noticeOpen()` can make the view give way (`Notice::figured`; then without the figure, as
    before), and a figure that cannot do something loads how it stands. hw-confirmed 2026-12-31 on DV: the archmage walks in the window, after three tries. `-visit` (3, 4),
    `-skills 20`, `-lessons 100`, `-joins 60`, `-muster 30`, `-seat 60 3`, `-shops 20`, `-arena 8 3` on Ancestral Home, Demonary of Doom, Cross Island and the six towns: 0 wrong;
  - `-visit` (3 and 4) over the 85 maps with the spoils' hints: 0 wrong but Gold Rush's deal and Zanfas's Challenge (no memory for a hint), as before; the spoils' window in 20 runs;
  - surrender on DV (Ancestral Home, the saved game of day 44 before the red town Kisan, 26650 gold): the white flag in the battle opens "Желаете сдаться ценой 10952 золота? Все
    герои и войска вернутся в город Вышний Вайкомб." with the gold, the price, the button that pays, the faces of the two heroes and the cross; the cross goes back to the battle;
    paid: the results say "Враг принял ваши условия и позволил вашему войску вернуться в город Вышний Вайкомб." with the enemy as the winner and no losses, the army stands at its
    town with all it had, 15698 gold are left. The question of a retreat beside it ("Вы уверены, что хотите отступить в Вышний Вайкомб? Вы потеряете все войска!"). hw-confirmed
    2026-12-31 on DV. The heroes' names were nowhere in the window: a hint tells them now (`Notice::tip()`), hw-confirmed the same day ("Архимемнон"). `-arena 8 3`, with
    `GIVEUP=1` and `WALLS=5` too, on Ancestral Home, Cross Island, A Land without a King: 0 wrong. NOT hw-tested: surrender to neutral ones (only a note), the computer's hero
    who asks to surrender, the advice to surrender;
  - the magic lamp on DV (Beyond the lake, a death town at the start; no map has a lamp, so a build of that hour made every creature bank one, as `LAMPS=1` does, gave the army
    500 of each and the town its transformer): "Волшебная лампа ... Вы все равно хотите потереть лампу?" with the genies ("Группа") over the place, the battle, the results, the
    hero's own necromancy (10 ghosts), and then nothing: the wish was lost. The place's words that wait after a battle (`owed`) came after the map's scripts in the loop, and
    `World::stir()` wipes what is to be said. They come before the scripts now. Then the wish: "Покоренные джинны согласились исполнить ваше желание ...", crystal, gems, mercury
    and sulfur 20 each, 5000 gold (chosen at first, red), wood and ore 40, the artifact "Арбалет Вальдера"; a click chooses, OK closes. hw-confirmed 2026-12-31 on DV. That the
    hero has the artifact then was not looked at there (`-visit` with `LAMPS=1` does);
  - the undead transformer on DV (the same town, from the list of what a town does, "Посмотреть преобразователь нежити"): "Преобразователь нежити превращает существ уровня 1 и
    2 в скелетов, а уровня 3 и 4 — в призраков.", the garrison's row with 28 imps and the army's with 486, each where it stands in the town, "Выбрать все", the button that
    transforms (its hint is "OK") and the cross; a click lights a ring (yellow, not orange) and puts it out again, "Выбрать все" lights both; transformed with only the army's
    chosen: 405 skeletons in its place, the garrison's imps as they were. hw-confirmed 2026-12-31 on DV;
  - `LAMPS=1 -visit` (3, 4), `UNDEAD=1 -seat 60 3`, `-events 2`, `-walk 60 3` on Beyond the lake and Ancestral Home: 0 wrong (the change is in the board's loop, which `h4map`
    has not);
  - the teleporter's window on DV (Marauders of the High Seas, "Шквалы открытого моря": a portal with three ends six cells from the start; the ship lands, which ends the day,
    and the army walks in the next day): "Портал — Ступив в портал, вы чувствуете, как ваше тело переносится в дальние края.", the two other ends each with its small map (dark
    where nothing is known, a dot where the end is) and "Портал 1", "Портал 2" below, the first one red, the cross and OK; a click makes the other one red, OK: the army stands
    at that portal, where the small map had the dot. PSRAM free 142 KB with the window open. hw-confirmed 2027-01-01 on DV;
  - the coliseum's window on DV (Midnight Mayhem, "Полуночный кошмар", eight cells from the start): "Колизей Магии — Здесь избранный герой может сразиться с несколькими
    волшебными драконами и получить в награду полный уровень опыта. Кто из героев желает войти в Колизей?", the prize with "+1 Уровень", the hero's face, the cross and OK;
    the hero chosen and OK: the field with the hero alone and one faerie dragon; lost at level 1, the results ("Увы, превосходящие силы противника нанесли вам поражение!"),
    then "... Мало Волшебные драконы оказались слишком сильны для героя (Ксерксон). Его тело было возвращено вам ...": the word for how many and the brackets are the Russian
    data's own. hw-confirmed 2027-01-01 on DV. A fight that is won there: NOT hw-tested;
  - the face in that window had no hint: the heroes one of whom is chosen (the coliseum, and the window of a gem and the like, `Say::PICKS`) tell their names now
    (`Notice::tip()`). hw-confirmed 2027-01-01 on DV in the coliseum ("Ксерксон");
  - the saved game "w_coliseum" on the card is of a campaign that is not there: "this campaign is not in the archives", and the list of scenarios; as it should be;
  - the tree of knowledge's window on DV (Run! Cronx is coming!, "Спасайся! Кронкс идет!", seven cells from the start, trolls and bandits beside it): "Древо познания —
    Ветви этого древнего, могучего дерева раскачиваются ... зарой 2500 золота у моих корней!", the price's picture with "2500" (hint "Золото"), the prize with
    "+1 Уровень", the button that buys, the hero's face, the cross. The cross: nothing is paid. Bought: "Вы закопали 2500 золота у корней Древа познания, и ваш уровень
    опыта немедленно повышается!" with "Дерден (2): +1000 опыта", 18954 of gold became 16454, then the window of a new level. Once more: "Это Древо познания не поможет
    вам." An army whose hero fell (Chasing Reptiles): "Только герои могут получать опыт от Древа познания." PSRAM free 520 KB with the window open.
    hw-confirmed 2027-01-01 on DV. A tree that wants gems, and a choice among several heroes: NOT hw-tested;
  - the mana vortex's window on DV (the same map, 34 34): "Вихрь магической энергии — Историки считают ...", the picture with "+20 очков магии", the army's seven places
    with the hero in his own, the cross and OK. The cross: nothing happens. OK: "Ваша предельная магическая энергия удвоилась."; then the hint over it
    "Вихрь магической энергии (уже посещено)" and at a visit "Вы уже посетили Вихрь магической энергии. До конца недели вы не сможете воспользоваться им вновь."
    PSRAM free 58 KB with the window open the first time, 188 KB the second. hw-confirmed 2027-01-01 on DV. Several heroes there: NOT hw-tested;
  - the faces in those two windows had no hint: they tell the heroes' names now, as in the coliseum (`Notice::tip()`). hw-confirmed 2027-01-01 on DV ("Дерден" in both);
  - an army without a hero was told "(уже посещена)" over a fountain of magic it had not been to (seen on DV on Chasing Reptiles): the wells of mana say so only
    to an army with heroes now, as a tree does (`World::useOf()` for `IS_MANA`). NOT hw-tested after the change;
  - in the windows where creatures are hired in a town the button with the coins hires and the tick only closes: as the game has it; a click on a dwelling of the map
    on the way opens its window of hiring. hw-confirmed 2027-01-01 on DV;
  - the sanctuary's window in a game on DV (Revolution, "Революция", seven cells from the start, evil eyes and orcs before it): the hint "Святилище" over it; "Святилище —
    Какие-то монахи построили это Святилище на благословенной земле. Они уберегут вас от врагов за плату в 200 золота в день. Они обладают также способностью воскрешать
    мертвых героев.", the door that is the button, "Войти в убежище" under it, the cross. The door: 20000 of gold became 19800, the army left the map and the panel's
    list, the sanctuary has the player's flag. A click on it then: "Желаете покинуть это святое место?" with yes and no; yes: the army stands beside it and is in the
    panel again. Once more the same day: "Вы уже заплатили за ночёвку в этом Святилище, поэтому можете заходить свободно." PSRAM free 454 KB with the window open.
    hw-confirmed 2027-01-01 on DV. A dead hero who lives again there, a night in it and an enemy who comes by: NOT hw-tested;
  - the prison on DV (Manifestations, "Состязания"; the army stands in a pocket of the map's own at the start and was put beside the prison at 37 53 by a key of
    the test): the hint "Тюрьма" over it, the guard fled, then "Тюрьма — Стража покинула Тюрьму, оставив ключи от замка висеть лишь чуть дальше, чем может дотянуться
    узник. ... 'Освободи меня, и я буду служить тебе!' — кричит Хексс." with OK; the prison is gone from the map, Хексс is the fourth in the army and its face in the
    panel's list. PSRAM free 642 KB with the window open. hw-confirmed 2027-01-01 on DV. An army that is full (the hero beside it): NOT hw-tested;
  - the list of scenarios opens at the top after a start of the board and at the scenario chosen last after "Новый сценарий" in a game. hw-confirmed 2027-01-01 on DV;
  - the gem's window in a game on DV (Danger in the Trees, "Опасная чаща"; the forest and the fog are in the way, so the army was put beside the gem at 14 30 by a key
    of the test, its guard fled): "Сапфир Защиты — Вы берете Сапфир Защиты и успеваете подумать о его ценности, пока его сила перетекает в вас. Все, что осталось от
    самоцвета — безжизненный серый камешек.", the picture of defence with "+6", the hero's face (hint "Тамара"), the cross and OK; OK: the gem is gone from the map
    and nothing more is said. PSRAM free 306 KB with the window open. hw-confirmed 2027-01-01 on DV. Several heroes, and the cross: NOT hw-tested in a game;
  - the temple's window there (the Temple of Life at 29 35): "Храм Жизни — Вы подходите к Храму Жизни, благоговейно потупив голову ...", everyone of the army in a row
    (Тамара, Арбалетчики, Крестьяне) with the sign of morale and "+2" over each and the name under, OK; once more the same day: "Вы уже молились сегодня. Не досаждайте
    богам лишний раз." The faces have no hints: their names are under them. PSRAM free 581 KB with the window open. hw-confirmed 2027-01-01 on DV. An army the temple
    does nothing for (`pray.negative`): NOT hw-tested;
  - a hint left a piece of itself on the map ("Сухая трава" and "рава" beside it, seen on DV) when a key moved the picture under it (space: the army in the middle):
    the key did its deed first and the hint put back what it kept of the picture afterwards, elsewhere. A key closes the hint before it acts now (the loop of `main.cpp`).
    hw-confirmed 2027-01-01 on DV ("Луг", the view moved a little, space: only the new hint is there);
  - the witch's hut in a game on DV (Revolution, "Революция", the hut at 31 15): the note "Ведьмина лачуга ... Магия Жизни не учится" with the skill's picture
    for a hero who cannot learn it. hw-confirmed 2027-01-01 on DV. A hero who learns there: NOT hw-tested in a game;
  - the school's window there (the school of magic at 49 26; the army was put beside it by a key of the test, 500 peasants for its guards): two skills, the price,
    the button that teaches, the hero's face, OK. Two things were wrong and are put right:
    the window opened on its first skill even when nobody of the army may learn it (price 0, a grey button), it opens on the first one somebody may learn now
    (`Lesson::open`); and the note after the lesson named the school's first skill ("Магия Жизни") when "Магия Природы" was learnt: `World::told` is given the
    skill now (`_named`, `%skill_name` in `words()`). Seen after it: price 2000, the button alive, "... обучение навыку Магия Природы ... Валлия: Магия Природы
    I круга", 2000 gold less. hw-confirmed 2027-01-01 on DV. The school of war, the university and the war college: NOT hw-tested in a game;
  - the altar's window there (the altar of Life Magic at 49 28): the skill, the hero, the cross and OK; OK: "Вы усвоили навык Магии Жизни. Валлия: Магия Жизни
    II круга", and the altar is gone from the map. hw-confirmed 2027-01-01 on DV. An altar of any skill (`IS_ANY_ALTAR`): NOT hw-tested in a game;
  - a picture with the word "DELETE" lay on that map: a random artifact had become "Руки легионера" (`arms_of_legion`). The parts of the statue of legion are
    of the type Special and marked as coming at random in `table.artifacts`, but their pictures for the map are that placeholder (in the English data, too);
    `World::relics()` leaves the Special ones out now. On the board that spot has another artifact after it; hw-confirmed 2027-01-01 on DV for that one spot only;
  - the windows that are smaller than the screen stand over the map now, as the hero's sheet does and as the game shows them, not on black: the lessons (school,
    altar, hut, university, joins), the new level, the caravans, the quest log, the scenario's information and the settings. Each has `under` (what `draw()` puts
    around it; nullptr: black), `belowSeen()` of `main.cpp` keeps the map's picture and colours when such a window opens on the map (1 MB of PSRAM free and no
    curtain, else black as before), and the map, a town, the menu and a battle let it go (`belowFree()`). Seen on DV: the school and the altar, the quest log (Q),
    the scenario's information (I), the settings (palette 36.3 dB, PSRAM free 4843 KB), the new level twice in a row (Ancestral Home, experience given by a key
    of the test; palette 33.7 dB, PSRAM free 4296 and 4280 KB) and the map whole again after each. hw-confirmed 2027-01-01 on DV. The caravans' window (no
    caravans on those maps), these windows in a town, and with less than 1 MB free: NOT hw-tested. The thieves' guild, the kingdom and the saved games fill the
    screen and stay as they were;
  - the university's window in a game on DV (Revolution, the magic university at 19 30; its guards fled from 500 crossbowmen and squires of the test): four
    courses, the price, the button, the hero, OK, over the map. Its words were wrong on the map (not in a town): `World::words()` had put the name of the first
    course for "%skill_name" before `Lesson::compose()` could put the skill with its level there ("... курс навыка Мистицизм I ступени слишком сложен. Но за
    2000 золота она может выучить Мистицизм", "уже знает навык Мистицизм" for the course of Целительство). `World::told()` with `UNNAMED` leaves the word alone
    now. Seen after it: "... может выучить Магия Жизни II круга", "... уже знает навык Целительство I ступени ...", "... Шарм I ступени слишком сложен ...
    Магия Порядка I круга"; the lesson: "Теперь ваш герой искушен в навыке Магия Порядка I круга. Валлия: Магия Порядка I круга", then "Валлия уже выучил
    навык ..." (the translation's own "выучил"), price 0 and a grey button. hw-confirmed 2027-01-01 on DV. The war college and a town's university: NOT hw-tested
    in a game after this;
  - the caravans in a game on DV (Revolution, the town Авсибо): the caravanserai built (4000 gold, 10 wood), its menu over the town with "Создать", "Отчеты",
    "Прибывшие" and what each says when there is nothing ("У караванов должно быть место назначения ...", "Ни один караван не идет к городу Авсибо", "У стен
    города Авсибо нет караванов ..."); after a dwelling of crossbowmen was taken: "Создать караван" (from "Стрельбище: 1" to Авсибо, "Вы можете купить до 16
    ... за 1 день"), the hiring window over it, "Сегодня караван отправляется в путь и прибудет в Авсибо через 1 день", the reports with the caravan (1 day,
    16 crossbowmen, "Из Стрельбище в Авсибо"), and the next day the 16 stand in the town's garrison. The menu is back over the town after each window. PSRAM free
    3104 KB. hw-confirmed 2027-01-01 on DV. The title of the reports was cut ("Посмотреть караваны, идущие к городу Авс"): `Yard::draw()` takes a smaller font
    still when the 14 is too wide; that: NOT hw-tested. Also NOT hw-tested: the caravans of all towns from the map (the game's menu) with some on the way, a
    caravan that waits at the walls ("Прибывшие"), heroes in a caravan;
  - a hero that retreats from a battle (the button, "Вы уверены, что хотите отступить в Авсибо? Вы потеряете все войска!") stands at its town's gate afterwards.
    hw-confirmed 2027-01-01 on DV;
  - `-visit 3` on Sea Politics: 2 wrong after the random artifacts changed ("the window of Ore Deposit ... is another when drawn anew", 10 and 40 pixels, with
    "no memory for a picture" around them: the host's memory of that run, as Gold Rush with seed 4 before, which is at 0 now). NOT looked into further;
  - the file of the pictures (`heroes4.bin`) was full on DV after many games (191 MB; a map wants 64 MB free) and `mapLoad()` made it anew, as it is meant to: but
    the windows' pictures, which are unpacked into it when the board starts, went with the others, and a map in memory leaves no room to unpack them: "no memory for
    75168 bytes of a picture", a question that took 2266 ms instead of 101, and the school's window did not open ("bad zlib data"). The next start of the board
    unpacked them again (some minutes), so it was only till then. `mapLoad()` asks for the room before the map is opened now and, when the file is made anew,
    shows "The pictures are unpacked again.." and runs `prepares()` (the windows' and the towns' pictures; `unpacks()` of the start is that and the films and the
    pointers). With a build of the test whose second map finds the file full: "Начать сначала", the words and the bar for about two and a half minutes, the file
    108 MB, then the question of the guards in 101 ms and the college's window, no "no memory" in the log. hw-confirmed 2027-01-01 on DV;
  - "Начать сначала" of the game's menu ("Вы действительно хотите начать игру заново? Текущая игра будет потеряна."): the map begins again. hw-confirmed
    2027-01-01 on DV;
  - the caravans' reports with the title whole ("Посмотреть караваны, идущие к городу Авсибо.") and the caravans of all towns from the map (W: "Посмотреть
    караваны", the caravan on its way; it fills the screen; PSRAM free 4435 KB). hw-confirmed 2027-01-01 on DV;
  - the library on DV (Revolution, 53 42; a school by its kind, a window of its own size over the map): "Библиотека — Библиотекарь тихим голосом зачитывает ...",
    2000 gold, the button, the hero; paid: "Вы платите взнос, и кто-то указывает вам путь. Спешите — читальный зал скоро закрывается! Валлия: Магия Жизни II
    круга", then price 0 and a grey button. hw-confirmed 2027-01-01 on DV;
  - the school of war on DV (Ancestral Home, "Владения предков", underground at 24 42): "Военная школа", two skills (Ратное дело I, Благородство I), 2000; the
    second one chosen and paid: "Вы платите взнос за обучение навыку Благородство ... Пирвиан: Благородство I ступени". hw-confirmed 2027-01-01 on DV;
  - the war college there (12 38; its guards let go): "Военный университет", four courses, "Пирвиан считает, что курс навыка Атака I ступени слишком сложен. Но
    за 2000 золота он может выучить Тактика I ступени", the lesson: "Теперь ваш герой искушен в навыке Тактика I ступени". hw-confirmed 2027-01-01 on DV. A
    town's university: NOT hw-tested in a game after the change of its words;
  - the quick combat ("Быстрый бой" of the question when the enemy flees): the results at once ("Вы сразили врага!", the losses of both). The hero (a priest of
    level 1) fell there with 500 crossbowmen and 500 squires against 6 and 21, and in the same battle fought by the computer for the person (the key A) he was
    seen to walk before the squires towards the enemy: `Battle::think()` sent whoever cannot strike this turn nearer, a hero too, and let him strike whatever
    the answer. A hero whom the enemy would kill in two turns and who has creatures on his side keeps out of it now (`shy`: no blow whose answer costs more than
    it is worth, and he waits or defends instead of walking nearer); the easiest computer (`dull`) is as before. After it the same quick combat: no losses, the
    hero alive. hw-confirmed 2027-01-01 on DV. `-battle 100`, `-arena 8` (3 and 4; `WALLS=5`, `GIVEUP=1`, `PERSONS=3` with 5), `-rivals 28` with 3 and 4,
    `-visit`, `-seat 60` on Ancestral Home, Revolution, A Land without a King, Gold Rush, Chasing Reptiles: 0 wrong. How it changes who wins among the computers:
    NOT measured;
  - the windows of a town over the town on DV (Ancestral Home, the town Брисбэйт): the purchase of a building (the abbey, then the seminary: "Дает базовый
    уровень в 4 навыках за 2000 золотых каждый ...", 5750 gold and more), the tavern ("Таверна", the ring of heroes, "Архимемнон, Рыцарь", 1500; hired: he stands
    in the garrison), the seminary without a hero ("В этом месте только герой может учиться навыкам по 2000 золота каждый", no rings) and with him ("Архимемнон
    считает, что курс навыка Шарм I ступени слишком сложен. Но за 2000 золота он может выучить Магия Порядка I круга", the lesson, "Теперь ваш герой искушен
    ..."). PSRAM free 2591 KB. hw-confirmed 2027-01-01 on DV. A label of three rows ("Магия Природы I круга" under the second course) is higher than its place
    even in the smallest font and its first row lay on the frame of the picture: the rows of a text that has too many stand closer now (`Lesson::draw()`,
    three quarters of the font's height at the least), and the three rows are on the plate. hw-confirmed 2027-01-01 on DV (the seminary once more). NOT
    compared with the game;
  - a game saved with a caravan on its way and loaded again on DV (Revolution, "unicar"): the caravans' window has it as before (1 day, 16 crossbowmen, "Из
    Стрельбище в Авсибо"), and the next day they stand in the garrison. The name of a new saved game begins with the name of the one loaded ("uni"), as the
    game has it. hw-confirmed 2027-01-01 on DV;
  - the other witch's hut of Revolution (23 39; its guard fled and is seen to walk away) says the same as the first ("Магия Жизни не учится"): both teach Life
    Magic there, which the hero has;
  - a hero who learns in a hut on DV (Ancestral Home, underground): the beastmaster's hut at 19 43, "Хижина зверолова — Старый зверолов предлагает вам
    деревянную миску ... и будет тебе Тактика. Кто тут не брезгливый?", the skill (Тактика I ступени), the button, the hero; learnt: "Жуков вам пробовать еще не
    доводилось ... Пирвиан: Тактика I ступени", the button grey after it. The witch's hut at 45 26: "Ведьмина лачуга — ... Это зелье научит тебя навыку
    Магия Хаоса", left with OK and nothing learnt, the same offer at the next visit, then learnt: "Опасно, конечно, принимать зелье из рук этой странной старухи
    ... Пирвиан: Магия Хаоса I круга". PSRAM free 4653 KB. hw-confirmed 2027-01-01 on DV. An altar of any skill (`random_teacher`): none on the small maps
    looked at, NOT hw-tested in a game;
  - the quick combat once more (the guards on the way to a dwelling, 18 of them): no losses. hw-confirmed 2027-01-01 on DV;
  - the hiring window of a dwelling on that map with 33 KB of PSRAM free: "black for a while", then the window over the map in 1091 ms with the creature's
    face where the figures go (no room for them; 141 KB free with it open); with 62 KB free the figures were there. Seen on DV 2027-01-01, as it is meant;
  - the mercenary camp on DV (Danger in the Trees, 11 45; its guards, 9 and 16, beaten by the computer for the person with the key A: one squire lost, the hero,
    a knight, alive): "Лагерь наемников — Кристиан бьется с новичками-наемниками ... Кристиан: +1 скорости" with the picture. hw-confirmed 2027-01-01 on DV;
  - the blacksmith there (42 41): "Кузница", four things (1000, 1000, 500, 250) and five potions at 500 on their shelves, the arrows under each, the army, the
    gold; one potion chosen ("Больше"), the sum 500, "Купить": 19,500 gold left and the counters at 0 again. A shop in 1957 ms, PSRAM free 4231 KB. hw-confirmed
    2027-01-01 on DV. What was bought in the hero's sheet: not looked at;
  - the dream teacher there (25 38; the kind "sphinx"): "Толкователь снов — Кристиан садится перед огромной крысиной головой ... Кристиан: +500 опыта". A guard
    on the way was beaten in a quick combat and the new level's window came after its results (space took what it offered, as Enter does). hw-confirmed
    2027-01-01 on DV;
  - after the change of the battle's computer `-battle 100`, `-arena 8 3`, `-rivals 28` with 3 and 4 over all 85 maps: 0 wrong but `-arena 8 3` on Sisters of
    Might and Magic (1), Valleys of the Damned (5), its allied one (1) and Zanfas's Challenge (27): "no window for a hint" with "no memory for a picture"
    around it. With the battle's code of before: 5 and 28 on the two that were run again, so it is not of this change; the largest maps and the host's memory
    for a window: NOT looked into;
  - a battle lost on DV (Ancestral Home: 16 crossbowmen, 36 squires and the priest against 6 and 9, fought by the computer for the person; the priest stayed
    behind till nobody else was left): "Итоги боя — Увы, превосходящие силы противника нанесли вам поражение!", the losses of both, then the map without the
    army, the town still the person's. hw-confirmed 2027-01-01 on DV. (One shot of the probe showed the main menu in the middle of it, with "error writing USB
    data": the probe's, the board went on.)
  - a game loaded in which the person has no army (the "Текущий Ход" of Ancestral Home after the lost battle: day 2, 19,500 gold, the town) showed the middle
    of the map, which is dark there: only stars. `mapLoad()` puts the view on a town of the person's when there is nobody to choose. hw-confirmed 2027-01-01 on
    DV (the same game loaded again: the town in the middle). The saved games' list has the day's game first and the one of before as "Предыдущий Ход"; that one, of another map
    (Revolution, day 2, the army at its dwelling, 16,186 gold), loaded from the game's menu of Ancestral Home: hw-confirmed 2027-01-01 on DV;
  - The land above the picture's upper edge: the ground of a hill in the first rows is drawn higher than the cell's own place, and the view stopped at `y = 0`, so on Danger in the
    Trees some 95 rows of the screen at the top (an oracle, a fountain, a chest, the dragons that guard them; 162 on Ancestral Home) were never seen and could not be clicked; the
    world view had known of it (`ABOVE` in `atlas.cpp`). `View::above( level )` is how far the ground rises over that edge, `Show::go()` lets the view up so far; above the ground
    there is the dark with its stars. The fog's blocks (`View::changed()`, `veiled()`) begin `OVER` above the edge now: else what the fog gave up there was not painted until all was
    drawn anew (`-visit 4` on Ancestral Home said so: 3 wrong, 0 after it). hw-confirmed 2027-01-01 on DV: the oracle at 37,2 of Danger in the Trees seen and visited, the one at 1,37
    too; a new game there begins at the upper edge, with the dark above the hills. The blocks' part is NOT hw-tested (the fog was lifted by a key of the test there). The same at the
    lower edge is the other way round and was left: under a hill of the last rows the screen is dark (seen at 69,34 there, a corner of some 50 pixels).
    Checks: `-visit` (3, 4), `-walk 60 3`, `-points 300`, `-atlas 40 3`, `-rivals 28 3` over all 85 maps: 0 wrong but Sea Politics (`-visit 3`: 2, as before) and Zanfas's
    Challenge (`-visit 3`: 985, `-visit 4`: 585, of the same kinds and about as many with the code of before: no words for the hints "shared damage", "tavern gender" and "puzzle_map gold", and the host's
    "no memory"; not looked into).
  - The oracles and the puzzle: "Черный Оракул" and its greeting in a note beside it, then the puzzle over the whole screen with "Посещено 1 из 4 оракулов" and a part of the
    painting, more of it after the second and the third, and after the fourth the land around the place in grey, with the dark beyond the map's edge; `P` shows it again from the map:
    hw-confirmed 2027-01-01 on DV (0.9 to 1.2 s each, "black for a while" with 61 to 77 KB of PSRAM free). Nothing marks the place in that land: it is the middle of the picture, as
    far as was seen; `D` there said "Ничего, кроме ямы", so either the middle was missed by a cell or more, or the place is another: NOT hw-tested, what is dug up.
  - The market: a trading post of Ice Age ("Базар", a unit of wood or ore for 250 gold, of the others for 500, wood sold for 62) and the market of the map's `M` ("Рынок", 375 and
    750): 750 gold for 3 wood bought, what one has and what is left shown before the deal, "Купить все" puts the bar to its end and does not buy by itself (the layer calls it
    `max_button`; what the original does with it is not known), the window shut without a deal leaves all as it was: hw-confirmed 2027-01-01 on DV (0.9 s, palette 35.5 dB). Heroes
    The hall of the Death town there has no marketplace among its buildings.
  - The tavern of the map (A Land without a King): the wheel of the eleven classes with the one of the town in the middle, "Он" and "Она", a click on a class shows the hero, the
    name, the two skills, 2,000 gold and the life's story; hired, she is in the army and the gold is 18,000: hw-confirmed 2027-01-01 on DV (1.1 s, "black for a while" with 29 KB of
    PSRAM free, 137 KB with the window there).
  - The shipyard of the map (the same map, 101,58): "Верфь" asks for 1000 gold and 10 wood with both pictures, the ship is there at once and the yard has the flag; with no wood
    the master's words and one button. The ship lay where nobody could come to it: `World::shipBy()` took the water with the largest row and column within three cells, here at the
    other shore of the bay ("There is no way" to 105,62 and to the sand beside it). Now it takes the water that has land beside it nearest to where one leaves the yard
    (`exitOf()`), and only without such water the old one; the towns' ships go the same way. hw-confirmed 2027-01-01 on DV: the ship beside the pier (103,61), a click and the army
    is aboard, "movement 0 of 1500".
  - A town's shipyard: grey in the hall of a town with no water ("Это здание нельзя строить" in the purchase window: A Land without a King, Marantea's island); on Sea Politics
    built for 2000 gold and 20 wood, the ships and the sheds stand in the town; a click on the sheds: "Вы не можете себе позволить новый корабль" with no wood, with 10 bought at
    the market "Желаете приобрести корабль?" with 1000 and 10, "Вы построили новый корабль", the ship beside the gate, and the army goes aboard: hw-confirmed 2027-01-01 on DV. A
    click on the masts in the town did nothing: NOT looked into.
    Checks: `-towns 16`, `-rivals 28` (3, 4), `-visit` (3, 4), `-seat 60 3` over all 85 maps: 0 wrong but Sea Politics (`-visit 3`: 2) and Zanfas's Challenge (`-visit`: 817
    and 571), both as before.
  - A ship with nobody aboard was "a ship" in the hint, in every language: it is the game's `empty_ship_name.misc` now ("Корабль"): hw-confirmed 2027-01-01 on DV.
  - The lighthouse (A Land without a King, 114,57): "Маяк" and its words in a note, the flag on it; once more: "Вы проверили: над этим маяком по-прежнему развевается ваш флаг";
    then a ship bought at the yard and the army aboard: "movement 0 of 2500", 1500 without the lighthouse: hw-confirmed 2027-01-01 on DV.
  - The port (`port`, "Морское Святилище": a sanctuary for ships): it was thought that no map has one (wrong: 20 on a dozen maps, below), so a key of the test made the map's sanctuary (86,45) a
    port: the hint, the port's own words ("Не человеческие руки возвели это Морское Святилище! ..."), the door with "Войти в убежище" and the cross; through the door the army is
    gone from the map and the panel, the flag is on the place, 200 gold less; a click on it: "Желаете покинуть это святое место?", and the army stands beside it again:
    hw-confirmed 2027-01-01 on DV. A real port at sea: below, 2027-01-02.
  - The ferry: every one was broken ("Переправа: Эту переправу уже давно никто не использовал. Возможно, она сломана."). A ferry's second word (`1` to `4`) is how its pier
    lies, and the two of a map have different ones (Ice Age 3 and 4, Head of the Dragon 2 and 4, Beyond the lake 1 and 3, Cross Island 2 and 4), but the way out was looked for
    among the ferries of the same word, as among portals. Now any other ferry is one (`goes()` in `places.cpp`); with more than two the window to choose comes. hw-confirmed
    2027-01-01 on DV, Ice Age: from the pier at the lower edge of the map (118,104) to the one at the upper edge (46,33) and back, no window between them. Three
    ferries and their window: below. NOT hw-tested: a ferry from a ship.
    Checks: `-visit` (3, 4), `-rivals 28` (3, 4), `-events 2`, `-save 8` over all 85 maps: 0 wrong but Sea Politics (`-visit 3`: 2) and Zanfas's Challenge (`-visit`: 817 and
    571), as before, and `-save 8` on Zanfas's Challenge, the same with the code of before: "not saved: no memory for the saved game" on the third day, and then `h4map` itself
    falls over the empty game (`host/h4map.cpp:5578`). Whether the board saves a game of that map (304x304, two levels, 436 armies): NOT hw-tested, not looked into.
  - The coliseum (Ice Age, 58,90): the window as before, the hero chosen, OK, the battle of the hero alone against a few faerie dragons (2.0 s to load, 2.9 MB of PSRAM free), lost
    by the computer for him (a hero of level 1), the results, and the note "В ходе жестокой битвы, Мало Волшебные драконы оказались слишком сильны для героя (Куртос). Его тело
    было возвращено вам, ...", the hero dead in his army: hw-confirmed 2027-01-01 on DV. "Мало" with its capital is the table's word for how many. The chosen face has no mark
    in the window. A victory there: below.
  - The portals (Danger in the Trees): the gateway at 42,36 takes the army to the other one (27,23) at once, with no window between two; the teleporter's entrance at 52,18
    ("Односторонний портал" in the hint, the way's arrows to it) takes it to its exit: hw-confirmed 2027-01-01 on DV. NOT hw-tested: more than two gateways of a kind and
    their window with the small maps.
  - The whirlpool (Head of the Dragon, 42,48): a ship bought at the yard of 41,58 (behind the yard's house, only its sails are seen there; a click on them and the army is
    aboard), beside the whirlpool "Водоворот" in the hint, a click and the ship is on the other whirlpool (69,39), nothing lost and no window: hw-confirmed 2027-01-01 on DV.
  - The windows after a battle (Danger in the Trees, an enemy's hero; the test keys gave the heroes necromancy and resurrection and the enemy seven artifacts): the
    battle's results, then "Воскрешение" ("Кристиан воскрешает часть ваших павших воинов", one of the four fallen is back), then "Некромантия" ("... оживляет существ:
    5 Скелеты."), then "Трофеи" with five artifacts (the hint "Зелье мага"; a click on one and on a hero's face gives it to him) and, after its OK, a second one with
    the other two: hw-confirmed 2027-01-01 on DV.
  - Surrender and retreat: without a town "У вас нет города, куда можно вернуться, поэтому сдаться вы не можете." (Danger in the Trees); with too little gold "У вас
    недостаточно золота, чтобы откупиться." (Ice Age, two stacks of 500); `r`: "Вы уверены, что хотите отступить в Леф? Вы потеряете все войска!", the results "Куртос
    постыдно бежит в город Леф" and the hero alone at the town; `s` with the army of the beginning: "Желаете сдаться ценой 3554 золота? Все герои и войска вернутся в
    город Леф.", paid, "Враг принял ваши условия и позволил вашему войску вернуться в город Леф", the army with all its troops at the town, the gold 3554 less:
    hw-confirmed 2027-01-01 on DV.
  - The largest map on the board (Zanfas's Challenge, 304x304, two levels, 436 armies): a new game, saved from the menu (392185 bytes in 4.1 s, PSRAM free 2850 KB in
    that window) and loaded again. After the saving or the loading the menu's button, the keys and clicks on the map did nothing, only hints came. Two things:
    - `View::wake()` found room for 4 grounds there (960 KB for the objects, 536 KB free), the place of the beginning (grass, rough land, water, two roads, in several
      textures) has 8: each picture read them from the card again, a step of the picture took 2.1-2.5 s and the next one 0.32 s, about 100 grounds read in 3 s (with 5
      grounds, too). Now `View::ground()` counts the grounds it reads instead of others: more than 6 in a second, and it takes one slot more of what `wake()` left for the
      others (256 KB of those 512 stay; `yield()` gives the slots back as before); when there is nothing for it, the objects' pictures give 192 KB (in `dirty()`, down
      to 384 KB, till the next `wake()`). The same game after it: 8 grounds, 768 KB for the objects, no ground read at rest, 110-116 pictures in 3 s, the longest step
      0.1 s, PSRAM free 583 KB; the same after a saving from the menu (with "Перезаписать файл zanz2?" before it). About 130 objects' pictures a second are read there
      (2 MB in 3 s): that is what is left of it.
    - `inputPoll()` was deaf for 60 ms after every pause of more than 150 ms (what was pressed while something loaded): with pictures that take longer each one was such
      a pause, and nothing was heard at all. Now only the first long pause does that, not the one after another long one. It is the input of all the images: NOT
      hw-tested with HoMM3 and the others.
    The end of the first day there: the others took 44.2 s (3 battles, 20 visits; the longest step 0.6 s), the autosave 392185 bytes, PSRAM free 480 KB, day 2 and the
    game goes on; the menu at the first click, a way of 27 cells found in 51 ms: hw-confirmed 2027-01-01 on DV. NOT hw-tested: the other boards; a long game there.
    Checks: `-walk 60 3`, `-visit` (3, 4), `-atlas 40 3`, `-towns 16`, `-seat 60`, `-yield 40`, `-save 8` over all 85 maps: 0 wrong but Sea Politics (`-visit 3`: 2) and
    Zanfas's Challenge (`-visit`: 817 and 571), as before; `-save 8` on Zanfas's Challenge had 0 wrong this time. `./build.sh all heroes4`: RAM 97.83%, 97.72%, 94.33%,
    99.98%, 94.25% (the first was 97.72%).
  - The others' turn on the largest map took 38 to 44 s on the board, 27 to 29.5 s of it thinking. Measured there (the host's profile showed another share:
    `Ways::guard()`, which is 2 s of it on the board, 60 times a day): 455 searches of a way a day took 22 s, 48 ms each, nearly all of them for the armies that
    roam, who look half a day around themselves; each search cleared all the nodes first, 744 KB in the PSRAM for the 46512 cells of that map. Now `Ways::search()`
    clears what the search before wrote, from the lowest to the highest node of it, and the bridges. The same days after it: 447 searches in 1.3 s, the others' turn
    6.4 s and 10.6 s: hw-confirmed 2027-01-01 on DV. `Ways::guard()` goes along the rows now and not by `Map::index()` of every cell (1.7 s for 53 times there).
    NOT hw-tested: the other boards.
    Checks: `-walk 60 3`, `-visit` (3, 4), `-rivals 28` (3, 4), `-events 2`, `-seat 60`, `-caravans 60`, `-posts 40`, `-save 8` over all 85 maps: 0 wrong but Sea
    Politics (`-visit 3`: 2) and Zanfas's Challenge (`-visit`: 817 and 571), as before. `./build.sh all heroes4`: the RAM line as before.
  - The line of figures (F12) showed "Picture 58457%" and "Card 1333654 KB" in its first second: both were counted since the line was seen last. Now from the
    moment it is switched on: "Picture 14%", then 31%, "Card 964 KB", then 731 KB (Zanfas's Challenge at rest, FPS 35, what the objects' pictures read there):
    hw-confirmed 2027-01-01 on DV. A right click on the town there (Нельсприт, nobody in it) opens its window with seven empty places.
  - The subterranean gate (Ice Age, 97,25): "Туннель" in the hint, two clicks and the army stands before the gate of the lower level, the small map and the
    level's button are those of the underground; back the same way. A dwelling on the map (84,10): "Нанять: Крестьяне", 15 gold each, 36 there, 540 for all; hired,
    36 peasants are in the army, the gold is 14,460, the dwelling has the flag (PSRAM free 108 KB in that window). The sphinx (70,65): "Толкователь снов" in the
    hint, its guards flee from two stacks of 500, then the window with its tale and "Куртос: +500 опыта": hw-confirmed 2027-01-01 on DV.
  - Zanfas's Challenge at rest read about 700 KB a second of the objects' pictures from the card (FPS 35, the processor 100%): the frames of what moves
    there do not fit in the ring together. `View::step()` counts what the ring reads in two seconds; more than half of the ring: the objects show every
    second frame, then every fourth (`_coarse`), till another map is opened; not in `h4map` (`steady`), where a picture must not depend on the clock: `-save 8` found that. Card 20 to 70 KB a second (at times 200), FPS 79 to 101, the processor 82 to 87%:
    hw-confirmed 2027-01-02 on DV. Ice Age reads 16 KB a second at rest and is as it was.
  - The ways' nodes (817 KB on that map) stayed in memory after the others' turn, and a window over the map found none: `-visit` on Zanfas's Challenge had
    817 and 571 wrong (the hints' texts and pictures), the market on the board did not open. The view lends them now (`View::lends()`, set in
    `World::dress()`): `yield( 1 )` asks the ways first (`Ways::spare()`, not in the middle of a search), `regain()` gives them back before the grounds
    (`Ways::whole()`), `holds()` counts them. `-visit 3` and `-visit 4` there: 0 wrong.
  - A window over the map with little memory left (fewer than 4 grounds, or less than 400 KB and no curtain: "black for a while") painted the whole land
    twice for its colours, each ground from the card again and again: the market on Zanfas's Challenge 48 s of a black screen, after the others' turn 10 s.
    Now such a window keeps the map's colours and only it is painted, with no land under it (`dealPaint()`, `Show::bare()`; not the obelisks' window, which
    shows the land): the market there 380 to 398 ms (palette 33.7 dB), a hint in it, a trade, and the map is back after Esc; the dwelling of Ice Age (97,36,
    "Ледяные ворота", after the battle with its guards and the necromancy's window) 393 ms with 101 KB of PSRAM free, the hint of an ability, four ice demons
    hired for 3400: hw-confirmed 2027-01-02 on DV. NOT hw-tested: the other boards.
    Checks: `-walk 60 3`, `-visit` (3, 4), `-rivals 28` (3, 4), `-events 2`, `-towns 16`, `-seat 60`, `-atlas 40 3`, `-yield 40`, `-caravans 60`, `-save 8`
    over all 85 maps: 0 wrong but Sea Politics (`-visit 3`: 2, as before). `./build.sh all heroes4`: RAM 97.83, 97.72, 94.43, 99.98 and 94.25%.
  - Sea Politics, `-visit 3`: "no memory for 35840 bytes of a picture" eight times, a creature in a dwelling's window was only its face: what unpacks a
    picture (`Pack::Out::more()`) asked for memory without the map giving way, and the view had borrowed grounds meanwhile. Now with `h3::roomAlloc()`: no
    such line there. The two wrong of that run are left and are not of memory: 10 and 40 pixels of reeds beside a resource that is taken, under a message,
    another when the whole is drawn anew (found on 2027-01-02, below).
    NOT hw-tested but a game loaded and a window opened on DV 2027-01-02.
    Checks: `-visit` (3, 4), `-seat 60`, `-towns 16`, `-walk 60 3` over all 85 maps: 0 wrong but those two. `./build.sh all heroes4`: the RAM line as before.
  - Sea Politics, the two wrong of `-visit 3`: `View::wears()` marked the place of a thing's new model with the height of the old one (`_high` was counted only after
    the loop), so a strip of it was not painted. Now it is counted before the place is marked: 0 wrong there.
  - A caravan that found the garrison full said nothing: in the others' turn the words are mute (`_mute`), and the person's own morning (`World::back()`) is still a
    part of it, so `arrives()` looked for its text and got an empty one. `raids()` already knew that; now `arrives()`, `releases()` and `jails()` do as well
    (`World::Aloud`): who camps before a town, who hides, heroes freed or brought to prison. `-caravans` holds it now: "they camp or wait, and nothing is told" (with
    the old code 1 wrong on Ice Age and Gold Rush). Ice Age, day 2: "Ваш караван прибыл в город Пастон, но там недостаточно места для войск. ...": hw-confirmed
    2027-01-02 on DV (the caravan made by the test). The news of a prison in the others' turn: NOT hw-tested.
  - "card read failed" and a black screen for good, then a HardFault in `memcpy`, both on DV in the test: not the card. The test painted the map under a window that
    had all the grounds (`_slots` 0), and `View::ground()` read one to address 0; the CRC is counted from there, so five tries in a row failed, and FatFs keeps
    an error in the open file (`FIL.err`), so everything after it failed, too. Now `ground()` gives nothing without a slot, `fileRead()` refuses a null address in
    words, and a file whose read or write failed is healed (`fileHeals()`) and read once more. The game itself was not seen to paint the map then. The
    healing, with the error set in all the files by the probe: "they are read", the game goes on (an earlier form of it, in pieces); the map painted under the
    army's window: nothing happens: hw-confirmed 2027-01-02 on DV. That sector read by itself: at 42 MHz 23000 times without a failure; at 25.2 MHz 13500 times, some ten
    failures, each well at the next try. It is the platform of HoMM3 and HoMM1, too: HoMM3
    came to its main menu with sound and back (hw-confirmed 2027-01-02 on DV); more of it and HoMM1: NOT hw-tested.
  - Seen on DV, hw-confirmed 2027-01-02 (the Russian version; the test put the army there, lifted the fog, and made the enemy one weak creature):
    - the coliseum won (Ice Age, 89,48): the results, the levels chosen, "После его победы, ..." and the experience;
    - the conservatory (Ice Age, 57,47; not 58,47): its window, the hints with its wares, two scrolls bought for 1000;
    - a real port at sea (Unhappy Times, 147,130): entered by ship, 200 gold, the flag, left again on the ship. There are 20 ports on a dozen maps (Ancestral Home,
      Barbarians from Below, Gold Rush, Marauders of the High Seas, Sea Politics, Straight of Sharks, Unhappy Times, both Wheel of Misfortune, Zanfas's Challenge);
    - a vein of gold (Unhappy Times, 138,106): its guards, the price, the mine with its flag;
    - the grail (Unhappy Times, 25,99): the obelisks' picture, dug up with `d`, brought to a town, its building stands;
    - the undead transformer (Ice Age): one stack, then all of them. The game's own texts differ: the window says levels 3 and 4 become ghosts, the building's words
      that level 4 becomes vampires; ours does as the building says;
    - the window of a caravan that waits: as many come in as there is room for;
    - three ferries (Manifestations, 44,48): the window with two little maps, the second chosen and reached;
    - the magic lamp (Beyond the lake, a creature bank made one: no map has any): the question, the battle, the wish with its seven materials and the artifact, a hint in
      it, the ring chosen;
    - an event's trigger (The Beowulf Tales, 37,16): its verses when the army steps there;
    - the file of the pictures became full and was made anew on the board (488 pictures in 34.4 s and the six towns), the game went on.
    Left: a ferry from a ship, more than two gateways of a kind, the other boards.
    Checks with the last code: `-caravans 60` (1, 2), `-visit 5`, `-yield 40`, `-army 14 2` over all 85 maps, 425 runs: 0 wrong but Sandstorm `-visit 5` ("a deal 4 keeps
    memory: 19924", the same with the code before); `-caravans 60`, `-visit 3`, `-rivals 28 3`, `-walk 60 3`, `-events 2`, `-save 8` over the 71 maps of the campaigns, 426
    runs: 0 wrong. Before the caravans' words and the null read, with `wears()` mended: `-visit` (3, 4), `-walk 60 3`, `-rivals 28 3`, `-events 2`, `-seat 60`, `-save 8` over
    the 85 maps, 595 runs: 0 wrong. The other modes of the list were not run. `./build.sh all`: HoMM4's RAM 97.83, 97.72, 94.43, 99.98 and 94.25%, as before.
  - The debug probe and a running board: `read_memory` without `halt` (as `tools/remote.sh` does) leaves the game alone; `halt` and `resume` of one core, or gdb's
    attach and detach, leave it standing ("resume of a SMP target failed") and it has to be started again: hw-confirmed 2027-01-01 on DV.
  - "movement 1327 of 2062" was read off the screen wrongly: the log has 2052 (1552 and the stables' 500);
  - a hint with "%artifact_list" (a blacksmith, a conservatory, held): `World::tellThing()` fills in what the shop sells. `-points 300` on Horseplay and Neutral Colors: 0 wrong;
  - `-shade 40`, "it learns though it was seen" on four maps: the test's, not the game's. It looked for other armies only around the end of the way; the hero had slipped by one
    beside another cell of it, or the way was a long one round. Others are looked for around the enemy now, and a way dearer than 1000 is not judged. 0 wrong on the four.
  Not found:
  - "Day 46. NAME: movement -10 of 1552": every place that writes an army's movement was read, and none lets it fall below nothing but the mark of a new army in a town (-1);
    `h4map` holds a negative one against every mode and never saw it. Not made to happen again;
  - a hint of the panel's creatures while a window was open: with the chest's window open the panel gave no hint on DV (2026-12-31), and every window answers for its own hints in
    `hintText()`. Which window it was is not known;
  - "an army that visits a town with stables is told of them each time": nothing in the code tells of a town's stables; they renew the week of faster walking at each visit, without
    a word. What was seen then is not known.
  Checks with the last code: `-points 300`, `-seat 60 3`, `-shade 40`, `-visit 4`, `-arena 4 3`, `-rivals 28 3` over the 85 maps, 510 runs: 505 with 0 wrong; the five others are
  the same with the code before (Gold Rush `-visit 4`, below; `-arena 4 3` on Sisters of Might and Magic and both Valleys of the Damned, "no window for a hint: (null)", and on
  Zanfas's Challenge, "a picture is missing", "no memory": the largest maps). `./build.sh all heroes4`: the RAM line as before (97.72%, 94.33%, 99.98%, 94.25%). The other modes
  of the list were not run again.
  Left: our own notes are English in every edition ("There is no way", "Day N. NAME: movement ..."); `-visit 4` on Gold Rush, "a deal 4 keeps memory: 15892" (hiring; the same with
  the code before, only that map and seed); the first key after a battle began did not come through the probe once: the probe's, as far as seen.
- Not held against the film: how fast the windows come and go (the film is cut, and its frames say little of that).
- Found on the way, not from this stage, open:
  - (0 wrong on 2027-01-02: `-visit 7` on Sea Politics, The Dragon's Wrath and Zanfas's Challenge, `-visit 6` and `8` on Demonary of Doom and Griffin's Gold, `-visit 4` on Gold Rush, `-seat 900 3` on Cross Island;)
  - five games that `h4map` saved on the PC are on DV's card (`/pico-heroes/heroes4/w_*.h4s`) and cannot be loaded there; the black screen after that is gone (above);
  - `nwc_logo` on DV: 389 pictures in 13.0 s, 266 of them too late.
  - `-visit 6` and `8`: "a deal 4 keeps memory" on Demonary of Doom and Griffin's Gold: the window of hiring keeps 12 to 17 KB after `close()` when memory ran out while it opened;
  - "a deal 4 keeps memory" (above) comes with "no memory for N bytes of a picture" each time, and again on Gold Rush with `-visit 4` since messages are narrower: probably pictures that had no
    room before the window and have it after, not a leak; not looked into further;
  - `-seat 900 3` on Cross Island: "a click of Mayhem, 11 pixels, the first at 608,302"; the same with the code before;
  - `GIVEUP=1 -arena 8 4` on the campaigns' `*18.0`: "a fighter's window is another when drawn anew"; the same with the code before.
- Checks: `-visit` over all 86 maps with seeds 4 and 5 before the spoils' window (0 wrong but for Gold Rush's deal and Zanfas's Challenge, where the map leaves no memory for a hint with either
  code), earlier with three more seeds; on A Land without a King, Demonary of Doom and the tutorial `*18.0`: `-army`, `-events 2`, `-towns 16`, `-seat 60` (with `GUEST=1`, `UNDEAD=1`), `-rivals 28`
  (three seeds, one with `LAMPS=1`), `-save 8`, `-battle 100`, `-arena 8` (and `WALLS=5`), `-book 60`, `-files 100`, `-skills 20`, `-lessons 100`, `-joins 60`, `-charms 45`, `-muster 30`, `-shops 20`,
  `-shade 40`, `-caravans 60`, `-posts 40`, `-yield 40`, `-points 300`, `-realm 60`, `-renown 60`, `-atlas 40`, `-options 300`, `-front 200`: 0 wrong (the hints of the menu's new lines were missing
  at first: `tips.cpp`). `-first 0` with a new pack: 0 wrong. Not run: the 71 maps of the campaigns but the tutorial, the sanitizers, `-films`, `-tours`, `-trail`, `-begin`.
- hw-confirmed 2026-12-31 on DV at 504/126/126, the Russian version (the army put beside each place and the fog lifted by the probe): the sanctuary's, the temple's, the gem's, the coliseum's, the vortex's
  and the tree's windows and the words after the vortex; a window in 51 to 55 ms; the gateway's window on Cross Island (three ends: 226 ms with its two small maps), the second end chosen and
  reached, a gateway with one other end without a window. The menu of a game with its eight lines, "Quit" asked and refused, New Campaign and New Scenario asked and done, the question at the end of a day in its corner (the
  reminder is a setting), narrow messages. NOT hw-tested: "Quit" answered with yes, the windows of resurrection, necromancy and surrender, of the lamp, the transformer and the spoils, several heroes in these windows, the other boards.
- A person's name. The original lets one type it in the column "Name" before a scenario (the hint `player_name` of `file_open`: "You can erase the default name and replace it with one of
  your own"); a hero's name is not asked for there. `Setup::name[PLAYERS][16]`: a click on the name of a ticked row, the letters, Enter or Esc or a click elsewhere ends it (`Begin::typed`, `types()`;
  as long as it is typed the keys are letters, 'g' and 'l' too). Empty: "Player" or "Player N" as before. `World::person()` gives it, else the colour: "It is %player_name's turn now" of several
  persons, and the name proposed in the table of scores. Saved games are version 14 (13 without the names is read: NOT tested with a file of 13). `-begin 700` types names and holds the world's
  against them: 0 wrong with seeds 3, 4, 7; `-save 8`, `-rivals 28 3`, `-seat 60 4`, `-renown 60`, `-points 300`, `-files 100`, `-front 200`, `-visit 5` on Cross Island and A Land without a King: 0 wrong.
  hw-confirmed 2026-12-31 on DV (keys through the probe): "wita 1" typed with its caret, a second person named, "Теперь ходит wita 1." before the first turn. NOT hw-tested: a real keyboard there, the table of scores.
- A picture of two colours on DV (the user's finding, seen through the probe 2026-12-31: the window of a creatures' home over the tutorial's map, `h3rgb` held the ten fixed colours and white
  only). `paletteEnd()` takes up to 393 KB for the list of the counted colours and chooses nothing without them, silently; over a map the grounds have taken what was free. `h3::paletteFits()` asks
  first, `coloursEnd()` in HoMM4's `main.cpp` lets grounds go till it does (all 38 places). The cause is read from the code: it did not happen again on the board, NOT hw-tested, and not
  made to happen on the host.
- SRAM of HoMM4's image on DV: 94.25%; the fullest image of all has 116 bytes left (99.98%).


### The start page with four games

- Four cards, 2 x 2 (`src/heroes3/core/start.cpp`), a plate on each with the game's name and its maps. The pictures are the games' own: HoMM1's `heroes.bmp` (the AGG of the first part has 14 bytes an
  entry and no offsets), HoMM4's menu picture out of `heroes4.h4r`. HoMM1: `/heroes1/data/HEROES.AGG`, `/heroes1/maps/*.map`.
- The finished page is kept in `/pico-heroes/start.page` and read back when nothing has changed (the files' sizes, the numbers of maps, the version): 0.85 s instead of 3.8, 4.7 the first time, when
  HoMM4's picture is looked for among 19000 names. Another look of the page needs another `MAGIC` there.
- The flash: HoMM3 and the start page at 0, 1 MB; HoMM2 at 0x100000, 3 MB; HoMM4 at 0x400000, 1.375 MB; HoMM1 at 0x560000, 0.625 MB (till 3.22 1 MB each, HoMM1 at 0x500000); HoMM2's sprite store from 0x600000, the clocks in the last sectors. `heroes4_image` is HoMM4 linked
  for that place, `heroes4` still starts by itself, for work on it.
- Two files a board: `-pico-heroes.uf2` with all, for 16 MB; `-pico-heroes-4mb.uf2` without HoMM4 and HoMM1: what they would write behind the end of a chip of 4 MB might land on the first image.
- HoMM4 takes the clocks, the brightness, the mouse's speed and the card's sign from the board's settings. The panel's first button, or Esc with no army chosen, asks in the game's own words and leads back.
  With HoMM4's or HoMM1's files only on the card that game starts at once: the page has no letters without HoMM2 or HoMM3. With these two a page of plain text asks (NOT hw-tested).
- Checks: `h3start` in four sets of games that are there or not, the kept page read back, cut short and with other facts; the HoMM3 suite (one map each, 159 maps, 20 campaigns): 0 wrong but the known row of
  `h3host` on Arrogance; `h4map` over 105 maps in the three ways and the six towns: 0 wrong.
- SRAM: the fullest image takes 94.0 % on OL, 94.1 on M2, 97.4 on M1, 97.5 on DV, 99.7 on Z0. hw-confirmed 2026-12-26 on DV at 504/126/126: the page with the mouse and the keys, each of HoMM2, HoMM3 and HoMM4 started from it, HoMM4's
  question answered both ways and the way back. NOT hw-tested: the other boards, a chip of 4 MB, HoMM4 alone on the card.

## Heroes I

Our own engine, `src/heroes1`; the formats and some numbers of the rules are learnt from OpenHeroes1 (github.com/sonchau-dev/openheroes1, MIT: its code may be taken with the author named,
`src/heroes1/LICENSE.openheroes1`). The game's screen is 640 x 480 with one palette of 256 colours: nothing is scaled, nothing is remapped. All a map's sprites are 0.95 MB and stay in PSRAM.

### Stage 1: the files, the map and its picture

- `files.cpp`: HEROES.AGG (its files lie one after another, the list has only sizes), the palette, ICN sprites. Letters and shadows have only a shape: their runs carry no bytes.
- `map.cpp`: always 72 x 72 cells of 10 bytes, going down first. What is left to chance (towns, monsters, resources, artifacts) is chosen once at the beginning; the notes of the author are found, not read yet.
- `view.cpp`: the original's order of drawing, any part of the map. Only monsters reach out of their cell. What moves has a new picture every 128 ms, monsters every 256; the water is five colours going round.

### Stage 2: the game's screen and the fourth image

- `show.cpp`: the frame (`bord.bmp`), a window of 448 x 448 on the map, the small map (2 points a cell, flat colours by ground, darker under trees and mountains), the six
  buttons, the day in the status window. The map is drawn in a band of 21 KB in SRAM and copied out; scrolled, what stays is moved.
- The disk and Esc lead to the start page, the hourglass counts the day; the other buttons and the lists have nothing behind them yet.
- The image is at 0x560000. `heroes1` starts by itself, for work on it.
- Checks: `h1map` over 21 maps and 9 of the campaigns, and by pieces; `-walk` compares 400 moves with a screen drawn anew on each; 334 sprite files whole: 0 wrong. A monster under moving water did not
  let the water move on every other step: found by `-walk`.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26: the start page's card, Claw and Archipelago, the small map, the hourglass, the way back. A map is there after 0.4 s, 7.0 MB of
  PSRAM are free. Scrolling 1.0 to 1.4 ms a frame, a jump 4, what moves 0.1 to 0.25 a step. NOT hw-tested: the disk by a click, the other boards.
- SRAM of HoMM1's image: 83 % on OL and M2, 87 on M1 and DV, 89 on Z0; the fullest image of all is still HoMM3's on Z0, 99.7.

### Stage 3: heroes, ways, days, the fog

- `world.cpp`: who owns which castle (as the author says, else by chance), the author's heroes or one in each castle with his first army, ways, movement, days with the income of towns and mines, piles, mines,
  what each player has seen. The prices of steps, the order in which ways are looked for, the first armies and the income are OpenHeroes1's.
- A step takes 200 ms; the window goes with the hero. Only what has changed is drawn: `World::dirty` gives the pieces, `Show::repaint` draws them.
- Simplified so far: the other players only get their income and stand still; a monster stops the hero beside it and says so, there are no battles; chests, campfires, artifacts, dwellings and towns only say that
  nothing happens yet; no boats. The difficulty is always the second of four. The author's other notes are not read.
- With the monsters in the way a hero reaches 30 to 500 cells on most maps; without them nearly all of the land he is on (counted over the 30 maps): so battles come next.
- Checks: `h1map MAP -army`, 28 days of all four players on 30 maps: each step allowed, no way through what stops one or through the dark, piles, mines, income, and the screen compared with one drawn anew:
  0 wrong, also with the address and undefined sanitizers (fewer days). It found the horse's tail a point outside of the hero's box.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26: a way shown and walked, a pile of wood, a sawmill captured with its flag, the next day, the fog and lifting it, the disk by a click.
  Walking costs 2.8 ms a frame, 16 at worst, 120 frames a second; standing 0.1. A map is there after 0.5 s, 6.5 MB of PSRAM are free. NOT hw-tested: meeting a monster or a hero, several heroes, the
  other boards.
- The two lists show their first four lines, their sliders do nothing yet.
- SRAM of HoMM1's image: 84 % on OL and M2, 88 on M1 and DV, 90 on Z0; the new tables are in PSRAM.

### Stage 4: battles

- `battle.cpp`: the rules without a picture: the order of turns, morale, damage, answers, creatures of two cells, hydras, ghosts that grow, the genie, what some strikes leave behind; and the computer's
  play, for `AUTO` and for who is attacked. A turn is a script of beats. `arena.cpp` plays them: the field, the pointer, the windows for a creature, the options, the retreat and the end.
- `window.cpp`: the original's window with a text and its buttons. A monster may join, for money or for nothing, or be refused; a level gained has its window too.
- `world.cpp`: who is met on the way attacks before what lies in the cell is visited. A click on a monster leads through the cells it guards itself. Experience, levels, the first skills.
- The pointer has the original's shapes, on the map and in battle, drawn in the scanout (`screenPointerShape`).
- Simplified so far: no spells, no surrender (their buttons are dark), no sieges, luck always 0; only one guard attacks a step; a hero who loses or retreats is gone, there is no tavern; losing the last one
  does not end the game; the other players' heroes still stand; monsters that won once no longer offer to join; no sound.
- Checks: `-rules`, 20000 battles of all 28 creatures: none without an end, at most 33 rounds. `-arena`, 180 battles, the screen as drawn anew. `-army`, 28 days on 30 maps, also with armies 15 times as large:
  726 monsters met, 530 beaten, 156 joined. 0 wrong everywhere; parts of all three also with the address and undefined sanitizers.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26: a click on a monster and the way to it, battles of 6 and 7 units, moves, a creature's window, the options, `AUTO` to the end, victory
  with its losses and defeat, back to the map. A battle is there after 0.2 s, drawn whole in 10 to 12 ms; 0.14 to 0.19 ms a step, 68 at worst; 5.9 MB of PSRAM are free. NOT hw-tested: joining and levels, a battle
  with another hero, the retreat, the pointer's shapes (the dumps do not show it), the other boards.
- SRAM of HoMM1's image: 85.6 % on OL, 85.7 on M2, 89.1 on M1 and DV, 91.3 on Z0; HoMM3's on Z0 stays at 99.7.

### Stage 5: the places on the map

- `places.cpp`: what each kind of place says and does: chests (gold or experience), campfires, lamps, artifacts lying free, guarded or for sale, dwellings and their weekly growth, mills, graves, ruins,
  shrines, wells, fountains, statues, stone liths, the daemon's cave, Dragon City. The artifacts work: skills, movement, morale, luck, gold. The tables of artifacts and spells are OpenHeroes1's (`relics.inc`).
- The world tells one event after another (`World::next`, `answer`, `hire`); the screen shows each in the original's window or in the status window, and asks where the original asks.
- The window for hiring is the original's. The right button tells the name of a place, a hero or a town, and what a button is for. Ending the turn asks first while a hero can still move.
- Simplified so far: the oracle has only his greeting, no table of the players; an obelisk only its text, no puzzle map and no ultimate artifact; a spell learnt is remembered, but there is no magic yet;
  buoys and whirlpools wait for boats; no news of the week; who comes out of a stone lith beside a monster is not attacked; the right button tells only the name of heroes and towns; an artifact is seen only
  when it is found, there is no hero's screen yet.
- Checks: `-army - 28 40 SEED`, 28 days on 30 maps with five seeds: 186 battles with guards, 3176 creatures hired, 116 jumps through liths, 385 artifacts carried, 4 heroes lost to the daemon, about 20000
  windows, all inside the screen, each kind of place visited. The checks of the earlier stages again. 0 wrong everywhere; `-army - 6 15` on 30 maps also with the address and undefined sanitizers.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26: a chest and its question, a windmill, an artifact, a kettle with mercury, the names by the right button, the question before
  the turn ends, a battle after it. 6.6 MB of PSRAM are free on the map. NOT hw-tested: mines' texts, dwellings and hiring, guards, levels, joining, stone liths, the other boards.
- SRAM of HoMM1's image: 85.9 % on OL, 86.0 on M2, 89.4 on M1 and DV, 91.6 on Z0.

### Stage 6: the hero's screen, two heroes meet

- `papers.cpp`: the original's hero screen (skills, morale and luck with what they come from, experience, the crest, the army, 14 artifacts, the bar that says what a click does), the spell book to look into,
  the window for creatures with their dismissal, and the window where two heroes of one player exchange creatures and artifacts. Places, words and rules are those OpenHeroes1 wrote down.
- All of it is drawn layer upon layer into the band in SRAM and copied out piece by piece; what was on the screen is kept in PSRAM and is back at once when it closes.
- A click on the chosen hero, a second one in the list, or Enter opens his screen. A click on another hero of one's own is the way to him; who stands beside him needs no movement. Shift, or a pad's
  shoulder, held with the second click divides the creatures.
- The rules are the hero's: `Hero::give`, `split`, `hand`. The last creatures of a hero stay with him, like ones are put together, the book and the Fizbin of Misfortune cannot be given away; with a book there
  is room for 13 artifacts. A hero who has neither a comrade nor a town cannot be dismissed.
- The creatures' window of battles is the same code now; the battle's options tell the hero's luck, which was always "Normal" there.
- Simplified so far: the book shows each spell as often as the knowledge allows, nothing is cast yet; artifacts lie without gaps. On none of the maps does the player begin with two heroes: they meet once the
  tavern is there.
- Checks: `h1map MAP -papers [TURNS] [SEED] [SHOTS]`, the mouse and the keys at random over two heroes: nobody and nothing is lost but what was dismissed after a question, the screen is as drawn anew, the map
  is back afterwards. 4500 windows with 30 seeds; `-army` with 154 friends met on the way; the checks of the earlier stages again: 0 wrong. `-papers` and `-army` also with the address and undefined sanitizers.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26: the hero's screen, the creatures' window, the right button on a skill, the empty bag; with a second hero
  put beside the first through the debug probe the way to him, the meeting, an artifact and creatures given away, back to the map. The screen is there after 220 ms, the meeting after 118, 5.7 MB of PSRAM
  are free. NOT hw-tested: the book, dividing creatures and Shift, dismissals, the other boards.
- SRAM of HoMM1's image: 86.2 % on OL, 86.3 on M2, 89.7 on M1 and DV, 91.9 on Z0; HoMM3's on Z0 stays at 99.7.

### Stage 7: towns

- `realm.cpp`: the rules. 12 buildings a side with their prices and needs, one a day; growth each week, the well's two more; the weeks' and months' names, a plague; garrisons of the towns nobody owns, stronger
  each week; the guild's spells; two heroes for hire a player, anew each week, at most 8 heroes, one at the gate; the thieves' guild's comparisons. A foreign town with a garrison is fought for, one
  without is taken. Prices, growth and words as OpenHeroes1 has them.
- `street.cpp`: the screen. The street of each of the four sides with its buildings moving, found by their points and not by their boxes; the garrison and the hero at the gate; the pages of the castle, the well,
  the thieves' and the mages' guild; the windows to build, to hire creatures and heroes, for the spell book and the tavern. A new building appears point by point, a hired hero too. The hero's screen opens from there.
- One building that moves is drawn a step: 0.1 ms on the average, the frames stay at 124 a second. The colours 247 to 250 go round as well: the foam, and the water in the streets.
- The panel's lists scroll, there can be more than four heroes and towns now. A hero who retreats keeps his artifacts and is for hire at his player's.
- Simplified so far: no ships in the dock (until stage 10); a garrison fights in the open field (until stage 9); a month of a creature brings none to
  the map; the crest opens no survey of the kingdom.
- Checks: `h1map MAP -town [TURNS] [SEED] [SHOTS]`, the mouse and the keys at random in towns of all sides: each building, creature, hero and book has cost what it should, nobody is lost but what was dismissed
  after a question, the screen is as drawn anew. 4500 visits on 30 maps with two seeds each; `-army` now builds, hires (829 heroes) and storms (34 garrisons); the checks of the earlier stages again:
  0 wrong. `-town`, `-army` and `-papers` also with the address and undefined sanitizers.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26: a town opened from the list in 134 ms with 6.2 MB of PSRAM free, the castle's page, a mages' guild built, a hero hired, his way to the
  first hero and their meeting, the proclamation of the second week. NOT hw-tested: the other sides' streets, the well, the thieves' guild, the spell book, garrisons fought, the other boards.
- SRAM of HoMM1's image: 87.0 % on OL, 87.1 on M2, 90.5 on M1 and DV, 92.8 on Z0.

### Stage 8: magic

- The book holds each spell so many times as the hero's knowledge is when he learns it; the guild of a town of his fills it up again, and what he has cast is gone from it.
- In a battle, one spell a round for each hero (`battle.cpp`, `arena.cpp`): a click on the tent, then "Cast Spell", or `C`; the book, a click on whom it is for with the spell's own pointer, the right button or
  Esc: not now. The original's pictures: the bolt, the storm over the whole field, the meteors, and Armageddon, for which green and blue go out of the palette and come back. A unit gone berserk
  goes for whoever is nearest, a blind or paralyzed one waits. The computer's heroes cast too. A spell can kill both sides: then the hero and whom he fought are both gone.
- On the map (`magic.cpp`, class `Sorcery`): the button with the flag opens the options, `C` the book, `M` the world. The six views of the world, 6 points a cell, with the original's small pictures; Town Gate, Dimension Door
  (it asks for a cell, the map lives on meanwhile), Identify Hero. Those two that jump, and what a tired hero may not, as in OpenHeroes1.
- Simplified so far: Summon Boat always fails (until stage 10); Identify Hero is remembered for the day, but there is no window yet that shows more for it; the puzzle and digging are dark in the options.
- Checks: `h1map MAP -magic [TURNS] [SEED] [SHOTS]`, the options, the book, the views and the door at random, with the mouse and the keys: 100 turns on each of the 30 maps and 1500 on 8 of them; `-rules 20000`, where every spell
  of a battle is cast and 19 battles leave nobody; `-arena`; the checks of the earlier stages again: 0 wrong. Also with the address and undefined sanitizers, on every fourth map.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26 (the hero's spells, armies and movement were written into the memory by the probe): the options, the book on the map (50 ms), the view of the world (90 ms), View All,
  Dimension Door, Town Gate; in two battles the book, Lightning Bolt, Storm, Armageddon with its colours. A step of a battle takes 0.1 to 0.2 ms, the worst 71. NOT hw-tested: the other spells, a computer's hero who casts, the
  other boards.
- SRAM of HoMM1's image: 88.0 % on OL and M2, 91.5 on M1 and DV, 93.7 on Z0.

### Stage 9: sieges

- A hostile hero in the gate of his town takes its garrison into his army, the most valuable first, as many as find room, and leads it (`World::man()`); who beats him has the town as well. A town with a castle
  has walls and a tower, and its tavern gives the defenders a point of morale; a tent has none of it. 500 experience more for a town.
- The wall is the fifth column of the field, one piece a row, two hits each. Before the attacker's first turn in a round the catapult throws once (`Battle::hurl()`), twice with the Ballista; who walks and finds no way
  goes to the wall and waits there, who flies goes over it. Over a standing wall a shot meets 4 points of defence more.
- The tower shoots once a round (`shootDown()`): its strength is 5, 4 more for each dwelling and 1 for each other building; its attack rises with the hero and the floors of the guild. Shooters first, then flyers.
- `arena.cpp`: the walls of the four sides, the paved yard, the rubble, the catapult, the stone and its cloud, the tower's bolt. The wall is drawn anew only when it has changed.
- There is no moat: it came with Heroes II.
- Simplified so far: nobody retreats or surrenders on the computer's side; no sounds yet.
- Checks: `-rules 20000`, where a third of the battles are sieges now: 7423, with 33642 stones, 15354 holes and 31803 bolts, 13758 battles won by the attackers and 6211 by the defenders, at most 27 rounds; every second seed of `-arena` is a siege;
  `-army` on the 30 maps fought 38 garrisons, 4 behind walls, 6 with a hero; the checks of the earlier stages again: 0 wrong. Also with the address and undefined sanitizers.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-26 (the hero's place and army were written into the memory by the probe): a barbarian's castle with a hero in it opened in 235 to 280 ms and drawn in 13,
  5.7 MB of PSRAM free; the catapult, a broken wall, the tower's shot, the victory, the castle taken. A step takes 0.1 ms on the average, the worst 73. NOT hw-tested: the other three sides' walls, the Ballista,
  a defence of one's own town, the other boards.
- SRAM of HoMM1's image: 88.0 % on OL, 88.1 on M2, 91.5 on M1 and DV, 93.7 on Z0.

### Stage 10: ships

- The dock of a town sells ships, 1000 gold and 10 wood each; that is no building, so it does not take the day's. The new one lies left below the gate; there is room for 32 on a map. A hero steps aboard and ashore for
  nothing, and either ends his day. At sea he has 60 points a day, 20 more for each lighthouse of his player's, a sorceress twice that, and what his artifacts add; each step costs the same.
- A ship keeps who has left it: Summon Boat brings his own, or else another one left by a hero of his player's, to the first free water beside him. At sea Town Gate fails and Dimension Door leads only to water.
- A whirlpool leads to another one and two times in three takes half of the weakest creatures, without a word. A hero at sea cannot attack one ashore, but can be attacked from there; who loses at sea goes down
  with his ship. Battles at sea are fought on the deck. These rules are as in OpenHeroes1.
- A mistake of stage 5 is gone with it: the table of a map's mines was read two records too late, so the first of them, Dragon City and the lighthouse, never belonged to anybody: beaten dragons brought no gold.
- Simplified so far: the original's own pointers over the map (the boat, the anchor) are not there yet; the computer's players do not sail, for they do not play at all.
- Checks: `-army` launches, boards, lands, calls ships and jumps at sea, and looks after each step that who sails is on the water and his ship is his alone; `-town` buys them (30).
  112 days on each of the 30 maps, `-army - 112 40`: 279 ships launched, 23 on one map at most, 1205 times aboard and 1158 ashore, 2054 whirlpools, 73 ships called and 554 jumps.
  The 250 checks of the earlier stages again, `-army` also with the address and undefined sanitizers: 0 wrong.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27: a ship bought in the dock (the dock was written into the memory by the probe), going aboard, sailing, going ashore; a battle on the deck with a hero put
  beside by the probe, loaded in 246 ms with 5.7 MB of PSRAM free, lost, and the ship gone with the hero. NOT hw-tested: whirlpools, lighthouses, Dragon City, Summon Boat, Dimension Door at sea, the other boards.
- SRAM of HoMM1's image: 88.1 % on OL, 88.3 on M2, 91.6 on M1, 91.7 on DV, 93.9 on Z0.

### Stage 11: the computer's players

- The other colours play (`src/heroes1/core/rival.cpp`): they build, hire creatures and heroes, buy ships, weigh what each place within reach is worth, take mines, treasures and towns, avoid what is too strong, and attack.
  The method and its numbers are those of OpenHeroes1 (MIT, named in the file); a battle between two computers is reckoned without the screen, one against the human is played on it.
- The search is cut into slices of 8 ms, so the picture and the mouse go on. The window below shows whose turn it is and an hourglass whose sand runs; heroes one can see are followed by the map.
- A human whom a computer attacks plays the right side of the field, with a hero or with a garrison alone. Heroes of the computer may retreat and then wait in their player's tavern.
- Who holds no town has seven days, then his heroes leave; who has neither town nor hero is out. The last one left wins; then, or when the human is out, the map begins anew until there is a menu to go to.
- Simplified so far: only the level "Average"; the computer casts no spells on the map, its heroes do not exchange troops and do not dig; an obelisk is worth the same at all times.
- Checks: `-rivals [DAYS] [SEED] [HUMAN]` plays a map with all colours and looks after each day at the purses, armies, owners and heroes. 112 days on each of the 30 maps, three seeds, with and without an idle human:
  180 games, 0 wrong, a turn 1 to 20 ms on the PC; 30 more with the address and undefined sanitizers: nothing. The 254 checks of the earlier stages again, `-arena` now also with the human on the right: 0 wrong.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27: 36 days against one computer, its turn 150 to 810 ms, crest, sand and walking heroes; then its siege of the human's castle (loaded in 374 ms, 5.0 MB of PSRAM free),
  played with AUTO and lost, "You have been defeated!", and the new game. NOT hw-tested: several computers, the seven days, a victory, the other boards.
- SRAM of HoMM1's image: 88.3 % on OL, 88.5 on M2, 91.8 on M1, 91.9 on DV, 94.1 on Z0.

### Stage 12: the menu, the new game, saved games

- `Desk` (`src/heroes1/core/menu.cpp`) is all that is not the map: the main menu, the new game, the list of maps, the lists of saved games, the options, the scenario's information, the victory, the high scores, the credits.
  The windows are the original's own pictures; where their parts belong comes from OpenHeroes1 (MIT, named in the file).
- A new game has its difficulty, an opponent's level (none, dumb, average, smart, genius) for each other colour, the own colour, King of the Hill and the rating. The purses, the income, the growth of the creatures and what the computer dares
  depend on them. Two to four persons play by turns at one board: the screen is black until the next one says that he is there.
- A saved game (`save.cpp`, about 72 KB) is the game's memory as it is, with a version, the map's name and a sum; one of another version or a spoiled one is refused. It lies in `/pico-heroes/heroes1/NAME.h1s`, beside the options (`options.bin`)
  and the high scores (`scores.bin`), is written into a new file and only then takes the old one's place. The game saves itself each day as `AUTOSAVE` unless told not to. This format is our own; the PC's: "Saved games shared with the PC".
- Simplified so far: "Campaign Game" says that there are none yet; music and effects can be set, but there is no sound; several persons who win get no high score.
- Checks: `-save 40` plays 40 days, saves, loads into a fresh game, compares, and plays both on for as long: 30 maps, two seeds, 0 wrong, 15 of them also with the sanitizers; spoiled files are refused. `-menu 1500` presses and clicks at random
  through all windows: five seeds, two more with the sanitizers, 0 wrong. `-rivals` now draws levels, colours and the number of persons: 210 games, and the 254 checks of the earlier stages: 0 wrong.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27: the menu in 230 ms with 7.2 MB of PSRAM free, a new game, a game saved in 115 to 320 ms and loaded, two persons by turns with two computers, both kinds of victory
  (the others' fall was written into the memory by the probe), the name, the high scores and the options kept over a restart. NOT hw-tested: three and four persons, King of the Hill, a full card, the other boards.
- SRAM of HoMM1's image: 88.8 % on OL, 89.0 on M2, 92.3 on M1, 92.4 on DV, 94.5 on Z0.

### Stage 13: sound

- `src/heroes1/core/sound.cpp` mixes the archive's 169 sounds and, if it is there, the music of the CD's folder `SOUND` (`/heroes1/sound/heroes00.82m` and so on). Both are bare signed bytes, one channel, 22050 Hz.
  The second core mixes, over the loudspeaker code of Heroes III (`speakerStart()` takes the mixer now), to I2S, PWM or HDMI as chosen on the start page. The volumes are those of the game's options.
- Heard are: steps by the ground, what is taken up, who vanishes, building, the fanfare before a battle, each creature's walking, blow, shot and pain, the spells, luck and courage, the catapult and the tower;
  near the hero the map's own loops, four at most, softer with each cell. Which is whose comes from OpenHeroes1 (MIT). What another player does is heard only where it is seen.
- The music: each ground, the four towns, the tavern, four battles, victory and defeat, the others' turns, the menu; a place's own piece comes once and then the ground's again. Our copy of the game has no music,
  so it was tried only with files made by the test.
- Checks: `FOLDER -sound` sends each sound through the mixer, 800 at once, and songs that go round, fade, come between and are missing; every other check now says when a sound is asked for that does not exist (it found one mistake): 0 wrong.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27 by the counters, over I2S: steps, loops and a battle, 60 sounds asked for, the second core busy with them for 0.6 % of its time, the ring never empty after the start.
  1.0 MB of PSRAM goes to it: 4.6 MB are free in a battle. NOT hw-tested: how it sounds, HDMI, PWM, the music, the other boards.
- SRAM of HoMM1's image: 88.9 % on OL, 89.1 on M2, 92.4 on M1, 92.5 on DV, 94.7 on Z0.

### Stage 14: the ultimate artifact, the kingdom's summary

- `src/heroes1/core/treasure.cpp`: before the first day one of the four ultimate artifacts is buried on free ground that can be walked to, away from the towns and, with one person playing, from his first hero. Digging takes a whole day and leaves
  a hole. The rules, the numbers and the words come from OpenHeroes1 (MIT).
- Each obelisk uncovers its share of 48 wooden pieces of a map with a red cross; the new ones go point by point when its message is closed. The map shows only the ground, the mountains and the woods, as the original's does.
- The computer believes in a place once it knows 11 pieces, the more surely the more it knows, else it digs a few cells off; after each hole all of them guess anew. An obelisk is worth to it what it brings nearer, most at two thirds of the pieces.
- The summary of the kingdom (its button, or `K`): heroes, castles, towns, mines, treasury, the gold of a day. Other keys: `P` the puzzle, `D` dig.
- A saved game has a new version: those of stage 12 are refused.
- Checks: `-magic` now also walks to obelisks, digs here and there and opens the new windows; `-rivals` counts the holes: 168 in 210 games, 61 of them the right one. All 545 checks, with the sanitizers' part: 0 wrong.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27: the summary in 155 ms, an obelisk and its pieces going, digging a day too early and then a hole with nothing in it. NOT hw-tested: finding the artifact, the other boards.
- SRAM of HoMM1's image: 88.96% on OL, 89.14% on M2, 92.43% on M1, 92.53% on DV, 94.69% on Z0.

### Stage 15: campaigns

- `src/heroes1/core/campaign.cpp`: the campaigns of the four lords. Each has nine missions less one, for nobody storms his own castle. Who plays, how well, the goals and the words come from OpenHeroes1 (MIT, named in the file).
- The goals: the town of Gateway; the others' fall (missions 2 and 4); the Eye of Goros, dug up in the ultimate artifact's place; the lords' home castles, against one opponent each; at last the Dragon Citadel, against the others together.
- The days run on through the whole campaign and make its rating; it has high scores of its own. After a victory the next mission is saved as `SCENWNnn` before it begins; who loses is asked whether to play the mission again.
  The disk's window tells the mission and can begin it anew.
- The maps are `CAMP1.CMP` to `CAMP9.CMP` in `/heroes1/maps/`; without them the game says so and stays in the menu.
- A saved game has a new version once more: those of stage 14 are refused.
- Checks: `-menu` opens each lord's every mission; on a `.CMP` map `-rivals` and `-save` play the campaign's rules with an odd seed. 63 such runs were added; all 608 checks, with the sanitizers' part: 0 wrong.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27: the choice of the lord, the briefing, the word about missing maps. NOT hw-tested: a mission itself (the maps were not on the card), its end and the next one, the other boards.
- SRAM of HoMM1's image: 88.97% on OL, 89.15% on M2, 92.44% on M1, 92.54% on DV, 94.70% on Z0.

### Stage 16: surrender, the seer, the pointers, the months of a creature

- Surrender: the general's third button, with the original's window. The price is half of what the living creatures cost and goes to the other player. The hero waits in the tavern, with his whole army till the week is over. A hero cannot retreat from his own town, but he can surrender there.
  The computer never surrenders.
- With two persons at one board the general is now that of whose turn it is, not always the attacker's.
- The seer (the "Shrine" of an oracle) shows how all players stand, in the thieves' guild's table with all its rows.
- Over the map the pointer tells what a click would do, as the original's: helmet, castle, horse, sword, ship, anchor, two heroes, a visit, with the number of days it takes. All ways are looked for once per step of the hero.
- In the month of a creature some of them come to live on empty land, one cell in 128.
- A saved game has a new version once more. The rules and the words come from OpenHeroes1 (MIT).
- Checks: `-arena` gives up too, `-rivals` surrenders to the computer and counts the ransom and the army, and counts who comes in a month; `-magic` opens the seer's window; `-army` compares the pointer with the way. All 608 checks, with the sanitizers' part: 0 wrong.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27: the pointers of ground, a chest and the own hero, 2 ms at most to find which. NOT hw-tested: surrender, the seer, the months, the other boards.
- SRAM of HoMM1's image: 88.98% on OL, 89.16% on M2, 92.45% on M1, 92.55% on DV, 94.71% on Z0.

### Stage 17: compared with the original, picture by picture

- Five minutes of a recorded game of the original (campaign, second mission, `CAMP2.CMP`: a turn with sailing, View All, a turn of the others, the storm of a castle, a town with its guild), and single
  frames of the rest of that hour, were laid over our own pictures of the same scenes: the same map, towns, armies and spells, set up by a program that is not in the repository, nor are the frames.
- The same already: the ground, the way's arrows, the fog's edge, the small map, the lists, the view of the world, the street of a town, the guild, the field, who stands where, the sentences below, what the catapult aims at, the lightning's damage.
- Were different and are now as there:
  - the shade under windows and creatures: five steps down the row of its colour in the palette, no further than the row's end. Ours was half as bright, with blue specks on stone;
  - the towers of a castle's wall were not mirrored; the tent stands three points higher and behind who is in its row;
  - the window of a creature in battle opens beside it, without a button while the right mouse button is held, and shows the shots left and the skill with the hero's in brackets; the general's window;
  - the book: its places for spells, its shade; over the map it is in the middle of the map's window, not of the screen;
  - the sign of a spell sits behind the number of a creature, not beside it;
  - while the others play the game's name lies on the small map. NEXT HERO and MOVE are dim then, and whenever there is nobody or nowhere to go;
  - the hero's army beside the map begins with its last slot; the numbers, the name, the date and the hourglass are in their places;
  - a town: the stuffs' places, EXIT below is dim inside a house, OKAY of a plan is dim (and not missing) when it cannot be built, the cost stands under the text and not at the window's foot;
  - a message's text two points higher, its shade, the size of the one with a crest.
- The pointers, looked for in every second of the whole hour (about 1300 seconds of the map, three battles):
  - the same already: the horse over ground (with 2, 3, 4+ for the days), the rearing horse over gates, mines and buildings, the sword over enemies, their ships and towns and over guarded cells, the anchor at a shore, the ship, the helmet over the
    chosen hero, the arrow where nobody can go; in a battle the cross, the runner, the arrow, the "?", the helmet over a tent and the swords;
  - not the same, and now as there: over the walls of one's own town (the shut row above the gate) the pointer is the castle, whoever is chosen. A click there chooses the town and not a hero: the red frame goes to it in the list, the status
    shows the funds, MOVE is dim, the ground has the plain arrow. A second click enters it, and it stays chosen when one comes out. The same from the list of towns, where ours had kept the hero chosen;
  - not seen in the recording: the pointer over another hero of one's own (the meeting) and the red ship.
- Not compared: the menu, the hero's screen, the meeting of two heroes, the tavern's and the recruits' windows, the sounds, how fast things move.
- Checks: all of `h1map`'s over the 30 maps: 0 wrong.
- On DV at 504 MHz, the flash and the PSRAM at 126, hw-confirmed 2026-12-27: the map, the panel with the dim buttons, the logo in the others' turn, a message, a town, its castle page and a plan; the pointers over walls, gate, ground, hero, chest and water, and the two clicks on a castle. NOT hw-tested: the windows of a battle, the book, the other boards.
- SRAM of HoMM1's image: 89.04% on OL, 89.22% on M2, 92.51% on M1, 92.61% on DV, 94.77% on Z0.
