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
		/* not the parts' files (their overlays, below) nor the code
		 * that runs every frame (.data) */
		EXCLUDE_FILE(*libgcc.a:* *part_alku.o *part_beglogo.o *part_coman.o *coman_col.o *part_cred.o *part_endlogo.o *part_endscrl.o *part_glenz.o *part_jplogo.o *jp_line.o *part_lens.o *part_minvball.o *part_mntscrl.o *part_pam.o *part_panic.o *part_plz.o *plz_col.o *part_rayscrl.o *part_techno.o *part_tunneli.o *part_u2.o *visu.o *mixer.o *mix2.o *video.o *demo.o *split.o *job.o *slave.o *text.o) *(.text .text.*)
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
		EXCLUDE_FILE(*part_alku.o *part_beglogo.o *part_coman.o *coman_col.o *part_cred.o *part_endlogo.o *part_endscrl.o *part_glenz.o *part_jplogo.o *jp_line.o *part_lens.o *part_minvball.o *part_mntscrl.o *part_pam.o *part_panic.o *part_plz.o *plz_col.o *part_rayscrl.o *part_techno.o *part_tunneli.o *part_u2.o *visu.o *mixer.o *mix2.o *video.o *demo.o *split.o *job.o *slave.o *text.o) *(.rodata .rodata.*)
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
		EXCLUDE_FILE(*part_alku.o *part_beglogo.o *part_coman.o *coman_col.o *part_cred.o *part_endlogo.o *part_endscrl.o *part_glenz.o *part_jplogo.o *jp_line.o *part_lens.o *part_minvball.o *part_mntscrl.o *part_pam.o *part_panic.o *part_plz.o *plz_col.o *part_rayscrl.o *part_techno.o *part_tunneli.o *part_u2.o *visu.o) *(.data .data.*)
		*libgcc.a:*(.text .text.*)
		/* the code every frame runs besides the parts' own: sound,
		 * frame buffer, jobs and splits, the part loop, the slave's
		 * loop, the overlay text (2026-12-08 check: ROM code is slow,
		 * sh/hw.h) */
		*mixer.o(.text .text.* .rodata .rodata.*)
		*mix2.o(.text .text.* .rodata .rodata.*)
		*video.o(.text .text.* .rodata .rodata.*)
		*demo.o(.text .text.* .rodata .rodata.*)
		*split.o(.text .text.* .rodata .rodata.*)
		*job.o(.text .text.* .rodata .rodata.*)
		*slave.o(.text .text.* .rodata .rodata.*)
		*text.o(.text .text.* .rodata .rodata.*)

		_edata = .;
		. = ALIGN(0x4);
	} > ram
	_sdata = SIZEOF (.data);

	/* ---- the parts' overlays (2026-12-08) ----
	 * Each part's code, constants and initialized data (its files'
	 * .text, .rodata, .data, .data.ramcode) run from SDRAM at one address
	 * shared by all parts: demo.c part_load copies the part's from ROM
	 * when it starts. Its .bss: also one address for all parts, cleared
	 * when it starts. (Only one part runs at a time; the files of two
	 * parts never refer to each other: NOCROSSREFS.) */
	__ovl_code = ALIGN(ADDR(.data) + SIZEOF(.data), 16);
	OVERLAY __ovl_code : NOCROSSREFS AT (LOADADDR(.data) + SIZEOF(.data))
	{
		.ovl_alku { *part_alku.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_beglogo { *part_beglogo.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_coman { *part_coman.o(.text .text.* .rodata .rodata.* .data .data.*) *coman_col.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_cred { *part_cred.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_endlogo { *part_endlogo.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_endscrl { *part_endscrl.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_glenz { *part_glenz.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_jplogo { *part_jplogo.o(.text .text.* .rodata .rodata.* .data .data.*) *jp_line.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_lens { *part_lens.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_minvball { *part_minvball.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_mntscrl { *part_mntscrl.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_pam { *part_pam.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_panic { *part_panic.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_plz { *part_plz.o(.text .text.* .rodata .rodata.* .data .data.*) *plz_col.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_rayscrl { *part_rayscrl.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_techno { *part_techno.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_tunneli { *part_tunneli.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
		.ovl_u2 { *part_u2.o(.text .text.* .rodata .rodata.* .data .data.*) *visu.o(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(16); }
	}
	__ovl_code_end = .;
	__ovl_lma_end = LOADADDR(.ovl_u2) + SIZEOF(.ovl_u2);
	__ovl_rom = ADDR(.text) - LOADADDR(.text);    /* + an LMA = its ROM address */
	__ovlb = ALIGN(__ovl_code_end, 16);
	__ovlb_end = __ovlb;
	.ovlb_alku __ovlb (NOLOAD) : { *part_alku.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_alku));
	.ovlb_beglogo __ovlb (NOLOAD) : { *part_beglogo.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_beglogo));
	.ovlb_coman __ovlb (NOLOAD) : { *part_coman.o(.bss .bss.* COMMON) *coman_col.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_coman));
	.ovlb_cred __ovlb (NOLOAD) : { *part_cred.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_cred));
	.ovlb_endlogo __ovlb (NOLOAD) : { *part_endlogo.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_endlogo));
	.ovlb_endscrl __ovlb (NOLOAD) : { *part_endscrl.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_endscrl));
	.ovlb_glenz __ovlb (NOLOAD) : { *part_glenz.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_glenz));
	.ovlb_jplogo __ovlb (NOLOAD) : { *part_jplogo.o(.bss .bss.* COMMON) *jp_line.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_jplogo));
	.ovlb_lens __ovlb (NOLOAD) : { *part_lens.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_lens));
	.ovlb_minvball __ovlb (NOLOAD) : { *part_minvball.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_minvball));
	.ovlb_mntscrl __ovlb (NOLOAD) : { *part_mntscrl.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_mntscrl));
	.ovlb_pam __ovlb (NOLOAD) : { *part_pam.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_pam));
	.ovlb_panic __ovlb (NOLOAD) : { *part_panic.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_panic));
	.ovlb_plz __ovlb (NOLOAD) : { *part_plz.o(.bss .bss.* COMMON) *plz_col.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_plz));
	.ovlb_rayscrl __ovlb (NOLOAD) : { *part_rayscrl.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_rayscrl));
	.ovlb_techno __ovlb (NOLOAD) : { *part_techno.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_techno));
	.ovlb_tunneli __ovlb (NOLOAD) : { *part_tunneli.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_tunneli));
	.ovlb_u2 __ovlb (NOLOAD) : { *part_u2.o(.bss .bss.* COMMON) *visu.o(.bss .bss.* COMMON) . = ALIGN(16); }
	__ovlb_end = MAX(__ovlb_end, __ovlb + SIZEOF(.ovlb_u2));

	.bss ALIGN(__ovlb_end, 16) :
	{
		__bss_start = . ;
		*(.shbss)
		EXCLUDE_FILE(*part_alku.o *part_beglogo.o *part_coman.o *coman_col.o *part_cred.o *part_endlogo.o *part_endscrl.o *part_glenz.o *part_jplogo.o *jp_line.o *part_lens.o *part_minvball.o *part_mntscrl.o *part_pam.o *part_panic.o *part_plz.o *plz_col.o *part_rayscrl.o *part_techno.o *part_tunneli.o *part_u2.o *visu.o) *(.bss .bss.*)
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
	.u2_ovl (_part_work + 128 * 1024 - VISU_OVL_BYTES) : AT(__ovl_lma_end)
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
	ASSERT(LOADADDR(.u2_ovl) >= __ovl_lma_end, "U2 overlay LMA")

	.eh_frame 0 (NOLOAD) :
	{
		*(.eh_frame)
	}
}
