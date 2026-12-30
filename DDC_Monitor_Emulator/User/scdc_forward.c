#include "scdc_forward.h"
#include "ch32v20x.h"
#include "debug.h"

/*
 * Downstream SCDC software I2C on PB8/PB9.
 *
 * The earlier non-blocking bit engine did not produce any waveform on the
 * board, so the forwarding path is now a direct blocking bit-bang using
 * Delay_Us().  DDC_Sim holds the upstream SCL low during this short transfer
 * so the GPU is paused and cannot advance to its next SCDC read while the
 * CPU is busy.  Both pins are open-drain GPIOs and require external pull-ups.
 */

#define SCDC_ADDRESS_WRITE          0xA8U   /* (0x54 << 1) | write */
#define SCDC_HALF_BIT_US            5U      /* about 100 kHz */
#define SCDC_SCL_TIMEOUT_LOOPS      2000U

#define SCDC_SCL_PIN                GPIO_Pin_8
#define SCDC_SDA_PIN                GPIO_Pin_9

#define SCDC_SCL_READ()             ((GPIOB->INDR & SCDC_SCL_PIN) ? 1U : 0U)
#define SCDC_SDA_READ()             ((GPIOB->INDR & SCDC_SDA_PIN) ? 1U : 0U)
#define SCDC_SCL_LOW()              (GPIOB->BCR = SCDC_SCL_PIN)
#define SCDC_SCL_HIGH()             (GPIOB->BSHR = SCDC_SCL_PIN)
#define SCDC_SDA_LOW()              (GPIOB->BCR = SCDC_SDA_PIN)
#define SCDC_SDA_HIGH()             (GPIOB->BSHR = SCDC_SDA_PIN)

static uint16_t forward_attempts;
static uint16_t forward_successes;
static uint8_t last_result; /* 0 = pending/none, 1 = success, 2 = failure */
static uint8_t last_error;  /* 0 none, 1 addr NACK, 2 data NACK, 3 timeout, 4 bus busy, 5 queue/arg */

static void scdc_release_bus(void)
{
    SCDC_SCL_HIGH();
    SCDC_SDA_HIGH();
}

static uint8_t scdc_wait_scl_high(void)
{
    uint16_t guard = SCDC_SCL_TIMEOUT_LOOPS;

    SCDC_SCL_HIGH();
    while((SCDC_SCL_READ() == 0U) && (guard > 0U))
    {
        guard--;
        Delay_Us(1U);
    }
    return (guard > 0U) ? 1U : 0U;
}

static uint8_t scdc_start_condition(void)
{
    SCDC_SDA_HIGH();
    SCDC_SCL_HIGH();
    Delay_Us(SCDC_HALF_BIT_US);

    if((SCDC_SCL_READ() == 0U) || (SCDC_SDA_READ() == 0U))
    {
        return 0U;
    }

    SCDC_SDA_LOW();
    Delay_Us(SCDC_HALF_BIT_US);
    SCDC_SCL_LOW();
    Delay_Us(SCDC_HALF_BIT_US);
    return 1U;
}

static void scdc_stop_condition(void)
{
    SCDC_SDA_LOW();
    Delay_Us(SCDC_HALF_BIT_US);
    (void)scdc_wait_scl_high();
    Delay_Us(SCDC_HALF_BIT_US);
    SCDC_SDA_HIGH();
    Delay_Us(SCDC_HALF_BIT_US);
}

/*
 * Return values:
 *   0 = NACK
 *   1 = ACK
 *   2 = SCL high timeout
 */
static uint8_t scdc_write_byte(uint8_t value)
{
    uint8_t i;
    uint8_t ack;

    for(i = 0U; i < 8U; i++)
    {
        if((value & 0x80U) != 0U)
        {
            SCDC_SDA_HIGH();
        }
        else
        {
            SCDC_SDA_LOW();
        }
        value = (uint8_t)(value << 1);
        Delay_Us(SCDC_HALF_BIT_US);

        if(scdc_wait_scl_high() == 0U)
        {
            return 2U;
        }
        Delay_Us(SCDC_HALF_BIT_US);
        SCDC_SCL_LOW();
        Delay_Us(SCDC_HALF_BIT_US);
    }

    SCDC_SDA_HIGH();
    Delay_Us(SCDC_HALF_BIT_US);
    if(scdc_wait_scl_high() == 0U)
    {
        return 2U;
    }
    Delay_Us(SCDC_HALF_BIT_US);
    ack = (SCDC_SDA_READ() == 0U) ? 1U : 0U;
    SCDC_SCL_LOW();
    Delay_Us(SCDC_HALF_BIT_US);
    return ack;
}

/*
 * Result codes:
 *   0 = success
 *   1 = address byte NACK
 *   2 = data byte NACK
 *   3 = bus not free / start failed
 *   4 = SCL high timeout
 */
static uint8_t scdc_send_transaction(const uint8_t *data, uint8_t length)
{
    uint8_t i;
    uint8_t ack;

    if(scdc_start_condition() == 0U)
    {
        return 3U;
    }

    ack = scdc_write_byte(SCDC_ADDRESS_WRITE);
    if(ack != 1U)
    {
        scdc_stop_condition();
        return (ack == 2U) ? 4U : 1U;
    }

    for(i = 0U; i < length; i++)
    {
        ack = scdc_write_byte(data[i]);
        if(ack != 1U)
        {
            scdc_stop_condition();
            return (ack == 2U) ? 4U : 2U;
        }
    }

    scdc_stop_condition();
    return 0U;
}

static void scdc_record_result(uint8_t result)
{
    if(forward_attempts != 0xFFFFU)
    {
        forward_attempts++;
    }

    if(result == 0U)
    {
        if(forward_successes != 0xFFFFU)
        {
            forward_successes++;
        }
        last_result = 1U;
        last_error = 0U;
    }
    else
    {
        last_result = 2U;
        if(result == 1U)
        {
            last_error = 1U;
        }
        else if(result == 2U)
        {
            last_error = 2U;
        }
        else if(result == 3U)
        {
            last_error = 4U;
        }
        else
        {
            last_error = 3U;
        }
    }
}

/*
 * Recover a downstream slave that was left holding SDA low.  This blocking
 * recovery is only used during startup while the upstream HPD is still low,
 * so the GPU cannot be generating DDC traffic at this time.
 */
static void scdc_pins_prepare(void)
{
    GPIO_InitTypeDef gpio;
    uint8_t i;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    GPIO_SetBits(GPIOB, SCDC_SCL_PIN | SCDC_SDA_PIN);
    gpio.GPIO_Pin = SCDC_SCL_PIN | SCDC_SDA_PIN;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_OD;
    GPIO_Init(GPIOB, &gpio);
    Delay_Us(10U);

    if(SCDC_SDA_READ() == 0U)
    {
        for(i = 0U; i < 9U; i++)
        {
            SCDC_SCL_LOW();
            Delay_Us(5U);
            SCDC_SCL_HIGH();
            Delay_Us(5U);
        }
        SCDC_SDA_LOW();
        Delay_Us(5U);
        SCDC_SCL_HIGH();
        Delay_Us(5U);
        SCDC_SDA_HIGH();
        Delay_Us(5U);
    }
}

void SCDC_Forward_Init(void)
{
    forward_attempts = 0U;
    forward_successes = 0U;
    last_result = 0U;
    last_error = 0U;

    scdc_pins_prepare();
    scdc_release_bus();
}

uint8_t SCDC_Forward_Write(const uint8_t *data, uint8_t length)
{
    uint8_t result;

    if((data == 0) || (length < 2U))
    {
        last_result = 2U;
        last_error = 5U;
        return 0U;
    }

    result = scdc_send_transaction(data, length);
    scdc_record_result(result);
    return (result == 0U) ? 1U : 0U;
}

/*
 * Forced diagnostic used by the web UI.  Sends only the SCDC register
 * pointer 0x20 (TMDS_CONFIG), without a data byte, so no register changes.
 * Result codes are returned to the UART response for display.
 */
uint8_t SCDC_Forward_BlockingTest(void)
{
    uint8_t pointer = 0x20U;
    uint8_t result;

    result = scdc_send_transaction(&pointer, 1U);
    scdc_record_result(result);
    return result;
}

uint16_t SCDC_Forward_GetAttempts(void)
{
    return forward_attempts;
}

uint16_t SCDC_Forward_GetSuccesses(void)
{
    return forward_successes;
}

uint8_t SCDC_Forward_GetLastResult(void)
{
    return last_result;
}

uint8_t SCDC_Forward_GetLastError(void)
{
    return last_error;
}

uint8_t SCDC_Forward_GetBusLevels(void)
{
    uint8_t levels = 0U;

    if(SCDC_SCL_READ() != 0U)
    {
        levels |= 0x01U;
    }
    if(SCDC_SDA_READ() != 0U)
    {
        levels |= 0x02U;
    }
    return levels;
}
