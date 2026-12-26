ENTRY(_start)
SECTIONS {
	. = 0x07000100;
	.start : { *(.start.first) *(.start*) . = ALIGN(4); homeFrom = .; }
	/* Der Rest zieht beim Start an diese Adresse um, hinter dem Heap jedes Spiels */
	. = 0x0E800000;
	homeAt = .;
	.home : AT(homeFrom) { *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); homeCodeEnd = .; }
	.bss : { *(.bss*) *(COMMON) . = ALIGN(4); }
	homeEnd = .;
	/DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
