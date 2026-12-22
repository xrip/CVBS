#ifndef VGA_HAL_PY32F003_H
#define VGA_HAL_PY32F003_H

#include "vga_video.h"

/* Target CPU clock in Hz (48 MHz PLL). */
#ifndef VGA_SYSCLK_HZ
#define VGA_SYSCLK_HZ 48000000u
#endif

/*
 * Pin mapping on PY32F003F6P6 (20-pin):
 *   PA0..PA3 : 4-bit RGBI color outputs (B, G, R, Intensity) via DMA1 Ch1
 *   PA6      : HSYNC (TIM3_CH1 AF1 hardware PWM, negative polarity)
 *   PB0      : VSYNC (GPIO push-pull on GPIOB, negative polarity)
 */
void vga_hal_py32f003_init(vga_video_t *video);
void vga_hal_py32f003_start(void);
void vga_hal_py32f003_stop(void);

/* Bind this handler to TIM3_IRQHandler in the vector table. */
void vga_hal_py32f003_tim3_isr(void);

#endif /* VGA_HAL_PY32F003_H */
