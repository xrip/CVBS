#include "ntsc_video.h"
#include "ntsc_console.h"
#include "ntsc_hal_ch32v003.h"

/* Fits inside CH32V003 2 KB SRAM: 768 B text + ~560 B video struct = ~1328 B. */
static ntsc_video_t g_video;
static uint8_t g_text_buf[32 * 24];

__attribute__((interrupt("machine"), used))
void TIM2_IRQHandler(void) {
    ntsc_hal_ch32v003_tim2_isr();
}

/* Minimal CH32V003 vector entry keeping reset and TIM2 IRQ (vector #38). */
__attribute__((section(".text.vectors"), used))
const void *const g_ch32_vectors[39] = {
    [0]  = (const void *)0,
    [38] = TIM2_IRQHandler
};

int main(void) {
    ntsc_init(&g_video);
    ntsc_set_text1b_mode(&g_video, g_text_buf, 32u, 24u);

    ntsc_console_t con;
    ntsc_con_init(&con, &g_video);
    ntsc_con_set_cursor(&con, 1u);
    ntsc_con_set_attr(&con, NTSC_ATTR_INVERT);
    ntsc_con_puts(&con, " CH32V003 1-PIN PWM NTSC 256x192");
    ntsc_con_set_attr(&con, 0u);
    ntsc_con_puts(&con, "\n2KB SRAM / 16KB Flash\nReady.\n");

    ntsc_hal_ch32v003_init(&g_video);
    ntsc_hal_ch32v003_start();

    for (;;) {
        __asm__ volatile("wfi");
    }
}

__attribute__((naked, section(".text.start")))
void _start(void) {
    __asm__ volatile(
        "la sp, _estack\n"
        /* Copy .data (including SRAM nibble LUT) from Flash to SRAM. */
        "la a0, _sdata\n"
        "la a1, _edata\n"
        "la a2, _sidata\n"
        "0: bgeu a0, a1, 1f\n"
        "lw a3, 0(a2)\n"
        "sw a3, 0(a0)\n"
        "addi a0, a0, 4\n"
        "addi a2, a2, 4\n"
        "j 0b\n"
        "1: la a0, _sbss\n"
        "la a1, _ebss\n"
        "2: bgeu a0, a1, 3f\n"
        "sw zero, 0(a0)\n"
        "addi a0, a0, 4\n"
        "j 2b\n"
        "3: call main\n"
        "4: j 4b\n"
    );
}
