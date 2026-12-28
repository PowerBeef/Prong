.set noreorder
.section .boot,"ax"
.global _start
_start:
  lui $sp, 0x8038
  la $t0, __bss_start
  la $t1, __bss_end
1: sw $zero, 0($t0)
  addiu $t0, $t0, 4
  bltu $t0, $t1, 1b
  nop
  lui $t0, 0x2000          # FPU on
  mtc0 $t0, $12
  lui $t0, 0x0100
  ctc1 $t0, $31
  la $t9, main
  jalr $t9
  nop
2: b 2b
  nop
