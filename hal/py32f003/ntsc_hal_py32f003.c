#include "ntsc_hal_py32f003.h"
#include "py32f003_regs.h"

#define LINE_TICKS         NTSC_US_X100_TO_TICKS(NTSC_SYSCLK_HZ, NTSC_LINE_US_X100)
#define HSYNC_TICKS        NTSC_US_X100_TO_TICKS(NTSC_SYSCLK_HZ, NTSC_HSYNC_US_X100)
#define VSYNC_LONG_TICKS   NTSC_US_X100_TO_TICKS(NTSC_SYSCLK_HZ, NTSC_VSYNC_LONG_US_X100)
#define ACTIVE_START_TICKS NTSC_US_X100_TO_TICKS(NTSC_SYSCLK_HZ, NTSC_ACTIVE_START_US_X100)

static ntsc_video_t *g_hal_video = 0;
static const uint8_t *g_pending_dma_buf = 0;
static ntsc_line_kind_t g_current_kind = NTSC_LINE_BLANK;

void ntsc_hal_py32f003_init(ntsc_video_t *video) {
    g_hal_video = video;
    g_pending_dma_buf = 0;
    g_current_kind = NTSC_LINE_BLANK;

    py32_clock_init(NTSC_SYSCLK_HZ);

    /* Enable GPIOA, DMA1, TIM3, SYSCFG, and TIM1 clocks. */
    PY32_RCC->IOPENR  |= (1u << 0);     /* GPIOAEN */
    PY32_RCC->AHBENR  |= (1u << 0);     /* DMAEN */
    PY32_RCC->APBENR1 |= (1u << 1);     /* TIM3EN */
    PY32_RCC->APBENR2 |= (1u << 0) | (1u << 11); /* SYSCFGEN | TIM1EN */

    /* Configure PA1 as AF13 (TIM1_CH4), push-pull, very high speed (PA8 is unbonded on TSSOP20). */
    PY32_GPIOA->MODER   = (PY32_GPIOA->MODER   & ~(3u << 2))   | (2u << 2);
    PY32_GPIOA->OTYPER &= ~(1u << 1);
    PY32_GPIOA->PUPDR  &= ~(3u << 2);
    PY32_GPIOA->OSPEEDR = (PY32_GPIOA->OSPEEDR & ~(3u << 2))   | (3u << 2);
    PY32_GPIOA->AFRL    = (PY32_GPIOA->AFRL    & ~(0xFu << 4)) | (13u << 4);

    /* Configure TIM1 CH4: 12 MHz PWM carrier (ARR=3). Use OC4PE=0 for CPU-fed pixel edges. */
    PY32_TIM1->CR1 = 0u;
    PY32_TIM1->DIER = 0u;
    PY32_TIM1->PSC = 0u;
    PY32_TIM1->ARR = NTSC_PWM_ARR;
    PY32_TIM1->RCR = (NTSC_SYSCLK_HZ > 24000000u) ? NTSC_PWM_RCR : 0u;
    PY32_TIM1->CCR4 = NTSC_DUTY_BLACK;
#if NTSC_HAL_USE_DMA
    PY32_TIM1->CCMR2 = (6u << 12) | (1u << 11); /* OC4M = PWM Mode 1, OC4PE = 1 */
#else
    PY32_TIM1->CCMR2 = (6u << 12);              /* OC4M = PWM Mode 1, OC4PE = 0 */
#endif
    PY32_TIM1->CCER = (1u << 12);       /* CC4E */
    PY32_TIM1->BDTR = (1u << 15);       /* MOE */
    PY32_TIM1->EGR = 1u;                /* UG */

#if NTSC_HAL_USE_DMA
    /*
     * Silicon limit (PY32F003F18P6TU @ 48 MHz): DMA1 M->P takes >= 14 cycles/byte
     * (3.43 MHz max with PSIZE=16-bit). Use NTSC_WIDTH <= 160 with DMA or
     * NTSC_HAL_USE_DMA=0 (.ramfunc CPU loop) for 256 px.
     */
    py32_dma1_ch1_prime();
    PY32_SYSCFG_CFGR3 = (PY32_SYSCFG_CFGR3 & ~0x3Fu) |
                        PY32_DMA1_ACKLVL_FAST | PY32_DMA1_CH1_TIM1_UP;
    py32_dma_ch_t *ch1 = &PY32_DMA1->CH[0];
    ch1->CPAR = (uint32_t)&PY32_TIM1->CCR4;
    /* DIR=1 (M->P), MINC=1, PSIZE=16-bit (01), MSIZE=8-bit (00), PL=VeryHigh (11). */
    ch1->CCR = (1u << 4) | (1u << 7) | (1u << 8) | (3u << 12);
#endif

    /* Configure TIM3 as horizontal line timer. */
    PY32_TIM3->CR1 = (1u << 7);         /* ARPE */
    PY32_TIM3->PSC = 0u;
    PY32_TIM3->ARR = (uint16_t)(LINE_TICKS - 1u);
    PY32_TIM3->CCR1 = HSYNC_TICKS;
    PY32_TIM3->CCR2 = ACTIVE_START_TICKS;
    PY32_TIM3->EGR = 1u;
    PY32_TIM3->SR = 0u;
    /* Enable Update (line start) and CC1 (sync end); CC2 enables on active lines only. */
    PY32_TIM3->DIER = (1u << 0) | (1u << 1);

    /* Keep TIM3 (IRQ 16) at highest NVIC priority (0) for jitter-free sync. */
    PY32_NVIC_IPR4 &= ~0x000000FFu;
    PY32_NVIC_ISER = PY32_TIM3_IRQ_BIT;
}

void ntsc_hal_py32f003_start(void) {
    PY32_TIM1->CNT = 0u;
    PY32_TIM3->CNT = 0u;
    PY32_TIM1->CR1 = (1u << 7) | 1u;
    PY32_TIM3->CR1 |= 1u;
}

void ntsc_hal_py32f003_stop(void) {
    PY32_TIM3->CR1 &= ~1u;
#if NTSC_HAL_USE_DMA
    PY32_TIM1->DIER = 0u;
    PY32_DMA1->CH[0].CCR &= ~1u;
#endif
    PY32_TIM1->CCR4 = NTSC_DUTY_BLACK;
}

void ntsc_hal_py32f003_tim3_isr(void) {
    uint32_t sr = PY32_TIM3->SR;
    PY32_TIM3->SR = ~sr;

    if (sr & (1u << 0)) {
        /* Line start: drop output to 0.0 V sync level and gate off TIM1 DMA requests. */
#if NTSC_HAL_USE_DMA
        PY32_TIM1->DIER = 0u;
        PY32_DMA1->CH[0].CCR &= ~1u;
#endif
        PY32_TIM1->CCR4 = NTSC_DUTY_SYNC;
        g_current_kind = ntsc_begin_line(g_hal_video, &g_pending_dma_buf);
        PY32_TIM3->CCR1 = (g_current_kind == NTSC_LINE_VSYNC) ? VSYNC_LONG_TICKS : HSYNC_TICKS;
        /* Keep CC2 IRQ off during VSYNC and blanking lines to save 70 IRQs/frame. */
        if (g_current_kind == NTSC_LINE_ACTIVE) {
            PY32_TIM3->SR = ~(1u << 2);
            PY32_TIM3->DIER |= (1u << 2);
            /* Discard stale CC2IF left over from the preceding blanking line. */
            sr &= ~(1u << 2);
        } else {
            PY32_TIM3->DIER &= ~(1u << 2);
        }
    }

    if (sr & (1u << 1)) {
        /* End of HSYNC/VSYNC pulse: return to 0.25 V black level. */
        PY32_TIM1->CCR4 = NTSC_DUTY_BLACK;
        if (g_current_kind != NTSC_LINE_ACTIVE) {
            ntsc_finish_line(g_hal_video);
        }
    }

    if ((sr & (1u << 2)) && g_current_kind == NTSC_LINE_ACTIVE) {
        /* Start DMA immediately at CC2 for zero horizontal jitter, then render line N+1. */
        if (g_pending_dma_buf != 0) {
#if NTSC_HAL_USE_DMA
            py32_dma_ch_t *ch1 = &PY32_DMA1->CH[0];
            PY32_TIM1->CR1 = 0u;
            PY32_TIM1->DIER = 0u;
            PY32_TIM1->CNT = 0u;
            PY32_TIM1->EGR = 1u;
            PY32_TIM1->SR = 0u;
            ch1->CCR &= ~1u;
            PY32_DMA1->IFCR = 0x0Fu;
            ch1->CMAR = (uint32_t)g_pending_dma_buf;
            ch1->CNDTR = NTSC_LINE_BUF_SIZE;
            ch1->CCR |= 1u;
            PY32_TIM1->DIER = (1u << 8); /* UDE */
            PY32_TIM1->CR1 = (1u << 7) | 1u;
#else
            ntsc_pwm_feed_m0(g_pending_dma_buf,
                             (volatile uint16_t *)&PY32_TIM1->CCR4,
                             NTSC_LINE_BUF_SIZE);
#endif
        }
        ntsc_finish_line(g_hal_video);
    }
}
