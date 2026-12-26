#!/usr/bin/env python3
"""Images for different places of the flash in one UF2: uf2join.py OUT FIRST SECOND...
SPDX-License-Identifier: GPL-2.0-or-later"""
import struct, sys

ABSOLUTE = 0xE48BFF57   # picotool's block for the RP2350-E10 erratum: the first file's stays

def blocks(name):
    d = open(name, 'rb').read()
    for i in range(0, len(d), 512):
        b = d[i:i + 512]
        if struct.unpack('<I', b[:4])[0] != 0x0A324655:
            sys.exit(name + ': not a UF2')
        yield b, struct.unpack('<I', b[28:32])[0], struct.unpack('<I', b[12:16])[0]

out, first, *others = sys.argv[1:]
extra = [b for b, family, _ in blocks(first) if family == ABSOLUTE]
both = [x for x in blocks(first) if x[1] != ABSOLUTE]
starts = []
for name in others:
    more = [x for x in blocks(name) if x[1] != ABSOLUTE]
    # the board erases by sectors of 4 KB: the images must not share one
    if max(x[2] for x in both) >> 12 >= min(x[2] for x in more) >> 12:
        sys.exit('the images overlap')
    if {x[1] for x in both} != {x[1] for x in more}:
        sys.exit('images of different families')
    starts.append('0x%x' % more[0][2])
    both += more
with open(out, 'wb') as f:
    for b in extra:
        f.write(b)
    for i, (b, _, _) in enumerate(both):
        f.write(b[:20] + struct.pack('<II', i, len(both)) + b[28:])
print('%s: %d KB of flash, the others from %s' % (out, len(both) // 4, ', '.join(starts)))
