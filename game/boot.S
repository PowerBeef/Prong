# Our own boot loader: starts the memory chips, copies the program from the cartridge and jumps to it.
# It runs from RSP data memory at 0xa4000040.
.set noreorder
.set noat
.section .boot,"ax"
.global _start
_start:
  lui   $s0, 0xa470          # RI
  li    $t0, 0x40
  sw    $t0, 4($s0)          # config: automatic current
  li    $t1, 2000
1: bnez $t1, 1b
  addiu $t1, $t1, -1
  sw    $zero, 8($s0)        # load current
  li    $t0, 0x14
  sw    $t0, 12($s0)         # select
  sw    $zero, 0($s0)
  li    $t1, 100
1: bnez $t1, 1b
  addiu $t1, $t1, -1
  li    $t0, 0xe
  sw    $t0, 0($s0)
  li    $t1, 100
1: bnez $t1, 1b
  addiu $t1, $t1, -1
  lui   $s1, 0xa430          # MI
  li    $t0, 0x10f           # repeat the next write 16 times
  sw    $t0, 0($s1)
  lui   $s2, 0xa3f8          # all chips
  li    $t0, 0x18082838
  sw    $t0, 8($s2)          # write delay 1
  sw    $zero, 0x14($s2)
  lui   $t0, 0x8000
  sw    $t0, 4($s2)          # move every chip out of the way
  li    $t1, 0               # chip number
  lui   $s3, 0xa3f0
  li    $t9, 4
2: ori  $t2, $s3, 0x8000
  sll   $t3, $t1, 27
  sw    $t3, 4($t2)          # the first chip still disabled gets the next address
  sll   $t4, $t1, 11
  addu  $t4, $s3, $t4
  lui   $t5, 0x4200
  sw    $t5, 12($t4)         # enable it at full output current
  addiu $t1, $t1, 1
  bne   $t1, $t9, 2b
  nop
  li    $t0, 0x63634
  sw    $t0, 16($s0)         # refresh
  # caches
  mtc0  $zero, $28
  mtc0  $zero, $29
  lui   $t0, 0x8000
  li    $t1, 0x4000
  addu  $t1, $t0, $t1
3: cache 0x08, 0($t0)
  addiu $t0, $t0, 32
  bne   $t0, $t1, 3b
  nop
  lui   $t0, 0x8000
  li    $t1, 0x2000
  addu  $t1, $t0, $t1
3: cache 0x09, 0($t0)
  addiu $t0, $t0, 16
  bne   $t0, $t1, 3b
  nop
  # copy 1 MiB
  lui   $s4, 0xa460
4: lw   $t0, 16($s4)
  andi  $t0, $t0, 3
  bnez  $t0, 4b
  nop
  li    $t0, 0x400
  sw    $t0, 0($s4)
  lui   $t0, 0x1000
  ori   $t0, $t0, 0x1000
  sw    $t0, 4($s4)
  lui   $t0, 0x000f
  ori   $t0, $t0, 0xffff
  sw    $t0, 12($s4)
4: lw   $t0, 16($s4)
  andi  $t0, $t0, 3
  bnez  $t0, 4b
  nop
  li    $t0, 2
  sw    $t0, 16($s4)         # clear the interrupt
  lui   $t0, 0x8000
  ori   $t0, $t0, 0x0400
  jr    $t0
  nop
