#include "hw.h"
extern u8 *host_back;
#define IMG_LINE(y) ((volatile u8 *)host_back + (y) * 320)
void video_flip_request(void); void video_flip_wait(void); void video_flip(void);
static inline void video_set_border(u8 c) { (void)c; }
static inline void video_set_palette(const u16 *p, int a, int b) { (void)p; (void)a; (void)b; }
