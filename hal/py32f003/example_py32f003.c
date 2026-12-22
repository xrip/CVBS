#include "ntsc_video.h"
#include "ntsc_console.h"
#include "ntsc_hal_py32f003.h"
#include "py32f003_regs.h"

/* Fits easily inside PY32F003 4 KB SRAM (even with 2-byte DOS text: 1536 B). */
static ntsc_video_t g_video;
static uint8_t g_text_buf[32 * 24 * 2];

extern uint32_t _estack;
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

void Reset_Handler(void);
void Default_Handler(void);
void TIM3_IRQHandler(void);

/* Cortex-M0+ vector table (16 core exceptions + 17 IRQs up to TIM3 = IRQ 16). */
__attribute__((section(".vectors"), used))
const void *const g_vectors[33] = {
    [0]  = &_estack,
    [1]  = Reset_Handler,
    [2]  = Default_Handler,
    [3]  = Default_Handler,
    [16 + 16] = TIM3_IRQHandler
};

void TIM3_IRQHandler(void) {
    ntsc_hal_py32f003_tim3_isr();
}

void Default_Handler(void) {
    for (;;) {
    }
}

int main(void) {
    ntsc_init(&g_video);
    ntsc_set_text2b_mode(&g_video, g_text_buf, 32u, 24u);

    ntsc_console_t con;
    ntsc_con_init(&con, &g_video);
    ntsc_con_set_cursor(&con, 1u);
    ntsc_con_set_attr(&con, NTSC_ATTR_INVERT);
    ntsc_con_puts(&con, " PY32F003 1-PIN PWM NTSC 256x192");
    ntsc_con_set_attr(&con, 0u);
    ntsc_con_puts(&con, "\n4KB SRAM / 32KB Flash\n");
    ntsc_con_set_attr(&con, NTSC_ATTR_UNDERLINE);
    ntsc_con_puts(&con, "MS-DOS 2B Text Ready.\n");

    ntsc_hal_py32f003_init(&g_video);
    ntsc_hal_py32f003_start();

    for (;;) {
        __asm__ volatile("wfi");
    }
}

void Reset_Handler(void) {
    /* Point VTOR at Main Flash so IRQs work after ROM bootloader GO command. */
    PY32_SCB_VTOR = 0x08000000u;

    /* Copy .data (including SRAM nibble LUT) from Flash to SRAM. */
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
