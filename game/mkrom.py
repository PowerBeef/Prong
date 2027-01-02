#!/usr/bin/env python3
"""mkrom.py program boot rom title   puts a program into a cartridge image. The boot area only copies it, see boot.S."""
import struct
import sys

program, boot = (open(p, 'rb').read() for p in sys.argv[1:3])
assert len(boot) <= 0xFB0 and len(program) <= 0x100000
rom = bytearray(0x1000) + program
rom += bytes(0x101000 - len(rom))
struct.pack_into('>4I', rom, 0, 0x80371240, 15, 0x80000400, 0x1444)
rom[0x20:0x34] = sys.argv[4].encode().ljust(20)[:20]
rom[0x34:0x38] = b'\x01' * 4  # controllers with rumble packs
rom[0x3B:0x40] = b'NEDE\x30'  # "ED": what the cartridge holds is said by the last byte. 3: 32 KB that are kept
rom[0x40 : 0x40 + len(boot)] = boot
rom[0xFF0:0xFF8] = b'SWL1' + bytes(4)  # Prong's letter box, see MAIL in main.c
# the checksum that the boot chip's program would compare
M = 0xFFFFFFFF
t1 = t2 = t3 = t4 = t5 = t6 = 0xF8CA4DDC
for (d,) in struct.iter_unpack('>I', rom[0x1000:0x101000]):
    if (t6 + d) & M < t6:
        t4 = (t4 + 1) & M
    t6 = (t6 + d) & M
    t3 ^= d
    n = d & 31
    r = (d << n | d >> 32 - n) & M if n else d
    t5 = (t5 + r) & M
    t2 ^= r if t2 > d else t6 ^ d
    t1 = (t1 + (t5 ^ d)) & M
struct.pack_into('>2I', rom, 16, (t6 ^ t4 ^ t3) & M, (t5 ^ t2 ^ t1) & M)
open(sys.argv[3], 'wb').write(rom)
print(f'{sys.argv[3]}: {len(program)} bytes of program')
