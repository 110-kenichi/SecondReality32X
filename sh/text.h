#ifndef TEXT_H
#define TEXT_H

#include "hw.h"

#define PAL_TEXT_FG  1
#define PAL_TEXT_BG  2

/* 5x7 glyphs in 6x9 cells, drawn into the back buffer image (cell row y in
 * image lines). Only the characters the measurement screen needs. */
void text_draw(int x, int y, const char *s);
char *text_udec(char *p, u32 v, int width);   /* zero padded if width > 0 */
char *text_str(char *p, const char *s);

#endif
