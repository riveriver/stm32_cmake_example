# `uart_manage.c` 使用说明（新同事快速上手）

本文基于当前工程里的实现：
- [application/uart_manage.c](application/uart_manage.c)
- [application/uart_manage.h](application/uart_manage.h)

目标：让你可以快速用这套 `uart_manage` 完成自己的串口收发应用（USART1 + DMA + D-Cache）。

---

## 1. 这套模块做了什么

`uart_manage` 封装了 UART1 的 DMA 收发流程：

- **接收（RX）**
  - 使用 `HAL_UARTEx_ReceiveToIdle_DMA` 持续接收
  - 在 `RxEventCallback` 中拿到本次 `size`
  - 先 `dma_invalidate_cache_by_addr`，再把数据交给 `recv_callback`

- **发送（TX）**
  - 调用 `uart_manage_dma_send()` 提交发送数据
  - 若当前空闲，先直接启动一次 DMA 发送
  - 剩余数据进 `send_fifo`
  - 在 `HAL_UART_TxCpltCallback` 里续发 FIFO 中剩余数据

- **缓存一致性（H7 重点）**
  - TX 前做 `dma_clean_cache_by_addr`
  - RX 后做 `dma_invalidate_cache_by_addr`

---

## 2. 关键对象与接口

## 2.1 管理对象

头文件里有全局对象：

- `echo_uart_manage`：`uart_manage_t` 类型，保存 UART/DMA/缓冲区/FIFO/回调等状态。

## 2.2 你需要调用的公开接口

在 [application/uart_manage.h](application/uart_manage.h) 中：

- `void echo_uart_init(void);`
  - 初始化 UART 管理模块并启动 DMA 接收。

- `void echo_process_loop(uart_manage_t *m_obj);`
  - 主循环中调用，处理环形缓冲中的接收数据并触发发送。

- `int32_t uart_manage_dma_send(uart_manage_t *m_obj, uint8_t *buf, uint16_t len);`
  - 提交发送数据（内部会走 DMA + FIFO）。

---

## 3. 最小接入步骤

## 步骤 1：初始化

在板级初始化完成后调用：

```c
echo_uart_init();
```

## 步骤 2：主循环轮询处理

在 `while(1)` 中持续调用：

```c
echo_process_loop(&echo_uart_manage);
```

> 注意：不要让主循环长期阻塞（例如长时间 `HAL_Delay`），否则会降低处理吞吐并加大丢包风险。

## 步骤 3：需要主动发送时调用

```c
uint8_t msg[] = "hello\r\n";
(void)uart_manage_dma_send(&echo_uart_manage, msg, (uint16_t)(sizeof(msg) - 1U));
```

---

## 4. 接收回调怎么改成你自己的业务

当前默认是：

- `echo_recv_callback()` 把 DMA 收到的数据写入 `echo_lwrb`
- `echo_process_loop()` 从 `echo_lwrb` 读出后又回发（回显）

如果你要做自己的协议处理，有两种方式：

## 方式 A（推荐）：保留环形缓冲 + 在 `echo_process_loop` 里解析

优点：
- 更适合协议包处理（分包、粘包、跨帧）
- 中断里逻辑更轻

你只要把 `echo_process_loop()` 中“回发”改成“协议解析/业务处理”。

## 方式 B：在 `recv_callback` 里直接处理

优点：简单。
缺点：回调上下文更敏感，处理重逻辑会增加风险。

---

## 5. 当前实现的发送行为（必须知道）

`uart_manage_dma_send()` 当前策略：

- 若 UART 空闲：
  - 先发一段 `send_buffer_size`
  - 剩余数据进 `send_fifo`

- 若 UART 正忙：
  - 数据只进 `send_fifo`

- FIFO 写不下时：
  - 返回 `-1`

这意味着你在上层应检查返回值，必要时重试或记录丢包。

---

## 6. 当前实现的接收行为（必须知道）

在 `echo_recv_callback()` 中采用的是**拒写策略**：

- 如果环形缓冲剩余空间不够，直接返回 `-1`
- 不会自动丢弃旧数据

这适合“不能默默覆盖历史数据”的场景。若你希望“永远保最新”，可改成空间不足时 `skip` 旧数据再写入。

---

## 7. D-Cache 与 DMA 的注意事项（H743 重点）

你必须保持这两条：

- **TX 前 clean cache**：否则 DMA 可能看到旧数据
- **RX 后 invalidate cache**：否则 CPU 可能读到旧缓存

当前代码已经在：

- `dma_clean_cache_by_addr()`
- `dma_invalidate_cache_by_addr()`

里处理了，新增收发路径时不要绕开这两个步骤。

---

## 8. 中断回调职责（不要改重逻辑）

当前 HAL 回调分工：

- `HAL_UARTEx_RxEventCallback`
  - 处理本次接收
  - 立刻重启 `ReceiveToIdle_DMA`

- `HAL_UART_TxCpltCallback`
  - 调用 `uart_send_completed_hook` 续发 FIFO

- `HAL_UART_ErrorCallback`
  - 停 DMA、清错误标志、重启接收

建议：
- 回调中保持“短小、确定性”
- 复杂业务放主循环/任务里

---

## 9. 给新应用复制时的改造清单

1. 保留 `uart_manage_t` 和 DMA/FIFO 缓冲区定义。
2. 把 `echo_recv_callback` 改成你的接收入口。
3. 把 `echo_process_loop` 改成你的业务处理循环。
4. 在系统初始化后调用 `echo_uart_init()`。
5. 在主循环持续调用 `echo_process_loop(&echo_uart_manage)`。
6. 主动发送统一调用 `uart_manage_dma_send(...)`。
7. 检查所有发送返回值（`0` 成功，`-1` 失败）。

---

## 10. 常见问题排查

- **现象：长包发送不完整**
  - 检查 `send_fifo_size` 是否足够
  - 检查 `uart_manage_dma_send` 返回值是否被忽略

- **现象：偶发乱码/旧数据**
  - 检查 cache clean/invalidate 是否被删改

- **现象：偶发收不到后续数据**
  - 检查 `RxEventCallback` 是否每次都重启了 `ReceiveToIdle_DMA`

- **现象：高负载下丢包**
  - 主循环阻塞太久
  - 接收环形缓冲不足（拒写触发）

---

## 11. 推荐的下一步增强

- 增加统计计数：
  - `rx_reject_count`（接收拒写次数）
  - `tx_fifo_full_count`（发送 FIFO 满次数）
  - `uart_error_count`（UART 错误次数）

- 给关键路径加轻量日志（可编译开关控制），方便现场定位。

---

如果你准备把 USART2/USART3 也接入同一框架，建议下一步把当前 `echo_uart_manage` 抽象成“多实例管理”，我可以直接帮你做一版可复用模板。

---

## 12. 多实例管理模板（USART1/2/3 可复用）

下面给你一套可以直接套用的“多实例 UART 管理模板”。

目标：
- 同一套代码管理多个串口（USART1/USART2/USART3）
- 每个串口独立 RX/TX 缓冲区、FIFO、回调
- 中断回调里按 `huart` 自动分发到对应实例

### 12.1 设计原则

1. **一口一对象**：每个 UART 对应一个 `uart_manage_t` 实例。
2. **一口一缓冲**：每个实例有独立 `recv_buffer / send_buffer / send_fifo / lwrb`。
3. **统一接口**：对外只暴露 `uart_manage_init_instance / uart_manage_send / uart_manage_process`。
4. **统一中断分发**：在 HAL 回调中通过 `huart` 查表找到实例。

### 12.2 建议的数据结构（示例）

```c
typedef struct {
  uart_manage_t core;            /* 你现有的核心对象 */

  uint8_t* recv_dma_buf;
  uint16_t recv_dma_size;

  uint8_t* send_dma_buf;
  uint16_t send_dma_size;

  uint8_t* tx_fifo_buf;
  uint16_t tx_fifo_size;

  lwrb_t rx_lwrb;
  uint8_t* rx_ring_buf;
  uint16_t rx_ring_size;

  volatile uint8_t rx_pending;

  UART_HandleTypeDef* huart;
  DMA_HandleTypeDef* hdma_rx;
} uart_manage_instance_t;
```

> 说明：`core` 继续复用你当前 `uart_manage_t` 字段定义；扩展字段用于多实例运行时管理。

### 12.3 实例表（静态数组）

```c
#define UART_INST_MAX 3U

static uart_manage_instance_t g_uart_inst[UART_INST_MAX];

/* 例子：每口独立缓冲区 */
static uint8_t uart1_rx_dma[256] DMA_BUFFER;
static uint8_t uart1_tx_dma[256] DMA_BUFFER;
static uint8_t uart1_tx_fifo[256] DMA_BUFFER;
static uint8_t uart1_rx_ring[1024] DMA_BUFFER;

static uint8_t uart2_rx_dma[256] DMA_BUFFER;
static uint8_t uart2_tx_dma[256] DMA_BUFFER;
static uint8_t uart2_tx_fifo[256] DMA_BUFFER;
static uint8_t uart2_rx_ring[1024] DMA_BUFFER;

static uint8_t uart3_rx_dma[256] DMA_BUFFER;
static uint8_t uart3_tx_dma[256] DMA_BUFFER;
static uint8_t uart3_tx_fifo[256] DMA_BUFFER;
static uint8_t uart3_rx_ring[1024] DMA_BUFFER;
```

### 12.4 初始化接口模板

```c
int uart_manage_init_instance(uart_manage_instance_t* inst,
                UART_HandleTypeDef* huart,
                DMA_HandleTypeDef* hdma_rx,
                uint8_t* rx_dma, uint16_t rx_dma_size,
                uint8_t* tx_dma, uint16_t tx_dma_size,
                uint8_t* tx_fifo, uint16_t tx_fifo_size,
                uint8_t* rx_ring, uint16_t rx_ring_size,
                usart_call_back cb)
{
  if (inst == NULL || huart == NULL || hdma_rx == NULL || cb == NULL) {
    return -1;
  }

  memset(inst, 0, sizeof(*inst));

  inst->huart = huart;
  inst->hdma_rx = hdma_rx;

  inst->recv_dma_buf = rx_dma;
  inst->recv_dma_size = rx_dma_size;
  inst->send_dma_buf = tx_dma;
  inst->send_dma_size = tx_dma_size;
  inst->tx_fifo_buf = tx_fifo;
  inst->tx_fifo_size = tx_fifo_size;
  inst->rx_ring_buf = rx_ring;
  inst->rx_ring_size = rx_ring_size;

  inst->core.uart_h = huart;
  inst->core.dma_h = hdma_rx;
  inst->core.recv_buffer = rx_dma;
  inst->core.recv_buffer_size = rx_dma_size;
  inst->core.send_buffer = tx_dma;
  inst->core.send_buffer_size = tx_dma_size;
  inst->core.send_fifo_buffer = tx_fifo;
  inst->core.send_fifo_size = tx_fifo_size;
  inst->core.recv_callback = cb;
  inst->core.is_sending = 0U;

  fifo_s_init(&inst->core.send_fifo, tx_fifo, tx_fifo_size);
  lwrb_init(&inst->rx_lwrb, rx_ring, rx_ring_size);

  if (HAL_UARTEx_ReceiveToIdle_DMA(huart, rx_dma, rx_dma_size) != HAL_OK) {
    return -1;
  }
  __HAL_DMA_DISABLE_IT(hdma_rx, DMA_IT_HT);
  return 0;
}
```

### 12.5 回调分发模板（核心）

先写一个“通过 huart 找实例”的函数：

```c
static uart_manage_instance_t* uart_find_inst(UART_HandleTypeDef* huart)
{
  for (uint32_t i = 0; i < UART_INST_MAX; ++i) {
    if (g_uart_inst[i].huart == huart) {
      return &g_uart_inst[i];
    }
  }
  return NULL;
}
```

然后在 HAL 回调里统一分发：

```c
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t size)
{
  uart_manage_instance_t* inst = uart_find_inst(huart);
  if (inst == NULL || size == 0U) {
    return;
  }

  dma_invalidate_cache_by_addr(inst->core.recv_buffer, size);

  /* 拒写策略：空间不够直接失败 */
  if ((lwrb_sz_t)size <= lwrb_get_free(&inst->rx_lwrb)) {
    (void)lwrb_write(&inst->rx_lwrb, inst->core.recv_buffer, (lwrb_sz_t)size);
    inst->rx_pending = 1U;
  }

  (void)HAL_UARTEx_ReceiveToIdle_DMA(inst->huart, inst->core.recv_buffer, inst->core.recv_buffer_size);
  __HAL_DMA_DISABLE_IT(inst->hdma_rx, DMA_IT_HT);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  uart_manage_instance_t* inst = uart_find_inst(huart);
  if (inst != NULL) {
    inst->core.is_sending = 0U;
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  uart_manage_instance_t* inst = uart_find_inst(huart);
  if (inst == NULL) {
    return;
  }

  (void)HAL_UART_DMAStop(huart);
  huart->Instance->ICR = USART_ICR_FECF | USART_ICR_ORECF | USART_ICR_NECF | USART_ICR_PECF;
  (void)HAL_UARTEx_ReceiveToIdle_DMA(inst->huart, inst->core.recv_buffer, inst->core.recv_buffer_size);
  __HAL_DMA_DISABLE_IT(inst->hdma_rx, DMA_IT_HT);
}
```

### 12.6 主循环处理模板

```c
void uart_manage_poll_all(void)
{
  for (uint32_t i = 0; i < UART_INST_MAX; ++i) {
    uart_manage_instance_t* inst = &g_uart_inst[i];

    if (inst->huart == NULL) {
      continue;
    }

    if (inst->rx_pending != 0U) {
      inst->rx_pending = 0U;
      while (lwrb_get_full(&inst->rx_lwrb) > 0U) {
        lwrb_sz_t len = lwrb_get_linear_block_read_length(&inst->rx_lwrb);
        uint8_t* p = lwrb_get_linear_block_read_address(&inst->rx_lwrb);
        if (len == 0U || p == NULL) {
          break;
        }
        if (len > (lwrb_sz_t)UINT16_MAX) {
          len = (lwrb_sz_t)UINT16_MAX;
        }
        (void)inst->core.recv_callback(p, (uint16_t)len);
        (void)lwrb_skip(&inst->rx_lwrb, len);
      }
    }

    /* 这里可以继续调用每个实例的 TX kick 逻辑 */
  }
}
```

### 12.7 三口初始化示例

```c
void app_uart_init_all(void)
{
  (void)uart_manage_init_instance(&g_uart_inst[0], &huart1, &hdma_usart1_rx,
                  uart1_rx_dma, sizeof(uart1_rx_dma),
                  uart1_tx_dma, sizeof(uart1_tx_dma),
                  uart1_tx_fifo, sizeof(uart1_tx_fifo),
                  uart1_rx_ring, sizeof(uart1_rx_ring),
                  uart1_recv_callback);

  (void)uart_manage_init_instance(&g_uart_inst[1], &huart2, &hdma_usart2_rx,
                  uart2_rx_dma, sizeof(uart2_rx_dma),
                  uart2_tx_dma, sizeof(uart2_tx_dma),
                  uart2_tx_fifo, sizeof(uart2_tx_fifo),
                  uart2_rx_ring, sizeof(uart2_rx_ring),
                  uart2_recv_callback);

  (void)uart_manage_init_instance(&g_uart_inst[2], &huart3, &hdma_usart3_rx,
                  uart3_rx_dma, sizeof(uart3_rx_dma),
                  uart3_tx_dma, sizeof(uart3_tx_dma),
                  uart3_tx_fifo, sizeof(uart3_tx_fifo),
                  uart3_rx_ring, sizeof(uart3_rx_ring),
                  uart3_recv_callback);
}
```

主循环中：

```c
while (1) {
  uart_manage_poll_all();
  /* other tasks */
}
```

### 12.8 落地注意事项（多实例版）

1. 每个实例必须使用独立 DMA 缓冲区（不能共用数组）。
2. 每个实例都要做 RX invalidate / TX clean。
3. 回调分发必须先判空，防止未初始化实例访问。
4. 若使用拒写策略，建议增加 `rx_reject_count[i]` 统计，方便压测。
5. `huart2/huart3` 与对应 `hdma_usart2_rx/hdma_usart3_rx` 需在 CubeMX 里正确生成并开启中断。

---

如果你希望，我可以下一步直接把这套“多实例模板”落地成 `application/uart_manage_multi.c/.h` 两个文件，并把你当前 `echo_uart_manage` 平滑迁移过去（保持现有接口可兼容）。