#ifndef NTSC_GFX1BPP_H
#define NTSC_GFX1BPP_H

#include <stdint.h>
#include "ntsc_font8x8.h"

/* Optional minimal 1bpp drawing helpers. Unused inline functions cost 0 bytes. */

static inline void ntsc_gfx_clear(uint8_t *fb, uint16_t width_px, uint16_t height_px, uint8_t color) {
    uint32_t bytes = (uint32_t)(width_px >> 3) * (uint32_t)height_px;
    uint8_t fill = color ? 0xFFu : 0x00u;
    for (uint32_t i = 0; i < bytes; ++i) {
        fb[i] = fill;
    }
}

static inline void ntsc_gfx_set_pixel(uint8_t *fb, uint16_t width_px, uint16_t height_px,
                                      uint16_t x, uint16_t y, uint8_t color) {
    if (x >= width_px || y >= height_px) {
        return;
    }
    uint32_t idx = (uint32_t)y * (uint32_t)(width_px >> 3) + (uint32_t)(x >> 3);
    uint8_t mask = (uint8_t)(0x80u >> (x & 7u));
    if (color) {
        fb[idx] |= mask;
    } else {
        fb[idx] &= (uint8_t)~mask;
    }
}

static inline void ntsc_gfx_hline(uint8_t *fb, uint16_t width_px, uint16_t height_px,
                                  uint16_t x0, uint16_t x1, uint16_t y, uint8_t color) {
    if (y >= height_px || x0 >= width_px) {
        return;
    }
    if (x1 >= width_px) {
        x1 = (uint16_t)(width_px - 1u);
    }
    for (uint16_t x = x0; x <= x1; ++x) {
        ntsc_gfx_set_pixel(fb, width_px, height_px, x, y, color);
    }
}

static inline void ntsc_gfx_vline(uint8_t *fb, uint16_t width_px, uint16_t height_px,
                                  uint16_t x, uint16_t y0, uint16_t y1, uint8_t color) {
    if (x >= width_px || y0 >= height_px) {
        return;
    }
    if (y1 >= height_px) {
        y1 = (uint16_t)(height_px - 1u);
    }
    uint32_t stride = (uint32_t)(width_px >> 3);
    uint8_t mask = (uint8_t)(0x80u >> (x & 7u));
    uint8_t *p = fb + (uint32_t)y0 * stride + (uint32_t)(x >> 3);
    for (uint16_t y = y0; y <= y1; ++y) {
        if (color) {
            *p |= mask;
        } else {
            *p &= (uint8_t)~mask;
        }
        p += stride;
    }
}

static inline void ntsc_gfx_blit_8x8(uint8_t *fb, uint16_t width_px, uint16_t height_px,
                                     uint16_t x, uint16_t y, char ch) {
    uint8_t code = (uint8_t)ch & 0x7Fu;
    if ((x & 7u) == 0u && (uint32_t)x + 8u <= width_px && (uint32_t)y + 8u <= height_px) {
        uint32_t stride = (uint32_t)(width_px >> 3);
        uint8_t *p = fb + (uint32_t)y * stride + (uint32_t)(x >> 3);
        for (uint8_t r = 0; r < 8u; ++r) {
            *p = ntsc_font8x8_rows[r][code];
            p += stride;
        }
        return;
    }
    for (uint8_t r = 0; r < 8u; ++r) {
        uint8_t bits = ntsc_font8x8_rows[r][code];
        for (uint8_t c = 0; c < 8u; ++c) {
            ntsc_gfx_set_pixel(fb, width_px, height_px,
                               (uint16_t)(x + c), (uint16_t)(y + r),
                               (bits & (0x80u >> c)) ? 1u : 0u);
        }
    }
}

#endif /* NTSC_GFX1BPP_H */
