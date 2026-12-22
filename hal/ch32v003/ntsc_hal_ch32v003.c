#include "ntsc_hal_ch32v003.h"
#include "ch32v003_regs.h"

#define LINE_TICKS         NTSC_US_X100_TO_TICKS(NTSC_SYSCLK_HZ, NTSC_LINE_US_X100)
#define HSYNC_TICKS        NTSC_US_X100_TO_TICKS(NTSC_SYSCLK_HZ, NTSC_HSYNC_US_X100)
#define VSYNC_LONG_TICKS   NTSC_US_X100_TO_TICKS(NTSC_SYSCLK_HZ, NTSC_VSYNC_LONG_US_X100)
#define ACTIVE_START_TICKS NTSC_US_X100_TO_TICKS(NTSC_SYSCLK_HZ, NTSC_ACTIVE_START_US_X100)

static ntsc_video_t *g_hal_video = 0;
static const uint8_t *g_pending_dma_buf = 0;
static ntsc_line_kind_t g_current_kind = NTSC_LINE_BLANK;

static void clock_init_48mhz(void) {
    /* Set 1 Flash wait state before switching to 48 MHz. */
    CH32_FLASH->ACTLR = 1u;
    /* Enable PLL (HSI 24 MHz x 2 = 48 MHz). */
    CH32_RCC->CTLR |= (1u << 24);
    while ((CH32_RCC->CTLR & (1u << 25)) == 0u) {
    }
    CH32_RCC->CFGR0 = (CH32_RCC->CFGR0 & ~0x000000F3u) | 0x00000002u;
    while (((CH32_RCC->CFGR0 >> 2) & 3u) != 2u) {
    }
}

void ntsc_hal_ch32v003_init(ntsc_video_t *video) {
    g_hal_video = video;
    g_pending_dma_buf = 0;
    g_current_kind = NTSC_LINE_BLANK;

    clock_init_48mhz();

    /* Enable DMA1, AFIO, GPIOD, TIM1, and TIM2 clocks. */
    CH32_RCC->AHBPCENR |= CH32_RCC_AHB_DMA1;
    CH32_RCC->APB2PCENR |= CH32_RCC_APB2_AFIO | CH32_RCC_APB2_GPIOD | CH32_RCC_APB2_TIM1;
    CH32_RCC->APB1PCENR |= CH32_RCC_APB1_TIM2;

    /* Configure PD2 (TIM1_CH1) as 50 MHz Alternate Function Push-Pull (0xB). */
    CH32_GPIOD->CFGLR = (CH32_GPIOD->CFGLR & ~(0xFu << 8)) | (0xBu << 8);

    /* Configure TIM1: 12 MHz PWM carrier (ARR=3), RCR=1 -> 6 MHz pixel DMA rate. */
    CH32_TIM1->CTLR1 = 0u;
    CH32_TIM1->PSC = 0u;
    CH32_TIM1->ATRLR = NTSC_PWM_ARR;
    CH32_TIM1->RPTCR = NTSC_PWM_RCR;
    CH32_TIM1->CH1CVR = NTSC_DUTY_BLACK;
    /* OC1M = 110 (PWM Mode 1), OC1PE = 1 (preload on update). */
    CH32_TIM1->CHCTLR1 = (6u << 4) | (1u << 3);
    CH32_TIM1->CCER = 1u;               /* CC1E */
    CH32_TIM1->BDTR = (1u << 15);       /* MOE */
    CH32_TIM1->SWEVGR = 1u;             /* UG: latch shadow registers */

#if NTSC_HAL_USE_DMA
    /* Configure DMA1 Channel 5 for TIM1_UP -> TIM1->CH1CVR. */
    ch32_dma_ch_t *ch5 = &CH32_DMA1->CH[4];
    ch5->CFGR = 0u;
    ch5->PADDR = (uint32_t)&CH32_TIM1->CH1CVR;
    /* DIR=1 (M->P), MINC=1, PSIZE=16-bit (01), MSIZE=8-bit (00), PL=VeryHigh (11). */
    ch5->CFGR = (1u << 4) | (1u << 7) | (1u << 8) | (3u << 12);
    CH32_TIM1->DMAINTENR = (1u << 8);   /* UDE */
#endif

    /* Configure TIM2 as horizontal line timer (63.556 us NTSC / 64 us PAL). */
    CH32_TIM2->CTLR1 = (1u << 7);       /* ARPE */
    CH32_TIM2->PSC = 0u;
    CH32_TIM2->ATRLR = (uint16_t)(LINE_TICKS - 1u);
    CH32_TIM2->CH1CVR = HSYNC_TICKS;
    CH32_TIM2->CH2CVR = ACTIVE_START_TICKS;
    CH32_TIM2->SWEVGR = 1u;
    CH32_TIM2->INTFR = 0u;
    /* Enable Update (line start) and CC1 (sync end); CC2 enables on active lines only. */
    CH32_TIM2->DMAINTENR = (1u << 0) | (1u << 1);

    CH32_PFIC_IENR2 = CH32_TIM2_IRQ_BIT;
}

void ntsc_hal_ch32v003_start(void) {
    CH32_TIM1->CTLR1 = (1u << 7) | 1u;  /* ARPE | CEN */
    CH32_TIM2->CTLR1 |= 1u;             /* CEN */
}

void ntsc_hal_ch32v003_stop(void) {
    CH32_TIM2->CTLR1 &= ~1u;
#if NTSC_HAL_USE_DMA
    CH32_DMA1->CH[4].CFGR &= ~1u;
#endif
    CH32_TIM1->CH1CVR = NTSC_DUTY_BLACK;
}

void ntsc_hal_ch32v003_tim2_isr(void) {
    uint32_t sr = CH32_TIM2->INTFR;
    CH32_TIM2->INTFR = ~sr;

    if (sr & (1u << 0)) {
        /* Line start: drop output to 0.0 V sync level. */
        CH32_TIM1->CH1CVR = NTSC_DUTY_SYNC;
#if NTSC_HAL_USE_DMA
        CH32_DMA1->CH[4].CFGR &= ~1u;
#endif
        g_current_kind = ntsc_begin_line(g_hal_video, &g_pending_dma_buf);
        CH32_TIM2->CH1CVR = (g_current_kind == NTSC_LINE_VSYNC) ? VSYNC_LONG_TICKS : HSYNC_TICKS;
        /* Keep CC2 IRQ off during VSYNC and blanking lines to save 70 IRQs/frame. */
        if (g_current_kind == NTSC_LINE_ACTIVE) {
            CH32_TIM2->INTFR = ~(1u << 2);
            CH32_TIM2->DMAINTENR |= (1u << 2);
        } else {
            CH32_TIM2->DMAINTENR &= ~(1u << 2);
        }
    }

    if (sr & (1u << 1)) {
        /* End of HSYNC/VSYNC pulse: return to 0.25 V black level. */
        CH32_TIM1->CH1CVR = NTSC_DUTY_BLACK;
        if (g_current_kind != NTSC_LINE_ACTIVE) {
            ntsc_finish_line(g_hal_video);
        }
    }

    if ((sr & (1u << 2)) && g_current_kind == NTSC_LINE_ACTIVE) {
        /* Start DMA immediately at CC2 for zero horizontal jitter, then render line N+1. */
        if (g_pending_dma_buf != 0) {
#if NTSC_HAL_USE_DMA
            ch32_dma_ch_t *ch5 = &CH32_DMA1->CH[4];
            ch5->CFGR &= ~1u;
            ch5->MADDR = (uint32_t)g_pending_dma_buf;
            ch5->CNTR = NTSC_LINE_BUF_SIZE;
            ch5->CFGR |= 1u;
#else
            ntsc_pwm_feed_rv32ec(g_pending_dma_buf,
                                 (volatile uint16_t *)&CH32_TIM1->CH1CVR,
                                 NTSC_LINE_BUF_SIZE);
#endif
        }
        ntsc_finish_line(g_hal_video);
    }
}
