# The memory bench

fheroes2 as a 32-bit PC program (pointers of the chip's size) whose `new` takes memory
from one block of a fixed size. It loads a map, lets the computer play N days, opens six
towns and fights six battles, and stops with a call stack when the memory runs out.
It says nothing about speed.

```
host/build.sh                                               # -> build-host/h2
H2_DATA=/path/to/game host/run.sh GateHell.mp2 8 7864320 7602176
```

`H2_DATA` holds `data/`, `maps/` and fheroes2's own `files/`; it is only read.
The first build fetches the 32-bit C++ libraries with `apt-get download` and unpacks them
into `build-host/root`; nothing is installed. SDL2 headers must be there (`libsdl2-dev`).

Runs differ from each other (the computer players are random): a size counts as good
after several runs.

| Variable | |
|---|---|
| `H2_HEAP` | the block's size in bytes; `run.sh` sets it |
| `H2_PIN` | how many of the last touched sprites may not move (1) |
| `H2_EVERY` | a screenshot every so many frames (400) |
| `H2_PROF=1`, `H2_PROFAT=bytes` | list what holds memory, by call chain |
