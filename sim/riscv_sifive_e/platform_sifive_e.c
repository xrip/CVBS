#include "sim_platform.h"

/* SiFive E310 UART0 registers modeled by QEMU sifive_e machine. */
#define SIFIVE_UART0_BASE   0x10013000u
#define UART0_TXDATA        (*(volatile uint32_t *)(SIFIVE_UART0_BASE + 0x00u))
#define UART0_TXCTRL        (*(volatile uint32_t *)(SIFIVE_UART0_BASE + 0x08u))
#define UART0_IP            (*(volatile uint32_t *)(SIFIVE_UART0_BASE + 0x14u))

void sim_platform_init(void) {
    /* Enable TX with watermark txcnt = 1 so IP.TXWM signals an empty FIFO. */
    UART0_TXCTRL = (1u << 16) | 1u;
}

void sim_putc(char c) {
    while ((UART0_TXDATA & 0x80000000u) != 0u || (UART0_IP & 1u) == 0u) {
    }
    UART0_TXDATA = (uint32_t)(uint8_t)c;
}

void sim_exit(int code) {
    (void)code;
    /* Host runner stops QEMU cleanly on SIM_DONE. */
    for (;;) {
        __asm__ volatile("nop");
    }
}
