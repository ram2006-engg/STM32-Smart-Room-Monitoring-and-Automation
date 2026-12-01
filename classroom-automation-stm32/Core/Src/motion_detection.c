#include "motion_detection.h"

static void PIR_GPIO_Init(void);
static void PIR_EXTI0_Init(void);

/*
 * Current PIR state:
 *
 * 0 = no motion
 * 1 = motion detected
 *
 * Add this variable to Live Expressions if required.
 */
volatile uint8_t pir_motion_detected = 0U;


void PIR_Motion_Init(void)
{
    PIR_GPIO_Init();
    PIR_EXTI0_Init();

    /*
     * Read the initial PA0 state.
     */
    pir_motion_detected =
        ((GPIOA->IDR & (1UL << 0U)) != 0U)
        ? 1U
        : 0U;
}


static void PIR_GPIO_Init(void)
{
    /*
     * Enable GPIOA peripheral clock.
     */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;

    /*
     * Configure PA0 as input mode: 00.
     */
    GPIOA->MODER &= ~(3UL << (0U * 2U));

    /*
     * Configure PA0 with pull-down: 10.
     *
     * This keeps PA0 LOW when the PIR output is inactive
     * or disconnected.
     */
    GPIOA->PUPDR &= ~(3UL << (0U * 2U));
    GPIOA->PUPDR |=  (2UL << (0U * 2U));
}


static void PIR_EXTI0_Init(void)
{
    /*
     * Enable SYSCFG peripheral clock.
     */
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;

    /*
     * Temporarily mask EXTI line 0 while configuring it.
     */
    EXTI->IMR &= ~EXTI_IMR_MR0;

    /*
     * Map EXTI line 0 to GPIOA pin 0.
     *
     * EXTICR1 EXTI0 bits = 0000 means GPIOA.
     */
    SYSCFG->EXTICR[0] &= ~SYSCFG_EXTICR1_EXTI0;

    /*
     * Rising edge:
     * PIR output changes LOW to HIGH when motion starts.
     */
    EXTI->RTSR |= EXTI_RTSR_TR0;

    /*
     * Falling edge:
     * PIR output changes HIGH to LOW when motion ends.
     */
    EXTI->FTSR |= EXTI_FTSR_TR0;

    /*
     * Clear any old pending EXTI0 interrupt.
     *
     * The pending flag is cleared by writing one.
     */
    EXTI->PR = EXTI_PR_PR0;

    /*
     * Clear any pending interrupt inside the NVIC.
     */
    NVIC_ClearPendingIRQ(EXTI0_IRQn);

    /*
     * Set interrupt priority and enable EXTI0.
     */
    NVIC_SetPriority(EXTI0_IRQn, 2U);
    NVIC_EnableIRQ(EXTI0_IRQn);

    /*
     * Unmask EXTI line 0.
     */
    EXTI->IMR |= EXTI_IMR_MR0;
}


/*
 * Return the current motion state.
 */
uint8_t PIR_Motion_IsDetected(void)
{
    return pir_motion_detected;
}


/*
 * EXTI0 interrupt handler for PA0.
 *
 * This interrupt executes on both rising and falling edges.
 */
void EXTI0_IRQHandler(void)
{
    if ((EXTI->PR & EXTI_PR_PR0) != 0U)
    {
        /*
         * Read the current PA0 level.
         *
         * HIGH means motion is active.
         * LOW means motion has ended.
         */
        pir_motion_detected =
            ((GPIOA->IDR & (1UL << 0U)) != 0U)
            ? 1U
            : 0U;

        /*
         * Clear the EXTI0 pending flag.
         */
        EXTI->PR = EXTI_PR_PR0;
    }
}
