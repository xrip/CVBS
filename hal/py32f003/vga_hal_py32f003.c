#include "vga_hal_py32f003.h"
#include "py32f003_regs.h"

#define VGA_LINE_TICKS         VGA_US_X100_TO_TICKS(VGA_SYSCLK_HZ, VGA_LINE_US_X100)
#define VGA_HSYNC_TICKS        VGA_US_X100_TO_TICKS(VGA_SYSCLK_HZ, VGA_HSYNC_US_X100)
#define VGA_ACTIVE_START_TICKS VGA_US_X100_TO_TICKS(VGA_SYSCLK_HZ, VGA_ACTIVE_START_US_X100)

static vga_video_t *g_vga_hal = 0;

static void clock_init_48mhz(void) {
    uint32_t hsi24_trim = *(volatile const uint32_t *)0x1FFF0F10u;
    PY32_RCC->ICSCR = (PY32_RCC->ICSCR & ~0x0000FFFFu) | (hsi24_trim & 0x0000FFFFu);
    while ((PY32_RCC->CR & (1u << 10)) == 0u) {
    }
    PY32_FLASH->ACR = 1u;
    PY32_RCC->PLLCFGR = 0u;
    PY32_RCC->CR |= (1u << 24);
    while ((PY32_RCC->CR & (1u << 25)) == 0u) {
    }
    PY32_RCC->CFGR = (PY32_RCC->CFGR & ~0x7u) | 0x2u;
    while (((PY32_RCC->CFGR >> 3) & 0x7u) != 0x2u) {
    }
}

void vga_hal_py32f003_init(vga_video_t *video) {
    g_vga_hal = video;
    clock_init_48mhz();

    /* Enable GPIOA, GPIOB, DMA1, TIM3, SYSCFG, and TIM1 clocks. */
    PY32_RCC->IOPENR  |= (1u << 0) | (1u << 1);
    PY32_RCC->AHBENR  |= (1u << 0);
    PY32_RCC->APBENR1 |= (1u << 1);
    PY32_RCC->APBENR2 |= (1u << 0) | (1u << 11);

    /* PA0..PA3: general-purpose push-pull outputs, very high speed (RGBI). */
    PY32_GPIOA->ODR = 0u;
    PY32_GPIOA->MODER   = (PY32_GPIOA->MODER   & ~0x000000FFu) | 0x00000055u;
    PY32_GPIOA->OSPEEDR = (PY32_GPIOA->OSPEEDR & ~0x000000FFu) | 0x000000FFu;

    /* PA6: AF1 (TIM3_CH1) hardware HSYNC PWM; AF mode ignores DMA ODR writes. */
    PY32_GPIOA->MODER   = (PY32_GPIOA->MODER   & ~(3u << 12)) | (2u << 12);
    PY32_GPIOA->OSPEEDR = (PY32_GPIOA->OSPEEDR & ~(3u << 12)) | (3u << 12);
    PY32_GPIOA->AFRL    = (PY32_GPIOA->AFRL    & ~(0xFu << 24)) | (1u << 24);

    /* PB0: VSYNC GPIO push-pull on separate port GPIOB (idle HIGH). */
    PY32_GPIOB->BSRR = 1u;
    PY32_GPIOB->MODER   = (PY32_GPIOB->MODER   & ~3u) | 1u;
    PY32_GPIOB->OSPEEDR = (PY32_GPIOB->OSPEEDR & ~3u) | 3u;

    /* TIM1 triggers DMA1 Ch1 at the pixel clock (ARR=5 -> 8 MHz @ 48 MHz). */
    PY32_TIM1->CR1 = 0u;
    PY32_TIM1->PSC = 0u;
    PY32_TIM1->ARR = VGA_PIXEL_ARR;
    PY32_TIM1->RCR = 0u;
    PY32_TIM1->EGR = 1u;
    PY32_TIM1->DIER = (1u << 8);        /* UDE */

    /* Map TIM1_UP to DMA1 Ch1: 8-bit SRAM scanline -> 16-bit GPIOA->ODR. */
    PY32_SYSCFG_CFGR3 = (PY32_SYSCFG_CFGR3 & ~0x1Fu) | PY32_DMA1_CH1_TIM1_UP;
    py32_dma_ch_t *ch1 = &PY32_DMA1->CH[0];
    ch1->CCR = 0u;
    ch1->CPAR = (uint32_t)&PY32_GPIOA->ODR;
    ch1->CCR = (1u << 4) | (1u << 7) | (1u << 8) | (3u << 12);

    /* TIM3 generates hardware HSYNC on PA6 (PWM Mode 2: LOW while CNT < CCR1). */
    PY32_TIM3->CR1 = (1u << 7);         /* ARPE */
    PY32_TIM3->PSC = 0u;
    PY32_TIM3->ARR = (uint16_t)(VGA_LINE_TICKS - 1u);
    PY32_TIM3->CCR1 = VGA_HSYNC_TICKS;
    PY32_TIM3->CCR2 = VGA_ACTIVE_START_TICKS;
    PY32_TIM3->CCMR1 = (7u << 4) | (1u << 3); /* OC1M=111 (PWM2), OC1PE=1 */
    PY32_TIM3->CCER = 1u;               /* CC1E */
    PY32_TIM3->EGR = 1u;
    PY32_TIM3->SR = 0u;
    /* One interrupt per VGA line at active video start (CC2). */
    PY32_TIM3->DIER = (1u << 2);

    PY32_NVIC_ISER = PY32_TIM3_IRQ_BIT;
}

void vga_hal_py32f003_start(void) {
    PY32_TIM1->CR1 = (1u << 7) | 1u;
    PY32_TIM3->CR1 |= 1u;
}

void vga_hal_py32f003_stop(void) {
    PY32_TIM3->CR1 &= ~1u;
    PY32_DMA1->CH[0].CCR &= ~1u;
    PY32_GPIOA->ODR = 0u;
    PY32_GPIOB->BSRR = 1u;
}

void vga_hal_py32f003_tim3_isr(void) {
    PY32_TIM3->SR = ~(1u << 2);

    const uint8_t *dma_buf = 0;
    vga_line_kind_t kind = vga_begin_line(g_vga_hal, &dma_buf);
    if (kind == VGA_LINE_ACTIVE && dma_buf != 0) {
        py32_dma_ch_t *ch1 = &PY32_DMA1->CH[0];
        ch1->CCR &= ~1u;
        ch1->CMAR = (uint32_t)dma_buf;
        ch1->CNDTR = VGA_LINE_BUF_SIZE;
        ch1->CCR |= 1u;
    }

    if (vga_is_vsync_line(g_vga_hal->current_line)) {
        PY32_GPIOB->BSRR = (1u << 16);  /* VSYNC active LOW */
    } else {
        PY32_GPIOB->BSRR = 1u;          /* VSYNC idle HIGH */
    }

    vga_finish_line(g_vga_hal);
}
