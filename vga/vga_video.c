#include "vga_video.h"
#include "ntsc_font8x8.h"

#define MASK4(b0, b1, b2, b3) \
    ((uint32_t)(b0) | ((uint32_t)(b1) << 8) | ((uint32_t)(b2) << 16) | ((uint32_t)(b3) << 24))

#define Z 0x00u
#define F 0xFFu

/* Bit 3 of nibble is leftmost pixel (byte 0 in little-endian store). */
#if VGA_LUT_IN_SRAM
uint32_t vga_nibble_mask_lut[16] __attribute__((aligned(4))) = {
#else
const uint32_t vga_nibble_mask_lut[16] __attribute__((aligned(4))) = {
#endif
    MASK4(Z, Z, Z, Z), MASK4(Z, Z, Z, F), MASK4(Z, Z, F, Z), MASK4(Z, Z, F, F),
    MASK4(Z, F, Z, Z), MASK4(Z, F, Z, F), MASK4(Z, F, F, Z), MASK4(Z, F, F, F),
    MASK4(F, Z, Z, Z), MASK4(F, Z, Z, F), MASK4(F, Z, F, Z), MASK4(F, Z, F, F),
    MASK4(F, F, Z, Z), MASK4(F, F, Z, F), MASK4(F, F, F, Z), MASK4(F, F, F, F)
};

#undef Z
#undef F
#undef MASK4

#define SPLAT4(c) (0x01010101u * (uint32_t)(c))

#if VGA_LUT_IN_SRAM
uint32_t vga_color_splat_lut[16] __attribute__((aligned(4))) = {
#else
const uint32_t vga_color_splat_lut[16] __attribute__((aligned(4))) = {
#endif
    SPLAT4(0),  SPLAT4(1),  SPLAT4(2),  SPLAT4(3),
    SPLAT4(4),  SPLAT4(5),  SPLAT4(6),  SPLAT4(7),
    SPLAT4(8),  SPLAT4(9),  SPLAT4(10), SPLAT4(11),
    SPLAT4(12), SPLAT4(13), SPLAT4(14), SPLAT4(15)
};

#undef SPLAT4

static void fill_black_line(uint8_t *dst, uint16_t width) {
    uint32_t *d32 = (uint32_t *)dst;
    uint16_t words = (uint16_t)(width >> 2);
    for (uint16_t i = 0; i < words; ++i) {
        d32[i] = 0u;
    }
    dst[width] = 0u;
}

static uint16_t scale_src_row(uint16_t y, uint8_t scale_y) {
    if (scale_y <= 1u) {
        return y;
    }
    if (scale_y == 2u) {
        return (uint16_t)(y >> 1);
    }
    if (scale_y == 4u) {
        return (uint16_t)(y >> 2);
    }
    if (scale_y == 8u) {
        return (uint16_t)(y >> 3);
    }
    uint16_t rem = y;
    uint16_t q = 0u;
    while (rem >= scale_y) {
        rem = (uint16_t)(rem - scale_y);
        q++;
    }
    return q;
}

void vga_init(vga_video_t *v) {
    v->mode = VGA_MODE_CALLBACK;
    v->width = VGA_WIDTH;
    v->active_lines = VGA_ACTIVE_LINES;
    v->current_line = 0;
    v->frame_count = 0;
    v->scale_y = 2u;
    v->last_src_y = 0xFFFFu;
    v->active_buf_idx = 0;
    v->callback = 0;
    v->callback_ctx = 0;
    v->text_buf = 0;
    v->text_cols = 0;
    v->text_rows = 0;
    v->text_top_row = 0;
    v->cursor_x = 0;
    v->cursor_y = 0;
    v->cursor_color = VGA_WHITE;
    v->cursor_enabled = 0;
    v->fb = 0;
    v->fb_stride_bytes = 0;
    v->fb_height = 0;
    v->fb_1bpp_attr = VGA_ATTR(VGA_WHITE, VGA_BLACK);

    fill_black_line(v->line_buf[0], v->width);
#if VGA_DOUBLE_BUFFER
    fill_black_line(v->line_buf[1], v->width);
#endif
}

void vga_set_callback_mode(vga_video_t *v, vga_scanline_cb_t cb, void *ctx, uint8_t scale_y) {
    v->callback = cb;
    v->callback_ctx = ctx;
    v->scale_y = (scale_y == 0u) ? 1u : scale_y;
    v->last_src_y = 0xFFFFu;
    v->mode = VGA_MODE_CALLBACK;
}

void vga_set_text16_mode(vga_video_t *v, uint8_t *buf, uint8_t cols, uint8_t rows, uint8_t scale_y) {
    v->text_buf = buf;
    v->text_cols = cols;
    v->text_rows = rows;
    v->text_top_row = 0;
    v->scale_y = (scale_y == 0u) ? 1u : scale_y;
    v->last_src_y = 0xFFFFu;
    v->mode = VGA_MODE_TEXT_16;
}

void vga_set_4bpp_mode(vga_video_t *v, const uint8_t *fb, uint16_t width_px,
                       uint16_t height_px, uint8_t scale_y) {
    v->fb = fb;
    v->fb_stride_bytes = (uint16_t)(width_px >> 1);
    v->fb_height = height_px;
    v->scale_y = (scale_y == 0u) ? 1u : scale_y;
    v->last_src_y = 0xFFFFu;
    v->mode = VGA_MODE_FB_4BPP;
}

void vga_set_1bpp_mode(vga_video_t *v, const uint8_t *fb, uint16_t width_px,
                       uint16_t height_px, uint8_t scale_y, uint8_t fg_bg_attr) {
    v->fb = fb;
    v->fb_stride_bytes = (uint16_t)(width_px >> 3);
    v->fb_height = height_px;
    v->scale_y = (scale_y == 0u) ? 1u : scale_y;
    v->fb_1bpp_attr = fg_bg_attr;
    v->last_src_y = 0xFFFFu;
    v->mode = VGA_MODE_FB_1BPP;
}

vga_line_kind_t vga_classify_line(const vga_video_t *v, uint16_t raw_line) {
    if (raw_line >= VGA_FIRST_ACTIVE_LINE &&
        raw_line < (uint16_t)(VGA_FIRST_ACTIVE_LINE + v->active_lines)) {
        return VGA_LINE_ACTIVE;
    }
    return VGA_LINE_BLANK;
}

void vga_expand_4bpp_c(uint8_t *dst, const uint8_t *src, uint32_t width_bytes) {
    while (width_bytes != 0u) {
        uint8_t b = *src++;
        dst[0] = (uint8_t)(b >> 4);
        dst[1] = (uint8_t)(b & 0x0Fu);
        dst += 2;
        --width_bytes;
    }
}

void vga_render_text16_c(uint8_t *dst, const uint8_t *row_cells,
                         const uint8_t *font_row, uint32_t cols) {
    uint32_t *d32 = (uint32_t *)dst;
    const uint32_t *masks = vga_nibble_mask_lut;
    const uint32_t *splat = vga_color_splat_lut;

    while (cols != 0u) {
        uint32_t ch = row_cells[0] & 0x7Fu;
        uint32_t attr = row_cells[1];
        row_cells += 2;

        uint32_t fg4 = splat[attr & 0x0Fu];
        uint32_t bg4 = splat[attr >> 4];
        uint32_t diff4 = fg4 ^ bg4;
        uint32_t glyph = font_row[ch];

        d32[0] = (masks[glyph >> 4] & diff4) ^ bg4;
        d32[1] = (masks[glyph & 0x0Fu] & diff4) ^ bg4;
        d32 += 2;
        --cols;
    }
}

void vga_expand_1bpp_c(uint8_t *dst, const uint8_t *src, uint32_t width_bytes,
                       uint32_t fg_bg_attr) {
    uint32_t *d32 = (uint32_t *)dst;
    const uint32_t *masks = vga_nibble_mask_lut;
    uint32_t fg4 = vga_color_splat_lut[fg_bg_attr & 0x0Fu];
    uint32_t bg4 = vga_color_splat_lut[(fg_bg_attr >> 4) & 0x0Fu];
    uint32_t diff4 = fg4 ^ bg4;

    while (width_bytes != 0u) {
        uint32_t b = *src++;
        d32[0] = (masks[b >> 4] & diff4) ^ bg4;
        d32[1] = (masks[b & 0x0Fu] & diff4) ^ bg4;
        d32 += 2;
        --width_bytes;
    }
}

static void apply_cursor_overlay(const vga_video_t *v, uint8_t *dst, uint16_t src_y) {
    if (!v->cursor_enabled) {
        return;
    }
    if ((v->frame_count >> VGA_BLINK_SHIFT) & 1u) {
        return;
    }
    uint16_t text_row = (uint16_t)(src_y >> 3);
    uint16_t glyph_row = (uint16_t)(src_y & 7u);
    if (text_row == v->cursor_y && glyph_row >= 6u && v->cursor_x < v->text_cols) {
        uint32_t *d32 = (uint32_t *)(dst + ((uint32_t)v->cursor_x << 3));
        uint32_t c4 = vga_color_splat_lut[v->cursor_color & 0x0Fu];
        d32[0] = c4;
        d32[1] = c4;
    }
}

void vga_render_scanline(const vga_video_t *v, uint8_t *dst, uint16_t src_y) {
    switch (v->mode) {
    case VGA_MODE_CALLBACK:
        if (v->callback != 0) {
            v->callback(dst, src_y, v->width, v->callback_ctx);
        } else {
            fill_black_line(dst, v->width);
        }
        break;

    case VGA_MODE_TEXT_16: {
        uint32_t row = (uint32_t)(src_y >> 3);
        uint32_t max_cols = (uint32_t)(v->width >> 3);
        if (v->text_buf == 0 || row >= v->text_rows) {
            fill_black_line(dst, v->width);
            break;
        }
        uint32_t phys_row = row + v->text_top_row;
        if (phys_row >= v->text_rows) {
            phys_row -= v->text_rows;
        }
        uint32_t cols = (v->text_cols < max_cols) ? v->text_cols : max_cols;
        const uint8_t *row_cells = v->text_buf + (phys_row * v->text_cols * 2u);
        const uint8_t *font_row = ntsc_font8x8_rows[src_y & 7u];
#if VGA_USE_ASM
        vga_render_text16_asm(dst, row_cells, font_row, cols);
#else
        vga_render_text16_c(dst, row_cells, font_row, cols);
#endif
        if (cols < max_cols) {
            fill_black_line(dst + (cols << 3), (uint16_t)((max_cols - cols) << 3));
        }
        apply_cursor_overlay(v, dst, src_y);
        break;
    }

    case VGA_MODE_FB_4BPP: {
        uint32_t max_bytes = (uint32_t)(v->width >> 1);
        if (v->fb == 0 || src_y >= v->fb_height) {
            fill_black_line(dst, v->width);
            break;
        }
        uint32_t bytes = (v->fb_stride_bytes < max_bytes) ? v->fb_stride_bytes : max_bytes;
        const uint8_t *src = v->fb + (uint32_t)src_y * v->fb_stride_bytes;
#if VGA_USE_ASM
        vga_expand_4bpp_asm(dst, src, bytes);
#else
        vga_expand_4bpp_c(dst, src, bytes);
#endif
        if (bytes < max_bytes) {
            fill_black_line(dst + (bytes << 1), (uint16_t)((max_bytes - bytes) << 1));
        }
        break;
    }

    case VGA_MODE_FB_1BPP: {
        uint32_t max_bytes = (uint32_t)(v->width >> 3);
        if (v->fb == 0 || src_y >= v->fb_height) {
            fill_black_line(dst, v->width);
            break;
        }
        uint32_t bytes = (v->fb_stride_bytes < max_bytes) ? v->fb_stride_bytes : max_bytes;
        const uint8_t *src = v->fb + (uint32_t)src_y * v->fb_stride_bytes;
#if VGA_USE_ASM
        vga_expand_1bpp_asm(dst, src, bytes, v->fb_1bpp_attr);
#else
        vga_expand_1bpp_c(dst, src, bytes, v->fb_1bpp_attr);
#endif
        if (bytes < max_bytes) {
            fill_black_line(dst + (bytes << 3), (uint16_t)((max_bytes - bytes) << 3));
        }
        break;
    }
    }

    /* Trailing 0x00 byte blanks RGBI pins after DMA finishes the active line. */
    dst[v->width] = 0u;
}

vga_line_kind_t vga_begin_line(const vga_video_t *v, const uint8_t **out_dma_buf) {
    uint16_t raw_line = v->current_line;
    vga_line_kind_t kind = vga_classify_line(v, raw_line);

    if (kind == VGA_LINE_ACTIVE) {
        if (out_dma_buf != 0) {
#if VGA_DOUBLE_BUFFER
            *out_dma_buf = v->line_buf[v->active_buf_idx];
#else
            *out_dma_buf = v->line_buf[0];
#endif
        }
    } else if (out_dma_buf != 0) {
        *out_dma_buf = 0;
    }
    return kind;
}

void vga_finish_line(vga_video_t *v) {
    uint16_t raw_line = v->current_line;
    vga_line_kind_t kind = vga_classify_line(v, raw_line);

    if (kind == VGA_LINE_ACTIVE) {
        uint16_t next_active_y = (uint16_t)(raw_line - VGA_FIRST_ACTIVE_LINE + 1u);
        if (next_active_y < v->active_lines) {
            uint16_t next_src_y = scale_src_row(next_active_y, v->scale_y);
            /* Reuse the current buffer across repeated vertical VGA lines. */
            if (next_src_y != v->last_src_y) {
                v->last_src_y = next_src_y;
#if VGA_DOUBLE_BUFFER
                uint8_t next_buf = (uint8_t)(v->active_buf_idx ^ 1u);
                vga_render_scanline(v, v->line_buf[next_buf], next_src_y);
                v->active_buf_idx = next_buf;
#else
                vga_render_scanline(v, v->line_buf[0], next_src_y);
#endif
            }
        }
    } else if (raw_line == (uint16_t)(VGA_FIRST_ACTIVE_LINE - 1u)) {
        /* Pre-render logical row 0 on the blanking line before active video. */
        v->active_buf_idx = 0;
        v->last_src_y = 0u;
        vga_render_scanline(v, v->line_buf[0], 0u);
    }

    raw_line++;
    if (raw_line >= VGA_TOTAL_LINES) {
        raw_line = 0;
        v->frame_count++;
    }
    v->current_line = raw_line;
}

vga_line_kind_t vga_step_line(vga_video_t *v, const uint8_t **out_dma_buf) {
    vga_line_kind_t kind = vga_begin_line(v, out_dma_buf);
    vga_finish_line(v);
    return kind;
}
