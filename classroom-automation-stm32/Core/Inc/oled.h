#ifndef OLED_H
#define OLED_H

#include <stdint.h>

extern volatile uint8_t oled_i2c_address;

uint8_t OLED_Init(void);
void OLED_Clear(void);
void OLED_SetCursor(uint8_t column, uint8_t page);
void OLED_WriteChar(char character);
void OLED_Print(const char *text);

#endif
