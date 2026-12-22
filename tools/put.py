#!/usr/bin/env python3
"""Files to the board's card through the debug probe, while the test firmware runs:
  tools/put.py ELF CARD-DIR FILE...
What the card has already is skipped. SPDX-License-Identifier: GPL-2.0-or-later"""
import glob, os, socket, subprocess, sys, tempfile, time, zlib

elf, folder, files = sys.argv[1], sys.argv[2].rstrip('/'), sys.argv[3:]
sdk = os.path.expanduser('~/.pico-sdk')
nm = sorted(glob.glob(sdk + '/toolchain/14_3*/bin/arm-none-eabi-nm'))[-1]
ocd = sorted(glob.glob(sdk + '/openocd/*'))[-1]
sym = {l.split()[-1]: int(l.split()[0], 16) for l in subprocess.check_output([nm, elf], text=True).splitlines() if len(l.split()) == 3}
P, S, HALF = sym['h3put'], sym['h3screen'], 131072
tmp = tempfile.mkdtemp()
log = open(tmp + '/log', 'w')
server = subprocess.Popen([ocd + '/openocd', '-s', ocd + '/scripts', '-f', 'interface/cmsis-dap.cfg', '-f', 'target/rp2350.cfg',
                           '-c', 'adapter speed 12000; gdb_port disabled; telnet_port disabled; tcl_port 6677; init; targets rp2350.cm0'], stdout=log, stderr=log)
for _ in range(50):
    try:
        s = socket.create_connection(('127.0.0.1', 6677)); break
    except OSError:
        time.sleep(.1)
else:
    sys.exit(open(tmp + '/log').read())

def cmd(c):
    s.sendall(c.encode() + b'\x1a')
    r = b''
    while not r.endswith(b'\x1a'):
        d = s.recv(4096)
        if not d:
            sys.exit('openocd is gone: ' + open(tmp + '/log').read()[-500:])
        r += d
    return r[:-1].decode()
def words(a, n): return [int(x, 0) for x in cmd(f'read_memory {a:#x} 32 {n}').split()]
def put(a, *v): cmd(f'write_memory {a:#x} 32 {{{" ".join(hex(x) for x in v)}}}')
def block(a, b):
    open(tmp + '/b', 'wb').write(b)
    r = cmd(f'capture {{load_image {tmp}/b {a:#x} bin}}')
    if f'{len(b)} bytes' not in r:
        sys.exit('load_image: ' + r)

bad = 0
try:
    for path in files:
        name = f'{folder}/{os.path.basename(path)}'
        t = time.time()
        block(P + 28, name.encode().ljust(232, b'\0'))
        put(P, 0, 0, 0, 0, 0, 0, 0)
        put(P, 1)
        while (st := words(P, 1)[0]) == 1:
            if time.time() - t > 60: sys.exit('the firmware does not answer')
        seq = crc = total = 0
        with open(path, 'rb') as f:
            while st == 2:
                b = f.read(HALF)
                while True:
                    st, _, ack = words(P, 3)
                    if st != 2 or seq - ack < 2: break
                if st != 2: break
                if b: block(S + (seq & 1) * HALF, b)
                put(P + 12 + 4 * (seq & 1), len(b))
                seq += 1
                put(P + 4, seq)
                crc = zlib.crc32(b, crc); total += len(b)
                if not b:
                    while (st := words(P, 1)[0]) == 2: time.sleep(.05)
        w = words(P, 7)
        ok = st == 4 or (st == 3 and w[5] == crc)
        bad += not ok
        print(name, 'there already' if st == 4 else f'{total} bytes, {total / 1e3 / (time.time() - t):.0f} KB/s, CRC ' + ('ok' if ok else f'BAD (state {st}, error {w[6]})'), flush=True)
        if not ok: break
finally:
    try: cmd('shutdown')
    except SystemExit: pass
    server.wait(5)
sys.exit(bad != 0)
