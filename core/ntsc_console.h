#ifndef NTSC_CONSOLE_H
#define NTSC_CONSOLE_H

#include <stdint.h>
#include "ntsc_video.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    ntsc_video_t *video;
    uint8_t attr;
} ntsc_console_t;

void ntsc_con_init(ntsc_console_t *con, ntsc_video_t *video);
void ntsc_con_clear(ntsc_console_t *con);
void ntsc_con_goto(ntsc_console_t *con, uint8_t x, uint8_t y);
void ntsc_con_set_attr(ntsc_console_t *con, uint8_t attr);
void ntsc_con_set_cursor(ntsc_console_t *con, uint8_t enabled);
void ntsc_con_scroll_one(ntsc_console_t *con);
void ntsc_con_putc(ntsc_console_t *con, char c);
void ntsc_con_puts(ntsc_console_t *con, const char *s);

#ifdef __cplusplus
}
#endif

#endif /* NTSC_CONSOLE_H */
