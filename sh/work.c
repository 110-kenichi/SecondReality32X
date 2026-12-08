#include "work.h"

/* 16-byte aligned: one SH-2 cache line. MINVBALL's 16-byte dots are here
 * (2026-12-08: at 0x0601D0DC each dot was split over two lines) */
u32 part_work[PART_WORK_BYTES / 4] __attribute__((aligned(16)));
