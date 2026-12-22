#ifndef VGA_HAL_CH32V003_H
#define VGA_HAL_CH32V003_H

#include "vga_video.h"

/* Target CPU clock in Hz (CH32V003 HSI + PLL = 48 MHz). */
#ifndef VGA_SYSCLK_HZ
#define VGA_SYSCLK_HZ 48000000u
#endif

/*
 * Pin mapping on CH32V003F4P6 (20-pin):
 *   PC0..PC3 : 4-bit RGBI color outputs (B, G, R, Intensity) via DMA1 Ch5
 *   PD4      : HSYNC (TIM2_CH1 hardware PWM, negative polarity)
 *   PD3      : VSYNC (GPIO push-pull, negative polarity)
 */
void vga_hal_ch32v003_init(vga_video_t *video);
void vga_hal_ch32v003_start(void);
void vga_hal_ch32v003_stop(void);

/* Bind this handler to TIM2_IRQHandler in the vector table. */
void vga_hal_ch32v003_tim2_isr(void);

#endif /* VGA_HAL_CH32V003_H */
