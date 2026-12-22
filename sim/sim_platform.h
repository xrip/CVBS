#ifndef SIM_PLATFORM_H
#define SIM_PLATFORM_H

#include <stdint.h>

void sim_platform_init(void);
void sim_putc(char c);
void sim_exit(int code);

#endif /* SIM_PLATFORM_H */
