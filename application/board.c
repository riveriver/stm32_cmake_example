#include "board.h"
#include "stm32h7xx_hal.h"
#include <stdio.h>
#include "uart_manage.h"

extern UART_HandleTypeDef huart1;
extern volatile uint8_t uart1_rx_byte;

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

  uint32_t uid0 = HAL_GetUIDw0();
  uint32_t uid1 = HAL_GetUIDw1();
  uint8_t mac[6] = {
      (uint8_t)(uid0 & 0xFFu),
      (uint8_t)((uid0 >> 8) & 0xFFu),
      (uint8_t)((uid0 >> 16) & 0xFFu),
      (uint8_t)(uid1 & 0xFFu),
      (uint8_t)((uid1 >> 8) & 0xFFu),
      (uint8_t)((uid1 >> 16) & 0xFFu),
  };

  mac[0] = (uint8_t)((mac[0] & 0xFEu) | 0x02u);

  char message[128];
  uint32_t seconds = HAL_GetTick() / 1000u;
  int len = snprintf(message, sizeof(message),
                     "[%lu]Hello from STM32(%02X:%02X:%02X:%02X:%02X:%02X)\r\n",
                     (unsigned long)seconds,
                     mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  if (len > 0)
  {
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)message, (uint16_t)len, 1000u);
  }
}


void board_init(void)
{
 install_heartbeat_led();
 (void)HAL_UART_Receive_IT(&huart1, &uart1_rx_byte, 1u);
}