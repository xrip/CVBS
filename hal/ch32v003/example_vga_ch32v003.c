#include "vga_video.h"
#include "vga_console.h"
#include "vga_hal_ch32v003.h"

/* Fits inside CH32V003 2 KB SRAM: 1000 B DOS text + ~370 B VGA + 128 B LUTs. */
static vga_video_t g_vga;
static uint8_t g_text_buf[20 * 25 * 2] __attribute__((aligned(4)));

__attribute__((interrupt("machine"), used))
void TIM2_IRQHandler(void) {
    vga_hal_ch32v003_tim2_isr();
}

__attribute__((section(".text.vectors"), used))
const void *const g_ch32_vga_vectors[39] = {
    [0]  = (const void *)0,
    [38] = TIM2_IRQHandler
};

int main(void) {
    vga_init(&g_vga);
    vga_set_text16_mode(&g_vga, g_text_buf, 20u, 25u, 2u);

    vga_console_t con;
    vga_con_init(&con, &g_vga);
    vga_con_set_cursor(&con, 1u, VGA_YELLOW);
    vga_con_set_color(&con, VGA_YELLOW, VGA_BLUE);
    vga_con_puts(&con, " CH32V003 16C VGA   ");
    vga_con_set_color(&con, VGA_BRIGHT_GREEN, VGA_BLACK);
    vga_con_puts(&con, "\n640x480 HSYNC+VSYNC\n");
    vga_con_set_color(&con, VGA_WHITE, VGA_BLACK);
    vga_con_puts(&con, "20x25 MS-DOS RGBI\nReady.\n");

    vga_hal_ch32v003_init(&g_vga);
    vga_hal_ch32v003_start();

    for (;;) {
        __asm__ volatile("wfi");
    }
}

__attribute__((naked, section(".text.start")))
void _start(void) {
    __asm__ volatile(
        "la sp, _estack\n"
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
