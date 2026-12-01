#include "LCD_interface.h"
#include "stm32f4xx.h"
#include "delay.h"

/*
 * LCD connections:
 *
 * RS  -> PA10 / D2
 * E   -> PB6  / D10
 * DB4 -> PB4  / D5
 * DB5 -> PB10 / D6
 * DB6 -> PA9  / D8
 * DB7 -> PC7  / D9
 * R/W -> GND
 */

static void GPIO_init(void);
static void enable_pulse_init(void);
static void LCD_write_nibble(uint8_t nibble);
static void LCD_Send_byte(uint8_t value, uint8_t rs);


static void GPIO_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN |
                    RCC_AHB1ENR_GPIOBEN |
                    RCC_AHB1ENR_GPIOCEN;

    (void)RCC->AHB1ENR;

    /* PA9 = DB6, PA10 = RS */
    GPIOA->MODER &= ~((3UL << 18U) | (3UL << 20U));
    GPIOA->MODER |=  (1UL << 18U) | (1UL << 20U);

    GPIOA->OTYPER &= ~((1UL << 9U) | (1UL << 10U));
    GPIOA->OSPEEDR &= ~((3UL << 18U) | (3UL << 20U));
    GPIOA->PUPDR &= ~((3UL << 18U) | (3UL << 20U));

    /* PB4 = DB4, PB6 = E, PB10 = DB5 */
    GPIOB->MODER &= ~((3UL << 8U) |
                      (3UL << 12U) |
                      (3UL << 20U));

    GPIOB->MODER |=  (1UL << 8U) |
                     (1UL << 12U) |
                     (1UL << 20U);

    GPIOB->OTYPER &= ~((1UL << 4U) |
                       (1UL << 6U) |
                       (1UL << 10U));

    GPIOB->OSPEEDR &= ~((3UL << 8U) |
                        (3UL << 12U) |
                        (3UL << 20U));

    GPIOB->PUPDR &= ~((3UL << 8U) |
                      (3UL << 12U) |
                      (3UL << 20U));

    /* PC7 = DB7 */
    GPIOC->MODER &= ~(3UL << 14U);
    GPIOC->MODER |=  (1UL << 14U);

    GPIOC->OTYPER &= ~(1UL << 7U);
    GPIOC->OSPEEDR &= ~(3UL << 14U);
    GPIOC->PUPDR &= ~(3UL << 14U);

    /* Initially set RS, E, DB4–DB7 LOW */
    GPIOA->BSRR = (1UL << (9U + 16U)) |
                  (1UL << (10U + 16U));

    GPIOB->BSRR = (1UL << (4U + 16U)) |
                  (1UL << (6U + 16U)) |
                  (1UL << (10U + 16U));

    GPIOC->BSRR = (1UL << (7U + 16U));
}


static void enable_pulse_init(void)
{
    /* PB6 LOW */
    GPIOB->BSRR = (1UL << (6U + 16U));
    Delay_us(2U);

    /* PB6 HIGH */
    GPIOB->BSRR = (1UL << 6U);
    Delay_us(5U);

    /* PB6 LOW: LCD reads the data here */
    GPIOB->BSRR = (1UL << (6U + 16U));
    Delay_us(5U);
}


static void LCD_write_nibble(uint8_t nibble)
{
    /* Clear DB4, DB5, DB6 and DB7 */
    GPIOB->BSRR = (1UL << (4U + 16U)) |
                  (1UL << (10U + 16U));

    GPIOA->BSRR = (1UL << (9U + 16U));
    GPIOC->BSRR = (1UL << (7U + 16U));

    /* Set DB4 */
    if ((nibble & 0x01U) != 0U)
    {
        GPIOB->BSRR = (1UL << 4U);
    }

    /* Set DB5 */
    if ((nibble & 0x02U) != 0U)
    {
        GPIOB->BSRR = (1UL << 10U);
    }

    /* Set DB6 */
    if ((nibble & 0x04U) != 0U)
    {
        GPIOA->BSRR = (1UL << 9U);
    }

    /* Set DB7 */
    if ((nibble & 0x08U) != 0U)
    {
        GPIOC->BSRR = (1UL << 7U);
    }

    Delay_us(5U);

    enable_pulse_init();
}


static void LCD_Send_byte(uint8_t value, uint8_t rs)
{
    if (rs == 0U)
    {
        /* RS LOW: command mode */
        GPIOA->BSRR = (1UL << (10U + 16U));
    }
    else
    {
        /* RS HIGH: character mode */
        GPIOA->BSRR = (1UL << 10U);
    }

    Delay_us(5U);

    /* Send upper four bits first */
    LCD_write_nibble((uint8_t)(value >> 4U));

    /* Send lower four bits second */
    LCD_write_nibble((uint8_t)(value & 0x0FU));

    Delay_us(200U);
}


void LCD_Command(uint8_t command)
{
    LCD_Send_byte(command, 0U);

    if ((command == 0x01U) || (command == 0x02U))
    {
        Delay_ms(5U);
    }
}


void LCD_Data(uint8_t data)
{
    LCD_Send_byte(data, 1U);
}


void LCD_Init(void)
{
    GPIO_init();

    Delay_ms(200U);

    /* RS LOW for initialization */
    GPIOA->BSRR = (1UL << (10U + 16U));

    /* Force LCD into 4-bit mode */
    LCD_write_nibble(0x03U);
    Delay_ms(10U);

    LCD_write_nibble(0x03U);
    Delay_ms(5U);

    LCD_write_nibble(0x03U);
    Delay_ms(5U);

    LCD_write_nibble(0x02U);
    Delay_ms(5U);

    /* 4-bit, two lines, 5x8 font */
    LCD_Command(0x28U);

    /* Display off during setup */
    LCD_Command(0x08U);

    /* Clear LCD */
    LCD_Command(0x01U);

    /* Cursor moves right */
    LCD_Command(0x06U);

    /* Display on, cursor off */
    LCD_Command(0x0CU);
}


void LCD_Set_Cursor(uint8_t row, uint8_t column)
{
    if (column > 15U)
    {
        column = 15U;
    }

    if (row == 0U)
    {
        LCD_Command((uint8_t)(0x80U + column));
    }
    else
    {
        LCD_Command((uint8_t)(0xC0U + column));
    }
}


void LCD_Print(const char *text)
{
    if (text == 0)
    {
        return;
    }

    while (*text != '\0')
    {
        LCD_Data((uint8_t)*text);
        text++;
    }
}
