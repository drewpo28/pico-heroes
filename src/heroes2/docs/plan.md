# HoMM2 on RP2350: plan and measurements

Every number here is from the PC bench (`host/`) unless marked otherwise.
Only the speed test has run on hardware (stage 1).

## Memory

The board has 520 KB of SRAM and 8 MB of PSRAM. The 640x480 picture takes 300 KB of SRAM.
Everything the game allocates has to fit in PSRAM.

The unmodified game does not fit: it stops at the first battle even with all 8 MB.
With the changes below, on the bench (2026-12-22; a run = loading, days of play, six
towns, six battles):

| Heap | GateHell, 144x144 | DRAGONW, GhostPlt, SlayerLeg, 8 days |
|---|---|---|
| 7.5 MB | 6 of 6 | 3 of 3 |
| 7.25 MB | 4 of 4 | |
| 7.0 MB | 4 of 7 | 3 of 3 |
| 6.75 MB | 0 of 1 | |

So the target is a 7.5 MB heap, which leaves 0.5 MB for everything the bench does not count:
the sprite cache's own tables (about 200 KB for 9,400 sprites), sound, file buffers, saving.

### What makes it fit

- **Sprites are evicted.** Decoded, they are about 55 MB; 1 to 2.5 MB are resident. An evicted
  sprite goes to the card once and is read back from there.
- **One block, two ends.** The ordinary heap grows from the bottom, sprite pixels sit at
  the top, the boundary moves. Sprites can be moved, so the top never fragments.
- **Small objects** (up to 128 bytes) come from 4 KB pages of one size.
- **Engine changes:** region nodes freed after the map is loaded (877 KB); no snapshot of the
  whole screen under a full-screen window that is right over the map: the map redraws itself.
- **Saves go to the card piece by piece** (`src/port/h2zip.h`), the file format is upstream's.
  The world, about 1.5 MB before zlib, is never in memory whole; zlib takes about 100 KB. A save
  is written to `NAME.sav.tmp`, read back and checked, and only then replaces the old one. A load
  checks the whole file before it touches the world. Autosave is on. Files: `/heroes2/files/save`.
  Checked on the PC against upstream's own code, both ways and with damaged files.
  hw-confirmed 2026-12-22 (DV, map "Alteris"): 105 KB, 0.75 s to write and 0.2 s to check; saved,
  replaced, loaded after a reset and from inside a game, autosave at the end of a turn.
  NOT hw-tested: deleting a save, a full card, power lost while saving, campaign saves.
- **The date** (`src/port/clock.cpp`) goes on from the newest save or the day of the build: the
  board has no clock. hw-confirmed 2026-12-22 (DV) for the dates of new saves; NOT hw-tested: going on from a newer save.
- **A full-screen window over another window keeps a copy of the screen** (300 KB); only one right
  over the map does without. Before, the hero's screen opened from the level up dialog left a
  black screen (seen on DV, 2026-12-22). hw-confirmed 2026-12-22 (DV) with the hero's screen over
  the kingdom overview; the level up dialog itself is drawn right (hw-confirmed 2026-12-22, DV).

Not done yet, if more room is needed: full-screen backgrounds as one layer instead of two
(307 KB each), one path-finding cache for the computer players instead of two (405 KB),
one AGG index (78 KB).

### Traffic to the card at 7.5 MB

- Map: 85-88% of the frames load nothing. The first frame loads about 6.6 MB.
- Battle: about 7 KB a frame.
- Town: about 24 KB a frame, 1.3-1.5 MB on opening.

## Code size

Compiled for Cortex-M33 (`./build.sh DV engine`): about 2.7 MB of code and constants, so 4 MB
of flash is tight and 16 MB is comfortable. The colour conversion table (256 KB) goes to
PSRAM; it could be a constant in flash.

## Risks

1. **Speed.** Unknown: drawing from PSRAM, reading sprites back, the computer's turn on a
   144x144 map. The speed test answers the first two and hints at the third.
2. **PSRAM and the picture.** No DMA to or from PSRAM while the picture runs.
3. **Saving and loading** near the memory limit.
4. **Music.** The MIDI music needs a synthesiser and instruments; the original CD tracks
   can be streamed from the card.

## Stages

- [x] 0. Memory bench on the PC.
- [x] 1. Speed test on hardware. Builds for DV, M1, M2, Z0 and OL; run on DV.
  Go on if a map frame takes under about 50 ms and an 8 KB random read under about 5 ms.
  DV (Pico Plus 2, 504 MHz, PSRAM /4), hw-confirmed 2026-12-22: map frame 31.6 ms (ground
  5.2, objects 26.5), battle frame 15.8 ms, 640x480 background 5.6 ms, map search 144x144
  115 ms; PSRAM read 54.8, write 16.3, copy 8.0 MB/s, random read 273 ns; SRAM copy
  695 MB/s; picture 59.9 Hz (PIO). Card (SPI, 42 MHz, heroes2.agg read): 3.6-4.0 MB/s,
  3.83 MB/s to PSRAM; random 2 KB 1.35 ms, 8 KB 2.90 ms, 32 KB 9.44 ms; no errors.
  So the map's first frame (6.6 MB) takes about 1.7 s, opening a town (1.5 MB) about 0.4 s.
- [ ] 2. The game starts: the port's replacement for SDL (screen, keys, mouse, time, files),
  the bench's heap moved to `src/port` with evicted sprites on the card, the main menu.
  Linked (`heroes2`, 2.7 MB of flash) and run on DV, hw-confirmed 2026-12-22: the engine
  reads the AGG and `files/data/resurrection.h2d` from `/heroes2` on the card, writes its
  `fheroes2.cfg`, plays `anim/H2XINTRO.SMK` and shows the main menu over HDMI (PIO), the
  software cursor driven by a USB mouse (keyboard and pad mapped, not tried yet). The frame:
  the engine's image (PSRAM) copied by the CPU, changed rectangle only, into a 300 KB SRAM
  frame that core 1 scans out. Sound is a stub, nothing is evicted yet. On the card:
  `/heroes2/{data,anim,maps}` and `/heroes2/files/data/resurrection.h2d`. Needs `-uart` on
  DV: the native USB port is the input host.
- [ ] 3. A map can be played: mouse, streamed saving and loading.
- [ ] 4. Sound effects, music.
  `src/port/sound.cpp`: the engine's Audio, Mixer and Music without SDL, 22050 Hz stereo to
  the DAC, mixed by core 1 in its idle time, so it goes on while the engine loads. The music
  is the game's own MIDI (XMI) through a small FM synthesiser, `src/port/synth.h`: no sound
  bank; OGG and MP3 tracks are not played. The engine's cache of sounds is kept under 512 KB.
  On DV, 2026-12-22 (hw-confirmed from the log): I2S runs, the menu's music takes 2-4% of
  core 1, the ring never ran dry after the start, also over a 1.8 s load. How it sounds, the
  effects, the 3D position: NOT hw-tested.
  - Sound over HDMI (murr-sdk's `FRANK_AUDIO_HDMI`), chosen in the game's Audio settings
    ("Output"), kept in fheroes2.cfg ("hdmi audio"): 22050 Hz made 44100. On DV, 2026-12-22
    (hw-confirmed from the counters): 44100 frames a second taken, none missed in 5 s in the menu,
    in the settings, on the map and in a battle (61-88 FPS); the line interrupt 17 us at most of 31.7, 34% of core 1; to and
    fro three times; kept over a reset. The picture goes for 0.3 s when HDMI comes on (the
    monitor takes the link anew). DEL held at power-on: back to the DAC, and saved.
    murr-sdk's PIO HDMI sends one frame of four and what lies between (`make_audio_packet`), so
    above some 5 kHz the sound is duller than from the DAC. Heard by the user from the
    monitor. NOT hw-tested: DEL, boards but DV.
- [ ] 5. Speed: hot drawing code in SRAM, core 1's spare time.
  - Measured in the game on DV, 2026-12-22 (hw-confirmed, `perf:` lines): menu and small
    redraws are light (CPU 10-40%); a run of full redraws of the map goes at about 12.5 FPS
    with the CPU at 100%, the frame copy only 7% of it: the engine's drawing is the cost.
  - The heap packed itself at every sprite allocation once 1 MB was free below the boundary,
    where sprites do not go (2660 compactions, 371 MB moved, the game silent for minutes;
    hw-confirmed 2026-12-22, DV). Now: eviction 128 KB at a time, a sliding compaction only
    when it makes the room, the sprite table in chunks. Stress-tested on the PC; in the game
    NOT hw-tested.
    The game played on with it for several turns, no stall (hw-confirmed 2026-12-22, DV):
    a turn's long jobs take 2.5-3.3 s, one of 10.1 s is a map's load (half of it writing
    3622 sprites to the swap file).
  - image.cpp, screen.cpp and libsmacker at -O2 instead of -Os: seconds of scrolling at 95-100%
    CPU went from 11.5-12.8 to 13.0-17.7 FPS (not the same scenes; DV, 2026-12-22).
  - Profile of map redraws (PC sampled through the probe, 6400 samples, DV, 2026-12-22):
    Blit 36%, memcpy 35% (tiles and the frame copy, waiting for PSRAM), the rest under 3%
    each. Blit onto a single-layer image now goes four pixels at a time from SRAM
    (h2blitRow, compared with the old loop on the PC); with it
    scrolling runs mostly at 15-23 FPS (hw-confirmed 2026-12-22, DV; not the same scenes).
  - Flash at 126 MHz (RXDELAY 5) instead of 66: 2.8 MB read in 57 ms instead of 102, checksum
    right at read delays 3-7, wrong at 1-2 (hw-confirmed 2026-12-22, DV).
  - PSRAM at 126 MHz (hw-confirmed 2026-12-22, DV): read 55 MB/s; write through the XIP cache
    16, past it (the uncached alias, the lines invalidated first) 46; memcpy inside PSRAM 8.
  - `src/port/compose.cpp`: the map's blits are written down and each 32x32 cell is made in
    SRAM and goes out once: 73 -> 62 ms for a still view full of monsters (map "Alteris").
    A cell made of the same blits as in the last picture is left as it is, or copied from the
    picture in SRAM when the map has scrolled: 45 ms. Lists from a scratch buffer instead of a
    deque per tile: 41 ms; scrolling at 24-28 FPS (hw-confirmed 2026-12-22, DV).
  - When only the map's position is new (`h2composeScrolled`), the engine goes over the tiles
    near the strip that came in, and the rest is copied: 5-15 ms a picture, 50 FPS with the CPU
    at 67-79%, which is the engine's own limit (a step each 20 ms). 300 pictures, 218 of them
    made so, compared with a full drawing: no pixel differs (hw-confirmed 2026-12-22, DV).
  - Scrolling with the pointer at the screen's edge never worked: the port's render engine
    did not say that the mouse is in the window (fixed, hw-confirmed 2026-12-22, DV).
  - Battle: 10-14 FPS at 100% CPU, 65% of it memcpy: the background, 640x443, goes PSRAM to PSRAM
    twice a frame (profile, hw-confirmed 2026-12-22, DV). `h2copy()` takes it through SRAM
    and past the cache: 24-27 FPS, at times 38 (hw-confirmed 2026-12-22, DV; not the same
    battles).
  - The battlefield is now made in cells of its own, as the map is (`h2compose.h`, "the
    battlefield"): of 280 cells some 265 stay from the frame before, only the rest are drawn and
    go on to the picture. Auto combat at speed 9: 80-86 FPS with the CPU at 60-71%, 2.4-3.3 ms a
    frame (39-62 FPS in the seconds when sprites are still being read). The player's turn with
    the mouse at rest: 21-24 FPS, the pace of the animations, CPU at 47-53%, 11 ms a frame,
    12-13 ms with the turn order bar and the damage popup. Compared with a full drawing over a
    whole battle with turn order, damage info and hit points on (1000 frames, 253257 cells
    kept): no pixel differs; before it 300 frames with a spell (Bless) and the shadow cursor,
    the same (hw-confirmed 2026-12-22, DV). Castle sieges, area
    spells, battles on water and of two heroes: looked right to the user in play, no comparison
    made (hw-confirmed 2026-12-22, DV). NOT hw-tested: the maelstrom's moving ground.
  - `src/port/store.cpp`: sprites up to 8 KB are written once to the flash, 3.5 MB to 16 MB less
    64 KB, found again by their contents and drawn from there. Loading "Alteris": 12.9 s
    with the swap file only; 5.8 s from the store (hw-confirmed 2026-12-22, DV); the first
    time about 36 s, 84 blocks of an older firmware erased and 3277 sprites written. What
    is there is never removed; full, the rest goes to the swap file. Power cuts while
    writing were tried on the PC only.
    Another firmware may write into it: pico-heroes3's HoMM2 has its store at 0x400000, and
    after it 248 sprites here were its bytes, drawn as black holes and stripes
    (hw-confirmed 2026-12-23, DV). Now a sprite found is compared whole, and the start looks
    at one in every 64 KB and begins the store anew if it is wrong: 91 blocks erased, 3490
    sprites written, the same map right again (hw-confirmed 2026-12-23, DV). At that start the
    USB mouse and keyboard did not work, at the next they did; likely the index's erase, with
    interrupts off, while they were being found. The input now starts after it: NOT hw-tested.
    Stalls of seconds with the sound broken, told by the user, were the store's erases: from the log of a game (DV, 2026-12-25)
    0.32 s for a block of 64 KB, 1 ms for a sprite written; 32 blocks and 1401 sprites at the start of a battle, 11.5 s, and the sound
    ran dry as often as blocks were erased (14 for 13, 32 for 32, 7 for 7). In the next game, the store full and nothing erased, it never
    did after the start (hw-confirmed 2026-12-25, DV). So all that is not blank is erased at the start now, once, half a minute at most,
    with a notice; in the game sprites are only written. NOT hw-tested.
    Small sprites for the swap file took 2 ms each (514 in one go); those next to each other in the file are written together now,
    32 KB at a time: works, but wins little, 411 in 0.45 s against 514 in 0.62 s; it is the bytes that count (hw-confirmed 2026-12-25, DV). What is left of a battle's start is the decoding, and packing the sprites, 0.25 s.
    A socket board (M1, and nearly any other) takes modules with 4 MB of flash and with 16. The store and the kept clocks went by the
    build's size, M1's 4 MB, and were off there on a module with 16; now by the chip's own (`h2flashSize`, which also looks whether
    the flash repeats itself behind its end). With 4 MB there is no room for them: the firmware takes it all. NOT hw-tested.
  - The FPS figure counts pictures shown: 4 on a still map (its animation's step is 250 ms),
    200 with the mouse moving (only the cursor's square is drawn). It tells the speed only with
    the CPU near 100%.
  - The board's own settings (`src/port/board.cpp`): a BOARD sign in the main menu and an item in
    Game Settings open one window: the figures, the card icon, brightness (a gamma on the
    palette), mouse speed, date and time, information, restart, USB update (BOOTSEL). Kept in
    fheroes2.cfg; the date goes on from the newer of the newest save and that file. The sign is
    made at run time of the CREDITS and LOAD signs; at 640x480 only.
  - "Quit" in a game or the editor goes to the main menu (it ended the program, and the picture
    stood still); in the main menu it restarts the board.
    Both hw-confirmed 2026-12-22 (DV), kept over a restart, a game loaded again after quitting
    one. NOT hw-tested: USB update, the mouse's speed by hand, quitting the editor.
  - Frequency, in the same window (`src/port/speed.cpp`): the processor at 252, 378 or 504 MHz,
    the flash and the PSRAM at that divided, up to 126. The board starts at the firmware's own
    clocks and sets the chosen ones before core 1, the picture and the card; the flash is read and
    the PSRAM tested at them. New ones are on trial: not confirmed in the main menu in 20 s, or
    the board reset, and the ones before are back. The choice is in the flash sector at 0xFF0000,
    after the sprite store (0xFFD000 on is a Bluetooth stack's, not ours).
    hw-confirmed 2026-12-22 (DV): the eleven combinations with one divider for both start, 252 and
    504 / 63 and 378 through the window, "No answer" and a reset in the trial go back. HDMI sound with
    nothing missing at all three. At 252 a battle runs at 56-78 FPS, but core 1 is 94% busy and a
    line may take 35 us of its 31.7: the picture held, there is no room for more on it. 378: 45%
    and 23 us in the menu. NOT hw-tested: clocks that fail the read test (all offered ones
    pass), different dividers for the two, other boards.
    The firmware's own clocks are 252 / 63 / 63 at 1.30 V since 2026-12-22 (they were 504 / 126 /
    126, as most figures above were measured). There, hw-confirmed 2026-12-22 (DV): a still map
    47% of the CPU (86 ms a picture), a map moving under a hero 11 FPS at 100%, auto combat 42-65
    FPS, sound and picture kept; 504 / 126 / 126 chosen in the window comes up from it.
    A reset by the debugger at 378 / 63 once hung in the boot's first steps (murr-sdk's
    warm-reset gotcha); 3 restarts from the menu there were clean.
  - A memory card at the top right while the card works or the game is busy without a new
    picture (blue; red when it writes), in place of the LOADING box; the figures' bar
    is off until F12 or the Board window. Both are put into a copy of the line on its way out (`row()` in display.cpp), not into
    the frame, so they do not flicker; the line interrupt takes 14 us at most of 31.7
    (hw-confirmed 2026-12-22, DV; the icon by the user's eye). They are not in
    `remote.sh`'s screenshots.
  - The bar (`src/port/bar.cpp`): 16 lines, the game's window background and small font, taken from
    its sprites in the main menu, so there is none before it. The letters go to the line interrupt
    as steps from point to point, not as a bitmap: with HDMI sound a line takes 19 us at most at
    504 MHz (27 with a bitmap, 17 without the bar), 40 at 252, where 44100 frames of sound and 60
    pictures a second are kept in a battle all the same. hw-confirmed 2026-12-22 (DV) by the
    counters, the memory read back and the user's eye; NOT hw-tested: the evil interface's.
  - The palette waits for the frame it is for (`h2palette()`, `h2frame()` in display.cpp): it is
    the whole screen's at once, and a video's last picture stood in the game's colours for the 1.7 s
    the main menu was loaded. Between two quite different palettes the screen is black while the
    frame is copied. hw-confirmed 2026-12-22 (DV), palette and frame read back through the change,
    and by the user's eye.
  - Each map was twice in the list: SDL_GetPrefPath() gave "/heroes2/" and FHEROES2_DATA "/heroes2",
    two folders to the engine. Both are "/heroes2" now; hw-confirmed 2026-12-22 (DV), by the user too.
  - A key held repeats (`repeatKey()` in input.cpp), which on a PC the system does: after 0.4 s, 30
    times a second, only the arrows, Home to Page Down, the keypad and Backspace: a repeated Enter
    would answer the next window too. hw-confirmed 2026-12-22 (DV) on the map with keys sent by
    remote.sh, and by the user on a USB keyboard.
  - The `speed` target does not link since the engine's images may lie in the arena (h2arenaTaken,
    h2arenaSurface are the port's): to be mended when it is wanted again.
  - `tools/remote.sh` drives the mouse and takes screenshots through the debug probe.
  - The 640x480 mode's 27 KB of tables are the port's own buffer: from the SRAM heap they
    failed once 1 KB less was left (no picture; fixed, hw-confirmed 2026-12-22, DV).
