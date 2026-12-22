#include <stdint.h>
#include "vga_video.h"
#include "vga_console.h"
#include "vga_gfx4bpp.h"
#include "ntsc_font8x8.h"
#include "ntsc_gfx1bpp.h"
#include "sim_platform.h"

#ifndef SIM_HAS_ASM
#define SIM_HAS_ASM 0
#endif

#ifndef SIM_DUMP_FRAMES
#define SIM_DUMP_FRAMES 1
#endif

static vga_video_t g_vga;
static uint8_t g_text16[20 * 25 * 2] __attribute__((aligned(4)));
static uint8_t g_fb4bpp[80 * 50] __attribute__((aligned(4))); /* 160x50 @ 4bpp */
static uint8_t g_fb1bpp[20 * 50] __attribute__((aligned(4))); /* 160x50 @ 1bpp */

static uint8_t g_ref_line[VGA_LINE_BUF_STRIDE] __attribute__((aligned(4)));
#if SIM_HAS_ASM
static uint8_t g_tst_line[VGA_LINE_BUF_STRIDE] __attribute__((aligned(4)));
#endif

__attribute__((noinline))
void sim_bench_end(void) {
    __asm__ volatile("" ::: "memory");
}

__attribute__((noinline))
void sim_bench_vga_4bpp_c(void) {
    vga_expand_4bpp_c(g_ref_line, g_fb4bpp, 80u);
    sim_bench_end();
}

__attribute__((noinline))
void sim_bench_vga_text16_c(void) {
    vga_render_text16_c(g_ref_line, g_text16, ntsc_font8x8_rows[3], 20u);
    sim_bench_end();
}

__attribute__((noinline))
void sim_bench_vga_1bpp_c(void) {
    vga_expand_1bpp_c(g_ref_line, g_fb1bpp, 20u, VGA_ATTR(VGA_YELLOW, VGA_BLUE));
    sim_bench_end();
}

#if SIM_HAS_ASM
__attribute__((noinline))
void sim_bench_vga_4bpp_asm(void) {
    vga_expand_4bpp_asm(g_tst_line, g_fb4bpp, 80u);
    sim_bench_end();
}

__attribute__((noinline))
void sim_bench_vga_text16_asm(void) {
    vga_render_text16_asm(g_tst_line, g_text16, ntsc_font8x8_rows[3], 20u);
    sim_bench_end();
}

__attribute__((noinline))
void sim_bench_vga_1bpp_asm(void) {
    vga_expand_1bpp_asm(g_tst_line, g_fb1bpp, 20u, VGA_ATTR(VGA_YELLOW, VGA_BLUE));
    sim_bench_end();
}
#endif

static void procedural_rgbi_cb(uint8_t *dst, uint16_t src_y, uint16_t width, void *ctx) {
    (void)ctx;
    for (uint16_t x = 0; x < width; ++x) {
        if (src_y < 64u) {
            /* 16 vertical RGBI color bars across 160 pixels (10 px each). */
            uint8_t bar = (uint8_t)((x * 16u) / width);
            dst[x] = bar & 0x0Fu;
        } else {
            dst[x] = (uint8_t)(((x >> 3) + (src_y >> 3)) & 0x0Fu);
        }
    }
}

static void dump_vga_frame(const char *tag, vga_video_t *v) {
#if !SIM_DUMP_FRAMES
    (void)tag;
    (void)v;
    return;
#else
    static const char hex[] = "0123456789ABCDEF";
    /* Dump logical height (active_lines / 2) so 400-line 2x output stays compact. */
    uint16_t out_h = (uint16_t)(v->active_lines >> 1);
    sim_puts("FRAME_RGBI_BEGIN ");
    sim_puts(tag);
    sim_puts(" ");
    sim_put_u32(v->width);
    sim_puts(" ");
    sim_put_u32(out_h);
    sim_puts("\n");

    v->current_line = 0;
    uint16_t active_idx = 0;
    for (uint16_t raw = 0; raw < VGA_TOTAL_LINES; ++raw) {
        const uint8_t *dma_buf = 0;
        vga_line_kind_t kind = vga_step_line(v, &dma_buf);
        if (kind == VGA_LINE_ACTIVE && dma_buf != 0) {
            if ((active_idx & 1u) == 0u) {
                for (uint16_t x = 0; x < v->width; ++x) {
                    sim_putc(hex[dma_buf[x] & 0x0Fu]);
                }
                sim_putc('\n');
            }
            active_idx++;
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

    vga_init(&g_vga);
    if (!vga_is_vsync_line(VGA_VSYNC_START_LINE) ||
        vga_is_vsync_line(VGA_VSYNC_END_LINE) ||
        vga_classify_line(&g_vga, 0u) != VGA_LINE_BLANK ||
        vga_classify_line(&g_vga, VGA_FIRST_ACTIVE_LINE) != VGA_LINE_ACTIVE) {
        sim_puts("FAIL vga_timing\n");
        fails++;
    }

    /* 1. 16-color MS-DOS 20x25 console with O(1) ring scroll. */
    vga_set_text16_mode(&g_vga, g_text16, 20u, 25u, 2u);
    vga_console_t con;
    vga_con_init(&con, &g_vga);
    vga_con_set_cursor(&con, 1u, VGA_YELLOW);
    vga_con_set_color(&con, VGA_YELLOW, VGA_BLUE);
    vga_con_puts(&con, " 16-COLOR VGA DOS   ");
    vga_con_set_color(&con, VGA_BRIGHT_CYAN, VGA_BLACK);
    vga_con_puts(&con, "\n640x480 HSYNC+VSYNC\n");
    vga_con_set_color(&con, VGA_BRIGHT_GREEN, VGA_BLACK);
    vga_con_puts(&con, "160x200 20x25 RGBI\n");
    for (uint8_t c = 0; c < 16u; ++c) {
        vga_con_set_color(&con, (uint8_t)(15u - c), c);
        vga_con_putc(&con, (c < 10u) ? (char)('0' + c) : (char)('A' + (c - 10u)));
    }
    vga_con_set_color(&con, VGA_WHITE, VGA_BLACK);
    vga_con_goto(&con, 0u, 24u);
    vga_con_puts(&con, "Scroll trigger\nC:\\VGA>");
    if (g_vga.text_top_row != 1u) {
        sim_puts("FAIL vga_ring_scroll\n");
        fails++;
    }
    dump_vga_frame("vga_text16", &g_vga);

    /* 2. 4bpp 16-color framebuffer (160x50, scale_y=8 -> 400 lines). */
    vga_gfx4_clear(g_fb4bpp, 160u, 50u, VGA_BLUE);
    for (uint16_t c = 0; c < 16u; ++c) {
        vga_gfx4_fill_rect(g_fb4bpp, 160u, 50u, (uint16_t)(c * 10u), 4u, 10u, 16u, (uint8_t)c);
    }
    const char *lbl = "4BPP 16-COLOR";
    for (uint16_t i = 0; lbl[i] != '\0'; ++i) {
        vga_gfx4_blit_8x8(g_fb4bpp, 160u, 50u, (uint16_t)(28u + i * 8u), 28u,
                          lbl[i], VGA_YELLOW, VGA_RED);
    }
    vga_set_4bpp_mode(&g_vga, g_fb4bpp, 160u, 50u, 8u);
    /* Verify repeated-row reuse across all 400 active VGA lines. */
    g_vga.current_line = 0;
    for (uint16_t raw = 0; raw < VGA_TOTAL_LINES; ++raw) {
        const uint8_t *dma_buf = 0;
        vga_line_kind_t kind = vga_step_line(&g_vga, &dma_buf);
        if (kind == VGA_LINE_ACTIVE && dma_buf != 0) {
            uint16_t src_y = (uint16_t)((raw - VGA_FIRST_ACTIVE_LINE) >> 3);
            vga_render_scanline(&g_vga, g_ref_line, src_y);
            for (uint16_t x = 0; x < g_vga.width; ++x) {
                if (dma_buf[x] != g_ref_line[x]) {
                    sim_puts("FAIL vga_scale_y_reuse\n");
                    fails++;
                    break;
                }
            }
        }
    }
    dump_vga_frame("vga_4bpp", &g_vga);

    /* 3. 1bpp tinted framebuffer (160x50, scale_y=8). */
    ntsc_gfx_clear(g_fb1bpp, 160u, 50u, 0u);
    ntsc_gfx_hline(g_fb1bpp, 160u, 50u, 0u, 159u, 0u, 1u);
    ntsc_gfx_hline(g_fb1bpp, 160u, 50u, 0u, 159u, 49u, 1u);
    ntsc_gfx_vline(g_fb1bpp, 160u, 50u, 0u, 0u, 49u, 1u);
    ntsc_gfx_vline(g_fb1bpp, 160u, 50u, 159u, 0u, 49u, 1u);
    const char *lbl1 = "VGA 1BPP";
    for (uint16_t i = 0; lbl1[i] != '\0'; ++i) {
        ntsc_gfx_blit_8x8(g_fb1bpp, 160u, 50u, (uint16_t)(48u + i * 8u), 20u, lbl1[i]);
    }
    vga_set_1bpp_mode(&g_vga, g_fb1bpp, 160u, 50u, 8u, VGA_ATTR(VGA_YELLOW, VGA_BLUE));
    dump_vga_frame("vga_1bpp", &g_vga);

    /* 4. Framebufferless 16-color callback mode. */
    vga_set_callback_mode(&g_vga, procedural_rgbi_cb, 0, 2u);
    dump_vga_frame("vga_callback", &g_vga);

    /* Populate varied patterns for bit-exact C vs ASM checks. */
    for (uint32_t i = 0; i < 80u; ++i) {
        g_fb4bpp[i] = (uint8_t)((i * 29u + 7u) ^ 0x5Au);
    }
    for (uint32_t i = 0; i < 20u; ++i) {
        g_fb1bpp[i] = (uint8_t)((i * 53u) ^ 0xA5u);
        g_text16[i * 2u] = (uint8_t)((i * 3u + 33u) & 0x7Fu);
        g_text16[i * 2u + 1u] = (uint8_t)(((i * 7u) & 0x0Fu) | (((i * 11u + 3u) & 0x0Fu) << 4));
    }

#if SIM_HAS_ASM
    vga_expand_4bpp_c(g_ref_line, g_fb4bpp, 80u);
    vga_expand_4bpp_asm(g_tst_line, g_fb4bpp, 80u);
    fails += compare_lines("vga_4bpp_c_vs_asm", g_ref_line, g_tst_line, 160u);

    for (uint32_t r = 0; r < 8u; ++r) {
        vga_render_text16_c(g_ref_line, g_text16, ntsc_font8x8_rows[r], 20u);
        vga_render_text16_asm(g_tst_line, g_text16, ntsc_font8x8_rows[r], 20u);
        fails += compare_lines("vga_text16_c_vs_asm", g_ref_line, g_tst_line, 160u);
    }

    vga_expand_1bpp_c(g_ref_line, g_fb1bpp, 20u, VGA_ATTR(VGA_YELLOW, VGA_BLUE));
    vga_expand_1bpp_asm(g_tst_line, g_fb1bpp, 20u, VGA_ATTR(VGA_YELLOW, VGA_BLUE));
    fails += compare_lines("vga_1bpp_c_vs_asm", g_ref_line, g_tst_line, 160u);
#endif

    sim_bench_vga_4bpp_c();
    sim_bench_vga_text16_c();
    sim_bench_vga_1bpp_c();
#if SIM_HAS_ASM
    sim_bench_vga_4bpp_asm();
    sim_bench_vga_text16_asm();
    sim_bench_vga_1bpp_asm();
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
