#include <stdint.h>
#include <stdio.h>

#include "stm32f4xx.h"
#include "system_stm32f4xx.h"

#include "headcount_circuit.h"
#include "light_detection.h"
#include "motion_detection.h"
#include "oled.h"
#include "temparature_sensor.h"

/* Provided by the shared delay.c module. */
void Delay_Init(void);
void Delay_ms(uint32_t milliseconds);

/* Fan automatic-control thresholds */
#define FAN_HIGH_TEMP_C          30.0f
#define FAN_LOW_TEMP_C           28.0f
#define FAN_HIGH_HUMIDITY        70.0f
#define FAN_LOW_HUMIDITY         65.0f

#define FAN_HIGH_DUTY_PERCENT    80U
#define FAN_LOW_DUTY_PERCENT     40U

/*
 * Your measurements show:
 *   low ADC reading  = bright
 *   high ADC reading = dark
 */
#define LIGHT_DARK_THRESHOLD     3000U
#define LIGHT_BRIGHT_THRESHOLD   2500U

/* DHT22: take readings at least 2 seconds apart. */
#define DHT_READ_EVERY_LOOPS     20U

/* Live Expressions: DHT22 */
volatile float dht_temperature = 0.0f;
volatile float dht_humidity = 0.0f;
volatile uint8_t dht_status = 0U;
volatile uint8_t dht_data_valid = 0U;
volatile uint32_t dht_attempts = 0U;
volatile uint32_t dht_success_count = 0U;
volatile uint32_t dht_error_count = 0U;

/* Live Expressions: sensors and outputs */
volatile uint16_t light_raw_value = 0U;
volatile uint8_t motion_detected = 0U;
volatile uint8_t room_is_dark = 0U;

volatile uint8_t fan_duty_percent = 0U;
volatile uint8_t led_duty_percent = 0U;

/* Manual control: 0 = automatic, 1 = use manual duty value */
volatile uint8_t manual_fan_override_enable = 0U;
volatile uint8_t manual_led_override_enable = 0U;
volatile uint8_t manual_fan_duty_percent = 0U;
volatile uint8_t manual_led_duty_percent = 0U;

static uint8_t light_state_initialized = 0U;
static uint8_t fan_state_initialized = 0U;
static uint8_t fan_is_high = 0U;
static uint8_t manual_fan_was_active = 0U;

/* ---------- PWM setup ---------- */

static uint32_t APB_Timer_Clock_Hz(uint8_t use_apb2)
{
    uint32_t cfgr = RCC->CFGR;
    uint32_t prescaler_bits;
    uint32_t divider;
    uint32_t timer_clock;

    if (use_apb2 != 0U)
    {
        prescaler_bits = (cfgr >> 13U) & 0x07U;
    }
    else
    {
        prescaler_bits = (cfgr >> 10U) & 0x07U;
    }

    if (prescaler_bits < 4U)
    {
        divider = 1U;
    }
    else
    {
        divider = 1UL << (prescaler_bits - 3U);
    }

    timer_clock = SystemCoreClock / divider;

    if (divider > 1U)
    {
        timer_clock *= 2U;
    }

    return timer_clock;
}

static void Fan_PWM_Init(void)
{
    uint32_t timer_clock;

    /* PB6 / D10 = TIM4_CH1, AF2. */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    (void)RCC->AHB1ENR;

    GPIOB->MODER &= ~(3UL << (6U * 2U));
    GPIOB->MODER |=  (2UL << (6U * 2U));
    GPIOB->OTYPER &= ~(1UL << 6U);
    GPIOB->PUPDR &= ~(3UL << (6U * 2U));
    GPIOB->OSPEEDR |= (2UL << (6U * 2U));

    GPIOB->AFR[0] &= ~(0xFUL << 24U);
    GPIOB->AFR[0] |=  (2UL << 24U);

    RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;
    (void)RCC->APB1ENR;

    timer_clock = APB_Timer_Clock_Hz(0U);

    /* 20 kHz PWM. */
    TIM4->CR1 = 0U;
    TIM4->PSC = (timer_clock / 1000000U) - 1U;
    TIM4->ARR = 49U;
    TIM4->CCR1 = 0U;

    TIM4->CCMR1 &= ~((7UL << 4U) | (1UL << 3U));
    TIM4->CCMR1 |=  (6UL << 4U) | (1UL << 3U);

    TIM4->CCER |= 1UL;
    TIM4->EGR = 1UL;
    TIM4->CR1 = (1UL << 7U) | 1UL;
}

static void LED_PWM_Init(void)
{
    uint32_t timer_clock;

    /* PA8 / D7 = TIM1_CH1, AF1. */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;

    GPIOA->MODER &= ~(3UL << (8U * 2U));
    GPIOA->MODER |=  (2UL << (8U * 2U));
    GPIOA->OTYPER &= ~(1UL << 8U);
    GPIOA->PUPDR &= ~(3UL << (8U * 2U));
    GPIOA->OSPEEDR |= (2UL << (8U * 2U));

    GPIOA->AFR[1] &= ~0xFUL;
    GPIOA->AFR[1] |=  1UL;

    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;
    (void)RCC->APB2ENR;

    timer_clock = APB_Timer_Clock_Hz(1U);

    /* 20 kHz PWM. */
    TIM1->CR1 = 0U;
    TIM1->PSC = (timer_clock / 1000000U) - 1U;
    TIM1->ARR = 49U;
    TIM1->CCR1 = 0U;

    TIM1->CCMR1 &= ~((7UL << 4U) | (1UL << 3U));
    TIM1->CCMR1 |=  (6UL << 4U) | (1UL << 3U);

    TIM1->CCER |= 1UL;
    TIM1->EGR = 1UL;
    TIM1->BDTR |= (1UL << 15U);
    TIM1->CR1 = (1UL << 7U) | 1UL;
}

static void Fan_PWM_Set(uint8_t duty_percent)
{
    if (duty_percent > 100U)
    {
        duty_percent = 100U;
    }

    fan_duty_percent = duty_percent;
    TIM4->CCR1 = ((TIM4->ARR + 1U) * duty_percent) / 100U;
}

static void LED_PWM_Set(uint8_t duty_percent)
{
    if (duty_percent > 100U)
    {
        duty_percent = 100U;
    }

    led_duty_percent = duty_percent;
    TIM1->CCR1 = ((TIM1->ARR + 1U) * duty_percent) / 100U;
}

/* ---------- Sensor-based control ---------- */

static void Update_Light_State(void)
{
    if (light_adc_error != 0U)
    {
        return;
    }

    if (light_state_initialized == 0U)
    {
        /* Initial reading: classify readings outside the hysteresis band. */
        if (light_raw_value >= LIGHT_DARK_THRESHOLD)
        {
            room_is_dark = 1U;
            light_state_initialized = 1U;
        }
        else if (light_raw_value <= LIGHT_BRIGHT_THRESHOLD)
        {
            room_is_dark = 0U;
            light_state_initialized = 1U;
        }
        else
        {
            /* Ambiguous middle range: keep the LED off initially. */
            room_is_dark = 0U;
        }
    }
    else if (light_raw_value >= LIGHT_DARK_THRESHOLD)
    {
        room_is_dark = 1U;
    }
    else if (light_raw_value <= LIGHT_BRIGHT_THRESHOLD)
    {
        room_is_dark = 0U;
    }
    /* Between thresholds, keep the previous state to prevent flicker. */
}

static void Update_Fan_Control(void)
{
    if ((manual_fan_override_enable != 0U) ||
        (dht_data_valid == 0U))
    {
        return;
    }

    if (fan_state_initialized == 0U)
    {
        fan_is_high =
            ((dht_temperature >= FAN_HIGH_TEMP_C) ||
             (dht_humidity >= FAN_HIGH_HUMIDITY)) ? 1U : 0U;
        fan_state_initialized = 1U;
    }
    else if ((dht_temperature >= FAN_HIGH_TEMP_C) ||
             (dht_humidity >= FAN_HIGH_HUMIDITY))
    {
        fan_is_high = 1U;
    }
    else if ((dht_temperature <= FAN_LOW_TEMP_C) &&
             (dht_humidity <= FAN_LOW_HUMIDITY))
    {
        fan_is_high = 0U;
    }

    Fan_PWM_Set(fan_is_high ? FAN_HIGH_DUTY_PERCENT
                            : FAN_LOW_DUTY_PERCENT);
}

static void Apply_Controls(void)
{
    if (manual_fan_override_enable != 0U)
    {
        manual_fan_was_active = 1U;
        Fan_PWM_Set(manual_fan_duty_percent);
    }
    else
    {
        if (manual_fan_was_active != 0U)
        {
            fan_state_initialized = 0U;
            manual_fan_was_active = 0U;
        }

        Update_Fan_Control();
    }

    if (manual_led_override_enable != 0U)
    {
        LED_PWM_Set(manual_led_duty_percent);
    }
    else
    {
        /* Automatic light requires both darkness and motion. */
        LED_PWM_Set((motion_detected && room_is_dark) ? 100U : 0U);
    }
}

static void Read_Temperature_Humidity(void)
{
    float temperature;
    float humidity;

    dht_attempts++;

    dht_status = DHT22_Read_Data(&temperature, &humidity);

    if (dht_status != 0U)
    {
        dht_temperature = temperature;
        dht_humidity = humidity;
        dht_data_valid = 1U;
        dht_success_count++;

        Update_Fan_Control();
    }
    else
    {
        dht_error_count++;
    }
}

static void Update_Display(void)
{
    char line[24];

    if (oled_i2c_address == 0U)
    {
        return;
    }

    OLED_SetCursor(0U, 0U);
    (void)snprintf(line, sizeof(line), "T:%uC H:%u%%      ",
                   (unsigned)(dht_temperature + 0.5f),
                   (unsigned)(dht_humidity + 0.5f));
    OLED_Print(line);

    OLED_SetCursor(0U, 2U);
    (void)snprintf(line, sizeof(line), "Count:%lu       ",
                   (unsigned long)headcount_value);
    OLED_Print(line);

    OLED_SetCursor(0U, 4U);
    (void)snprintf(line, sizeof(line), "Fan:%u%% Light:%u ",
                   (unsigned)fan_duty_percent,
                   (unsigned)light_raw_value);
    OLED_Print(line);

    OLED_SetCursor(0U, 6U);
    (void)snprintf(line, sizeof(line), "Motion:%s Dark:%s ",
                   motion_detected ? "ON" : "OFF",
                   room_is_dark ? "ON" : "OFF");
    OLED_Print(line);
}

int main(void)
{
   uint8_t loop_count = 0U;

    SystemCoreClockUpdate();
    Delay_Init();

    Fan_PWM_Init();
    LED_PWM_Init();

    light_detection_Init();
    Headcount_Init();
    PIR_Motion_Init();

    DHT22_Set_Pin_Input();

    if (OLED_Init() != 0U)
    {
        OLED_Clear();
    }

    Delay_ms(2000U);
    Read_Temperature_Humidity();

    while (1)
    {
        Headcount_Process();

        /* Use raw ADC data; do not call LightDetection_Process(). */
        light_raw_value = LightDetection_ReadRaw();
        Update_Light_State();

        motion_detected = PIR_Motion_IsDetected();

        Apply_Controls();

        loop_count++;
        if (loop_count >= DHT_READ_EVERY_LOOPS)
        {
            loop_count = 0U;
            Read_Temperature_Humidity();
        }

        Update_Display();
    }
}
