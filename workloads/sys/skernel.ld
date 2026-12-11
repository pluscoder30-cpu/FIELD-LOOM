OUTPUT_FORMAT("binary")
ENTRY(_skstart)
SECTIONS {
  . = 0x10000;
  .text : { *(.text) }
  .data : { *(.data) }
}
