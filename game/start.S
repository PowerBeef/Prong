# Compiled for the n32 rules: 32 bit addresses, whole registers, 32 numbers with a fraction.
.set noreorder
.set noat
.section .boot,"ax"
.global _start
_start:
  la    $29, stack_top
  la    $8, __bss_start
  la    $9, __bss_end
1: sw   $0, 0($8)
  addiu $8, $8, 4
  sltu  $10, $8, $9
  bnez  $10, 1b
  nop
  lui   $8, 0x2400           # the floating point unit on, with all its registers
  mtc0  $8, $12
  lui   $8, 0x0100           # very small numbers become zero
  ctc1  $8, $31
  jal   main
  nop
2: b 2b
  nop

.text
.global vector, vector_end, idle
# Copied to 0x80000180. Everything that interrupts goes to interrupt() in C, on its own stack.
vector:
  lui   $26, %hi(entry)
  addiu $26, $26, %lo(entry)
  jr    $26
  nop
vector_end:

.macro each what               # what C may change: numbers first, then those with a fraction
.irp n, 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,24,25,31,29
  \what\()d $\n, 8*\n($26)
.endr
.endm
.macro eachf what
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,21,23,25,27,29,31
  \what\()dc1 $f\n, 256+8*\n($26)
.endr
.endm
entry:
  la    $26, context
  each s
  eachf s
  mfhi  $8
  mflo  $9
  mfc0  $10, $14
  cfc1  $11, $31
  sd    $8, 0($26)
  sd    $9, 128($26)
  sw    $10, 136($26)
  sw    $11, 140($26)
  mfc0  $4, $13
  mfc0  $12, $12
  sw    $12, 144($26)
  addiu $13, $0, -4          # a mistake in here should tell where it happened
  and   $12, $12, $13
  mtc0  $12, $12
  la    $29, side_top
  jal   interrupt
  nop
  la    $26, context
  lw    $12, 144($26)
  mtc0  $12, $12
  eachf l
  ld    $8, 0($26)
  ld    $9, 128($26)
  lw    $10, 136($26)
  lw    $11, 140($26)
  mthi  $8
  mtlo  $9
  ctc1  $11, $31
  la    $8, idle             # whoever waits for something goes on after the waiting loop
  subu  $8, $10, $8
  sltiu $8, $8, 36           # the length of idle
  beqz  $8, 1f
  nop
  la    $10, idle_end
1: mtc0 $10, $14
  each l
  eret
  nop

idle:                        # lets interrupts in and returns after the next one
  mfc0  $8, $12
  nop
  ori   $8, $8, 0x401
  mtc0  $8, $12
  nop
  nop
  nop
1: b    1b
  nop
idle_end:
  jr    $31
  nop

.bss
.align 4
.global context
context: .space 512
.space 16384
stack_top: .space 16
.space 16384
side_top: .space 16
