#ifndef SCDC_FORWARD_H
#define SCDC_FORWARD_H

#include <stdint.h>

/*
 * Blocking SCDC write forwarder for the downstream DDC bus.
 *
 * PB8/PB9 are used as GPIO open-drain pins and driven by a software I2C
 * master.  While a downstream write is in progress the caller holds the
 * upstream SCL low, so the GPU is paused and cannot advance to its next DDC
 * transaction.  The transfer is short (about 250 us at 100 kHz).
 */

void SCDC_Forward_Init(void);

/*
 * Queue one SCDC write transaction: data[0] is the register pointer and
 * data[1..length-1] are the data bytes.  Returns 1 when queued.
 */
uint8_t SCDC_Forward_Write(const uint8_t *data, uint8_t length);
uint8_t SCDC_Forward_BlockingTest(void);

uint16_t SCDC_Forward_GetAttempts(void);
uint16_t SCDC_Forward_GetSuccesses(void);
uint8_t SCDC_Forward_GetLastResult(void);
uint8_t SCDC_Forward_GetLastError(void);
uint8_t SCDC_Forward_GetBusLevels(void);

#endif
