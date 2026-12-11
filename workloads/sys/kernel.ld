OUTPUT_FORMAT("binary")
ENTRY(_kstart)
SECTIONS {
  . = 0x10000;
  .text : { *(.text) }
  .data : { *(.data) }
}
