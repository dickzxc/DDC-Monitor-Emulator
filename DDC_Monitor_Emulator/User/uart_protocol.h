#ifndef UART_PROTOCOL_H
#define UART_PROTOCOL_H

#include <stdint.h>

#define UART_PROTOCOL_VERSION   1U
#define UART_FW_VERSION_MAJOR   1U
#define UART_FW_VERSION_MINOR   5U

void UART_Protocol_Init(void);
void UART_Protocol_Poll(void);

#endif
