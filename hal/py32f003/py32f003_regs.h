#ifndef PY32F003_REGS_H
#define PY32F003_REGS_H

#include <stdint.h>

/* Minimal direct-register map for PY32F003 1-pin PWM video output. */

typedef struct {
    volatile uint32_t CR;
    volatile uint32_t ICSCR;
    volatile uint32_t CFGR;
    volatile uint32_t PLLCFGR;
    volatile uint32_t RES0[2];
    volatile uint32_t CIER;
    volatile uint32_t CIFR;
    volatile uint32_t CICR;
    volatile uint32_t IOPRSTR;
    volatile uint32_t AHBRSTR;
    volatile uint32_t APBRSTR1;
    volatile uint32_t APBRSTR2;
    volatile uint32_t IOPENR;
    volatile uint32_t AHBENR;
    volatile uint32_t APBENR1;
    volatile uint32_t APBENR2;
} py32_rcc_t;

typedef struct {
    volatile uint32_t ACR;
} py32_flash_t;

typedef struct {
    volatile uint32_t MODER;
    volatile uint32_t OTYPER;
    volatile uint32_t OSPEEDR;
    volatile uint32_t PUPDR;
    volatile uint32_t IDR;
    volatile uint32_t ODR;
    volatile uint32_t BSRR;
    volatile uint32_t LCKR;
    volatile uint32_t AFRL;
    volatile uint32_t AFRH;
} py32_gpio_t;

typedef struct {
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t SMCR;
    volatile uint32_t DIER;
    volatile uint32_t SR;
    volatile uint32_t EGR;
    volatile uint32_t CCMR1;
    volatile uint32_t CCMR2;
    volatile uint32_t CCER;
    volatile uint32_t CNT;
    volatile uint32_t PSC;
    volatile uint32_t ARR;
    volatile uint32_t RCR;
    volatile uint32_t CCR1;
    volatile uint32_t CCR2;
    volatile uint32_t CCR3;
    volatile uint32_t CCR4;
    volatile uint32_t BDTR;
} py32_tim_t;

typedef struct {
    volatile uint32_t CCR;
    volatile uint32_t CNDTR;
    volatile uint32_t CPAR;
    volatile uint32_t CMAR;
    volatile uint32_t RES;
} py32_dma_ch_t;

typedef struct {
    volatile uint32_t ISR;
    volatile uint32_t IFCR;
    py32_dma_ch_t CH[3];
} py32_dma_t;

#define PY32_TIM3          ((py32_tim_t *)0x40000400u)
#define PY32_SYSCFG_CFGR3  (*(volatile uint32_t *)0x4001001Cu)
#define PY32_TIM1          ((py32_tim_t *)0x40012C00u)
#define PY32_DMA1          ((py32_dma_t *)0x40020000u)
#define PY32_RCC           ((py32_rcc_t *)0x40021000u)
#define PY32_FLASH         ((py32_flash_t *)0x40022000u)
#define PY32_GPIOA         ((py32_gpio_t *)0x50000000u)
#define PY32_GPIOB         ((py32_gpio_t *)0x50000400u)

#define PY32_NVIC_ISER     (*(volatile uint32_t *)0xE000E100u)
#define PY32_NVIC_IPR4     (*(volatile uint32_t *)0xE000E410u)
#define PY32_SCB_VTOR      (*(volatile uint32_t *)0xE000ED08u)
#define PY32_TIM3_IRQ_BIT  (1u << 16)

/* SYSCFG_CFGR3 DMA1 Channel 1 map value for TIM1_UP and fast DMA ack bit. */
#define PY32_DMA1_CH1_TIM1_UP 0x10u
#define PY32_DMA1_ACKLVL_FAST (1u << 5)

/* Prime DMA1_CH1 with a 1-byte MEM2MEM transfer so peripheral requests trigger reliably. */
static inline void py32_dma1_ch1_prime(void) {
    volatile uint8_t prime_src = 0u;
    volatile uint8_t prime_dst = 0u;
    py32_dma_ch_t *ch1 = &PY32_DMA1->CH[0];
    ch1->CCR = 0u;
    PY32_DMA1->IFCR = 0x0Fu;
    ch1->CPAR = (uint32_t)&prime_src;
    ch1->CMAR = (uint32_t)&prime_dst;
    ch1->CNDTR = 1u;
    ch1->CCR = (1u << 14) | 1u; /* MEM2MEM | EN */
    for (uint32_t t = 0u; t < 1000u && (PY32_DMA1->ISR & 0x02u) == 0u; ++t) {
    }
    ch1->CCR = 0u;
    PY32_DMA1->IFCR = 0x0Fu;
}

static inline void py32_clock_init(uint32_t sysclk_hz) {
    /* Select 24 MHz HSI (HSI_FS = 4) and load 13-bit factory trim from 0x1FFF0F10. */
    uint32_t hsi24_trim = *(volatile const uint32_t *)0x1FFF0F10u;
    PY32_RCC->ICSCR = (PY32_RCC->ICSCR & ~0x0000FFFFu) | (0x4u << 13) | (hsi24_trim & 0x1FFFu);
    while ((PY32_RCC->CR & (1u << 10)) == 0u) {
    }
    if (sysclk_hz > 24000000u) {
        /* Set 1 Flash wait state and enable PLL (24 MHz HSI x 2 = 48 MHz). */
        PY32_FLASH->ACR = 1u;
        PY32_RCC->PLLCFGR = 0u;
        PY32_RCC->CR |= (1u << 24);
        while ((PY32_RCC->CR & (1u << 25)) == 0u) {
        }
        PY32_RCC->CFGR = (PY32_RCC->CFGR & ~0x7u) | 0x2u;
        while (((PY32_RCC->CFGR >> 3) & 0x7u) != 0x2u) {
        }
    }
}

#endif /* PY32F003_REGS_H */
