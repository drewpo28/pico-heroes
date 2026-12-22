# Plan

State on 2026-12-23: the formats, the four screens and the swap work on DV (hw-confirmed 2026-12-23,
seen as dumps of the picture's memory, not judged on a monitor). The builds for M1 M2 Z0 OL and the
252 MHz one are NOT hw-tested.

## Memory

SRAM, DV build: 475 of 480 KB, the screen being 300, the half-and-half colour table 64, the PIO
video's tables 27, a band of the picture 16. The table is for the scaled picture only: with
the window it is free.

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

Myth and Legend, 16 px a frame; the card: 3.92 MB/s, a sprite of 2.5 KB in 1.04 ms.

| | Window: mean, worst | Scaled 0.8: mean, worst | of it the card (scaled) |
|---|---|---|---|
| Adventure, cache 4 MB | 30.8, 59 ms | 49.5, 76 ms | 3.0 ms |
| Adventure, cache 2 MB | 30.8, 51 ms | 49.6, 74 ms | 3.0 ms |
| Adventure, cache 1 MB | 31.9, 59 ms | 51.5, 78 ms | 4.9 ms |
| Town | 8.0, 8 ms | 20.2, 20 ms | 0 |
| Battle | 11.8, 26 ms | 23.3, 23 ms | 0 |
| Hero | 13.8, 14 ms | 27.9, 28 ms | 0 |

The swap costs little; 1-2 MB of cache are enough. The time goes into drawing: the adventure map
is at 20 frames a second when scaled. Everything is redrawn in each frame now; a map that stands
still and a scroll that keeps what is on the screen are the first things to gain from.

Loading: adventure map 9.3 s (swap written 2.7, card read 1.4, inflate 1.2, packing 1.0, the rest,
3 s, is not broken down), town 1.8, battle 3.4, hero 1.5. Packing once for all screens would take most
of it away. PSRAM free with the adventure map loaded and no cache: 6.2 MB.

## 800x600 on a 640x480 screen

1. The game's own layout, a 640x480 window that follows the pointer. Nothing is
   moved, nothing is redrawn.
2. The same scaled by 0.8. **Chosen by drew 2026-12-23.** It stays readable in the PC pictures; it costs drawing all 800x600 and
   the 64 KB table.
3. A new layout for 640x480: every dialog has to be done by hand. The bugs seen in the other port
   (a button out of place, artefacts on the hero screen) look like this way's.

The test has 1 and 2 (`V`).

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
not fit.** So the proposal is **an engine of our own** on `src/core`, with compact tables made from
the game's own text files, and VCMI as the reference for the rules (its licence allows taking code).

## Stages

1. The test firmware, its figures from DV. **Done.**
2. Faster scaled adventure map; the sprites packed into the swap once.
3. A hero walks the adventure map; then towns, battles, saves, the AI, sound.

Left for later: town buildings (their places are in the game's exe, so the town is empty here),
water and lava by palette cycling.
