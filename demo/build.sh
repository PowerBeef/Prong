#!/bin/bash
# build.sh name "Title" -> name.z64
set -e; cd "$(dirname "$0")"
F="--target=mips-unknown-elf -march=mips3 -mabi=32 -mno-abicalls -fno-pic -G0 -ffreestanding -fno-builtin -nostdlib -O2 -mhard-float -ffast-math -fno-strict-aliasing -Wall -Wno-unused"
clang $F -c boot.S -o boot.o; ld.lld --section-start=.boot=0xa4000040 -e _start boot.o -o boot.elf; llvm-objcopy -O binary -j .boot boot.elf boot.bin
clang $F -c start.S -o start.o
o=""; for s in ${3:-$1.c}; do clang $F $CF -c $s -o ${s%.*}.o; o="$o ${s%.*}.o"; done
ld.lld -T link.ld start.o $o -o $1.elf; llvm-objcopy -O binary $1.elf $1.bin; python3 mkrom.py $1.bin boot.bin $1.z64 "$2"
