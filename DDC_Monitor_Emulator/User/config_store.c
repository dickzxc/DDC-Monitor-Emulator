#include "config_store.h"
#include "edid_mag255f.h"
#include "ch32v20x.h"
#include <string.h>

#define CONFIG_FLASH_PAGE_SIZE       0x1000UL
#define CONFIG_SLOT_A_ADDR           0x0800E000UL
#define CONFIG_SLOT_B_ADDR           0x0800F000UL

#define CONFIG_RECORD_MAGIC          0x314C4643UL  /* "CFL1" */
#define CONFIG_RECORD_VERSION        1U

typedef struct
{
    uint32_t magic;
    uint32_t sequence;
    uint16_t version;
    uint16_t payload_size;
    device_config_t config;
    uint32_t crc32;
} config_record_t;

typedef char config_record_size_check[(sizeof(config_record_t) % 2U == 0U) ? 1 : -1];

static const char default_capabilities[] =
    "(prot(monitor)type(LCD)model(CND)cmds(01 02 03 07 0C E3 F3)vcp(04 10 12 14(04 05 08 0B) 16 18 1A 60(0F 11 12) CC(01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0F 12 13 14 16 18 19 1A 1D 1E 21 23 24 25 30 31 32) D6(05))mswhql(1)asset_eep(40)mccs_ver(2.2))";

/*
 * Values read from a real MAG 255F X24 through the Windows DDC/CI API.
 * VCP 0x10 (brightness) and 0x12 (contrast) are stored separately because
 * they are the two values exposed as quick controls in the web UI.
 */
static const vcp_entry_t default_vcp_entries[] =
{
    { 0x02U, 1U, 2U, 2U },       /* New control value */
    { 0x04U, 0U, 0U, 1U },       /* Restore factory defaults */
    { 0x05U, 0U, 0U, 1U },       /* Restore brightness/contrast */
    { 0x08U, 0U, 0U, 1U },       /* Restore factory default color */
    { 0x14U, 1U, 6U, 11U },      /* Select color preset */
    { 0x16U, 1U, 50U, 100U },    /* Red gain */
    { 0x18U, 1U, 50U, 100U },    /* Green gain */
    { 0x1AU, 1U, 50U, 100U },    /* Blue gain */
    { 0x52U, 1U, 50U, 100U },    /* Manufacturer-specific */
    { 0x60U, 1U, 15U, 18U },     /* Input source */
    { 0x62U, 1U, 100U, 100U },   /* Audio volume */
    { 0x6CU, 1U, 80U, 100U },    /* Red black level */
    { 0x6EU, 1U, 80U, 100U },    /* Green black level */
    { 0x70U, 1U, 80U, 100U },    /* Blue black level */
    { 0xCCU, 1U, 13U, 30U },     /* Manufacturer-specific */
    { 0xD6U, 1U, 1U, 5U },       /* Power mode */
    { 0xDFU, 1U, 514U, 65535U }, /* Manufacturer-specific */
    { 0xE6U, 1U, 0U, 0U }        /* Manufacturer-specific */
};

device_config_t g_device_config;

static uint8_t active_slot = 0xFFU;
static uint32_t active_sequence = 0U;
static uint8_t from_flash = 0U;

static uint32_t crc32_calculate(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFUL;
    uint32_t i;
    uint8_t bit;

    for(i = 0U; i < length; i++)
    {
        crc ^= data[i];
        for(bit = 0U; bit < 8U; bit++)
        {
            if(crc & 1UL)
            {
                crc = (crc >> 1) ^ 0xEDB88320UL;
            }
            else
            {
                crc >>= 1;
            }
        }
    }
    return ~crc;
}

static uint8_t config_is_valid(const device_config_t *config)
{
    uint8_t i;

    if((config->magic != DEVICE_CONFIG_MAGIC) ||
       (config->caps_len > DEVICE_CAPS_MAX) ||
       (config->vcp_count > DEVICE_VCP_MAX))
    {
        return 0U;
    }
    if((config->brightness > config->brightness_max) ||
       (config->contrast > config->contrast_max) ||
       (config->brightness_max == 0U) ||
       (config->contrast_max == 0U))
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

static uint8_t config_record_is_valid(const config_record_t *record)
{
    uint32_t crc;

    if((record->magic != CONFIG_RECORD_MAGIC) ||
       (record->version != CONFIG_RECORD_VERSION) ||
       (record->payload_size != DEVICE_CONFIG_SIZE) ||
       (config_is_valid(&record->config) == 0U))
    {
        return 0U;
    }

    crc = crc32_calculate((const uint8_t *)record, (uint32_t)(sizeof(config_record_t) - sizeof(uint32_t)));
    return (crc == record->crc32) ? 1U : 0U;
}

void ConfigStore_GetDefaults(device_config_t *config)
{
    uint16_t i;

    memset(config, 0, sizeof(*config));
    config->magic = DEVICE_CONFIG_MAGIC;
    config->brightness = 50U;
    config->brightness_max = 100U;
    config->contrast = 50U;
    config->contrast_max = 100U;
    config->hdcp_bksv[0] = 0x0EU;
    config->hdcp_bksv[1] = 0xADU;
    config->hdcp_bksv[2] = 0xC8U;
    config->hdcp_bksv[3] = 0xC5U;
    config->hdcp_bksv[4] = 0x8FU;
    config->hdcp_bcaps = 0x81U;
    config->hdcp2_version = 0x04U;
    config->scdc_sink_version = 0x01U;
    config->scdc_tmds_default = 0x00U;
    config->scdc_config0_default = 0x00U;
    config->caps_len = (uint16_t)(sizeof(default_capabilities) - 1U);
    for(i = 0U; i < config->caps_len; i++)
    {
        config->caps[i] = (uint8_t)default_capabilities[i];
    }
    for(i = 0U; i < DEVICE_EDID_SIZE; i++)
    {
        config->edid[i] = edid_mag255f[i];
    }
    config->vcp_count = (uint8_t)(sizeof(default_vcp_entries) / sizeof(default_vcp_entries[0]));
    for(i = 0U; i < config->vcp_count; i++)
    {
        config->vcp[i] = default_vcp_entries[i];
    }
}

static void config_set_default_state(void)
{
    ConfigStore_GetDefaults(&g_device_config);
    active_slot = 0xFFU;
    active_sequence = 0U;
    from_flash = 0U;
}

uint8_t ConfigStore_Init(void)
{
    const config_record_t *a = (const config_record_t *)CONFIG_SLOT_A_ADDR;
    const config_record_t *b = (const config_record_t *)CONFIG_SLOT_B_ADDR;
    uint8_t a_valid = config_record_is_valid(a);
    uint8_t b_valid = config_record_is_valid(b);

    if(a_valid && (!b_valid || (a->sequence >= b->sequence)))
    {
        g_device_config = a->config;
        active_slot = 0U;
        active_sequence = a->sequence;
        from_flash = 1U;
        return 1U;
    }

    if(b_valid)
    {
        g_device_config = b->config;
        active_slot = 1U;
        active_sequence = b->sequence;
        from_flash = 1U;
        return 1U;
    }

    config_set_default_state();
    return 0U;
}

uint8_t ConfigStore_LoadFlash(void)
{
    return ConfigStore_Init();
}

uint8_t ConfigStore_Save(void)
{
    static config_record_t record;
    uint32_t target_address;
    uint32_t i;
    FLASH_Status status;
    uint8_t target_slot;

    if(config_is_valid(&g_device_config) == 0U)
    {
        return 1U;
    }

    memset(&record, 0, sizeof(record));
    record.magic = CONFIG_RECORD_MAGIC;
    record.sequence = active_sequence + 1U;
    if(record.sequence == 0U)
    {
        record.sequence = 1U;
    }
    record.version = CONFIG_RECORD_VERSION;
    record.payload_size = DEVICE_CONFIG_SIZE;
    record.config = g_device_config;
    record.crc32 = crc32_calculate((const uint8_t *)&record,
                                   (uint32_t)(sizeof(record) - sizeof(record.crc32)));

    target_slot = (active_slot == 0U) ? 1U : 0U;
    target_address = (target_slot == 0U) ? CONFIG_SLOT_A_ADDR : CONFIG_SLOT_B_ADDR;

    FLASH_Unlock();
    status = FLASH_ErasePage(target_address);
    if(status == FLASH_COMPLETE)
    {
        for(i = 0U; i < sizeof(record); i += 2U)
        {
            uint16_t halfword = (uint16_t)((uint16_t)((const uint8_t *)&record)[i] |
                                           ((uint16_t)((const uint8_t *)&record)[i + 1U] << 8));
            status = FLASH_ProgramHalfWord(target_address + i, halfword);
            if(status != FLASH_COMPLETE)
            {
                break;
            }
        }
    }
    FLASH_Lock();

    if(status != FLASH_COMPLETE)
    {
        return 2U;
    }

    if(config_record_is_valid((const config_record_t *)target_address) == 0U)
    {
        return 3U;
    }

    active_slot = target_slot;
    active_sequence = record.sequence;
    from_flash = 1U;
    return 0U;
}

uint8_t ConfigStore_IsFromFlash(void)
{
    return from_flash;
}

uint8_t ConfigStore_GetActiveSlot(void)
{
    return active_slot;
}

uint32_t ConfigStore_GetSequence(void)
{
    return active_sequence;
}
