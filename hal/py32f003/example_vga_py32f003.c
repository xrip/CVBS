#include "vga_video.h"
#include "vga_console.h"
#include "vga_hal_py32f003.h"
#include "py32f003_regs.h"

static vga_video_t g_vga;
static uint8_t g_text_buf[20 * 25 * 2] __attribute__((aligned(4)));

extern uint32_t _estack;
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

void Reset_Handler(void);
void Default_Handler(void);
void TIM3_IRQHandler(void);

__attribute__((section(".vectors"), used))
const void *const g_vectors[33] = {
    [0]  = &_estack,
    [1]  = Reset_Handler,
    [2]  = Default_Handler,
    [3]  = Default_Handler,
    [16 + 16] = TIM3_IRQHandler
};

void TIM3_IRQHandler(void) {
    vga_hal_py32f003_tim3_isr();
}

void Default_Handler(void) {
    for (;;) {
    }
}

int main(void) {
    vga_init(&g_vga);
    vga_set_text16_mode(&g_vga, g_text_buf, 20u, 25u, 2u);

    vga_console_t con;
    vga_con_init(&con, &g_vga);
    vga_con_set_cursor(&con, 1u, VGA_YELLOW);
    vga_con_set_color(&con, VGA_YELLOW, VGA_BLUE);
    vga_con_puts(&con, " PY32F003 16C VGA   ");
    vga_con_set_color(&con, VGA_BRIGHT_CYAN, VGA_BLACK);
    vga_con_puts(&con, "\n640x480 HSYNC+VSYNC\n");
    vga_con_set_color(&con, VGA_WHITE, VGA_BLACK);
    vga_con_puts(&con, "20x25 MS-DOS RGBI\nReady.\n");

    vga_hal_py32f003_init(&g_vga);
    vga_hal_py32f003_start();

    for (;;) {
        __asm__ volatile("wfi");
    }
}

void Reset_Handler(void) {
    PY32_SCB_VTOR = 0x08000000u;

    uint32_t *src = &_sidata;
    for (uint32_t *dst = &_sdata; dst < &_edata; ++dst, ++src) {
        *dst = *src;
    }
    for (uint32_t *p = &_sbss; p < &_ebss; ++p) {
        *p = 0u;
    }
    main();
    for (;;) {
    }
}
