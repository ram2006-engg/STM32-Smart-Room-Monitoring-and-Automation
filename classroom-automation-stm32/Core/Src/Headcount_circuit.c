#include "headcount_circuit.h"
#include "stm32f4xx.h"
#include "delay.h"

/*
 * Sensor 1: TRIG PB10 / D6, ECHO PA4 / A2 through a voltage divider.
 * Sensor 2: TRIG PA7 / D11, ECHO PA6 / D12 through a voltage divider.
 *
 * Direction assumption:
 * Sensor 1 first, then Sensor 2 = entry.
 * Sensor 2 first, then Sensor 1 = exit.
 */

#define SENSOR1_TRIG_GPIO       GPIOB
#define SENSOR1_TRIG_PIN        10U
#define SENSOR1_ECHO_GPIO       GPIOA
#define SENSOR1_ECHO_PIN        4U

#define SENSOR2_TRIG_GPIO       GPIOA
#define SENSOR2_TRIG_PIN        7U
#define SENSOR2_ECHO_GPIO       GPIOA
#define SENSOR2_ECHO_PIN        6U

#define INVALID_DISTANCE        0xFFFFFFFFUL
#define ECHO_TIMEOUT_US         30000U
#define SENSOR_SPACING_MS       60U

#define DETECT_ON_CM            25U
#define DETECT_OFF_CM           35U
#define SEQUENCE_TIMEOUT_CYCLES 25U

/*
 * Error codes:
 * 0 = measurement succeeded
 * 1 = ECHO was already high before triggering
 * 2 = ECHO did not go high
 * 3 = ECHO stayed high too long
 * 4 = distance was outside 2–400 cm
 */

volatile uint32_t headcount_value = 0U;
volatile uint32_t headcount_entries = 0U;
volatile uint32_t headcount_exits = 0U;

volatile uint32_t headcount_distance_cm = INVALID_DISTANCE;
volatile uint32_t headcount_distance2_cm = INVALID_DISTANCE;

volatile uint32_t headcount_echo_errors = 0U;
volatile uint32_t headcount_sensor1_echo_errors = 0U;
volatile uint32_t headcount_sensor2_echo_errors = 0U;

volatile uint8_t headcount_ultrasonic_active = 0U;
volatile uint8_t headcount_ultrasonic2_active = 0U;

volatile uint8_t headcount_sensor1_error_code = 0U;
volatile uint8_t headcount_sensor2_error_code = 0U;

/*
 * State:
 * 0 = waiting for a sensor to activate
 * 1 = Sensor 1 activated first; waiting for Sensor 2 (entry)
 * 2 = Sensor 2 activated first; waiting for Sensor 1 (exit)
 * 3 = locked until both sensors clear
 */
volatile uint8_t headcount_state = 3U;

static uint8_t sequence_cycles = 0U;
static uint8_t clear_cycles = 0U;

static void Configure_Output(GPIO_TypeDef *gpio, uint32_t pin)
{
    uint32_t shift = pin * 2U;
    uint32_t mask = 1UL << pin;

    gpio->BSRR = mask << 16U;
    gpio->MODER &= ~(3UL << shift);
    gpio->MODER |=  (1UL << shift);
    gpio->OTYPER &= ~mask;
    gpio->OSPEEDR &= ~(3UL << shift);
    gpio->PUPDR &= ~(3UL << shift);
}

static void Configure_Echo_Input(GPIO_TypeDef *gpio, uint32_t pin)
{
    uint32_t shift = pin * 2U;

    gpio->MODER &= ~(3UL << shift);
    gpio->PUPDR &= ~(3UL << shift);

    /* ECHO is divided to 3.3 V; use a pull-down for a defined idle state. */
    gpio->PUPDR |= (2UL << shift);
}

static uint32_t Read_Ultrasonic_CM(GPIO_TypeDef *trig_gpio,
                                   uint32_t trig_pin,
                                   GPIO_TypeDef *echo_gpio,
                                   uint32_t echo_pin,
                                   volatile uint8_t *error_code)
{
    uint32_t trig_mask = 1UL << trig_pin;
    uint32_t echo_mask = 1UL << echo_pin;
    uint32_t start_time;
    uint32_t pulse_width_us;
    uint32_t distance_cm;

    *error_code = 0U;

    if ((echo_gpio->IDR & echo_mask) != 0U)
    {
        *error_code = 1U;
        return INVALID_DISTANCE;
    }

    /* HC-SR04 trigger pulse: at least 10 microseconds HIGH. */
    trig_gpio->BSRR = trig_mask << 16U;
    Delay_us(2U);
    trig_gpio->BSRR = trig_mask;
    Delay_us(10U);
    trig_gpio->BSRR = trig_mask << 16U;

    /* Wait for ECHO rising edge, with a timeout. */
    start_time = TIM2->CNT;
    while ((echo_gpio->IDR & echo_mask) == 0U)
    {
        if ((uint32_t)(TIM2->CNT - start_time) >= ECHO_TIMEOUT_US)
        {
            *error_code = 2U;
            return INVALID_DISTANCE;
        }
    }

    /* Measure ECHO HIGH pulse width. */
    start_time = TIM2->CNT;
    while ((echo_gpio->IDR & echo_mask) != 0U)
    {
        if ((uint32_t)(TIM2->CNT - start_time) >= ECHO_TIMEOUT_US)
        {
            *error_code = 3U;
            return INVALID_DISTANCE;
        }
    }

    pulse_width_us = (uint32_t)(TIM2->CNT - start_time);
    distance_cm = pulse_width_us / 58U;

    if ((distance_cm < 2U) || (distance_cm > 400U))
    {
        *error_code = 4U;
        return INVALID_DISTANCE;
    }

    return distance_cm;
}

static void Update_Active_Flag(uint32_t distance_cm,
                               volatile uint8_t *active)
{
    if (distance_cm <= DETECT_ON_CM)
    {
        *active = 1U;
    }
    else if (distance_cm >= DETECT_OFF_CM)
    {
        *active = 0U;
    }
    /* Between the thresholds, retain the previous state to reduce chatter. */
}

static void Update_Headcount_State(void)
{
    switch (headcount_state)
    {
        case 0U:
            sequence_cycles = 0U;

            if ((headcount_ultrasonic_active != 0U) &&
                (headcount_ultrasonic2_active == 0U))
            {
                headcount_state = 1U;
            }
            else if ((headcount_ultrasonic2_active != 0U) &&
                     (headcount_ultrasonic_active == 0U))
            {
                headcount_state = 2U;
            }
            else if ((headcount_ultrasonic_active != 0U) &&
                     (headcount_ultrasonic2_active != 0U))
            {
                /* Both activated together; direction cannot be determined. */
                headcount_state = 3U;
                clear_cycles = 0U;
            }
            break;

        case 1U:
            if (headcount_ultrasonic2_active != 0U)
            {
                headcount_value++;
                headcount_entries++;
                headcount_state = 3U;
                clear_cycles = 0U;
                sequence_cycles = 0U;
            }
            else if (++sequence_cycles >= SEQUENCE_TIMEOUT_CYCLES)
            {
                headcount_state = 3U;
                clear_cycles = 0U;
                sequence_cycles = 0U;
            }
            break;

        case 2U:
            if (headcount_ultrasonic_active != 0U)
            {
                if (headcount_value > 0U)
                {
                    headcount_value--;
                }

                headcount_exits++;
                headcount_state = 3U;
                clear_cycles = 0U;
                sequence_cycles = 0U;
            }
            else if (++sequence_cycles >= SEQUENCE_TIMEOUT_CYCLES)
            {
                headcount_state = 3U;
                clear_cycles = 0U;
                sequence_cycles = 0U;
            }
            break;

        case 3U:
        default:
            if ((headcount_ultrasonic_active == 0U) &&
                (headcount_ultrasonic2_active == 0U))
            {
                if (++clear_cycles >= 2U)
                {
                    clear_cycles = 0U;
                    sequence_cycles = 0U;
                    headcount_state = 0U;
                }
            }
            else
            {
                clear_cycles = 0U;
            }
            break;
    }
}

void Headcount_Init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN |
                    RCC_AHB1ENR_GPIOBEN;
    (void)RCC->AHB1ENR;

    Configure_Output(SENSOR1_TRIG_GPIO, SENSOR1_TRIG_PIN);
    Configure_Echo_Input(SENSOR1_ECHO_GPIO, SENSOR1_ECHO_PIN);
    Configure_Output(SENSOR2_TRIG_GPIO, SENSOR2_TRIG_PIN);
    Configure_Echo_Input(SENSOR2_ECHO_GPIO, SENSOR2_ECHO_PIN);

    headcount_value = 0U;
    headcount_entries = 0U;
    headcount_exits = 0U;

    headcount_distance_cm = INVALID_DISTANCE;
    headcount_distance2_cm = INVALID_DISTANCE;

    headcount_echo_errors = 0U;
    headcount_sensor1_echo_errors = 0U;
    headcount_sensor2_echo_errors = 0U;

    headcount_ultrasonic_active = 0U;
    headcount_ultrasonic2_active = 0U;
    headcount_sensor1_error_code = 0U;
    headcount_sensor2_error_code = 0U;

    sequence_cycles = 0U;
    clear_cycles = 0U;
    headcount_state = 3U;
}

void Headcount_Process(void)
{
    uint32_t distance1;
    uint32_t distance2;

    distance1 = Read_Ultrasonic_CM(SENSOR1_TRIG_GPIO,
                                   SENSOR1_TRIG_PIN,
                                   SENSOR1_ECHO_GPIO,
                                   SENSOR1_ECHO_PIN,
                                   &headcount_sensor1_error_code);

    /* Let the first echo die away before pinging the second sensor. */
    Delay_ms(SENSOR_SPACING_MS);

    distance2 = Read_Ultrasonic_CM(SENSOR2_TRIG_GPIO,
                                   SENSOR2_TRIG_PIN,
                                   SENSOR2_ECHO_GPIO,
                                   SENSOR2_ECHO_PIN,
                                   &headcount_sensor2_error_code);

    if (distance1 == INVALID_DISTANCE)
    {
        headcount_distance_cm = INVALID_DISTANCE;
        headcount_sensor1_echo_errors++;
        headcount_echo_errors++;
        headcount_ultrasonic_active = 0U;
    }
    else
    {
        headcount_distance_cm = distance1;
        Update_Active_Flag(distance1, &headcount_ultrasonic_active);
    }

    if (distance2 == INVALID_DISTANCE)
    {
        headcount_distance2_cm = INVALID_DISTANCE;
        headcount_sensor2_echo_errors++;
        headcount_echo_errors++;
        headcount_ultrasonic2_active = 0U;
    }
    else
    {
        headcount_distance2_cm = distance2;
        Update_Active_Flag(distance2, &headcount_ultrasonic2_active);
    }

    if ((distance1 == INVALID_DISTANCE) ||
        (distance2 == INVALID_DISTANCE))
    {
        /* Do not infer direction from an incomplete pair of readings. */
        headcount_state = 3U;
        clear_cycles = 0U;
        sequence_cycles = 0U;
    }
    else
    {
        Update_Headcount_State();
    }

    Delay_ms(SENSOR_SPACING_MS);
}
