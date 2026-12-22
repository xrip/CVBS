#ifndef VGA_CONFIG_H
#define VGA_CONFIG_H

/* Active horizontal width in pixels. Must be a multiple of 8 (default 160 @ 8 MHz DMA). */
#ifndef VGA_WIDTH
#define VGA_WIDTH 160u
#endif

/* Active visible height in raw VGA lines (centered inside 480 lines). */
#ifndef VGA_ACTIVE_LINES
#define VGA_ACTIVE_LINES 400u
#endif

/* 1 = ping-pong 2-line buffer, 0 = single-line buffer. */
#ifndef VGA_DOUBLE_BUFFER
#define VGA_DOUBLE_BUFFER 1
#endif

/* 1 = use architecture assembly kernels, 0 = use portable C kernels. */
#ifndef VGA_USE_ASM
#define VGA_USE_ASM 0
#endif

/* 1 = place 64-byte mask and splat LUTs in SRAM (.data) for 0-wait lookups. */
#ifndef VGA_LUT_IN_SRAM
#define VGA_LUT_IN_SRAM 1
#endif

/*
 * Pixel clock timer reload for TIM1_UP -> DMA -> GPIO->ODR at 48 MHz:
 *   ARR = 5 -> 6 cycles/pixel -> 8.0 MHz pixel clock (160 px = 20.0 us)
 *   ARR = 7 -> 8 cycles/pixel -> 6.0 MHz pixel clock (128 px = 21.3 us)
 */
#ifndef VGA_PIXEL_ARR
#define VGA_PIXEL_ARR 5u
#endif

/* Standard VESA 640x480 @ 60 Hz timing (times in 0.01 us units). */
#define VGA_TOTAL_LINES          525u
#define VGA_VISIBLE_LINES        480u
#define VGA_VSYNC_START_LINE     490u
#define VGA_VSYNC_END_LINE       492u
#define VGA_FIRST_ACTIVE_LINE    ((VGA_VISIBLE_LINES - VGA_ACTIVE_LINES) / 2u)

#define VGA_LINE_US_X100         3178u
#define VGA_HSYNC_US_X100        381u
#define VGA_ACTIVE_START_US_X100 620u

#define VGA_US_X100_TO_TICKS(sysclk_hz, us_x100) \
    ((uint16_t)(((uint64_t)(sysclk_hz) * (uint64_t)(us_x100)) / 100000000ull))

/* Add one trailing 0x00 black byte so DMA blanks RGBI pins after the line. */
#define VGA_LINE_BUF_SIZE   (VGA_WIDTH + 1u)
#define VGA_LINE_BUF_STRIDE ((VGA_LINE_BUF_SIZE + 3u) & ~3u)

/* Classic MS-DOS 4-bit RGBI colors (bit0=B, bit1=G, bit2=R, bit3=Intensity). */
#define VGA_BLACK         0x0u
#define VGA_BLUE          0x1u
#define VGA_GREEN         0x2u
#define VGA_CYAN          0x3u
#define VGA_RED           0x4u
#define VGA_MAGENTA       0x5u
#define VGA_BROWN         0x6u
#define VGA_LIGHT_GRAY    0x7u
#define VGA_DARK_GRAY     0x8u
#define VGA_BRIGHT_BLUE   0x9u
#define VGA_BRIGHT_GREEN  0xAu
#define VGA_BRIGHT_CYAN   0xBu
#define VGA_BRIGHT_RED    0xCu
#define VGA_BRIGHT_MAGENTA 0xDu
#define VGA_YELLOW        0xEu
#define VGA_WHITE         0xFu

/* Pack foreground (bits 3..0) and background (bits 7..4) like MS-DOS 0xB800. */
#define VGA_ATTR(fg, bg) ((uint8_t)(((fg) & 0x0Fu) | (((bg) & 0x0Fu) << 4)))

#ifndef VGA_BLINK_SHIFT
#define VGA_BLINK_SHIFT 4u
#endif

#endif /* VGA_CONFIG_H */
