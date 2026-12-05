/*
 * One SDRAM work area shared by the parts (only one part runs at a time)
 * and the measurement screen (TESTPAT builds). A part may use it from its
 * init() until it ends; nothing in it survives a part change.
 * Size: RAYSCRL needs the most (sh/part_rayscrl.c: 20858 entries of 4
 * bytes, 3 x 5373 entry starts of 2 bytes, then the two logs of changed
 * entries, 2 bytes each, in the rest: 128 KB leaves 3849 each); the K8 test's
 * 64,000-byte source image fits. SDRAM use 2026-12-05: .data + .bss about
 * 188 KB with 112 KB here, the master stack starts at 0x0603F000.
 */
#ifndef WORK_H
#define WORK_H

#include "hw.h"

#define PART_WORK_BYTES  (128 * 1024)
extern u32 part_work[PART_WORK_BYTES / 4];

#endif
