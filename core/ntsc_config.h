#ifndef NTSC_CONFIG_H
#define NTSC_CONFIG_H

/* Select video standard: 0 = NTSC 240p (262 lines), 1 = PAL-50 (312 lines). */
#ifndef NTSC_STANDARD_PAL
#define NTSC_STANDARD_PAL 0
#endif

/* Active horizontal width in pixels. Must be a multiple of 8. */
#ifndef NTSC_WIDTH
#define NTSC_WIDTH 256u
#endif

/* Active visible height in scanlines. */
#ifndef NTSC_ACTIVE_LINES
#define NTSC_ACTIVE_LINES 192u
#endif

/* 1 = ping-pong 2-line duty buffer, 0 = single-line buffer rendered in HBLANK. */
#ifndef NTSC_DOUBLE_BUFFER
#define NTSC_DOUBLE_BUFFER 1
#endif

/* 1 = use architecture assembly kernels, 0 = use portable C kernels. */
#ifndef NTSC_USE_ASM
#define NTSC_USE_ASM 0
#endif

/* 1 = place 64-byte nibble LUT in SRAM (.data) to avoid Flash wait states. */
#ifndef NTSC_LUT_IN_SRAM
#define NTSC_LUT_IN_SRAM 1
#endif

/*
 * TIM1 PWM carrier settings for 48 MHz default clock:
 *   ARR = 3 -> 4 ticks per PWM period -> 12 MHz PWM carrier.
 *   RCR = 1 -> 2 PWM periods per DMA update -> 8 cycles/pixel -> 6 MHz pixel clock.
 *
 * PWM Mode 1 duty levels (CCR in 0..ARR+1):
 *   0 -> 0%   (0.00 V sync)
 *   1 -> 25%  (0.25 V black, near 28.6% NTSC blanking)
 *   2 -> 50%  (0.50 V dark gray)
 *   3 -> 75%  (0.75 V light gray)
 *   4 -> 100% (1.00 V white)
 */
#ifndef NTSC_PWM_ARR
#define NTSC_PWM_ARR 3u
#endif

#ifndef NTSC_PWM_RCR
#define NTSC_PWM_RCR 1u
#endif

#ifndef NTSC_DUTY_SYNC
#define NTSC_DUTY_SYNC 0u
#endif

#ifndef NTSC_DUTY_BLACK
#define NTSC_DUTY_BLACK 1u
#endif

#ifndef NTSC_DUTY_GRAY
#define NTSC_DUTY_GRAY 2u
#endif

#ifndef NTSC_DUTY_LGRAY
#define NTSC_DUTY_LGRAY 3u
#endif

#ifndef NTSC_DUTY_WHITE
#define NTSC_DUTY_WHITE 4u
#endif

/* Frame timing geometry (times in 0.01 us units) for 240p NTSC or 288p PAL-50. */
#if NTSC_STANDARD_PAL
#define NTSC_TOTAL_LINES        312u
#define NTSC_VSYNC_LINES        3u
#define NTSC_FIRST_ACTIVE_LINE  46u
#define NTSC_LINE_US_X100       6400u
#define NTSC_HSYNC_US_X100      470u
#define NTSC_VSYNC_LONG_US_X100 5930u
#define NTSC_ACTIVE_START_US_X100 1050u
#else
#define NTSC_TOTAL_LINES        262u
#define NTSC_VSYNC_LINES        3u
#define NTSC_FIRST_ACTIVE_LINE  36u
#define NTSC_LINE_US_X100       6356u
#define NTSC_HSYNC_US_X100      470u
#define NTSC_VSYNC_LONG_US_X100 5886u
#define NTSC_ACTIVE_START_US_X100 940u
#endif

#define NTSC_US_X100_TO_TICKS(sysclk_hz, us_x100) \
    ((uint16_t)(((uint64_t)(sysclk_hz) * (uint64_t)(us_x100)) / 100000000ull))

/* Add one trailing black duty byte so DMA leaves output at black level. */
#define NTSC_LINE_BUF_SIZE   (NTSC_WIDTH + 1u)
/* Pad line stride to 4 bytes for aligned 32-bit stores on Cortex-M0 and RV32EC. */
#define NTSC_LINE_BUF_STRIDE ((NTSC_LINE_BUF_SIZE + 3u) & ~3u)

/* Blink period half-cycle in frames (~0.5 s at 60 Hz). */
#ifndef NTSC_BLINK_SHIFT
#define NTSC_BLINK_SHIFT 4u
#endif

#endif /* NTSC_CONFIG_H */
