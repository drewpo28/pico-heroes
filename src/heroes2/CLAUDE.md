# pico-heroes2

fheroes2 (Heroes of Might and Magic II) as an RP2350 firmware on murr-sdk. Read
`docs/plan.md` first: the state, the numbers, the memory design, the stages.

- `src/port` what the patched engine asks of the port (`h2pager.h`); `src/speed` the
  speed-test firmware; `host/` the PC memory bench; `murr-sdk/` submodule.
- `fheroes2/` is upstream ihhub/fheroes2 at the commit in `tools/engine-diff.sh`, sources
  only. Change it as little as possible, mark each change `pico-heroes2:`, and look at the
  whole set with `tools/engine-diff.sh`. Bench-only hooks go behind `H2_BENCH`.
- Licence GPL-2.0-or-later. Do not copy code from GPL-3.0 projects (frank-diablo). Game data
  (AGG, maps, music) never enters the repository.
- `image()` and `transform()` pointers live until the next image is touched: a sprite may move
  or be evicted. Do not keep them.
- No DMA to or from PSRAM while the picture runs. What core 1 calls from the scanout is in SRAM.
- After an engine change: `./build.sh DV engine` and a bench run (`host/README.md`).
- Every finding is marked `hw-confirmed <date>` (and on what board) or `NOT hw-tested`.
