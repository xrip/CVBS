#ifndef NTSC_FONT8X8_H
#define NTSC_FONT8X8_H

#include <stdint.h>

/*
 * Row-transposed 8x8 monochrome bitmap font in Flash (1024 bytes).
 * Layout: ntsc_font8x8_rows[row][code] where row is 0..7 and code is 0..127.
 * Computing font_row = ntsc_font8x8_rows[y & 7] once per scanline removes
 * per-character multiply/shift inside the hot loop.
 */
extern const uint8_t ntsc_font8x8_rows[8][128];

#endif /* NTSC_FONT8X8_H */
