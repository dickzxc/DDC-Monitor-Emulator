#ifndef DDC_SIM_H
#define DDC_SIM_H

#include <stdint.h>

/*
 * Software I2C slave for the GPU-facing DDC bus.
 *
 * Pins:
 *   PB10 / I2C2_SCL : SCL input (external 5 V DDC pull-up required)
 *   PB11 / I2C2_SDA : SDA open-drain
 *   PA15            : HPD MOSFET gate, PA15=1 pulls HPD low, PA15=0 releases HPD high
 *   PB8 / PB9       : downstream SCDC SCL/SDA, software I2C master (GPIO open-drain)
 *
 * Addresses implemented:
 *   0x50  EDID (MAG 255F X24)
 *   0x37  DDC/CI, VCP 0x10 brightness and 0x12 contrast
 *   0x54  SCDC
 *   0x3A  HDCP capability reads only
 */
#include "device_config.h"

void DDC_Sim_Init(void);
void DDC_Sim_Poll(void);
void DDC_Sim_HpdDisable(void);
void DDC_Sim_HpdEnable(void);
void DDC_Sim_HoldClockLow(void);
void DDC_Sim_ReleaseClock(void);
void DDC_Sim_ResetBus(void);
uint8_t DDC_Sim_ApplyConfig(const device_config_t *config);

#endif
