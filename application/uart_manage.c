#include "uart_manage.h"

// echo uart 
extern UART_HandleTypeDef huart1;
volatile uint8_t uart1_rx_byte = 0;
volatile int8_t uart1_recv_count = 0;
volatile int8_t uart1_error_count = 0;


void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    uart1_recv_count++;
    (void)HAL_UART_Transmit(&huart1, &uart1_rx_byte, 1u, 100u);
    (void)HAL_UART_Receive_IT(&huart1, &uart1_rx_byte, 1u);
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    uart1_error_count++;
    (void)HAL_UART_Receive_IT(&huart1, &uart1_rx_byte, 1u);
  }
}



