#include "ntsc_console.h"

static uint8_t phys_row_of(const ntsc_video_t *v, uint8_t logical_y) {
    uint16_t r = (uint16_t)v->text_top_row + (uint16_t)logical_y;
    if (r >= v->text_rows) {
        r -= v->text_rows;
    }
    return (uint8_t)r;
}

static void clear_phys_row(const ntsc_console_t *con, uint8_t phys_row) {
    ntsc_video_t *v = con->video;
    if (v->mode == NTSC_MODE_TEXT_2B) {
        uint8_t *p = v->text_buf + (uint32_t)phys_row * v->text_cols * 2u;
        for (uint8_t x = 0; x < v->text_cols; ++x) {
            p[0] = (uint8_t)' ';
            p[1] = con->attr;
            p += 2;
        }
    } else {
        uint8_t *p = v->text_buf + (uint32_t)phys_row * v->text_cols;
        uint8_t blank = (uint8_t)' ' | ((con->attr & NTSC_ATTR_INVERT) ? NTSC_CELL1B_INVERT : 0u);
        for (uint8_t x = 0; x < v->text_cols; ++x) {
            p[x] = blank;
        }
    }
}

void ntsc_con_init(ntsc_console_t *con, ntsc_video_t *video) {
    con->video = video;
    con->attr = 0u;
    ntsc_con_clear(con);
}

void ntsc_con_clear(ntsc_console_t *con) {
    ntsc_video_t *v = con->video;
    v->text_top_row = 0u;
    v->cursor_x = 0u;
    v->cursor_y = 0u;
    for (uint8_t r = 0; r < v->text_rows; ++r) {
        clear_phys_row(con, r);
    }
}

void ntsc_con_goto(ntsc_console_t *con, uint8_t x, uint8_t y) {
    ntsc_video_t *v = con->video;
    if (x >= v->text_cols) {
        x = (uint8_t)(v->text_cols - 1u);
    }
    if (y >= v->text_rows) {
        y = (uint8_t)(v->text_rows - 1u);
    }
    v->cursor_x = x;
    v->cursor_y = y;
}

void ntsc_con_set_attr(ntsc_console_t *con, uint8_t attr) {
    con->attr = attr;
}

void ntsc_con_set_cursor(ntsc_console_t *con, uint8_t enabled) {
    con->video->cursor_enabled = enabled ? 1u : 0u;
}

void ntsc_con_scroll_one(ntsc_console_t *con) {
    ntsc_video_t *v = con->video;
    uint8_t old_top = v->text_top_row;
    uint8_t next_top = (uint8_t)(old_top + 1u);
    if (next_top >= v->text_rows) {
        next_top = 0u;
    }
    v->text_top_row = next_top;
    /* Clear only the recycled row for O(1) scrolling. */
    clear_phys_row(con, old_top);
}

static void newline(ntsc_console_t *con) {
    ntsc_video_t *v = con->video;
    v->cursor_x = 0u;
    if ((uint8_t)(v->cursor_y + 1u) < v->text_rows) {
        v->cursor_y++;
    } else {
        ntsc_con_scroll_one(con);
    }
}

void ntsc_con_putc(ntsc_console_t *con, char c) {
    ntsc_video_t *v = con->video;
    if (c == '\r') {
        v->cursor_x = 0u;
        return;
    }
    if (c == '\n') {
        newline(con);
        return;
    }
    if (c == '\b') {
        if (v->cursor_x > 0u) {
            v->cursor_x--;
        }
        return;
    }
    if (c == '\t') {
        uint8_t spaces = (uint8_t)(4u - (v->cursor_x & 3u));
        while (spaces-- > 0u) {
            ntsc_con_putc(con, ' ');
        }
        return;
    }

    uint8_t pr = phys_row_of(v, v->cursor_y);
    uint8_t code = (uint8_t)c & 0x7Fu;
    if (v->mode == NTSC_MODE_TEXT_2B) {
        uint8_t *p = v->text_buf + ((uint32_t)pr * v->text_cols + v->cursor_x) * 2u;
        p[0] = code;
        p[1] = con->attr;
    } else {
        uint8_t *p = v->text_buf + (uint32_t)pr * v->text_cols + v->cursor_x;
        *p = code | ((con->attr & NTSC_ATTR_INVERT) ? NTSC_CELL1B_INVERT : 0u);
    }

    v->cursor_x++;
    if (v->cursor_x >= v->text_cols) {
        newline(con);
    }
}

void ntsc_con_puts(ntsc_console_t *con, const char *s) {
    while (*s != '\0') {
        ntsc_con_putc(con, *s++);
    }
}
