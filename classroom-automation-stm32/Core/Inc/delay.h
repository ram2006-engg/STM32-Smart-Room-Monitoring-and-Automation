#ifndef DELAY_H
#define DELAY_H

#include <stdint.h>

void Delay_Init(void);
void Delay_us(uint32_t microseconds);
void Delay_ms(uint32_t milliseconds);

#endif
