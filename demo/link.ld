OUTPUT_ARCH(mips) ENTRY(_start)
SECTIONS {
  . = 0x80000400;
  .text : { *(.boot) *(.text .text.*) }
  .rodata : { *(.rodata .rodata.*) *(.data .data.*) *(.sdata .sdata.*) }
  . = ALIGN(16);
  __image_end = .;
  .bss (NOLOAD) : { __bss_start = .; *(.sbss .sbss.* .scommon) *(.bss .bss.*) *(COMMON) . = ALIGN(16); __bss_end = .; }
  /DISCARD/ : { *(.reginfo) *(.MIPS.*) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) *(.eh_frame*) }
}
