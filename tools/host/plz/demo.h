#ifndef DEMO_H
#define DEMO_H
#include "hw.h"
const u8 *demo_data(u32 index, u32 *size);
int demo_musplus(void);
int demo_musplus_reached(int *armed, int lo);
extern u8 demo_dac[768];
#endif
