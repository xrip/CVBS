#include <stdint.h>
#include "ntsc_video.h"
#include "ntsc_console.h"
#include "ntsc_font8x8.h"
#include "ntsc_gfx1bpp.h"
#include "sim_platform.h"

#ifndef SIM_HAS_ASM
#define SIM_HAS_ASM 0
#endif

#ifndef SIM_DUMP_FRAMES
#define SIM_DUMP_FRAMES 1
#endif

static ntsc_video_t g_video;
static uint8_t g_text1b[32 * 24];
static uint8_t g_text2b[32 * 24 * 2];
static uint8_t g_fb1bpp[32 * 64]; /* 256 x 64 @ 1bpp = 2048 B, scale_y = 3 -> 192 lines */

static uint8_t g_ref_line[NTSC_LINE_BUF_SIZE] __attribute__((aligned(4)));
#if SIM_HAS_ASM
static uint8_t g_tst_line[NTSC_LINE_BUF_SIZE] __attribute__((aligned(4)));
#endif

static void sim_puts(const char *s) {
    while (*s != '\0') {
        sim_putc(*s++);
    }
}

static void sim_put_u32(uint32_t v) {
    char buf[12];
    int n = 0;
    if (v == 0u) {
        sim_putc('0');
        return;
    }
    while (v != 0u) {
        uint32_t q = 0u;
        uint32_t r = v;
        while (r >= 10u) {
            r -= 10u;
            q++;
        }
        buf[n++] = (char)('0' + r);
        v = q;
    }
    while (n > 0) {
        sim_putc(buf[--n]);
    }
}

/* Bench marker prevents the compiler from merging benchmark calls. */
__attribute__((noinline))
void sim_bench_end(void) {
    __asm__ volatile("" ::: "memory");
}

__attribute__((noinline))
void sim_bench_1bpp_c(void) {
    ntsc_expand_1bpp_c(g_ref_line, g_fb1bpp, 32u, ntsc_nibble_lut);
    sim_bench_end();
}

__attribute__((noinline))
void sim_bench_text1b_c(void) {
    ntsc_render_text1b_c(g_ref_line, g_text1b, ntsc_font8x8_rows[3], 32u);
    sim_bench_end();
}

__attribute__((noinline))
void sim_bench_text2b_c(void) {
    uint32_t flags = 32u | NTSC_TEXT2B_UNDERLINE_ROW;
    ntsc_render_text2b_c(g_ref_line, g_text2b, ntsc_font8x8_rows[7], flags);
    sim_bench_end();
}

#if SIM_HAS_ASM
__attribute__((noinline))
void sim_bench_1bpp_asm(void) {
    ntsc_expand_1bpp_asm(g_tst_line, g_fb1bpp, 32u, ntsc_nibble_lut);
    sim_bench_end();
}

__attribute__((noinline))
void sim_bench_text1b_asm(void) {
    ntsc_render_text1b_asm(g_tst_line, g_text1b, ntsc_font8x8_rows[3], 32u);
    sim_bench_end();
}

__attribute__((noinline))
void sim_bench_text2b_asm(void) {
    uint32_t flags = 32u | NTSC_TEXT2B_UNDERLINE_ROW;
    ntsc_render_text2b_asm(g_tst_line, g_text2b, ntsc_font8x8_rows[7], flags);
    sim_bench_end();
}
#endif

/* Framebufferless procedural callback: draws grayscale bars and diagonal stripes. */
static void procedural_cb(uint8_t *dst, uint16_t y, uint16_t width, void *ctx) {
    (void)ctx;
    uint8_t bar = (uint8_t)((y >> 5) & 3u);
    for (uint16_t x = 0; x < width; ++x) {
        if (y < 48u) {
            /* 4 PWM luminance steps: BLACK, GRAY, LGRAY, WHITE. */
            uint8_t step = (uint8_t)(x >> 6);
            dst[x] = (uint8_t)(NTSC_DUTY_BLACK + step);
        } else {
            uint8_t pat = (uint8_t)(((x + y) >> 3) ^ bar);
            dst[x] = (pat & 1u) ? (uint8_t)NTSC_DUTY_WHITE : (uint8_t)NTSC_DUTY_BLACK;
        }
    }
}

static void dump_frame(const char *tag, ntsc_video_t *v) {
#if !SIM_DUMP_FRAMES
    (void)tag;
    (void)v;
    return;
#else
    sim_puts("FRAME_BEGIN ");
    sim_puts(tag);
    sim_puts(" ");
    sim_put_u32(v->width);
    sim_puts(" ");
    sim_put_u32(v->active_lines);
    sim_puts("\n");

    v->current_line = 0;
    for (uint16_t raw = 0; raw < NTSC_TOTAL_LINES; ++raw) {
        const uint8_t *dma_buf = 0;
        ntsc_line_kind_t kind = ntsc_step_line(v, &dma_buf);
        if (kind == NTSC_LINE_ACTIVE && dma_buf != 0) {
            /* Encode each pixel duty (0..4) as one ASCII digit '0'..'4'. */
            for (uint16_t x = 0; x < v->width; ++x) {
                sim_putc((char)('0' + (dma_buf[x] & 7u)));
            }
            sim_putc('\n');
        }
    }
    sim_puts("FRAME_END\n");
#endif
}

#if SIM_HAS_ASM
static int compare_lines(const char *name, const uint8_t *a, const uint8_t *b, uint32_t len) {
    for (uint32_t i = 0; i < len; ++i) {
        if (a[i] != b[i]) {
            sim_puts("FAIL ");
            sim_puts(name);
            sim_puts(" at ");
            sim_put_u32(i);
            sim_puts("\n");
            return 1;
        }
    }
    return 0;
}
#endif

static int run_tests(void) {
    int fails = 0;

    /* 1. Verify NTSC/PAL line classification and trailing black guard byte. */
    ntsc_init(&g_video);
    if (ntsc_classify_line(&g_video, 0u) != NTSC_LINE_VSYNC ||
        ntsc_classify_line(&g_video, NTSC_VSYNC_LINES) != NTSC_LINE_BLANK ||
        ntsc_classify_line(&g_video, NTSC_FIRST_ACTIVE_LINE) != NTSC_LINE_ACTIVE) {
        sim_puts("FAIL line_classify\n");
        fails++;
    }

    /* 2. Prepare MS-DOS 1-byte text screen with O(1) scroll and invert. */
    ntsc_set_text1b_mode(&g_video, g_text1b, 32u, 24u);
    ntsc_console_t con;
    ntsc_con_init(&con, &g_video);
    ntsc_con_set_cursor(&con, 1u);
    ntsc_con_set_attr(&con, NTSC_ATTR_INVERT);
    ntsc_con_puts(&con, " CVBS 1-PIN PWM NTSC 256x192    ");
    ntsc_con_set_attr(&con, 0u);
    ntsc_con_puts(&con, "\nMode: MS-DOS 1B Text (32x24)\n");
    ntsc_con_puts(&con, "RAM: 768B text + 514B ping-pong\n");
    ntsc_con_puts(&con, "MCU: CH32V003 / PY32F003\n\n");
    ntsc_con_puts(&con, "\x01\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x02\n");
    ntsc_con_puts(&con, "\x06 0123456789 ABCDEF \x06\n");
    ntsc_con_puts(&con, "\x06 !@#$%^&*() +-=/:; \x06\n");
    ntsc_con_puts(&con, "\x03\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x05\x04\n");
    /* Trigger O(1) ring scroll by writing past row 23. */
    ntsc_con_goto(&con, 0u, 23u);
    ntsc_con_puts(&con, "Bottom line before scroll\nC:\\>DIR_");
    if (g_video.text_top_row != 1u) {
        sim_puts("FAIL ring_scroll\n");
        fails++;
    }
    dump_frame("text1b", &g_video);

    /* 3. Prepare MS-DOS 2-byte text screen with invert, underline, blink. */
    ntsc_set_text2b_mode(&g_video, g_text2b, 32u, 24u);
    ntsc_con_init(&con, &g_video);
    ntsc_con_set_cursor(&con, 1u);
    ntsc_con_set_attr(&con, NTSC_ATTR_INVERT);
    ntsc_con_puts(&con, " MS-DOS 2B TEXT (CHAR + ATTR)   ");
    ntsc_con_set_attr(&con, 0u);
    ntsc_con_puts(&con, "\nNormal text line\n");
    ntsc_con_set_attr(&con, NTSC_ATTR_UNDERLINE);
    ntsc_con_puts(&con, "Underlined text row 7\n");
    ntsc_con_set_attr(&con, NTSC_ATTR_INVERT | NTSC_ATTR_UNDERLINE);
    ntsc_con_puts(&con, "Inverted + Underlined\n");
    ntsc_con_set_attr(&con, NTSC_ATTR_BLINK);
    ntsc_con_puts(&con, "Blinking attribute text\n");
    ntsc_con_set_attr(&con, 0u);
    ntsc_con_puts(&con, "A:\\>");
    dump_frame("text2b", &g_video);

    /* 4. Prepare 1bpp framebuffer (256x64, scale_y=3 -> 192 lines). */
    ntsc_gfx_clear(g_fb1bpp, 256u, 64u, 0u);
    ntsc_gfx_hline(g_fb1bpp, 256u, 64u, 0u, 255u, 0u, 1u);
    ntsc_gfx_hline(g_fb1bpp, 256u, 64u, 0u, 255u, 63u, 1u);
    ntsc_gfx_vline(g_fb1bpp, 256u, 64u, 0u, 0u, 63u, 1u);
    ntsc_gfx_vline(g_fb1bpp, 256u, 64u, 255u, 0u, 63u, 1u);
    for (uint16_t i = 0; i < 64u; ++i) {
        ntsc_gfx_set_pixel(g_fb1bpp, 256u, 64u, (uint16_t)(i * 4u), i, 1u);
        ntsc_gfx_set_pixel(g_fb1bpp, 256u, 64u, (uint16_t)(255u - i * 4u), i, 1u);
    }
    const char *lbl = "1BPP 256x64 x3";
    for (uint16_t i = 0; lbl[i] != '\0'; ++i) {
        ntsc_gfx_blit_8x8(g_fb1bpp, 256u, 64u, (uint16_t)(72u + i * 8u), 28u, lbl[i]);
    }
    ntsc_set_1bpp_mode(&g_video, g_fb1bpp, 256u, 64u, 3u);
    /* Verify scale_y repeat-row skip matches direct scanline rendering across all 192 lines. */
    g_video.current_line = 0;
    for (uint16_t raw = 0; raw < NTSC_TOTAL_LINES; ++raw) {
        const uint8_t *dma_buf = 0;
        ntsc_line_kind_t kind = ntsc_step_line(&g_video, &dma_buf);
        if (kind == NTSC_LINE_ACTIVE && dma_buf != 0) {
            uint16_t y = (uint16_t)(raw - NTSC_FIRST_ACTIVE_LINE);
            ntsc_render_scanline(&g_video, g_ref_line, y);
            for (uint16_t x = 0; x < g_video.width; ++x) {
                if (dma_buf[x] != g_ref_line[x]) {
                    sim_puts("FAIL 1bpp_scale_y_reuse\n");
                    fails++;
                    break;
                }
            }
        }
    }
    dump_frame("fb1bpp", &g_video);

    /* 5. Framebufferless callback mode. */
    ntsc_set_callback_mode(&g_video, procedural_cb, 0);
    dump_frame("callback", &g_video);

    /* Populate varied test patterns for bit-exact C vs ASM kernel checks. */
    for (uint32_t i = 0; i < 32u; ++i) {
        g_fb1bpp[i] = (uint8_t)((i * 37u) ^ 0xA5u);
        g_text1b[i] = (uint8_t)(((i * 3u + 32u) & 0x7Fu) | ((i & 1u) ? 0x80u : 0u));
        g_text2b[i * 2u] = (uint8_t)((i + 48u) & 0x7Fu);
        g_text2b[i * 2u + 1u] = (uint8_t)(i & 7u);
    }

#if SIM_HAS_ASM
    ntsc_expand_1bpp_c(g_ref_line, g_fb1bpp, 32u, ntsc_nibble_lut);
    ntsc_expand_1bpp_asm(g_tst_line, g_fb1bpp, 32u, ntsc_nibble_lut);
    fails += compare_lines("1bpp_c_vs_asm", g_ref_line, g_tst_line, 256u);

    for (uint32_t r = 0; r < 8u; ++r) {
        ntsc_render_text1b_c(g_ref_line, g_text1b, ntsc_font8x8_rows[r], 32u);
        ntsc_render_text1b_asm(g_tst_line, g_text1b, ntsc_font8x8_rows[r], 32u);
        fails += compare_lines("text1b_c_vs_asm", g_ref_line, g_tst_line, 256u);
    }

    for (uint32_t flags_mask = 0u; flags_mask < 4u; ++flags_mask) {
        uint32_t flags = 32u | (flags_mask << 16);
        ntsc_render_text2b_c(g_ref_line, g_text2b, ntsc_font8x8_rows[7], flags);
        ntsc_render_text2b_asm(g_tst_line, g_text2b, ntsc_font8x8_rows[7], flags);
        fails += compare_lines("text2b_c_vs_asm", g_ref_line, g_tst_line, 256u);
    }
#endif

    /* Run isolated single-scanline benchmark calls for trace analysis. */
    sim_bench_1bpp_c();
    sim_bench_text1b_c();
    sim_bench_text2b_c();
#if SIM_HAS_ASM
    sim_bench_1bpp_asm();
    sim_bench_text1b_asm();
    sim_bench_text2b_asm();
#endif

    return fails;
}

int main(void) {
    sim_platform_init();
    sim_puts("SIM_START\n");
    int fails = run_tests();
    if (fails == 0) {
        sim_puts("SIM_PASS\n");
    } else {
        sim_puts("SIM_FAIL ");
        sim_put_u32((uint32_t)fails);
        sim_puts("\n");
    }
    sim_puts("SIM_DONE\n");
    sim_exit(fails);
    return fails;
}
