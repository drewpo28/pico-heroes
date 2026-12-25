# Heroes II

Heroes of Might and Magic II on RP2350 boards with 8 MB of PSRAM, a microSD card and HDMI: the
[fheroes2](https://github.com/ihhub/fheroes2) 1.1.18 engine on top of [murr-sdk](https://github.com/rh1tech/murr).

It is one of the two games in this repository's firmware. How to build it, and which files it needs on the
card, is in the [README](../../README.md#files-on-the-sd-card) of the repository.

- `fheroes2/`: the engine with the port's changes.
- `src/port/`: the port: picture, sound, input, files, memory, the board's settings.
- `host/`: a PC bench that plays the game inside a heap of the board's size.

The plan and the measurements are in [docs/plan.md](docs/plan.md).

## Licence

GPL-2.0-or-later, as fheroes2 ([LICENSE](../../LICENSE)). murr-sdk is MIT.
Heroes of Might and Magic is a trademark of Ubisoft; this project has nothing to do with them.
