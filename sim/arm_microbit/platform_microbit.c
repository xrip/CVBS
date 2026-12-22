#include "sim_platform.h"

/* nRF51822 UART0 registers modeled by QEMU microbit machine. */
#define NRF_UART0_BASE          0x40002000u
#define UART0_TASKS_STARTTX     (*(volatile uint32_t *)(NRF_UART0_BASE + 0x008u))
#define UART0_EVENTS_TXDRDY     (*(volatile uint32_t *)(NRF_UART0_BASE + 0x11Cu))
#define UART0_ENABLE            (*(volatile uint32_t *)(NRF_UART0_BASE + 0x500u))
#define UART0_TXD               (*(volatile uint32_t *)(NRF_UART0_BASE + 0x51Cu))

void sim_platform_init(void) {
    UART0_ENABLE = 4u;
    UART0_EVENTS_TXDRDY = 0u;
    UART0_TASKS_STARTTX = 1u;
}

void sim_putc(char c) {
    UART0_EVENTS_TXDRDY = 0u;
    UART0_TXD = (uint32_t)(uint8_t)c;
    while (UART0_EVENTS_TXDRDY == 0u) {
    }
}

void sim_exit(int code) {
    (void)code;
    /* Avoid bkpt exception on Windows QEMU 10.2; host stops on SIM_DONE. */
    for (;;) {
        __asm__ volatile("nop");
    }
}
