OUTPUT_ARCH(sh)
SEARCH_DIR(.)

/* The memory map look like this:
 * +--------------------+ <- 0x02000000
 * | .text              |
 * |        _etext      |
 * |        ctor list   | the ctor and dtor lists are for
 * |        dtor list   | C++ support
 * +--------------------+
 * .                    .
 * .                    .
 * .                    .
 * +--------------------+ <- 0x06000000
 * | .data              | initialized data goes here
 * |        _edata      |
 * +--------------------+
 * | .bss               |
 * |        __bss_start | start of bss, cleared by crt0
 * |        _end        | start of heap, used by sbrk()
 * +--------------------+
 * .                    .
 * .                    .
 * .                    .
 * |        __stack     | top of stack (for Master SH2)
 * +--------------------+ <- 0x0603FC00
 */

MEMORY {
	rom (rx) : ORIGIN = 0x02000000, LENGTH = 0x00400000
	ram (wx) : ORIGIN = 0x06000000, LENGTH = 0x0003FC00
}

PROVIDE (__stack = 0x0603FC00);

SECTIONS {
	.text 0x02000000 : AT(0x00000000) {
		/* libgcc's helpers (__sdivsi3, __ashlsi3_r0, __ashiftrt_r4_n, ...)
		 * go with .data to SDRAM: loops in SDRAM call them, and ROM
		 * code is slow (sh/hw.h; tools/rom-refs.sh) */
		EXCLUDE_FILE(*libgcc.a:*) *(.text .text.*)
		. = ALIGN(0x4);

		__CTOR_LIST__ = .;
		___CTOR_LIST__ = .;
		LONG((__CTOR_END__ - __CTOR_LIST__) / 4 - 2)
		*(.ctors)
		LONG(0)
		__CTOR_END__ = .;
		__DTOR_LIST__ = .;
		___DTOR_LIST__ = .;
		LONG((__DTOR_END__ - __DTOR_LIST__) / 4 - 2)
		*(.dtors)
		LONG(0)
		__DTOR_END__ = .;
		*(.rodata .rodata.*)
		*(.gcc_except_table .gcc_except_table.*)

		/* TECHNO's inner loops: copied into part_work when the part
		 * starts and run there (SDRAM is full, sh/part_techno.c) */
		. = ALIGN(0x10);
		__techno_hot_start = .;
		*(.techno_hot)
		__techno_hot_end = .;
		. = ALIGN(0x4);

		. = ALIGN(0x10);
		__INIT_SECTION__ = . ;
		*(.init)
		SHORT (0x000B)	/* rts */
		SHORT (0x0009)	/* nop */

		. = ALIGN(0x10);
		__FINI_SECTION__ = . ;
		*(.fini)
		SHORT (0x000B)	/* rts */
		SHORT (0x0009)	/* nop */

		_etext = .;
		*(.lit)
		. = ALIGN(0x4);
	} > rom
	_stext = SIZEOF (.text);

	.data 0x06000000 : AT(LOADADDR(.text) + SIZEOF(.text)) {
		*(.got.plt) *(.got)
		*(.shdata)
		*(.data .data.*)
		*libgcc.a:*(.text .text.*)
		_edata = .;
		. = ALIGN(0x4);
	} > ram
	_sdata = SIZEOF (.data);

	.bss 0x06000000 + SIZEOF(.data) :
	{
		__bss_start = . ;
		*(.shbss)
		*(.bss .bss.*)
		*(COMMON)
		_end =  ALIGN (0x8);
		__end = _end;
		end = _end;
	} > ram
	/* the master stack goes down from 0x0603F000 (sh/start.s): .bss must
	 * end below it with room for the stack (2026-12-08: .bss reached
	 * 0x0603F0E0, LNS&ZOOM's rotpic at the end of part_work wrote over
	 * the stack). 4 KB: the builds of 2026-12-07 ran with about 1.5 KB */
	ASSERT(_end <= 0x0603F000 - 0x1000, "SDRAM: .bss reaches the master stack")

	/* U2A / U2E's object and fill code (sh/visu.c section .u2_hot):
	 * stored in ROM after .data, linked to run at the end of part_work
	 * (sh/work.c), where visu_init copies it (SDRAM has no room for it
	 * to stay; ROM code is slow, 2026-12-08 hardware p18diag: the object
	 * code from ROM took 4.7x ares' time on the clip). The part's own
	 * area ends before it (VISU_OVL_BYTES, sh/visu.h). */
	VISU_OVL_BYTES = 0x3800;
	/* its VMA is inside .bss (part_work): Makefile links with
	 * --no-check-sections; the ASSERTs below check the placement */
	.u2_ovl (_part_work + 128 * 1024 - VISU_OVL_BYTES) : AT(LOADADDR(.data) + SIZEOF(.data))
	{
		__u2_ovl_start = .;
		/* the fill's functions in a row (sh/visu.c HOTFILL): the
		 * cache holds them together */
		__u2_fill_start = .;
		*(.u2_hot.fill)
		__u2_fill_end = .;
		*(.u2_hot)
		. = ALIGN(0x4);
		__u2_ovl_end = .;
	}
	__u2_ovl_load = ADDR(.text) - LOADADDR(.text) + LOADADDR(.u2_ovl);   /* its ROM address */
	ASSERT(SIZEOF(.u2_ovl) <= VISU_OVL_BYTES, "U2 overlay over VISU_OVL_BYTES")
	ASSERT(ADDR(.u2_ovl) >= ADDR(.bss) && ADDR(.u2_ovl) + VISU_OVL_BYTES <= _end, "U2 overlay outside part_work")
	ASSERT(LOADADDR(.u2_ovl) >= LOADADDR(.data) + SIZEOF(.data), "U2 overlay LMA")

	.eh_frame 0 (NOLOAD) :
	{
		*(.eh_frame)
	}
}
