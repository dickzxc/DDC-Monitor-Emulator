#include "uart_protocol.h"
#include "config_store.h"
#include "ddc_sim.h"
#include "scdc_forward.h"
#include "ch32v20x.h"
#include "debug.h"
#include <string.h>

#define UART_SOF1                0xAAU
#define UART_SOF2                0x55U
#define UART_MAX_PAYLOAD         1280U
#define UART_RESPONSE_FLAG       0x80U

#define CMD_GET_INFO             0x01U
#define CMD_GET_CONFIG           0x02U
#define CMD_SET_CONFIG           0x03U
#define CMD_SAVE_CONFIG          0x04U
#define CMD_GET_EDID             0x05U
#define CMD_SET_EDID             0x06U
#define CMD_LOAD_CONFIG          0x07U
#define CMD_HPD_PULSE            0x08U
#define CMD_GET_DEFAULT_CONFIG   0x09U
#define CMD_TEST_DOWNSTREAM      0x0AU

#define STATUS_OK                0x00U
#define STATUS_BAD_COMMAND       0x01U
#define STATUS_BAD_LENGTH        0x02U
#define STATUS_BAD_CONFIG        0x03U
#define STATUS_FLASH_ERASE       0x04U
#define STATUS_FLASH_PROGRAM     0x05U
#define STATUS_FLASH_VERIFY      0x06U
#define STATUS_NO_FLASH_CONFIG   0x07U
#define STATUS_BUSY              0x08U

static uint8_t rx_frame_payload[UART_MAX_PAYLOAD];
static uint16_t rx_payload_len;
static uint16_t rx_payload_pos;
static uint8_t rx_cmd;
static uint8_t rx_crc_low;
static uint8_t rx_state;

static uint8_t tx_frame[7U + UART_MAX_PAYLOAD];
static volatile uint16_t tx_length;
static volatile uint16_t tx_position;
static volatile uint8_t tx_busy;

static device_config_t temp_config;

static uint16_t crc16_update(uint16_t crc, uint8_t value)
{
    uint8_t bit;

    crc ^= (uint16_t)((uint16_t)value << 8);
    for(bit = 0U; bit < 8U; bit++)
    {
        if(crc & 0x8000U)
        {
            crc = (uint16_t)((crc << 1) ^ 0x1021U);
        }
        else
        {
            crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static uint8_t config_is_valid(const device_config_t *config)
{
    uint8_t i;

    if((config->magic != DEVICE_CONFIG_MAGIC) ||
       (config->caps_len > DEVICE_CAPS_MAX) ||
       (config->vcp_count > DEVICE_VCP_MAX) ||
       (config->brightness_max == 0U) || (config->contrast_max == 0U) ||
       (config->brightness > config->brightness_max) ||
       (config->contrast > config->contrast_max))
    {
        return 0U;
    }
    for(i = 0U; i < config->vcp_count; i++)
    {
        if(config->vcp[i].current > config->vcp[i].maximum)
        {
            return 0U;
        }
    }
    return 1U;
}

static void uart_send_response(uint8_t command, uint8_t status, const uint8_t *data, uint16_t data_length)
{
    uint16_t payload_length;
    uint16_t crc;
    uint16_t i;

    if(tx_busy)
    {
        return;
    }
    if(data_length > (UART_MAX_PAYLOAD - 1U))
    {
        return;
    }

    payload_length = (uint16_t)(data_length + 1U);
    tx_frame[0] = UART_SOF1;
    tx_frame[1] = UART_SOF2;
    tx_frame[2] = (uint8_t)(command | UART_RESPONSE_FLAG);
    tx_frame[3] = (uint8_t)(payload_length & 0xFFU);
    tx_frame[4] = (uint8_t)(payload_length >> 8);
    tx_frame[5] = status;
    for(i = 0U; i < data_length; i++)
    {
        tx_frame[6U + i] = data[i];
    }

    crc = 0xFFFFU;
    for(i = 0U; i < (uint16_t)(3U + payload_length); i++)
    {
        crc = crc16_update(crc, tx_frame[2U + i]);
    }
    tx_frame[5U + payload_length] = (uint8_t)(crc & 0xFFU);
    tx_frame[6U + payload_length] = (uint8_t)(crc >> 8);
    tx_length = (uint16_t)(7U + payload_length);
    tx_position = 0U;
    tx_busy = 1U;

    USART_SendData(USART1, tx_frame[0]);
    tx_position = 1U;
    USART_ITConfig(USART1, USART_IT_TXE, ENABLE);
}

static void uart_handle_command(uint8_t command, const uint8_t *data, uint16_t length)
{
    uint8_t info[18];
    uint8_t status;
    uint16_t scdc_attempts;
    uint16_t scdc_successes;

    switch(command)
    {
        case CMD_GET_INFO:
            info[0] = UART_PROTOCOL_VERSION;
            info[1] = UART_FW_VERSION_MAJOR;
            info[2] = UART_FW_VERSION_MINOR;
            info[3] = (uint8_t)(DEVICE_CONFIG_SIZE & 0xFFU);
            info[4] = (uint8_t)(DEVICE_CONFIG_SIZE >> 8);
            info[5] = ConfigStore_GetActiveSlot();
            {
                uint32_t sequence = ConfigStore_GetSequence();
                info[6] = (uint8_t)(sequence & 0xFFU);
                info[7] = (uint8_t)((sequence >> 8) & 0xFFU);
                info[8] = (uint8_t)((sequence >> 16) & 0xFFU);
                info[9] = (uint8_t)((sequence >> 24) & 0xFFU);
            }
            info[10] = ConfigStore_IsFromFlash();
            scdc_attempts = SCDC_Forward_GetAttempts();
            scdc_successes = SCDC_Forward_GetSuccesses();
            info[11] = (uint8_t)(scdc_attempts & 0xFFU);
            info[12] = (uint8_t)(scdc_attempts >> 8);
            info[13] = (uint8_t)(scdc_successes & 0xFFU);
            info[14] = (uint8_t)(scdc_successes >> 8);
            info[15] = SCDC_Forward_GetLastResult();
            info[16] = SCDC_Forward_GetLastError();
            info[17] = SCDC_Forward_GetBusLevels();
            uart_send_response(command, STATUS_OK, info, sizeof(info));
            break;

        case CMD_GET_CONFIG:
            uart_send_response(command, STATUS_OK, (const uint8_t *)&g_device_config, sizeof(g_device_config));
            break;

        case CMD_SET_CONFIG:
            if(length != DEVICE_CONFIG_SIZE)
            {
                uart_send_response(command, STATUS_BAD_LENGTH, 0, 0);
            }
            else
            {
                memcpy(&temp_config, data, sizeof(temp_config));
                temp_config.reserved[0] = 0U;
                temp_config.reserved[1] = 0U;
                temp_config.reserved[2] = 0U;
                if(config_is_valid(&temp_config) == 0U)
                {
                    uart_send_response(command, STATUS_BAD_CONFIG, 0, 0);
                }
                else
                {
                    memcpy(&g_device_config, &temp_config, sizeof(g_device_config));
                    if(DDC_Sim_ApplyConfig(&g_device_config))
                    {
                        uart_send_response(command, STATUS_OK, 0, 0);
                    }
                    else
                    {
                        uart_send_response(command, STATUS_BAD_CONFIG, 0, 0);
                    }
                }
            }
            break;

        case CMD_SAVE_CONFIG:
            /*
             * Pull HPD low while the flash page is erased/programmed.  The
             * active copy remains the previous slot until the new slot passes
             * its CRC check, so a power loss during this operation is safe.
             */
            DDC_Sim_HpdDisable();
            DDC_Sim_ResetBus();
            Delay_Ms(10);
            status = ConfigStore_Save();
            if(status == 1U)
            {
                status = STATUS_BAD_CONFIG;
            }
            else if(status == 2U)
            {
                status = STATUS_FLASH_PROGRAM;
            }
            else if(status == 3U)
            {
                status = STATUS_FLASH_VERIFY;
            }
            DDC_Sim_ApplyConfig(&g_device_config);
            Delay_Ms(20);
            DDC_Sim_HpdEnable();
            uart_send_response(command, status, 0, 0);
            break;

        case CMD_GET_EDID:
            uart_send_response(command, STATUS_OK, g_device_config.edid, DEVICE_EDID_SIZE);
            break;

        case CMD_SET_EDID:
            if(length != DEVICE_EDID_SIZE)
            {
                uart_send_response(command, STATUS_BAD_LENGTH, 0, 0);
            }
            else
            {
                memcpy(g_device_config.edid, data, DEVICE_EDID_SIZE);
                DDC_Sim_ApplyConfig(&g_device_config);
                uart_send_response(command, STATUS_OK, 0, 0);
            }
            break;

        case CMD_LOAD_CONFIG:
            if(ConfigStore_LoadFlash() == 0U)
            {
                uart_send_response(command, STATUS_NO_FLASH_CONFIG, 0, 0);
            }
            else
            {
                DDC_Sim_HpdDisable();
                DDC_Sim_ResetBus();
                DDC_Sim_ApplyConfig(&g_device_config);
                Delay_Ms(100);
                DDC_Sim_HpdEnable();
                uart_send_response(command, STATUS_OK, 0, 0);
            }
            break;

        case CMD_HPD_PULSE:
            DDC_Sim_HpdDisable();
            DDC_Sim_ApplyConfig(&g_device_config);
            Delay_Ms(100);
            DDC_Sim_HpdEnable();
            uart_send_response(command, STATUS_OK, 0, 0);
            break;

        case CMD_GET_DEFAULT_CONFIG:
            ConfigStore_GetDefaults(&temp_config);
            uart_send_response(command, STATUS_OK, (const uint8_t *)&temp_config, sizeof(temp_config));
            break;

        case CMD_TEST_DOWNSTREAM:
            {
                uint8_t test_result = SCDC_Forward_BlockingTest();
                uart_send_response(command, STATUS_OK, &test_result, 1U);
            }
            break;

        default:
            uart_send_response(command, STATUS_BAD_COMMAND, 0, 0);
            break;
    }
}

static void uart_feed_byte(uint8_t value)
{
    switch(rx_state)
    {
        case 0U:
            if(value == UART_SOF1)
            {
                rx_state = 1U;
            }
            break;

        case 1U:
            if(value == UART_SOF2)
            {
                rx_state = 2U;
            }
            else if(value != UART_SOF1)
            {
                rx_state = 0U;
            }
            break;

        case 2U:
            rx_cmd = value;
            rx_state = 3U;
            break;

        case 3U:
            rx_payload_len = value;
            rx_state = 4U;
            break;

        case 4U:
            rx_payload_len |= (uint16_t)((uint16_t)value << 8);
            if(rx_payload_len > UART_MAX_PAYLOAD)
            {
                rx_state = 0U;
            }
            else
            {
                rx_payload_pos = 0U;
                rx_state = (rx_payload_len == 0U) ? 6U : 5U;
            }
            break;

        case 5U:
            rx_frame_payload[rx_payload_pos++] = value;
            if(rx_payload_pos >= rx_payload_len)
            {
                rx_state = 6U;
            }
            break;

        case 6U:
            rx_crc_low = value;
            rx_state = 7U;
            break;

        case 7U:
            {
                uint16_t crc = 0xFFFFU;
                uint16_t i;
                uint16_t received_crc = (uint16_t)((uint16_t)rx_crc_low | ((uint16_t)value << 8));

                crc = crc16_update(crc, rx_cmd);
                crc = crc16_update(crc, (uint8_t)(rx_payload_len & 0xFFU));
                crc = crc16_update(crc, (uint8_t)(rx_payload_len >> 8));
                for(i = 0U; i < rx_payload_len; i++)
                {
                    crc = crc16_update(crc, rx_frame_payload[i]);
                }
                if(crc == received_crc)
                {
                    uart_handle_command(rx_cmd, rx_frame_payload, rx_payload_len);
                }
                rx_state = 0U;
            }
            break;

        default:
            rx_state = 0U;
            break;
    }
}

void UART_Protocol_Init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef usart;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

    gpio.GPIO_Pin = GPIO_Pin_9; /* USART1_TX */
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_10; /* USART1_RX */
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &gpio);

    USART_StructInit(&usart);
    usart.USART_BaudRate = 115200U;
    usart.USART_WordLength = USART_WordLength_8b;
    usart.USART_StopBits = USART_StopBits_1;
    usart.USART_Parity = USART_Parity_No;
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    usart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART1, &usart);
    USART_ITConfig(USART1, USART_IT_TXE, DISABLE);
    USART_Cmd(USART1, ENABLE);
    NVIC_EnableIRQ(USART1_IRQn);

    rx_state = 0U;
    rx_payload_len = 0U;
    rx_payload_pos = 0U;
    tx_busy = 0U;
    tx_length = 0U;
    tx_position = 0U;
}

void UART_Protocol_Poll(void)
{
    while(USART_GetFlagStatus(USART1, USART_FLAG_RXNE) != RESET)
    {
        uint8_t value = (uint8_t)USART_ReceiveData(USART1);
        uart_feed_byte(value);
    }
}

void USART1_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));

void USART1_IRQHandler(void)
{
    if(USART_GetITStatus(USART1, USART_IT_TXE) != RESET)
    {
        if(tx_position < tx_length)
        {
            USART_SendData(USART1, tx_frame[tx_position]);
            tx_position++;
        }
        else
        {
            USART_ITConfig(USART1, USART_IT_TXE, DISABLE);
            tx_busy = 0U;
        }
    }
}
