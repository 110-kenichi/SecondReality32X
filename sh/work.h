/*
 * One SDRAM work area shared by the parts (only one part runs at a time)
 * and the measurement screen (TESTPAT builds). A part may use it from its
 * init() until it ends; nothing in it survives a part change.
 * Size: MNTSCRL needs the most (sh/part_mntscrl.c: its pixel lists and the
 * write log); the K8 test's 64,000-byte source image fits.
 */
#ifndef WORK_H
#define WORK_H

#include "hw.h"

#define PART_WORK_BYTES  (112 * 1024)
extern u32 part_work[PART_WORK_BYTES / 4];

#endif
