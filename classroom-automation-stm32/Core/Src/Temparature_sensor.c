#include "temparature_sensor.h"
#include "delay.h"
#include "stm32f4xx.h"

/*
 * DHT22 connection:
 * DATA -> PB5 (Arduino D4)
 */

#define DHT22_GPIO              GPIOB
#define DHT22_GPIO_CLK_ENABLE   RCC_AHB1ENR_GPIOBEN
#define DHT22_PIN               5U
#define DHT22_PIN_MASK          (1UL << DHT22_PIN)

/* Variables visible in Live Expressions */
volatile uint8_t dht22_driver_error = 0U;
volatile uint8_t dht22_raw_data[5] = {0U};

static uint8_t DHT22_Wait_For_State(uint8_t required_high,
                                     uint32_t timeout_us);

static void DHT22_Start(void);
static uint8_t DHT22_Check_Response(void);
static uint8_t DHT22_Read_Byte(uint8_t *value);

void DHT22_Set_Pin_Output(void)
{
    RCC->AHB1ENR |= DHT22_GPIO_CLK_ENABLE;
    (void)RCC->AHB1ENR;

    /* PB5 general-purpose output mode */
    DHT22_GPIO->MODER &= ~(3UL << (DHT22_PIN * 2U));
    DHT22_GPIO->MODER |=  (1UL << (DHT22_PIN * 2U));

    /* Open-drain output */
    DHT22_GPIO->OTYPER |= DHT22_PIN_MASK;

    /* Medium speed */
    DHT22_GPIO->OSPEEDR &= ~(3UL << (DHT22_PIN * 2U));
    DHT22_GPIO->OSPEEDR |=  (1UL << (DHT22_PIN * 2U));

    /* Internal pull-up */
    DHT22_GPIO->PUPDR &= ~(3UL << (DHT22_PIN * 2U));
    DHT22_GPIO->PUPDR |=  (1UL << (DHT22_PIN * 2U));
}

void DHT22_Set_Pin_Input(void)
{
    RCC->AHB1ENR |= DHT22_GPIO_CLK_ENABLE;
    (void)RCC->AHB1ENR;

    /* PB5 input mode */
    DHT22_GPIO->MODER &= ~(3UL << (DHT22_PIN * 2U));

    /* Internal pull-up */
    DHT22_GPIO->PUPDR &= ~(3UL << (DHT22_PIN * 2U));
    DHT22_GPIO->PUPDR |=  (1UL << (DHT22_PIN * 2U));
}

static void DHT22_Start(void)
{
    DHT22_Set_Pin_Output();

    /* Drive DATA LOW for at least 1 ms */
    DHT22_GPIO->BSRR = (DHT22_PIN_MASK << 16U);
    Delay_us(1200U);

    /* Release DATA line */
    DHT22_GPIO->BSRR = DHT22_PIN_MASK;
    Delay_us(30U);

    DHT22_Set_Pin_Input();
}

static uint8_t DHT22_Wait_For_State(uint8_t required_high,
                                     uint32_t timeout_us)
{
    TIM2->CNT = 0U;

    while (1)
    {
        uint8_t pin_high;

        pin_high = ((DHT22_GPIO->IDR & DHT22_PIN_MASK) != 0U) ? 1U : 0U;

        if (pin_high == required_high)
        {
            return 1U;
        }

        if (TIM2->CNT >= timeout_us)
        {
            return 0U;
        }
    }
}

static uint8_t DHT22_Check_Response(void)
{
    /* Sensor pulls DATA LOW */
    if (!DHT22_Wait_For_State(0U, 120U))
    {
        return 0U;
    }

    /* Sensor releases DATA HIGH after about 80 us */
    if (!DHT22_Wait_For_State(1U, 120U))
    {
        return 0U;
    }

    /* Sensor pulls DATA LOW to begin data bits */
    if (!DHT22_Wait_For_State(0U, 120U))
    {
        return 0U;
    }

    return 1U;
}

static uint8_t DHT22_Read_Byte(uint8_t *value)
{
    uint8_t data = 0U;

    if (value == 0)
    {
        return 0U;
    }

    for (uint8_t bit = 0U; bit < 8U; bit++)
    {
        /* Wait for 50 us LOW part of one bit to end */
        if (!DHT22_Wait_For_State(1U, 120U))
        {
            return 0U;
        }

        /* Sample 40 us after rising edge */
        Delay_us(40U);

        data <<= 1U;

        if ((DHT22_GPIO->IDR & DHT22_PIN_MASK) != 0U)
        {
            data |= 1U;
        }

        /* Wait for HIGH pulse to end */
        if (!DHT22_Wait_For_State(0U, 120U))
        {
            return 0U;
        }
    }

    *value = data;

    return 1U;
}

uint8_t DHT22_Read_Data(float *temperature_c,
                        float *humidity_percent)
{
    uint8_t rx_data[5] = {0U};
    uint8_t checksum;
    uint16_t raw_humidity;
    uint16_t raw_temperature;
    uint32_t saved_primask;

    if ((temperature_c == 0) || (humidity_percent == 0))
    {
        dht22_driver_error = 4U;
        return 0U;
    }

    dht22_driver_error = 0U;

    /* DHT22 timing must not be interrupted */
    saved_primask = __get_PRIMASK();
    __disable_irq();

    DHT22_Start();

    if (!DHT22_Check_Response())
    {
        dht22_driver_error = 1U;

        if (saved_primask == 0U)
        {
            __enable_irq();
        }

        return 0U;
    }

    for (uint8_t index = 0U; index < 5U; index++)
    {
        if (!DHT22_Read_Byte(&rx_data[index]))
        {
            dht22_driver_error = 2U;

            if (saved_primask == 0U)
            {
                __enable_irq();
            }

            return 0U;
        }
    }

    if (saved_primask == 0U)
    {
        __enable_irq();
    }

    for (uint8_t index = 0U; index < 5U; index++)
    {
        dht22_raw_data[index] = rx_data[index];
    }

    checksum = (uint8_t)(rx_data[0] + rx_data[1] +
                         rx_data[2] + rx_data[3]);

    if (rx_data[4] != checksum)
    {
        dht22_driver_error = 3U;
        return 0U;
    }

    raw_humidity = ((uint16_t)rx_data[0] << 8U) |
                   (uint16_t)rx_data[1];

    raw_temperature = ((uint16_t)(rx_data[2] & 0x7FU) << 8U) |
                      (uint16_t)rx_data[3];

    *humidity_percent = (float)raw_humidity / 10.0f;
    *temperature_c = (float)raw_temperature / 10.0f;

    if ((rx_data[2] & 0x80U) != 0U)
    {
        *temperature_c = -*temperature_c;
    }

    dht22_driver_error = 0U;
    return 1U;
}
