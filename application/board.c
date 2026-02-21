#include "board.h"
#include "main.h"
#include "stm32h7xx_hal.h"
#include <stdio.h>
#include <stdint.h>
#include "uart_manage.h"

extern UART_HandleTypeDef huart1;

void install_heartbeat_led(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_9, GPIO_PIN_RESET);

  /*Configure GPIO pin : LED1_Pin */
  GPIO_InitStruct.Pin = GPIO_PIN_9;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);
}

void heartbeat_task(void)
{
  HAL_GPIO_TogglePin(GPIOE, GPIO_PIN_9);

  static uint32_t seq = 0;
  char msg[96];

  int len = snprintf(msg, sizeof(msg), "[%lu] Hello from H7 DMA UART\r\n", (unsigned long)seq++);
  if (len > 0)
  {
    // uart_manage_dma_send(&echo_uart_manage, (uint8_t *)msg, (uint16_t)len);
  }
}

void board_config(void)
{
 install_heartbeat_led();
 echo_uart_init();
}
