
#include <stdint.h>
#include "stm32f4xx.h"
#include "system_stm32f4xx.h"

void Delay_Init(void)
{
    uint32_t pscale;  /* APB1 prescaler bits */
    uint32_t div;     /* APB1 divider value */
    uint32_t clock;   /* TIM2 input clock frequency */

    /* Update SystemCoreClock */
    SystemCoreClockUpdate();

    /* Enable TIM2 clock */
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;

    /*
     * Read APB1 prescaler bits from RCC_CFGR bits 12:10.
     * Do not modify RCC->CFGR here.
     */
    pscale = (RCC->CFGR >> 10U) & 0x07U;

    /* Convert prescaler bits into actual divider */
    if (pscale < 4U)
    {
        div = 1U;
    }
    else
    {
        div = 1UL << (pscale - 3U);
    }

    /* Calculate TIM2 clock */
    clock = SystemCoreClock / div;

    /*
     * TIM2 clock doubles when APB1 is divided.
     */
    if (div > 1U)
    {
        clock *= 2U;
    }

    /* Stop TIM2 before configuration */
    TIM2->CR1 &= ~TIM_CR1_CEN;

    /*
     * Configure TIM2 to count at 1 MHz.
     * One count equals one microsecond.
     */
    TIM2->PSC = (clock / 1000000U) - 1U;
    TIM2->ARR = 0xFFFFFFFFUL;

    /* Load the new prescaler */
    TIM2->EGR = TIM_EGR_UG;

    /* Clear flags and start count from zero */
    TIM2->SR = 0U;
    TIM2->CNT = 0U;

    /* Start TIM2 */
    TIM2->CR1 |= TIM_CR1_CEN;
}

void Delay_us(uint32_t microseconds)
{
    TIM2->CNT = 0U;

    while (TIM2->CNT < microseconds)
    {
        /* Wait */
    }
}

void Delay_ms(uint32_t milliseconds)
{
    while (milliseconds > 0U)
    {
        Delay_us(1000U);
        milliseconds--;
    }
}
