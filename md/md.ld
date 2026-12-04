OUTPUT_ARCH(m68k)
SEARCH_DIR(.)

MEMORY {
	rom (rx) : ORIGIN = 0x00880000, LENGTH = 4M
	ram (wx) : ORIGIN = 0x00FF0000, LENGTH = 64K
}

PROVIDE (__stack = 0x01000000);

SECTIONS {
	.text 0x008803F0 : {
		__text_start = .;
		*(.text.keepboot)
		*start.o(.text .text.* .rodata .rodata.*)
		__text_end = ALIGN(2);
	} > rom
	__text_size = SIZEOF(.text);

	.data 0x00FF0000 : AT(LOADADDR(.text) + SIZEOF(.text)) {
		__data_start = .;
		/* All code except start-up (md/start.s) runs from Work RAM, libgcc
		 * included, so the 68000 does not hold the cartridge bus while the
		 * SH2s read ROM (marsdev 32x-skeleton md_main.c gives the same
		 * advice). The 68000 still reads song patterns from ROM. */
		*(.ramcode)
		*(.text .text.*)
		*(.rodata .rodata.*)
		*(.data .data.*)
		__data_end = ALIGN(2);
	} > ram
	__data_size = SIZEOF(.data);

	.bss 0x00FF0000 + SIZEOF(.data) : {
		__bss_start = . ;
		*(.bss .bss.*)
		__bss_end = ALIGN(2);
	} > ram
	__bss_size = SIZEOF(.bss);
}
