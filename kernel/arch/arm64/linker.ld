OUTPUT_FORMAT(elf64-littleaarch64)
ENTRY(_start)
PHDRS {
  requests PT_LOAD FLAGS(6);
  text PT_LOAD FLAGS(5);
  rodata PT_LOAD FLAGS(4);
  data PT_LOAD FLAGS(6);
}
SECTIONS {
  . = 0xffffffff80000000;
  /* The kernel maps itself by these symbols; each part starts on its own page. */
  __requests_start = .;
  .limine_requests : {
    KEEP(*(.limine_requests_start))
    KEEP(*(.limine_requests))
    KEEP(*(.limine_requests_end))
  } :requests
  . = ALIGN(CONSTANT(MAXPAGESIZE));
  __text_start = .;
  .text : { *(.text .text.*) } :text
  . = ALIGN(CONSTANT(MAXPAGESIZE));
  __rodata_start = .;
  .rodata : { *(.rodata .rodata.*) } :rodata
  . = ALIGN(CONSTANT(MAXPAGESIZE));
  __data_start = .;
  .data : { *(.data .data.*) } :data
  .bss : { KEEP(*(.bss.stacks)) *(.bss .bss.*) *(COMMON) } :data
  . = ALIGN(CONSTANT(MAXPAGESIZE));
  __data_end = .;
  /DISCARD/ : { *(.eh_frame*) *(.note .note.*) *(.got .got.*) }
}
