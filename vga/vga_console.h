#ifndef VGA_CONSOLE_H
#define VGA_CONSOLE_H

#include <stdint.h>
#include "vga_video.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    vga_video_t *video;
    uint8_t attr;
} vga_console_t;

void vga_con_init(vga_console_t *con, vga_video_t *video);
void vga_con_clear(vga_console_t *con);
void vga_con_goto(vga_console_t *con, uint8_t x, uint8_t y);
void vga_con_set_color(vga_console_t *con, uint8_t fg, uint8_t bg);
void vga_con_set_cursor(vga_console_t *con, uint8_t enabled, uint8_t color);
void vga_con_scroll_one(vga_console_t *con);
void vga_con_putc(vga_console_t *con, char c);
void vga_con_puts(vga_console_t *con, const char *s);

#ifdef __cplusplus
}
#endif

#endif /* VGA_CONSOLE_H */
