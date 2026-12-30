#ifndef DEVICE_CONFIG_H
#define DEVICE_CONFIG_H

#include <stdint.h>

#define DEVICE_CONFIG_MAGIC      0x31434444UL  /* "DDC1" in little-endian memory */
#define DEVICE_EDID_SIZE         256U
#define DEVICE_CAPS_MAX          512U
#define DEVICE_VCP_MAX           48U
#define DEVICE_CONFIG_SIZE       1084U

typedef struct
{
    uint8_t code;
    uint8_t type;
    uint16_t current;
    uint16_t maximum;
} vcp_entry_t;

/*
 * Wire/flash layout (little-endian, naturally aligned, 408 bytes):
 *
 *   0   u32 magic
 *   4   u16 brightness current
 *   6   u16 brightness maximum
 *   8   u16 contrast current
 *  10   u16 contrast maximum
 *  12   u8  HDCP BKSV[5]
 *  17   u8  HDCP BCAPS
 *  18   u8  HDCP2Version
 *  19   u8  SCDC sink version (register 0x01)
 *  20   u8  SCDC TMDS_CONFIG default (register 0x20)
 *  21   u8  SCDC CONFIG_0 default (register 0x30)
 *  22   u16 capabilities length (0..512)
 *  24   u8  VCP entry count (0..48)
 *  25   u8  reserved[3] (0)
 *  28   u8  capabilities[512], not necessarily NUL terminated
 * 540   u8  EDID[256]
 * 796   vcp_entry_t vcp[48] (6 bytes each: code,type,current u16,maximum u16)
 */
typedef struct
{
    uint32_t magic;
    uint16_t brightness;
    uint16_t brightness_max;
    uint16_t contrast;
    uint16_t contrast_max;
    uint8_t hdcp_bksv[5];
    uint8_t hdcp_bcaps;
    uint8_t hdcp2_version;
    uint8_t scdc_sink_version;
    uint8_t scdc_tmds_default;
    uint8_t scdc_config0_default;
    uint16_t caps_len;
    uint8_t vcp_count;
    uint8_t reserved[3];
    uint8_t caps[DEVICE_CAPS_MAX];
    uint8_t edid[DEVICE_EDID_SIZE];
    vcp_entry_t vcp[DEVICE_VCP_MAX];
} device_config_t;

typedef char device_config_size_check[(sizeof(device_config_t) == DEVICE_CONFIG_SIZE) ? 1 : -1];

#endif
