# pico-heroes2

Heroes of Might and Magic II on RP2350 boards with 8 MB of PSRAM, a microSD card and
HDMI: the [fheroes2](https://github.com/ihhub/fheroes2) engine on top of
[murr-sdk](https://github.com/rh1tech/murr).

**There is no playable game yet.** What is here:

- `speed`: a test firmware. It draws HoMM2-like frames with the engine's own code and
  reads the card, with the 640x480 picture running, and prints how fast that is.
- `fheroes2/`: the engine with the port's changes; it compiles for the chip.
- `host/`: a PC bench that plays the game inside a heap of the board's size.

The plan and the measurements are in [docs/plan.md](docs/plan.md).

You need the original game's files (the free demo's data will do for a start). They are not
in this repository and must not be added to it.

## Build

```
git submodule update --init
./build.sh DV            # speed test -> build-dv/dv_heroes2-speed.uf2
./build.sh all           # every board
./build.sh DV engine     # the engine, compiled but not linked (wants SDL2 headers on the PC)
./flash.sh DV            # onto a board in BOOTSEL
```

The Pico SDK and the toolchain come from `PICO_SDK_PATH` / `PICO_TOOLCHAIN_PATH`, else from
`~/.pico-sdk`, where the VS Code extension puts them.

| Board | |
|---|---|
| `DV` | Pimoroni Pico DV Demo Base with a Pico Plus 2 |
| `M1`, `M2` | Murmulator 1.x, 2.0 |
| `Z0` | Waveshare RP2350-PiZero |
| `OL` | Olimex RP2350pc |

## The speed test

Flash it, wait about a minute. The results are on the screen, on the console (`~C run~`
repeats the test) and in `/pico-heroes2/speed-<board>.txt` on the card. If the card has
`heroes2.agg` in `/heroes2/data`, `/homm2/data` or `/data`, it is read; else the test writes
an 8 MB file of its own in `/pico-heroes2` and deletes it afterwards.

## Licence

GPL-2.0-or-later, as fheroes2 ([LICENSE](LICENSE)). murr-sdk is MIT.
Heroes of Might and Magic is a trademark of Ubisoft; this project has nothing to do with them.
