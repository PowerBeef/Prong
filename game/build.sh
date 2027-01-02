#!/bin/bash
# Builds swirlwind.z64. Needs clang, lld and Python. DEBUG=1 lets it print to a debugger's port.
set -e
cd "$(dirname "$0")"
o=${OUT:-/tmp/swirlwind}; mkdir -p "$o"
flags="--target=mips64-unknown-elf -march=mips3 -mabi=n32 -mno-abicalls -fno-pic -G0 -ffreestanding -fno-builtin -nostdlib ${OPT:--Os} -mhard-float
 -ffast-math -fno-strict-aliasing -fno-unroll-loops -Wall -Wno-unused -Wno-parentheses -Wno-shift-op-parentheses -I$o ${DEBUG:+-DDEBUG} $EXTRA"
python3 rsp.py swirl.rsp "$o/swirl.h"
clang --target=mips-unknown-elf -march=mips3 -mabi=32 -mno-abicalls -c boot.S -o "$o/boot.o"
ld.lld --section-start=.boot=0xa4000040 -e _start "$o/boot.o" -o "$o/boot.elf"
llvm-objcopy -O binary -j .boot "$o/boot.elf" "$o/boot.bin"
clang $flags -c start.S -o "$o/start.o"
clang $flags -c main.c -o "$o/main.o"
ld.lld -T link.ld "$o/start.o" "$o/main.o" -o "$o/game.elf"
llvm-objcopy -O binary "$o/game.elf" "$o/game.bin"
python3 mkrom.py "$o/game.bin" "$o/boot.bin" "${1:-swirlwind.z64}" Swirlwind
