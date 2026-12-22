#ifndef SIM_PLATFORM_H
#define SIM_PLATFORM_H

#include <stdint.h>

void sim_platform_init(void);
void sim_putc(char c);
void sim_exit(int code);

static inline void sim_puts(const char *s) {
    while (*s != '\0') {
        sim_putc(*s++);
    }
}

static inline void sim_put_u32(uint32_t v) {
    char buf[12];
    int n = 0;
    if (v == 0u) {
        sim_putc('0');
        return;
    }
    while (v != 0u) {
        uint32_t q = 0u;
        uint32_t r = v;
        while (r >= 10u) {
            r -= 10u;
            q++;
        }
        buf[n++] = (char)('0' + r);
        v = q;
    }
    while (n > 0) {
        sim_putc(buf[--n]);
    }
}

#endif /* SIM_PLATFORM_H */
