#ifndef JOB_H
#define JOB_H
#include "hw.h"
enum { JOB_PURGE = 1, JOB_MNT_SCR, JOB_MNT_REPLAY, JOB_MNT_MARK, JOB_RAY_SCR, JOB_RAY_REPLAY, JOB_RAY_MARK };
void host_post(u32 kind, u32 a, const void *b, u32 seq);
static u32 hseq;
static inline u32 job_next(void) { return hseq + 1; }
static inline void job_post(u32 kind, u32 a, const void *b) { hseq++; if (kind != JOB_PURGE) host_post(kind, a, b, hseq); }
static inline void job_wait(void) {}
static inline u32 job_slave_ticks(void) { return 0; }
#endif
