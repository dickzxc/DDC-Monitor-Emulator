#include "ddc_sim.h"
#include "device_config.h"
#include "scdc_forward.h"
#include "timebase.h"
#include "ch32v20x.h"

#define DDC_ADDR_EDID       0x50U
#define DDC_ADDR_DDC_CI     0x37U
#define DDC_ADDR_SCDC       0x54U
#define DDC_ADDR_HDCP       0x3AU

#define DDC_HPD_PORT        GPIOA
#define DDC_HPD_PIN         GPIO_Pin_15
#define DDC_SCL_PORT        GPIOB
#define DDC_SCL_PIN         GPIO_Pin_10
#define DDC_SDA_PORT        GPIOB
#define DDC_SDA_PIN         GPIO_Pin_11

/* PB8/PB9 are the downstream software-I2C SCDC write-forwarding pins. */
#define MON_SCL_PIN         GPIO_Pin_8
#define MON_SDA_PIN         GPIO_Pin_9

#define DDC_SCL_READ()      (((DDC_SCL_PORT->INDR) & DDC_SCL_PIN) ? 1U : 0U)
#define DDC_SDA_READ()      (((DDC_SDA_PORT->INDR) & DDC_SDA_PIN) ? 1U : 0U)
#define DDC_SDA_LOW()       (DDC_SDA_PORT->BCR = DDC_SDA_PIN)
#define DDC_SDA_RELEASE()   (DDC_SDA_PORT->BSHR = DDC_SDA_PIN)

#define DDC_VCP_BRIGHTNESS  0x10U
#define DDC_VCP_CONTRAST    0x12U

#define SCDC_WRITE_MAX      32U
/*
 * HPD is active-high at the GPU connector.  The 2N7002 is an inverting
 * open-drain stage: PA15=1 turns it on and pulls HPD low; PA15=0 releases
 * the line and the external pull-up makes HPD high.
 */

typedef enum
{
    I2C_IDLE = 0,
    I2C_ADDR_BITS,
    I2C_ADDR_ACK_WAIT_FALL,
    I2C_ADDR_ACK,
    I2C_RX_BITS,
    I2C_RX_ACK_WAIT_FALL,
    I2C_RX_ACK,
    I2C_TX_BITS,
    I2C_TX_ACK,
    I2C_TX_ACK_WAIT_FALL,
    I2C_IGNORE
} i2c_state_t;

static volatile uint8_t i2c_state = I2C_IDLE;
static uint8_t prev_scl = 1U;
static uint8_t prev_sda = 1U;
static uint8_t bit_count;
static uint8_t shift_byte;
static uint8_t selected_addr;
static uint8_t read_direction;
static uint8_t matched_addr;
static uint8_t first_write_byte;
static uint8_t tx_byte;
static uint8_t tx_bit_index;
static uint8_t master_acked;

static uint8_t edid_pointer;
static uint8_t scdc_pointer;
static uint8_t hdcp_pointer;
static uint8_t scdc_regs[256];

/* DDC/CI is a request write followed by a separate reply read. */
static uint8_t ddc_request[64];
static uint8_t ddc_request_len;
static uint8_t ddc_reply[64];
static uint8_t ddc_reply_len;
static uint8_t ddc_reply_index;

static uint8_t edid_data[DEVICE_EDID_SIZE];
static uint16_t brightness;
static uint16_t brightness_max;
static uint16_t contrast;
static uint16_t contrast_max;
static uint8_t hdcp_bksv_data[5];
static uint8_t hdcp_bcaps;
static uint8_t hdcp2_version;
static uint8_t ddc_capabilities[DEVICE_CAPS_MAX + 1U];
static uint16_t ddc_capabilities_len;
static vcp_entry_t vcp_entries[DEVICE_VCP_MAX];
static uint8_t vcp_entry_count;

static uint8_t scdc_status_stage;
static uint16_t scdc_clock_due;
static uint16_t scdc_lock_due;
static uint8_t scdc_write_data[SCDC_WRITE_MAX];
static uint8_t scdc_write_len;
static uint8_t scdc_write_overflow;

static void sda_set_bit(uint8_t value, uint8_t bit_index)
{
    if(value & (uint8_t)(1U << bit_index))
    {
        DDC_SDA_RELEASE();
    }
    else
    {
        DDC_SDA_LOW();
    }
}

static void scdc_clear_status(void)
{
    scdc_regs[0x21] &= (uint8_t)~0x01U;
    scdc_regs[0x40] &= (uint8_t)~0x0FU;
    scdc_status_stage = 0U;
}

static void scdc_schedule_status(void)
{
    uint16_t now = Timebase_Millis();

    scdc_clear_status();
    if(scdc_regs[0x20] & 0x03U)
    {
        scdc_status_stage = 1U;
        scdc_clock_due = (uint16_t)(now + 15U);
        scdc_lock_due = (uint16_t)(now + 45U);
    }
}

static void scdc_update_status_delayed(void)
{
    uint16_t now;

    if(scdc_status_stage == 0U)
    {
        return;
    }
    now = Timebase_Millis();

    if((scdc_status_stage == 1U) && ((int16_t)(now - scdc_clock_due) >= 0))
    {
        if(scdc_regs[0x20] & 0x03U)
        {
            scdc_regs[0x40] |= 0x01U; /* TMDS clock detected */
        }
        scdc_status_stage = 2U;
    }

    if((scdc_status_stage == 2U) && ((int16_t)(now - scdc_lock_due) >= 0))
    {
        if(scdc_regs[0x20] & 0x01U)
        {
            scdc_regs[0x21] |= 0x01U; /* Scrambling detected */
        }
        if((scdc_regs[0x20] & 0x03U) == 0x03U)
        {
            scdc_regs[0x40] |= 0x0EU; /* Three TMDS channels locked */
        }
        scdc_status_stage = 0U;
    }
}

static vcp_entry_t *find_vcp_entry(uint8_t vcp)
{
    uint8_t i;

    for(i = 0U; i < vcp_entry_count; i++)
    {
        if(vcp_entries[i].code == vcp)
        {
            return &vcp_entries[i];
        }
    }
    return 0;
}

static uint8_t next_read_byte(void)
{
    uint8_t value = 0xFFU;

    switch(selected_addr)
    {
        case DDC_ADDR_EDID:
            value = edid_data[edid_pointer];
            edid_pointer++;
            break;

        case DDC_ADDR_SCDC:
            value = scdc_regs[scdc_pointer];
            scdc_pointer++;
            break;

        case DDC_ADDR_HDCP:
            if(hdcp_pointer <= 4U)
            {
                value = hdcp_bksv_data[hdcp_pointer];
            }
            else if(hdcp_pointer == 0x40U)
            {
                value = hdcp_bcaps;
            }
            else if(hdcp_pointer == 0x50U)
            {
                value = hdcp2_version;
            }
            else
            {
                value = 0x00U;
            }
            hdcp_pointer++;
            break;

        case DDC_ADDR_DDC_CI:
            if(ddc_reply_index < ddc_reply_len)
            {
                value = ddc_reply[ddc_reply_index];
                ddc_reply_index++;
            }
            else
            {
                value = 0xFFU;
            }
            break;

        default:
            value = 0xFFU;
            break;
    }

    return value;
}

static void ddc_ci_set_reply_checksum(uint8_t checksum_index)
{
    uint8_t checksum = 0x50U;
    uint8_t i;

    for(i = 0U; i < checksum_index; i++)
    {
        checksum ^= ddc_reply[i];
    }
    ddc_reply[checksum_index] = checksum;
    ddc_reply_len = (uint8_t)(checksum_index + 1U);
    ddc_reply_index = 0U;
}

static void ddc_ci_build_get_vcp_reply(uint8_t vcp)
{
    uint8_t result = 0U;
    uint8_t type = 0U;
    uint16_t maximum = 0U;
    uint16_t current = 0U;

    if(vcp == DDC_VCP_CONTRAST)
    {
        maximum = contrast_max;
        current = contrast;
    }
    else if(vcp == DDC_VCP_BRIGHTNESS)
    {
        maximum = brightness_max;
        current = brightness;
    }
    else
    {
        vcp_entry_t *entry = find_vcp_entry(vcp);
        if(entry != 0)
        {
            type = entry->type;
            maximum = entry->maximum;
            current = entry->current;
        }
        else
        {
            result = 0x02U; /* Unsupported VCP code */
        }
    }

    ddc_reply[0] = 0x6EU; /* Display source address */
    ddc_reply[1] = 0x88U; /* Length: 8 following data bytes */
    ddc_reply[2] = 0x02U; /* Get VCP Feature Reply */
    ddc_reply[3] = result;
    ddc_reply[4] = vcp;
    ddc_reply[5] = type;
    ddc_reply[6] = (uint8_t)(maximum >> 8);
    ddc_reply[7] = (uint8_t)(maximum & 0xFFU);
    ddc_reply[8] = (uint8_t)(current >> 8);
    ddc_reply[9] = (uint8_t)(current & 0xFFU);
    ddc_ci_set_reply_checksum(10U);
}

static void ddc_ci_build_capabilities_reply(uint16_t offset)
{
    uint8_t fragment_length = 0U;
    uint8_t i;
    uint8_t checksum_index;

    if(offset < ddc_capabilities_len)
    {
        uint16_t remaining = (uint16_t)(ddc_capabilities_len - offset);
        fragment_length = (remaining > 32U) ? 32U : remaining;
    }

    ddc_reply[0] = 0x6EU;
    ddc_reply[1] = (uint8_t)(0x80U | (uint8_t)(3U + fragment_length));
    ddc_reply[2] = 0xE3U; /* Capabilities Reply */
    ddc_reply[3] = (uint8_t)(offset >> 8);
    ddc_reply[4] = (uint8_t)(offset & 0xFFU);

    for(i = 0U; i < fragment_length; i++)
    {
        ddc_reply[5U + i] = ddc_capabilities[offset + i];
    }

    checksum_index = (uint8_t)(5U + fragment_length);
    ddc_ci_set_reply_checksum(checksum_index);
}

static void ddc_ci_handle_request(void)
{
    uint8_t length;
    uint8_t i;
    uint8_t checksum = 0x6EU;
    uint8_t opcode;
    uint8_t vcp;

    if(ddc_request_len < 3U)
    {
        ddc_request_len = 0U;
        return;
    }

    length = ddc_request[1] & 0x7FU;
    if((ddc_request_len < (uint8_t)(length + 3U)) || (ddc_request[0] != 0x51U))
    {
        ddc_request_len = 0U;
        return;
    }

    for(i = 0U; i < (uint8_t)(length + 3U); i++)
    {
        checksum ^= ddc_request[i];
    }

    if(checksum != 0U)
    {
        ddc_request_len = 0U;
        return;
    }

    opcode = ddc_request[2];
    vcp = ddc_request[3];

    if((opcode == 0x01U) && (length >= 2U))
    {
        ddc_ci_build_get_vcp_reply(vcp);
    }
    else if((opcode == 0x03U) && (length >= 4U))
    {
        uint16_t value = (uint16_t)(((uint16_t)ddc_request[4] << 8) | ddc_request[5]);
        if(vcp == DDC_VCP_BRIGHTNESS)
        {
            if(value > brightness_max)
            {
                value = brightness_max;
            }
            brightness = value;
        }
        else if(vcp == DDC_VCP_CONTRAST)
        {
            if(value > contrast_max)
            {
                value = contrast_max;
            }
            contrast = value;
        }
        else
        {
            vcp_entry_t *entry = find_vcp_entry(vcp);
            if(entry != 0)
            {
                if(entry->type != 0U)
                {
                    if(value > entry->maximum)
                    {
                        value = entry->maximum;
                    }
                    entry->current = value;
                }
            }
        }
        /* DDC/CI Set VCP is a write-only request; the next Get VCP observes the value. */
    }
    else if((opcode == 0xF3U) && (length >= 3U))
    {
        uint16_t offset = (uint16_t)(((uint16_t)ddc_request[3] << 8) | ddc_request[4]);
        ddc_ci_build_capabilities_reply(offset);
    }

    ddc_request_len = 0U;
}

static void write_device_byte(uint8_t address, uint8_t value)
{
    switch(address)
    {
        case DDC_ADDR_EDID:
            if(first_write_byte)
            {
                edid_pointer = value;
                first_write_byte = 0U;
            }
            /* EDID is read-only; ignore bytes after the offset byte. */
            break;

        case DDC_ADDR_SCDC:
            if(scdc_write_len < SCDC_WRITE_MAX)
            {
                scdc_write_data[scdc_write_len] = value;
                scdc_write_len++;
            }
            else
            {
                scdc_write_overflow = 1U;
            }
            if(first_write_byte)
            {
                scdc_pointer = value;
                first_write_byte = 0U;
            }
            else
            {
                scdc_regs[scdc_pointer] = value;
                if(scdc_pointer == 0x20U)
                {
                    scdc_schedule_status();
                }
                scdc_pointer++;
            }
            break;

        case DDC_ADDR_HDCP:
            if(first_write_byte)
            {
                hdcp_pointer = value;
                first_write_byte = 0U;
            }
            else
            {
                /* HDCP AKSV/An writes are acknowledged but not authenticated. */
                hdcp_pointer++;
            }
            break;

        case DDC_ADDR_DDC_CI:
            if(ddc_request_len < sizeof(ddc_request))
            {
                ddc_request[ddc_request_len] = value;
                ddc_request_len++;
            }
            break;

        default:
            break;
    }
}

/*
 * Forward the current upstream SCDC write transaction to the downstream bus.
 * This runs synchronously at STOP, with the upstream SCL held low so the GPU
 * cannot advance to its next transaction during the short downstream write.
 */
static void scdc_forward_current_write(void)
{
    if((selected_addr == DDC_ADDR_SCDC) && (read_direction == 0U) &&
       (matched_addr != 0U) && (scdc_write_len >= 2U) &&
       (scdc_write_overflow == 0U))
    {
        /*
         * The downstream software I2C write is synchronous.  Hold the
         * upstream SCL low so the GPU cannot advance to its next DDC
         * transaction while the CPU is bit-banging PB8/PB9.  The GPU's next
         * SCDC read is only about 120 us after the write STOP, so without
         * this pause the upstream transaction would be missed.
         */
        DDC_Sim_HoldClockLow();
        SCDC_Forward_Write(scdc_write_data, scdc_write_len);
        DDC_Sim_ReleaseClock();
        scdc_write_len = 0U;
    }
}

static void on_start_condition(void)
{
    if((selected_addr == DDC_ADDR_DDC_CI) && (read_direction == 0U) && (ddc_request_len > 0U))
    {
        ddc_ci_handle_request();
    }

    i2c_state = I2C_ADDR_BITS;
    bit_count = 0U;
    shift_byte = 0U;
    matched_addr = 0U;
    tx_bit_index = 0U;
    DDC_SDA_RELEASE();
}

static void on_stop_condition(void)
{
    if((selected_addr == DDC_ADDR_DDC_CI) && (read_direction == 0U) && (ddc_request_len > 0U))
    {
        ddc_ci_handle_request();
    }

    /*
     * Forward only real SCDC register writes (pointer + data).  The local
     * emulated SCDC registers above still answer the GPU, while this mirrors
     * the write to the capture card or a real monitor.
     */
    scdc_forward_current_write();

    i2c_state = I2C_IDLE;
    bit_count = 0U;
    matched_addr = 0U;
    DDC_SDA_RELEASE();
}

static void on_scl_rising(uint8_t sda)
{
    switch(i2c_state)
    {
        case I2C_ADDR_BITS:
            shift_byte = (uint8_t)((shift_byte << 1) | sda);
            bit_count++;
            if(bit_count == 8U)
            {
                uint8_t address = (uint8_t)(shift_byte >> 1);
                uint8_t rw = (uint8_t)(shift_byte & 0x01U);

                if((address == DDC_ADDR_EDID) || (address == DDC_ADDR_DDC_CI) ||
                   (address == DDC_ADDR_SCDC) || (address == DDC_ADDR_HDCP))
                {
                    selected_addr = address;
                    read_direction = rw;
                    matched_addr = 1U;

                    if(rw == 0U)
                    {
                        first_write_byte = 1U;
                        if(address == DDC_ADDR_SCDC)
                        {
                            scdc_write_len = 0U;
                            scdc_write_overflow = 0U;
                        }
                        if(address == DDC_ADDR_DDC_CI)
                        {
                            ddc_request_len = 0U;
                        }
                    }
                    else if(address == DDC_ADDR_DDC_CI)
                    {
                        ddc_reply_index = 0U;
                    }

                    i2c_state = I2C_ADDR_ACK_WAIT_FALL;
                }
                else
                {
                    matched_addr = 0U;
                    i2c_state = I2C_IGNORE;
                    DDC_SDA_RELEASE();
                }
            }
            break;

        case I2C_RX_BITS:
            shift_byte = (uint8_t)((shift_byte << 1) | sda);
            bit_count++;
            if(bit_count == 8U)
            {
                i2c_state = I2C_RX_ACK_WAIT_FALL;
            }
            break;

        case I2C_TX_ACK:
            master_acked = (sda == 0U) ? 1U : 0U;
            i2c_state = I2C_TX_ACK_WAIT_FALL;
            break;

        default:
            break;
    }
}

static void on_scl_falling(void)
{
    switch(i2c_state)
    {
        case I2C_ADDR_ACK_WAIT_FALL:
            if(matched_addr)
            {
                DDC_SDA_LOW();
                i2c_state = I2C_ADDR_ACK;
            }
            else
            {
                DDC_SDA_RELEASE();
                i2c_state = I2C_IGNORE;
            }
            break;

        case I2C_ADDR_ACK:
            DDC_SDA_RELEASE();
            bit_count = 0U;
            shift_byte = 0U;
            if(read_direction == 0U)
            {
                i2c_state = I2C_RX_BITS;
            }
            else
            {
                tx_byte = next_read_byte();
                tx_bit_index = 0U;
                sda_set_bit(tx_byte, 7U);
                i2c_state = I2C_TX_BITS;
            }
            break;

        case I2C_RX_ACK_WAIT_FALL:
            DDC_SDA_LOW();
            i2c_state = I2C_RX_ACK;
            break;

        case I2C_RX_ACK:
            DDC_SDA_RELEASE();
            write_device_byte(selected_addr, shift_byte);
            bit_count = 0U;
            shift_byte = 0U;
            i2c_state = I2C_RX_BITS;
            break;

        case I2C_TX_BITS:
            if(tx_bit_index < 7U)
            {
                tx_bit_index++;
                sda_set_bit(tx_byte, (uint8_t)(7U - tx_bit_index));
            }
            else
            {
                DDC_SDA_RELEASE();
                i2c_state = I2C_TX_ACK;
            }
            break;

        case I2C_TX_ACK_WAIT_FALL:
            if(master_acked)
            {
                tx_byte = next_read_byte();
                tx_bit_index = 0U;
                sda_set_bit(tx_byte, 7U);
                i2c_state = I2C_TX_BITS;
            }
            else
            {
                DDC_SDA_RELEASE();
                i2c_state = I2C_IGNORE;
            }
            break;

        default:
            break;
    }
}

void DDC_Sim_ResetBus(void)
{
    i2c_state = I2C_IDLE;
    bit_count = 0U;
    shift_byte = 0U;
    matched_addr = 0U;
    tx_bit_index = 0U;
    selected_addr = 0U;
    read_direction = 0U;
    master_acked = 0U;
    edid_pointer = 0U;
    scdc_pointer = 0U;
    hdcp_pointer = 0U;
    scdc_write_len = 0U;
    scdc_write_overflow = 0U;
    ddc_request_len = 0U;
    ddc_reply_len = 0U;
    ddc_reply_index = 0U;
    DDC_SDA_RELEASE();
    prev_scl = DDC_SCL_READ();
    prev_sda = DDC_SDA_READ();
}

uint8_t DDC_Sim_ApplyConfig(const device_config_t *config)
{
    uint16_t i;

    if((config == 0) || (config->magic != DEVICE_CONFIG_MAGIC) ||
       (config->caps_len > DEVICE_CAPS_MAX) ||
       (config->vcp_count > DEVICE_VCP_MAX) ||
       (config->brightness_max == 0U) || (config->contrast_max == 0U))
    {
        return 0U;
    }

    for(i = 0U; i < DEVICE_EDID_SIZE; i++)
    {
        edid_data[i] = config->edid[i];
    }

    brightness_max = config->brightness_max;
    contrast_max = config->contrast_max;
    brightness = config->brightness;
    contrast = config->contrast;
    if(brightness > brightness_max)
    {
        brightness = brightness_max;
    }
    if(contrast > contrast_max)
    {
        contrast = contrast_max;
    }

    for(i = 0U; i < 5U; i++)
    {
        hdcp_bksv_data[i] = config->hdcp_bksv[i];
    }
    hdcp_bcaps = config->hdcp_bcaps;
    hdcp2_version = config->hdcp2_version;

    ddc_capabilities_len = config->caps_len;
    for(i = 0U; i < config->caps_len; i++)
    {
        ddc_capabilities[i] = config->caps[i];
    }
    ddc_capabilities[config->caps_len] = 0U;

    vcp_entry_count = config->vcp_count;
    for(i = 0U; i < config->vcp_count; i++)
    {
        vcp_entries[i] = config->vcp[i];
    }

    for(i = 0U; i < 256U; i++)
    {
        scdc_regs[i] = 0x00U;
    }
    scdc_regs[0x01] = config->scdc_sink_version;
    scdc_regs[0x20] = config->scdc_tmds_default;
    scdc_regs[0x30] = config->scdc_config0_default;
    scdc_schedule_status();

    DDC_Sim_ResetBus();
    return 1U;
}

void DDC_Sim_Init(void)
{
    GPIO_InitTypeDef gpio;
    uint16_t i;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB, ENABLE);

    /*
     * Hold HPD low while the emulated monitor initializes.
     * PA15 high turns the 2N7002 on and pulls HPD low.
     */
    GPIO_SetBits(DDC_HPD_PORT, DDC_HPD_PIN);
    gpio.GPIO_Pin = DDC_HPD_PIN;
    gpio.GPIO_Speed = GPIO_Speed_10MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(DDC_HPD_PORT, &gpio);

    /* SDA must start released (open-drain high). */
    DDC_SDA_RELEASE();
    gpio.GPIO_Pin = DDC_SDA_PIN;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_OD;
    GPIO_Init(DDC_SDA_PORT, &gpio);

    gpio.GPIO_Pin = DDC_SCL_PIN;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(DDC_SCL_PORT, &gpio);

    /*
     * Leave the downstream bus released/high-Z here.  SCDC_Forward_Init()
     * runs immediately afterwards and switches PB8/PB9 to remapped I2C1.
     */
    gpio.GPIO_Pin = (uint16_t)(MON_SCL_PIN | MON_SDA_PIN);
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOB, &gpio);

    for(i = 0U; i < 256U; i++)
    {
        scdc_regs[i] = 0x00U;
    }
    for(i = 0U; i < DEVICE_EDID_SIZE; i++)
    {
        edid_data[i] = 0x00U;
    }
    brightness = 0U;
    contrast = 0U;
    brightness_max = 1U;
    contrast_max = 1U;
    for(i = 0U; i < 5U; i++)
    {
        hdcp_bksv_data[i] = (uint8_t)i;
    }
    hdcp_bcaps = 0U;
    hdcp2_version = 0U;
    ddc_capabilities_len = 0U;
    ddc_capabilities[0] = 0U;
    vcp_entry_count = 0U;
    scdc_status_stage = 0U;
    scdc_clock_due = 0U;
    scdc_lock_due = 0U;
    scdc_write_len = 0U;
    scdc_write_overflow = 0U;
    DDC_Sim_ResetBus();
}

void DDC_Sim_HpdDisable(void)
{
    /* PA15 high turns the 2N7002 on and pulls HPD low. */
    GPIO_SetBits(DDC_HPD_PORT, DDC_HPD_PIN);
}

void DDC_Sim_HpdEnable(void)
{
    /* PA15 low releases HPD; external pull-up drives HPD high to the GPU. */
    GPIO_ResetBits(DDC_HPD_PORT, DDC_HPD_PIN);
}

/*
 * Temporarily turn the upstream SCL pin (PB10) into an open-drain output and
 * drive it low.  Used to clock-stretch the GPU while the downstream SCDC
 * software I2C write is performed.  The pin is restored to input-floating
 * afterwards, its normal software-slave mode.
 */
void DDC_Sim_HoldClockLow(void)
{
    GPIO_InitTypeDef gpio;

    GPIO_ResetBits(DDC_SCL_PORT, DDC_SCL_PIN);
    gpio.GPIO_Pin = DDC_SCL_PIN;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_OD;
    GPIO_Init(DDC_SCL_PORT, &gpio);
}

void DDC_Sim_ReleaseClock(void)
{
    GPIO_InitTypeDef gpio;

    GPIO_SetBits(DDC_SCL_PORT, DDC_SCL_PIN);
    gpio.GPIO_Pin = DDC_SCL_PIN;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(DDC_SCL_PORT, &gpio);
}

void DDC_Sim_Poll(void)
{
    uint8_t scl = DDC_SCL_READ();
    uint8_t sda = DDC_SDA_READ();

    scdc_update_status_delayed();

    if((scl == prev_scl) && (sda == prev_sda))
    {
        return;
    }

    /*
     * START: SDA falling while SCL is high.
     * STOP : SDA rising while SCL is high.
     * Data transitions are only valid while SCL is low.
     */
    if((prev_scl != 0U) && (scl != 0U))
    {
        if((prev_sda != 0U) && (sda == 0U))
        {
            on_start_condition();
            prev_scl = scl;
            prev_sda = sda;
            return;
        }
        if((prev_sda == 0U) && (sda != 0U))
        {
            on_stop_condition();
            prev_scl = scl;
            prev_sda = sda;
            return;
        }
    }

    if((prev_scl == 0U) && (scl != 0U))
    {
        on_scl_rising(sda);
    }
    else if((prev_scl != 0U) && (scl == 0U))
    {
        on_scl_falling();
    }

    prev_scl = scl;
    prev_sda = sda;
}
