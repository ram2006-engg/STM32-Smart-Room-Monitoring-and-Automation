#include "oled.h"
#include "stm32f4xx.h"
#include "system_stm32f4xx.h"
#include "delay.h"

#define OLED_ADDRESS_1    0x3CU
#define OLED_ADDRESS_2    0x3DU

#define OLED_WIDTH        128U
#define OLED_PAGES        8U

volatile uint8_t oled_i2c_address = 0U;

static void I2C1_Init(void);
static uint8_t I2C1_Write(uint8_t address,
                          uint8_t control,
                          const uint8_t *data,
                          uint16_t length);

static uint8_t Wait_Set(volatile uint32_t *reg,
                        uint32_t mask);

static uint8_t Wait_Clear(volatile uint32_t *reg,
                          uint32_t mask);

static uint8_t OLED_SendCommands(const uint8_t *commands,
                                 uint16_t length);

static uint8_t OLED_SendData(const uint8_t *data,
                             uint16_t length);


static uint8_t Wait_Set(volatile uint32_t *reg,
                        uint32_t mask)
{
    uint32_t timeout = 1000000U;

    while ((*reg & mask) == 0U)
    {
        if (timeout == 0U)
        {
            return 0U;
        }

        timeout--;
    }

    return 1U;
}


static uint8_t Wait_Clear(volatile uint32_t *reg,
                          uint32_t mask)
{
    uint32_t timeout = 1000000U;

    while ((*reg & mask) != 0U)
    {
        if (timeout == 0U)
        {
            return 0U;
        }

        timeout--;
    }

    return 1U;
}


static void I2C1_Init(void)
{
    uint32_t ppre1_bits;
    uint32_t apb1_divider;
    uint32_t pclk1_hz;
    uint32_t frequency_mhz;
    uint32_t ccr_value;

    /* Enable GPIOB and I2C1 clocks */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;

    (void)RCC->AHB1ENR;
    (void)RCC->APB1ENR;

    /*
     * PB8 = I2C1 SCL
     * PB9 = I2C1 SDA
     *
     * Alternate-function mode: 10
     */
    GPIOB->MODER &= ~((3UL << 16U) |
                      (3UL << 18U));

    GPIOB->MODER |=  (2UL << 16U) |
                     (2UL << 18U);

    /* I2C requires open-drain outputs */
    GPIOB->OTYPER |= (1UL << 8U) |
                     (1UL << 9U);

    /* High-speed GPIO */
    GPIOB->OSPEEDR &= ~((3UL << 16U) |
                        (3UL << 18U));

    GPIOB->OSPEEDR |=  (2UL << 16U) |
                       (2UL << 18U);

    /* Enable internal pull-ups */
    GPIOB->PUPDR &= ~((3UL << 16U) |
                      (3UL << 18U));

    GPIOB->PUPDR |=  (1UL << 16U) |
                     (1UL << 18U);

    /*
     * PB8 and PB9 use AFRH.
     * Select alternate function AF4 for I2C1.
     */
    GPIOB->AFR[1] &= ~((0xFUL << 0U) |
                       (0xFUL << 4U));

    GPIOB->AFR[1] |=  (4UL << 0U) |
                      (4UL << 4U);

    /* Reset I2C1 peripheral */
    RCC->APB1RSTR |= RCC_APB1RSTR_I2C1RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_I2C1RST;

    /*
     * Find the actual APB1 clock.
     */
    ppre1_bits = (RCC->CFGR >> 10U) & 0x07U;

    if (ppre1_bits < 4U)
    {
        apb1_divider = 1U;
    }
    else
    {
        apb1_divider = 1UL << (ppre1_bits - 3U);
    }

    pclk1_hz = SystemCoreClock / apb1_divider;
    frequency_mhz = pclk1_hz / 1000000U;

    /* Disable I2C before configuration */
    I2C1->CR1 &= ~I2C_CR1_PE;

    /*
     * CR2 FREQ stores the APB1 clock in MHz.
     */
    I2C1->CR2 = frequency_mhz & 0x3FU;

    /*
     * Standard-mode I2C at approximately 100 kHz:
     *
     * CCR = PCLK1 / (2 × I2C frequency)
     */
    ccr_value = pclk1_hz / (2U * 100000U);

    if (ccr_value < 4U)
    {
        ccr_value = 4U;
    }

    I2C1->CCR = ccr_value;

    /*
     * Maximum rise time for standard mode.
     */
    I2C1->TRISE = frequency_mhz + 1U;

    /*
     * Bit 14 should remain set in OAR1.
     * Own address is not needed in master mode.
     */
    I2C1->OAR1 = (1UL << 14U);

    /* Enable I2C1 */
    I2C1->CR1 |= I2C_CR1_PE;
}


static uint8_t I2C1_Write(uint8_t address,
                          uint8_t control,
                          const uint8_t *data,
                          uint16_t length)
{
    uint32_t dummy;

    if ((data == 0) || (length == 0U))
    {
        return 0U;
    }

    /* Wait until the bus is free */
    if (!Wait_Clear(&I2C1->SR2, I2C_SR2_BUSY))
    {
        return 0U;
    }

    /* Generate START condition */
    I2C1->CR1 |= I2C_CR1_START;

    if (!Wait_Set(&I2C1->SR1, I2C_SR1_SB))
    {
        I2C1->CR1 |= I2C_CR1_STOP;
        return 0U;
    }

    /*
     * Send 7-bit address with write bit = 0.
     */
    I2C1->DR = (uint8_t)(address << 1U);

    if (!Wait_Set(&I2C1->SR1, I2C_SR1_ADDR))
    {
        /* Clear acknowledge failure if present */
        I2C1->SR1 &= ~I2C_SR1_AF;
        I2C1->CR1 |= I2C_CR1_STOP;
        return 0U;
    }

    /*
     * Reading SR1 followed by SR2 clears ADDR.
     */
    dummy = I2C1->SR1;
    dummy = I2C1->SR2;
    (void)dummy;

    /* Send SSD1306 control byte */
    if (!Wait_Set(&I2C1->SR1, I2C_SR1_TXE))
    {
        I2C1->CR1 |= I2C_CR1_STOP;
        return 0U;
    }

    I2C1->DR = control;

    /* Send command or display bytes */
    for (uint16_t index = 0U; index < length; index++)
    {
        if (!Wait_Set(&I2C1->SR1, I2C_SR1_TXE))
        {
            I2C1->CR1 |= I2C_CR1_STOP;
            return 0U;
        }

        I2C1->DR = data[index];
    }

    /* Wait for the last byte to finish */
    if (!Wait_Set(&I2C1->SR1, I2C_SR1_BTF))
    {
        I2C1->CR1 |= I2C_CR1_STOP;
        return 0U;
    }

    /* Generate STOP condition */
    I2C1->CR1 |= I2C_CR1_STOP;

    return 1U;
}


static uint8_t OLED_SendCommands(const uint8_t *commands,
                                 uint16_t length)
{
    return I2C1_Write(
        oled_i2c_address,
        0x00U,
        commands,
        length
    );
}


static uint8_t OLED_SendData(const uint8_t *data,
                             uint16_t length)
{
    return I2C1_Write(
        oled_i2c_address,
        0x40U,
        data,
        length
    );
}


uint8_t OLED_Init(void)
{
    static const uint8_t init_commands[] =
    {
        0xD5U, 0x80U, /* Display clock */
        0xA8U, 0x3FU, /* Multiplex ratio: 64 */
        0xD3U, 0x00U, /* Display offset */
        0x40U,        /* Start line */
        0x8DU, 0x14U, /* Charge pump ON */
        0x20U, 0x02U, /* Page addressing mode */
        0xA1U,        /* Segment remap */
        0xC8U,        /* COM scan direction */
        0xDAU, 0x12U, /* COM pin configuration */
        0x81U, 0xCFU, /* Contrast */
        0xD9U, 0xF1U, /* Pre-charge */
        0xDBU, 0x40U, /* VCOM detect */
        0xA4U,        /* Use display RAM */
        0xA6U,        /* Normal display */
        0xAFU         /* Display ON */
    };

    uint8_t display_off = 0xAEU;

    I2C1_Init();

    Delay_ms(100U);

    /*
     * Try address 0x3C first.
     */
    oled_i2c_address = OLED_ADDRESS_1;

    if (!OLED_SendCommands(&display_off, 1U))
    {
        /*
         * If 0x3C does not acknowledge, try 0x3D.
         */
        oled_i2c_address = OLED_ADDRESS_2;

        if (!OLED_SendCommands(&display_off, 1U))
        {
            oled_i2c_address = 0U;
            return 0U;
        }
    }

    if (!OLED_SendCommands(
            init_commands,
            (uint16_t)sizeof(init_commands)))
    {
        return 0U;
    }

    Delay_ms(20U);

    OLED_Clear();

    return 1U;
}


void OLED_SetCursor(uint8_t column, uint8_t page)
{
    uint8_t commands[3];

    if (column >= OLED_WIDTH)
    {
        column = OLED_WIDTH - 1U;
    }

    if (page >= OLED_PAGES)
    {
        page = OLED_PAGES - 1U;
    }

    commands[0] = (uint8_t)(0xB0U | page);
    commands[1] = (uint8_t)(0x00U | (column & 0x0FU));
    commands[2] = (uint8_t)(0x10U | ((column >> 4U) & 0x0FU));

    OLED_SendCommands(commands, 3U);
}


void OLED_Clear(void)
{
    static const uint8_t zeros[OLED_WIDTH] = {0U};

    for (uint8_t page = 0U; page < OLED_PAGES; page++)
    {
        OLED_SetCursor(0U, page);
        OLED_SendData(zeros, OLED_WIDTH);
    }

    OLED_SetCursor(0U, 0U);
}


void OLED_WriteChar(char character)
{
    static const uint8_t digit_font[10][5] =
    {
        {0x3EU, 0x51U, 0x49U, 0x45U, 0x3EU}, /* 0 */
        {0x00U, 0x42U, 0x7FU, 0x40U, 0x00U}, /* 1 */
        {0x42U, 0x61U, 0x51U, 0x49U, 0x46U}, /* 2 */
        {0x21U, 0x41U, 0x45U, 0x4BU, 0x31U}, /* 3 */
        {0x18U, 0x14U, 0x12U, 0x7FU, 0x10U}, /* 4 */
        {0x27U, 0x45U, 0x45U, 0x45U, 0x39U}, /* 5 */
        {0x3CU, 0x4AU, 0x49U, 0x49U, 0x30U}, /* 6 */
        {0x01U, 0x71U, 0x09U, 0x05U, 0x03U}, /* 7 */
        {0x36U, 0x49U, 0x49U, 0x49U, 0x36U}, /* 8 */
        {0x06U, 0x49U, 0x49U, 0x29U, 0x1EU}  /* 9 */
    };

    uint8_t glyph[6] = {0U};
    uint8_t digit;

    if ((character >= '0') && (character <= '9'))
    {
        digit = (uint8_t)(character - '0');

        for (uint8_t index = 0U; index < 5U; index++)
        {
            glyph[index] = digit_font[digit][index];
        }
    }
    else
    {
        switch (character)
        {
            case 'T':
                glyph[0] = 0x01U;
                glyph[1] = 0x01U;
                glyph[2] = 0x7FU;
                glyph[3] = 0x01U;
                glyph[4] = 0x01U;
                break;

            case 'H':
                glyph[0] = 0x7FU;
                glyph[1] = 0x08U;
                glyph[2] = 0x08U;
                glyph[3] = 0x08U;
                glyph[4] = 0x7FU;
                break;

            case 'C':
                glyph[0] = 0x3EU;
                glyph[1] = 0x41U;
                glyph[2] = 0x41U;
                glyph[3] = 0x41U;
                glyph[4] = 0x22U;
                break;

            case 'E':
                glyph[0] = 0x7FU;
                glyph[1] = 0x49U;
                glyph[2] = 0x49U;
                glyph[3] = 0x49U;
                glyph[4] = 0x41U;
                break;

            case 'R':
                glyph[0] = 0x7FU;
                glyph[1] = 0x09U;
                glyph[2] = 0x19U;
                glyph[3] = 0x29U;
                glyph[4] = 0x46U;
                break;

            case ':':
                glyph[0] = 0x00U;
                glyph[1] = 0x36U;
                glyph[2] = 0x36U;
                glyph[3] = 0x00U;
                glyph[4] = 0x00U;
                break;

            case '.':
                glyph[0] = 0x00U;
                glyph[1] = 0x60U;
                glyph[2] = 0x60U;
                glyph[3] = 0x00U;
                glyph[4] = 0x00U;
                break;

            case '-':
                glyph[0] = 0x08U;
                glyph[1] = 0x08U;
                glyph[2] = 0x08U;
                glyph[3] = 0x08U;
                glyph[4] = 0x08U;
                break;

            case '%':
                glyph[0] = 0x63U;
                glyph[1] = 0x13U;
                glyph[2] = 0x08U;
                glyph[3] = 0x64U;
                glyph[4] = 0x63U;
                break;

            case ' ':
            default:
                /* Blank character */
                break;
        }
    }

    /* Blank column between characters */
    glyph[5] = 0x00U;

    OLED_SendData(glyph, 6U);
}


void OLED_Print(const char *text)
{
    if (text == 0)
    {
        return;
    }

    while (*text != '\0')
    {
        OLED_WriteChar(*text);
        text++;
    }
}


