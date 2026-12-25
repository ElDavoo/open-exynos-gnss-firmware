ENTRY(_start)
SECTIONS {
	. = 0x00200000;
	.text : { *(.start) *(.text*) *(.rodata*) . = ALIGN(4); }
	.data : { *(.data*) . = ALIGN(4); }
	.bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; }
	/DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
