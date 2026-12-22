#ifndef NTSC_HAL_PY32F003_H
#define NTSC_HAL_PY32F003_H

#include "ntsc_video.h"

/* 1 = TIM1_UP DMA1 Channel 1, 0 = CPU-fed 8-cycle/pixel fallback (PY32F002A). */
#ifndef NTSC_HAL_USE_DMA
#define NTSC_HAL_USE_DMA 1
#endif

/* Target CPU clock in Hz (48 MHz PLL or 24 MHz HSI). */
#ifndef NTSC_SYSCLK_HZ
#define NTSC_SYSCLK_HZ 48000000u
#endif

/* Configure clock, PA1 (TIM1_CH4 AF13) PWM, DMA1 Ch1, and TIM3 line IRQ. */
void ntsc_hal_py32f003_init(ntsc_video_t *video);
void ntsc_hal_py32f003_start(void);
void ntsc_hal_py32f003_stop(void);

/* Bind this handler to TIM3_IRQHandler in the vector table. */
void ntsc_hal_py32f003_tim3_isr(void);

/* Cycle-exact 8-cycle/pixel CPU-fed fallback from arch/cortex_m0. */
void ntsc_pwm_feed_m0(const uint8_t *src, volatile uint16_t *ccr, uint32_t count);

#endif /* NTSC_HAL_PY32F003_H */
