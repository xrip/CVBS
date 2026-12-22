#ifndef CH32V003_REGS_H
#define CH32V003_REGS_H

#include <stdint.h>

/* Minimal direct-register map for CH32V003 1-pin PWM video output. */

typedef struct {
    volatile uint32_t CTLR;
    volatile uint32_t CFGR0;
    volatile uint32_t INTR;
    volatile uint32_t APB2PRSTR;
    volatile uint32_t APB1PRSTR;
    volatile uint32_t AHBPCENR;
    volatile uint32_t APB2PCENR;
    volatile uint32_t APB1PCENR;
} ch32_rcc_t;

typedef struct {
    volatile uint32_t ACTLR;
} ch32_flash_t;

typedef struct {
    volatile uint32_t CFGLR;
    volatile uint32_t RES0;
    volatile uint32_t INDR;
    volatile uint32_t OUTDR;
    volatile uint32_t BSHR;
    volatile uint32_t BCR;
} ch32_gpio_t;

typedef struct {
    volatile uint32_t CTLR1;
    volatile uint32_t CTLR2;
    volatile uint32_t SMCFGR;
    volatile uint32_t DMAINTENR;
    volatile uint32_t INTFR;
    volatile uint32_t SWEVGR;
    volatile uint32_t CHCTLR1;
    volatile uint32_t CHCTLR2;
    volatile uint32_t CCER;
    volatile uint32_t CNT;
    volatile uint32_t PSC;
    volatile uint32_t ATRLR;
    volatile uint32_t RPTCR;
    volatile uint32_t CH1CVR;
    volatile uint32_t CH2CVR;
    volatile uint32_t CH3CVR;
    volatile uint32_t CH4CVR;
    volatile uint32_t BDTR;
} ch32_tim_t;

typedef struct {
    volatile uint32_t CFGR;
    volatile uint32_t CNTR;
    volatile uint32_t PADDR;
    volatile uint32_t MADDR;
    volatile uint32_t RES;
} ch32_dma_ch_t;

typedef struct {
    volatile uint32_t INTFR;
    volatile uint32_t INTFCR;
    ch32_dma_ch_t CH[7];
} ch32_dma_t;

#define CH32_TIM2   ((ch32_tim_t *)0x40000000u)
#define CH32_GPIOC  ((ch32_gpio_t *)0x40011000u)
#define CH32_GPIOD  ((ch32_gpio_t *)0x40011400u)
#define CH32_TIM1   ((ch32_tim_t *)0x40012C00u)
#define CH32_DMA1   ((ch32_dma_t *)0x40020000u)
#define CH32_RCC    ((ch32_rcc_t *)0x40021000u)
#define CH32_FLASH  ((ch32_flash_t *)0x40022000u)

/* PFIC interrupt enable registers (TIM2 IRQ = 38 -> IENR2 bit 6). */
#define CH32_PFIC_IENR2 (*(volatile uint32_t *)0xE000E104u)
#define CH32_TIM2_IRQ_BIT (1u << (38u - 32u))

/* RCC clock enable bits. */
#define CH32_RCC_AHB_DMA1   (1u << 0)
#define CH32_RCC_APB2_AFIO  (1u << 0)
#define CH32_RCC_APB2_GPIOC (1u << 4)
#define CH32_RCC_APB2_GPIOD (1u << 5)
#define CH32_RCC_APB2_TIM1  (1u << 11)
#define CH32_RCC_APB1_TIM2  (1u << 0)

static inline void ch32_clock_init_48mhz(void) {
    /* Set 1 Flash wait state before switching HSI 24 MHz x 2 PLL to 48 MHz. */
    CH32_FLASH->ACTLR = 1u;
    CH32_RCC->CTLR |= (1u << 24);
    while ((CH32_RCC->CTLR & (1u << 25)) == 0u) {
    }
    CH32_RCC->CFGR0 = (CH32_RCC->CFGR0 & ~0x000000F3u) | 0x00000002u;
    while (((CH32_RCC->CFGR0 >> 2) & 3u) != 2u) {
    }
}

#endif /* CH32V003_REGS_H */
