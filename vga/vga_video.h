#ifndef VGA_VIDEO_H
#define VGA_VIDEO_H

#include <stdint.h>
#include "vga_config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    VGA_MODE_CALLBACK = 0,
    VGA_MODE_TEXT_16  = 1,
    VGA_MODE_FB_4BPP  = 2,
    VGA_MODE_FB_1BPP  = 3
} vga_mode_t;

typedef enum {
    VGA_LINE_BLANK  = 0,
    VGA_LINE_ACTIVE = 1
} vga_line_kind_t;

/* Framebufferless 16-color callback. Writes width RGBI bytes (0x00..0x0F) into dst. */
typedef void (*vga_scanline_cb_t)(uint8_t *dst, uint16_t y, uint16_t width, void *ctx);

typedef struct {
    vga_mode_t mode;
    uint16_t width;
    uint16_t active_lines;
    uint16_t current_line;
    uint32_t frame_count;
    uint8_t scale_y;
    uint16_t last_src_y;

#if VGA_DOUBLE_BUFFER
    uint8_t line_buf[2][VGA_LINE_BUF_STRIDE] __attribute__((aligned(4)));
#else
    uint8_t line_buf[1][VGA_LINE_BUF_STRIDE] __attribute__((aligned(4)));
#endif
    uint8_t active_buf_idx;

    /* Callback mode state. */
    vga_scanline_cb_t callback;
    void *callback_ctx;

    /* 16-color MS-DOS text state: 2 bytes/cell [char, (bg << 4) | fg]. */
    uint8_t *text_buf;
    uint8_t text_cols;
    uint8_t text_rows;
    uint8_t text_top_row;
    uint8_t cursor_x;
    uint8_t cursor_y;
    uint8_t cursor_color;
    uint8_t cursor_enabled;

    /* 4bpp (2 px/byte) or 1bpp (8 px/byte) framebuffer state. */
    const uint8_t *fb;
    uint16_t fb_stride_bytes;
    uint16_t fb_height;
    uint8_t fb_1bpp_attr;
} vga_video_t;

/* 64-byte nibble-to-byte-mask table and 64-byte color-splat table. */
#if VGA_LUT_IN_SRAM
extern uint32_t vga_nibble_mask_lut[16];
extern uint32_t vga_color_splat_lut[16];
#else
extern const uint32_t vga_nibble_mask_lut[16];
extern const uint32_t vga_color_splat_lut[16];
#endif

void vga_init(vga_video_t *v);
void vga_set_callback_mode(vga_video_t *v, vga_scanline_cb_t cb, void *ctx, uint8_t scale_y);
void vga_set_text16_mode(vga_video_t *v, uint8_t *buf, uint8_t cols, uint8_t rows, uint8_t scale_y);
void vga_set_4bpp_mode(vga_video_t *v, const uint8_t *fb, uint16_t width_px,
                       uint16_t height_px, uint8_t scale_y);
void vga_set_1bpp_mode(vga_video_t *v, const uint8_t *fb, uint16_t width_px,
                       uint16_t height_px, uint8_t scale_y, uint8_t fg_bg_attr);

/* Return 1 when VSYNC output must be driven active LOW for raw_line. */
static inline uint8_t vga_is_vsync_line(uint16_t raw_line) {
    return (raw_line >= VGA_VSYNC_START_LINE && raw_line < VGA_VSYNC_END_LINE) ? 1u : 0u;
}

vga_line_kind_t vga_classify_line(const vga_video_t *v, uint16_t raw_line);

/* Render logical scanline src_y into dst (width + 1 bytes). */
void vga_render_scanline(const vga_video_t *v, uint8_t *dst, uint16_t src_y);

/* Split line step so hardware ISRs start DMA before rendering the next row. */
vga_line_kind_t vga_begin_line(const vga_video_t *v, const uint8_t **out_dma_buf);
void vga_finish_line(vga_video_t *v);
vga_line_kind_t vga_step_line(vga_video_t *v, const uint8_t **out_dma_buf);

/* Portable C scanline kernels (reference for tests and benchmarks). */
void vga_expand_4bpp_c(uint8_t *dst, const uint8_t *src, uint32_t width_bytes);
void vga_render_text16_c(uint8_t *dst, const uint8_t *row_cells,
                         const uint8_t *font_row, uint32_t cols);
void vga_expand_1bpp_c(uint8_t *dst, const uint8_t *src, uint32_t width_bytes,
                       uint32_t fg_bg_attr);

/* Architecture-optimized assembly kernels when linked. */
void vga_expand_4bpp_asm(uint8_t *dst, const uint8_t *src, uint32_t width_bytes);
void vga_render_text16_asm(uint8_t *dst, const uint8_t *row_cells,
                           const uint8_t *font_row, uint32_t cols);
void vga_expand_1bpp_asm(uint8_t *dst, const uint8_t *src, uint32_t width_bytes,
                         uint32_t fg_bg_attr);

#ifdef __cplusplus
}
#endif

#endif /* VGA_VIDEO_H */
