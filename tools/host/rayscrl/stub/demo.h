#include "hw.h"
void mntscrl_slave(u32 kind, u32 a, const void *b, u32 seq);
void rayscrl_slave(u32 kind, u32 a, const void *b, u32 seq);
const u8 *demo_data(u32 index, u32 *size);
extern u8 demo_dac[768];
static inline void demo_dac_upload(void) {}
int demo_musplus(void);
int demo_musplus_reached(int *armed, int lo);
void demo_draw_picture(const u8 *pixels);
u32 demo_mus_pos(void);
