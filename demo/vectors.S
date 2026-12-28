.set noreorder
.set noat
.text
.global exception_entry, exception_end, idle_wait
# copied to 0x80000180: counts vertical blanks, acknowledges what else may come up, steps over what the processor refuses
exception_entry:
  mfc0  $k1, $13
  andi  $k1, $k1, 0x7c
  beqz  $k1, 2f
  mfc0  $k1, $14
  addiu $k1, $k1, 4
  mtc0  $k1, $14
  nop
  eret
  nop
2:
  lui   $k0, 0xa430
  lw    $k1, 8($k0)
  andi  $k1, $k1, 8
  beqz  $k1, 1f
  lui   $k0, 0xa440
  sw    $zero, 0x10($k0)
  la    $k0, vblanks
  lw    $k1, 0($k0)
  addiu $k1, $k1, 1
  sw    $k1, 0($k0)
  mfc0  $k1, $14
  la    $k0, idle_wait
  subu  $k1, $k1, $k0
  sltiu $k1, $k1, 8
  beqz  $k1, 1f
  nop
  la    $k0, idle_done
  mtc0  $k0, $14
  nop
1: eret
  nop
exception_end:
idle_wait:
  b idle_wait
  nop
idle_done:
  jr $ra
  nop
