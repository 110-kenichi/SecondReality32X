#ifndef SHARED_H
#define SHARED_H
#include "hw.h"
typedef struct { u32 s_tick_count, s_mix_late, s_underruns; } shared_block;
extern shared_block g_shared;
#define SHARED (&g_shared)
#endif
