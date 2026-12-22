#include "ntsc_video.h"
#include "ntsc_font8x8.h"

#define PACK4(b0, b1, b2, b3) \
    ((uint32_t)(b0) | ((uint32_t)(b1) << 8) | ((uint32_t)(b2) << 16) | ((uint32_t)(b3) << 24))

#define B NTSC_DUTY_BLACK
#define W NTSC_DUTY_WHITE

/* Bit 3 of nibble is leftmost pixel (byte 0 in little-endian store). */
#if NTSC_LUT_IN_SRAM
uint32_t ntsc_nibble_lut[16] __attribute__((aligned(4))) = {
#else
const uint32_t ntsc_nibble_lut[16] __attribute__((aligned(4))) = {
#endif
    PACK4(B, B, B, B), PACK4(B, B, B, W), PACK4(B, B, W, B), PACK4(B, B, W, W),
    PACK4(B, W, B, B), PACK4(B, W, B, W), PACK4(B, W, W, B), PACK4(B, W, W, W),
    PACK4(W, B, B, B), PACK4(W, B, B, W), PACK4(W, B, W, B), PACK4(W, B, W, W),
    PACK4(W, W, B, B), PACK4(W, W, B, W), PACK4(W, W, W, B), PACK4(W, W, W, W)
};

#undef B
#undef W
#undef PACK4

static void fill_black_line(uint8_t *dst, uint16_t width) {
    uint32_t *d32 = (uint32_t *)dst;
    uint32_t black4 = ntsc_nibble_lut[0];
    uint16_t words = (uint16_t)(width >> 2);
    for (uint16_t i = 0; i < words; ++i) {
        d32[i] = black4;
    }
    dst[width] = (uint8_t)NTSC_DUTY_BLACK;
}

void ntsc_init(ntsc_video_t *v) {
    v->mode = NTSC_MODE_CALLBACK;
    v->width = NTSC_WIDTH;
    v->active_lines = NTSC_ACTIVE_LINES;
    v->current_line = 0;
    v->frame_count = 0;
    v->active_buf_idx = 0;
    v->callback = 0;
    v->callback_ctx = 0;
    v->text_buf = 0;
    v->text_cols = 0;
    v->text_rows = 0;
    v->text_top_row = 0;
    v->cursor_x = 0;
    v->cursor_y = 0;
    v->cursor_enabled = 0;
    v->fb_1bpp = 0;
    v->fb_stride_bytes = 0;
    v->fb_height = 0;
    v->fb_last_src_y = 0xFFFFu;
    v->fb_scale_y = 1;

    fill_black_line(v->line_buf[0], v->width);
#if NTSC_DOUBLE_BUFFER
    fill_black_line(v->line_buf[1], v->width);
#endif
}

void ntsc_set_callback_mode(ntsc_video_t *v, ntsc_scanline_cb_t cb, void *ctx) {
    v->callback = cb;
    v->callback_ctx = ctx;
    v->mode = NTSC_MODE_CALLBACK;
}

void ntsc_set_text1b_mode(ntsc_video_t *v, uint8_t *buf, uint8_t cols, uint8_t rows) {
    v->text_buf = buf;
    v->text_cols = cols;
    v->text_rows = rows;
    v->text_top_row = 0;
    v->mode = NTSC_MODE_TEXT_1B;
}

void ntsc_set_text2b_mode(ntsc_video_t *v, uint8_t *buf, uint8_t cols, uint8_t rows) {
    v->text_buf = buf;
    v->text_cols = cols;
    v->text_rows = rows;
    v->text_top_row = 0;
    v->mode = NTSC_MODE_TEXT_2B;
}

void ntsc_set_1bpp_mode(ntsc_video_t *v, const uint8_t *fb, uint16_t width_px,
                        uint16_t height_px, uint8_t scale_y) {
    v->fb_1bpp = fb;
    v->fb_stride_bytes = (uint16_t)(width_px >> 3);
    v->fb_height = height_px;
    v->fb_last_src_y = 0xFFFFu;
    v->fb_scale_y = (scale_y == 0u) ? 1u : scale_y;
    v->mode = NTSC_MODE_FB_1BPP;
}

static uint16_t fb_src_row(uint16_t y, uint8_t scale_y) {
    if (scale_y <= 1u) {
        return y;
    }
    if (scale_y == 2u) {
        return (uint16_t)(y >> 1);
    }
    if (scale_y == 4u) {
        return (uint16_t)(y >> 2);
    }
    /* Avoid libgcc software division on RV32EC and Cortex-M0. */
    uint16_t rem = y;
    uint16_t q = 0u;
    while (rem >= scale_y) {
        rem = (uint16_t)(rem - scale_y);
        q++;
    }
    return q;
}

ntsc_line_kind_t ntsc_classify_line(const ntsc_video_t *v, uint16_t raw_line) {
    if (raw_line < NTSC_VSYNC_LINES) {
        return NTSC_LINE_VSYNC;
    }
    if (raw_line >= NTSC_FIRST_ACTIVE_LINE &&
        raw_line < (uint16_t)(NTSC_FIRST_ACTIVE_LINE + v->active_lines)) {
        return NTSC_LINE_ACTIVE;
    }
    return NTSC_LINE_BLANK;
}

void ntsc_expand_1bpp_c(uint8_t *dst, const uint8_t *src, uint32_t width_bytes,
                        const uint32_t *lut) {
    uint32_t *d32 = (uint32_t *)dst;
    while (width_bytes != 0u) {
        uint32_t b = *src++;
        d32[0] = lut[b >> 4];
        d32[1] = lut[b & 0x0Fu];
        d32 += 2;
        --width_bytes;
    }
}

void ntsc_render_text1b_c(uint8_t *dst, const uint8_t *row_cells,
                          const uint8_t *font_row, uint32_t cols) {
    uint32_t *d32 = (uint32_t *)dst;
    const uint32_t *lut = ntsc_nibble_lut;
    while (cols != 0u) {
        int32_t cell = (int8_t)(*row_cells++);
        /* Sign extension of bit 7 builds a branchless invert mask. */
        uint32_t inv_mask = (uint32_t)(cell >> 31);
        uint32_t glyph = font_row[(uint32_t)cell & 0x7Fu] ^ inv_mask;
        d32[0] = lut[(glyph >> 4) & 0x0Fu];
        d32[1] = lut[glyph & 0x0Fu];
        d32 += 2;
        --cols;
    }
}

void ntsc_render_text2b_c(uint8_t *dst, const uint8_t *row_cells,
                          const uint8_t *font_row, uint32_t cols_and_flags) {
    uint32_t *d32 = (uint32_t *)dst;
    const uint32_t *lut = ntsc_nibble_lut;
    uint32_t cols = cols_and_flags & 0xFFFFu;
    uint32_t underline_row = (cols_and_flags & NTSC_TEXT2B_UNDERLINE_ROW) ? NTSC_ATTR_UNDERLINE : 0u;
    uint32_t blink_hide = (cols_and_flags & NTSC_TEXT2B_BLINK_HIDE) ? NTSC_ATTR_BLINK : 0u;

    while (cols != 0u) {
        uint32_t ch = row_cells[0] & 0x7Fu;
        uint32_t attr = row_cells[1];
        row_cells += 2;

        uint32_t glyph = font_row[ch];
        if (attr & blink_hide) {
            glyph = 0u;
        }
        if (attr & underline_row) {
            glyph = 0xFFu;
        }
        if (attr & NTSC_ATTR_INVERT) {
            glyph ^= 0xFFu;
        }

        d32[0] = lut[(glyph >> 4) & 0x0Fu];
        d32[1] = lut[glyph & 0x0Fu];
        d32 += 2;
        --cols;
    }
}

static void apply_cursor_overlay(const ntsc_video_t *v, uint8_t *dst, uint16_t y) {
    if (!v->cursor_enabled) {
        return;
    }
    if ((v->frame_count >> NTSC_BLINK_SHIFT) & 1u) {
        return;
    }
    uint16_t text_row = (uint16_t)(y >> 3);
    uint16_t glyph_row = (uint16_t)(y & 7u);
    /* Draw a 2-line bottom underline cursor on rows 6 and 7. */
    if (text_row == v->cursor_y && glyph_row >= 6u && v->cursor_x < v->text_cols) {
        uint32_t *d32 = (uint32_t *)(dst + ((uint32_t)v->cursor_x << 3));
        uint32_t white4 = ntsc_nibble_lut[15];
        d32[0] = white4;
        d32[1] = white4;
    }
}

void ntsc_render_scanline(const ntsc_video_t *v, uint8_t *dst, uint16_t y) {
    uint32_t max_bytes = (uint32_t)(v->width >> 3);

    switch (v->mode) {
    case NTSC_MODE_CALLBACK:
        if (v->callback != 0) {
            v->callback(dst, y, v->width, v->callback_ctx);
        } else {
            fill_black_line(dst, v->width);
        }
        break;

    case NTSC_MODE_TEXT_1B: {
        uint32_t row = (uint32_t)(y >> 3);
        if (v->text_buf == 0 || row >= v->text_rows) {
            fill_black_line(dst, v->width);
            break;
        }
        uint32_t phys_row = row + v->text_top_row;
        if (phys_row >= v->text_rows) {
            phys_row -= v->text_rows;
        }
        uint32_t cols = (v->text_cols < max_bytes) ? v->text_cols : max_bytes;
        const uint8_t *row_cells = v->text_buf + phys_row * v->text_cols;
        const uint8_t *font_row = ntsc_font8x8_rows[y & 7u];
#if NTSC_USE_ASM
        ntsc_render_text1b_asm(dst, row_cells, font_row, cols);
#else
        ntsc_render_text1b_c(dst, row_cells, font_row, cols);
#endif
        if (cols < max_bytes) {
            fill_black_line(dst + (cols << 3), (uint16_t)((max_bytes - cols) << 3));
        }
        apply_cursor_overlay(v, dst, y);
        break;
    }

    case NTSC_MODE_TEXT_2B: {
        uint32_t row = (uint32_t)(y >> 3);
        if (v->text_buf == 0 || row >= v->text_rows) {
            fill_black_line(dst, v->width);
            break;
        }
        uint32_t phys_row = row + v->text_top_row;
        if (phys_row >= v->text_rows) {
            phys_row -= v->text_rows;
        }
        uint32_t cols = (v->text_cols < max_bytes) ? v->text_cols : max_bytes;
        const uint8_t *row_cells = v->text_buf + (phys_row * v->text_cols * 2u);
        const uint8_t *font_row = ntsc_font8x8_rows[y & 7u];
        uint32_t flags = cols;
        if ((y & 7u) == 7u) {
            flags |= NTSC_TEXT2B_UNDERLINE_ROW;
        }
        if ((v->frame_count >> NTSC_BLINK_SHIFT) & 1u) {
            flags |= NTSC_TEXT2B_BLINK_HIDE;
        }
#if NTSC_USE_ASM
        ntsc_render_text2b_asm(dst, row_cells, font_row, flags);
#else
        ntsc_render_text2b_c(dst, row_cells, font_row, flags);
#endif
        if (cols < max_bytes) {
            fill_black_line(dst + (cols << 3), (uint16_t)((max_bytes - cols) << 3));
        }
        apply_cursor_overlay(v, dst, y);
        break;
    }

    case NTSC_MODE_FB_1BPP: {
        uint32_t src_y = fb_src_row(y, v->fb_scale_y);
        if (v->fb_1bpp == 0 || src_y >= v->fb_height) {
            fill_black_line(dst, v->width);
            break;
        }
        uint32_t bytes = (v->fb_stride_bytes < max_bytes) ? v->fb_stride_bytes : max_bytes;
        const uint8_t *src = v->fb_1bpp + src_y * v->fb_stride_bytes;
#if NTSC_USE_ASM
        ntsc_expand_1bpp_asm(dst, src, bytes, ntsc_nibble_lut);
#else
        ntsc_expand_1bpp_c(dst, src, bytes, ntsc_nibble_lut);
#endif
        if (bytes < max_bytes) {
            fill_black_line(dst + (bytes << 3), (uint16_t)((max_bytes - bytes) << 3));
        }
        break;
    }
    }

    /* Guarantee trailing black level when DMA finishes the line. */
    dst[v->width] = (uint8_t)NTSC_DUTY_BLACK;
}

ntsc_line_kind_t ntsc_begin_line(const ntsc_video_t *v, const uint8_t **out_dma_buf) {
    uint16_t raw_line = v->current_line;
    ntsc_line_kind_t kind = ntsc_classify_line(v, raw_line);

    if (kind == NTSC_LINE_ACTIVE) {
        if (out_dma_buf != 0) {
#if NTSC_DOUBLE_BUFFER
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

void ntsc_finish_line(ntsc_video_t *v) {
    uint16_t raw_line = v->current_line;
    ntsc_line_kind_t kind = ntsc_classify_line(v, raw_line);

    if (kind == NTSC_LINE_ACTIVE) {
        uint16_t next_active_y = (uint16_t)(raw_line - NTSC_FIRST_ACTIVE_LINE + 1u);
        if (next_active_y < v->active_lines) {
            uint8_t need_render = 1u;
            if (v->mode == NTSC_MODE_FB_1BPP && v->fb_scale_y > 1u) {
                uint16_t next_src_y = fb_src_row(next_active_y, v->fb_scale_y);
                /* Reuse the current duty buffer on repeated vertical lines. */
                need_render = (next_src_y != v->fb_last_src_y) ? 1u : 0u;
                v->fb_last_src_y = next_src_y;
            }
            if (need_render) {
#if NTSC_DOUBLE_BUFFER
                uint8_t next_buf = (uint8_t)(v->active_buf_idx ^ 1u);
                ntsc_render_scanline(v, v->line_buf[next_buf], next_active_y);
                v->active_buf_idx = next_buf;
#else
                ntsc_render_scanline(v, v->line_buf[0], next_active_y);
#endif
            }
        }
    } else if (raw_line == (uint16_t)(NTSC_FIRST_ACTIVE_LINE - 1u)) {
        /* Pre-render scanline 0 on the blanking line before active video. */
        v->active_buf_idx = 0;
        v->fb_last_src_y = 0u;
        ntsc_render_scanline(v, v->line_buf[0], 0u);
    }

    raw_line++;
    if (raw_line >= NTSC_TOTAL_LINES) {
        raw_line = 0;
        v->frame_count++;
    }
    v->current_line = raw_line;
}

ntsc_line_kind_t ntsc_step_line(ntsc_video_t *v, const uint8_t **out_dma_buf) {
    ntsc_line_kind_t kind = ntsc_begin_line(v, out_dma_buf);
    ntsc_finish_line(v);
    return kind;
}
