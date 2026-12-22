#ifndef VGA_GFX4BPP_H
#define VGA_GFX4BPP_H

#include <stdint.h>
#include "ntsc_font8x8.h"

/* Optional inline 4bpp (2 pixels/byte) drawing helpers. Zero Flash cost if unused. */

static inline void vga_gfx4_clear(uint8_t *fb, uint16_t width_px, uint16_t height_px, uint8_t color) {
    uint8_t packed = (uint8_t)(((color & 0x0Fu) << 4) | (color & 0x0Fu));
    uint32_t bytes = (uint32_t)(width_px >> 1) * (uint32_t)height_px;
    for (uint32_t i = 0; i < bytes; ++i) {
        fb[i] = packed;
    }
}

static inline void vga_gfx4_set_pixel(uint8_t *fb, uint16_t width_px, uint16_t height_px,
                                      uint16_t x, uint16_t y, uint8_t color) {
    if (x >= width_px || y >= height_px) {
        return;
    }
    uint32_t idx = (uint32_t)y * (uint32_t)(width_px >> 1) + (uint32_t)(x >> 1);
    uint8_t c = (uint8_t)(color & 0x0Fu);
    if ((x & 1u) == 0u) {
        fb[idx] = (uint8_t)((fb[idx] & 0x0Fu) | (c << 4));
    } else {
        fb[idx] = (uint8_t)((fb[idx] & 0xF0u) | c);
    }
}

static inline void vga_gfx4_fill_rect(uint8_t *fb, uint16_t width_px, uint16_t height_px,
                                      uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                                      uint8_t color) {
    for (uint16_t dy = 0; dy < h; ++dy) {
        for (uint16_t dx = 0; dx < w; ++dx) {
            vga_gfx4_set_pixel(fb, width_px, height_px,
                               (uint16_t)(x + dx), (uint16_t)(y + dy), color);
        }
    }
}

static inline void vga_gfx4_blit_8x8(uint8_t *fb, uint16_t width_px, uint16_t height_px,
                                     uint16_t x, uint16_t y, char ch, uint8_t fg, uint8_t bg) {
    uint8_t code = (uint8_t)ch & 0x7Fu;
    for (uint8_t r = 0; r < 8u; ++r) {
        uint8_t bits = ntsc_font8x8_rows[r][code];
        for (uint8_t c = 0; c < 8u; ++c) {
            uint8_t col = (bits & (0x80u >> c)) ? fg : bg;
            vga_gfx4_set_pixel(fb, width_px, height_px,
                               (uint16_t)(x + c), (uint16_t)(y + r), col);
        }
    }
}

#endif /* VGA_GFX4BPP_H */
