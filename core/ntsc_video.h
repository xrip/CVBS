#ifndef NTSC_VIDEO_H
#define NTSC_VIDEO_H

#include <stdint.h>
#include "ntsc_config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NTSC_MODE_CALLBACK = 0,
    NTSC_MODE_TEXT_1B  = 1,
    NTSC_MODE_TEXT_2B  = 2,
    NTSC_MODE_FB_1BPP  = 3
} ntsc_mode_t;

typedef enum {
    NTSC_LINE_VSYNC  = 0,
    NTSC_LINE_BLANK  = 1,
    NTSC_LINE_ACTIVE = 2
} ntsc_line_kind_t;

/* Attribute flags for 2-byte MS-DOS text cells. */
#define NTSC_ATTR_INVERT    0x01u
#define NTSC_ATTR_UNDERLINE 0x02u
#define NTSC_ATTR_BLINK     0x04u

/* Bit 7 of a 1-byte text cell inverts the glyph. */
#define NTSC_CELL1B_INVERT  0x80u

/* Packed flag bits for ntsc_render_text2b cols_and_flags parameter. */
#define NTSC_TEXT2B_UNDERLINE_ROW (1u << 16)
#define NTSC_TEXT2B_BLINK_HIDE    (1u << 17)

/* Framebufferless scanline callback. Writes width PWM duty bytes into dst. */
typedef void (*ntsc_scanline_cb_t)(uint8_t *dst, uint16_t y, uint16_t width, void *ctx);

typedef struct {
    ntsc_mode_t mode;
    uint16_t width;
    uint16_t active_lines;
    uint16_t current_line;
    uint32_t frame_count;

    /* Ping-pong or single-line PWM duty buffer. Each line ends with BLACK. */
#if NTSC_DOUBLE_BUFFER
    uint8_t line_buf[2][NTSC_LINE_BUF_STRIDE] __attribute__((aligned(4)));
#else
    uint8_t line_buf[1][NTSC_LINE_BUF_STRIDE] __attribute__((aligned(4)));
#endif
    uint8_t active_buf_idx;

    /* Callback mode state. */
    ntsc_scanline_cb_t callback;
    void *callback_ctx;

    /* Text mode state (1-byte or 2-byte cells). */
    uint8_t *text_buf;
    uint8_t text_cols;
    uint8_t text_rows;
    uint8_t text_top_row;
    uint8_t cursor_x;
    uint8_t cursor_y;
    uint8_t cursor_enabled;

    /* 1bpp framebuffer state. */
    const uint8_t *fb_1bpp;
    uint16_t fb_stride_bytes;
    uint16_t fb_height;
    uint16_t fb_last_src_y;
    uint8_t fb_scale_y;
} ntsc_video_t;

/* 64-byte nibble-to-PWM-duty lookup table (4 pixels per 32-bit word). */
#if NTSC_LUT_IN_SRAM
extern uint32_t ntsc_nibble_lut[16];
#else
extern const uint32_t ntsc_nibble_lut[16];
#endif

void ntsc_init(ntsc_video_t *v);
void ntsc_set_callback_mode(ntsc_video_t *v, ntsc_scanline_cb_t cb, void *ctx);
void ntsc_set_text1b_mode(ntsc_video_t *v, uint8_t *buf, uint8_t cols, uint8_t rows);
void ntsc_set_text2b_mode(ntsc_video_t *v, uint8_t *buf, uint8_t cols, uint8_t rows);
void ntsc_set_1bpp_mode(ntsc_video_t *v, const uint8_t *fb, uint16_t width_px,
                        uint16_t height_px, uint8_t scale_y);

/* Return the signal type for a raw frame line (0..NTSC_TOTAL_LINES-1). */
ntsc_line_kind_t ntsc_classify_line(const ntsc_video_t *v, uint16_t raw_line);

/* Render active scanline y (0..active_lines-1) into dst (width + 1 bytes). */
void ntsc_render_scanline(const ntsc_video_t *v, uint8_t *dst, uint16_t y);

/* Split line step so hardware ISRs start DMA before rendering line N+1. */
ntsc_line_kind_t ntsc_begin_line(const ntsc_video_t *v, const uint8_t **out_dma_buf);
void ntsc_finish_line(ntsc_video_t *v);

/* Advance one raw frame line and prepare the next line buffer if needed. */
ntsc_line_kind_t ntsc_step_line(ntsc_video_t *v, const uint8_t **out_dma_buf);

/* Portable C scanline kernels (also used as reference in tests). */
void ntsc_expand_1bpp_c(uint8_t *dst, const uint8_t *src, uint32_t width_bytes,
                        const uint32_t *lut);
void ntsc_render_text1b_c(uint8_t *dst, const uint8_t *row_cells,
                          const uint8_t *font_row, uint32_t cols);
void ntsc_render_text2b_c(uint8_t *dst, const uint8_t *row_cells,
                          const uint8_t *font_row, uint32_t cols_and_flags);

/* Architecture-optimized assembly kernels when linked. */
void ntsc_expand_1bpp_asm(uint8_t *dst, const uint8_t *src, uint32_t width_bytes,
                          const uint32_t *lut);
void ntsc_render_text1b_asm(uint8_t *dst, const uint8_t *row_cells,
                            const uint8_t *font_row, uint32_t cols);
void ntsc_render_text2b_asm(uint8_t *dst, const uint8_t *row_cells,
                            const uint8_t *font_row, uint32_t cols_and_flags);

#ifdef __cplusplus
}
#endif

#endif /* NTSC_VIDEO_H */
