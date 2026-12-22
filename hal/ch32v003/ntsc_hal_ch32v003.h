#ifndef NTSC_HAL_CH32V003_H
#define NTSC_HAL_CH32V003_H

#include "ntsc_video.h"

/* 1 = TIM1_UP DMA1 Channel 5, 0 = CPU-fed 8-cycle/pixel fallback loop. */
#ifndef NTSC_HAL_USE_DMA
#define NTSC_HAL_USE_DMA 1
#endif

/* Target CPU clock in Hz (CH32V003 HSI + PLL = 48 MHz). */
#ifndef NTSC_SYSCLK_HZ
#define NTSC_SYSCLK_HZ 48000000u
#endif

/* Configure 48 MHz clock, PD2 (TIM1_CH1) PWM, DMA1 Ch5, and TIM2 line IRQ. */
void ntsc_hal_ch32v003_init(ntsc_video_t *video);
void ntsc_hal_ch32v003_start(void);
void ntsc_hal_ch32v003_stop(void);

/* Bind this handler to TIM2_IRQHandler in the vector table. */
void ntsc_hal_ch32v003_tim2_isr(void);

/* Cycle-exact 8-cycle/pixel CPU-fed fallback from arch/rv32ec. */
void ntsc_pwm_feed_rv32ec(const uint8_t *src, volatile uint16_t *ccr, uint32_t count);

#endif /* NTSC_HAL_CH32V003_H */
