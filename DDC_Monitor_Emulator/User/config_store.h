#ifndef CONFIG_STORE_H
#define CONFIG_STORE_H

#include "device_config.h"

extern device_config_t g_device_config;

void ConfigStore_GetDefaults(device_config_t *config);
uint8_t ConfigStore_Init(void);
uint8_t ConfigStore_LoadFlash(void);
uint8_t ConfigStore_Save(void);
uint8_t ConfigStore_IsFromFlash(void);
uint8_t ConfigStore_GetActiveSlot(void);
uint32_t ConfigStore_GetSequence(void);

#endif
