#include "light_detection.h"
#include "stm32f4xx.h"

#define ADC_SAMPLE_COUNT  16U
#define ADC_TIMEOUT_COUNT 100000UL

volatile uint8_t light_adc_error = 0U;

static void Light_GPIO_Init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;

    /* PA1 = ADC1_IN1, analog mode, no pull-up/down. */
    GPIOA->MODER &= ~(3UL << (1U * 2U));
    GPIOA->MODER |=  (3UL << (1U * 2U));
    GPIOA->PUPDR &= ~(3UL << (1U * 2U));
}

static void Light_ADC_Init(void)
{
    volatile uint32_t settle;

    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->APB2ENR;

    /* ADC clock = PCLK2 / 4. */
    ADC->CCR &= ~ADC_CCR_ADCPRE;
    ADC->CCR |= ADC_CCR_ADCPRE_0;

    ADC1->CR2 &= ~ADC_CR2_ADON;
    ADC1->CR1 &= ~(ADC_CR1_RES | ADC_CR1_SCAN);
    ADC1->CR2 &= ~(ADC_CR2_CONT | ADC_CR2_ALIGN | ADC_CR2_EXTEN);

    /* One conversion in the sequence: channel 1 on PA1. */
    ADC1->SQR1 &= ~ADC_SQR1_L;
    ADC1->SQR3 &= ~ADC_SQR3_SQ1;
    ADC1->SQR3 |= 1UL;

    /* Long sample time for a stable sensor reading. */
    ADC1->SMPR2 &= ~(7UL << (1U * 3U));
    ADC1->SMPR2 |=  (7UL << (1U * 3U));

    ADC1->SR = 0U;
    ADC1->CR2 |= ADC_CR2_ADON;

    for (settle = 0U; settle < 1000U; settle++)
    {
        __NOP();
    }
}

void light_detection_Init(void)
{
    light_adc_error = 0U;
    Light_GPIO_Init();
    Light_ADC_Init();
}

uint16_t LightDetection_ReadRaw(void)
{
    uint32_t sum = 0U;
    uint32_t timeout;
    uint8_t sample;

    light_adc_error = 0U;

    for (sample = 0U; sample < ADC_SAMPLE_COUNT; sample++)
    {
        ADC1->SR = 0U;
        ADC1->CR2 |= ADC_CR2_SWSTART;

        timeout = ADC_TIMEOUT_COUNT;

        while ((ADC1->SR & ADC_SR_EOC) == 0U)
        {
            if (timeout == 0U)
            {
                light_adc_error = 1U;
                return 0U;
            }
            timeout--;
        }

        sum += (uint16_t)ADC1->DR;
    }

    return (uint16_t)(sum / ADC_SAMPLE_COUNT);
}

uint16_t LightDetection_Process(void)
{
    /* Reading only: LED logic belongs in main.c. */
    return LightDetection_ReadRaw();
}
