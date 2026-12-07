#ifndef TEXT_H
#define TEXT_H

#include "hw.h"

#define PAL_TEXT_FG  1
#define PAL_TEXT_BG  2

/* 5x7 glyphs drawn at 2x in 12x18 cells (TEXT_CW x TEXT_CH) into the back
 * buffer image; x must be a multiple of 4. Only the characters the
 * measurement screen needs. */
#define TEXT_CW 12
#define TEXT_CH 18
void text_draw(int x, int y, const char *s);
/* colours text_draw uses (default PAL_TEXT_FG / PAL_TEXT_BG) */
void text_colors(u32 fg, u32 bg);
char *text_udec(char *p, u32 v, int width);   /* zero padded if width > 0 */
char *text_str(char *p, const char *s);

#endif
