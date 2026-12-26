ENTRY(_start)
SECTIONS { . = BASE;
 .text : { *(.text.start) *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); }
 __image_start = ADDR(.text);
 .data : { *(.data .data.*) . = ALIGN(4); }
 __image_end = .;
 __bss_start = .;
 .bss : { *(.bss .bss.* COMMON) . = ALIGN(4); }
 _end = .;
 /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame) }
}
