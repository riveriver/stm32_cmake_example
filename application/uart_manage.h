// USART1 application setup
#ifndef UART_APP_H
#define UART_APP_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32h7xx_hal.h"

extern volatile uint8_t uart1_rx_byte;
extern volatile int8_t uart_recv_count;

#ifdef __cplusplus
}
#endif

#endif // UART_APP_H
