#!/usr/bin/env python3
# The games in one ELF, for a debugger: elfjoin.py OUT FIRST.elf SECOND.elf...
# FIRST as it is, with its symbols, and what each other one puts in the flash as one more section and segment.
# SPDX-License-Identifier: GPL-2.0-or-later
import struct
import sys

EHDR = struct.Struct('<16sHHIIIIIHHHHHH')
PHDR = struct.Struct('<IIIIIIII')     # type offset vaddr paddr filesz memsz flags align
SHDR = struct.Struct('<IIIIIIIIII')   # name type flags addr offset size link info addralign entsize


def read(path):
    d = open(path, 'rb').read()
    h = list(EHDR.unpack_from(d))
    if h[0][:6] != b'\x7fELF\x01\x01' or h[9] != PHDR.size or h[11] != SHDR.size:
        sys.exit(f'{path}: not a 32-bit little-endian ELF')
    return d, h, [PHDR.unpack_from(d, h[5] + i * PHDR.size) for i in range(h[10])]


def loads(phdrs):
    return [p for p in phdrs if p[0] == 1 and p[4]]


def put(o, data, align=4):
    o.extend(bytes(-len(o) % align))
    o.extend(data)
    return len(o) - len(data)


def join(out, first, second):
    d, h, phdrs = read(first)
    d2, _, phdrs2 = read(second)
    parts = loads(phdrs2)
    at = min(p[3] for p in parts)
    image = bytearray(b'\xff' * (max(p[3] + p[4] for p in parts) - at))
    for p in parts:
        image[p[3] - at:p[3] - at + p[4]] = d2[p[1]:p[1] + p[4]]
    for p in loads(phdrs):
        if p[3] < at + len(image) and at < p[3] + p[4]:
            sys.exit('the two images overlap')

    sections = [list(SHDR.unpack_from(d, h[6] + i * SHDR.size)) for i in range(h[12])]
    names = sections[h[13]]
    strings = d[names[4]:names[4] + names[5]]
    o = bytearray(d)


    names[4], names[5] = put(o, strings + b'.second\0'), len(strings) + 8
    where = put(o, image, 4096)
    sections.append([len(strings), 1, 2, at, where, len(image), 0, 0, 4, 0])
    phdrs.append((1, where, at, at, len(image), len(image), 4, 4096))
    h[5], h[10] = put(o, b''.join(PHDR.pack(*p) for p in phdrs)), len(phdrs)
    h[6], h[12] = put(o, b''.join(SHDR.pack(*s) for s in sections)), len(sections)
    o[:EHDR.size] = EHDR.pack(*h)
    open(out, 'wb').write(o)


out, first, *others = sys.argv[1:]
for name in others:
    join(out, first, name)
    first = out
