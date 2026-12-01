#ifndef LCD_INTERFACE_H
#define LCD_INTERFACE_H

#include <stdint.h>

void LCD_Init(void);
void LCD_Command(uint8_t command);
void LCD_Data(uint8_t data);
void LCD_Set_Cursor(uint8_t row, uint8_t column);
void LCD_Print(const char *text);

#endif
