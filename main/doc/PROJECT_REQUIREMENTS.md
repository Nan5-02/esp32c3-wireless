# ESP32 无线串口透传项目说明

> 本文档用于帮助后续 AI/开发者快速理解本项目目标、当前状态和实现约束。修改架构或继续开发前，请先阅读本文档。

## 1. 项目目标

开发一个运行在 ESP32/ESP32-C3 上的可复用无线串口透传器：

- 从硬件 UART 接收原始字节数据。
- 通过 Wi-Fi、BLE 等无线方式发送数据。
- 同时支持无线链路接收数据并写回 UART TX。
- UART 与无线传输模块必须解耦，后续可单独增加 TCP、UDP、BLE、MQTT、WebSocket 等通道。
- 优先实现正确、可靠的字节流透传，不假设每次接收的数据就是一帧完整业务数据。

本项目的核心问题是：**UART 的瞬时输入速率可能高于 Wi-Fi/BLE 的实际输出速率**。因此必须提供有界缓冲、流量监测和明确的拥塞处理策略，避免随机丢字节、缓冲区无限增长或系统阻塞。

## 2. 当前运行环境

- 芯片：当前 `sdkconfig` 构建目标为 ESP32-C3。
- 框架：ESP-IDF v6.0.2。
- UART 驱动：ESP-IDF `esp_driver_uart`。
- 任务调度：FreeRTOS。
- 当前工程入口：`main/main.c`。
- 当前已有 Wi-Fi STA 初始化和 HTTP Web Server。
- BLE 数据透传模块尚未实现。
- 当前 Web Server 不是 UART 透传链路，仅是既有基础功能。

## 3. 推荐软件分层

```text
main/
├── drv/       硬件驱动层：只配置 ESP-IDF UART，暴露事件队列
├── app/       应用逻辑层：UART 收发任务、环形缓冲区、数据流调度
├── core/      无线与网络核心：Wi-Fi、TCP、BLE、MQTT 等
├── cfg/       引脚、缓冲区和业务配置
├── system/    系统信息与基础设施
└── doc/       项目设计文档
```

职责约定：

- `drv_uart` 不解析业务数据，不直接操作 Wi-Fi/BLE。
- `app_uart` 负责从 UART 事件队列读取数据并写入缓冲区。
- `app_ringbuffer` 是通用数据缓冲模块，不依赖 UART/Wi-Fi/BLE。
- Wi-Fi/BLE 发送任务只消费缓冲区中的数据，不直接阻塞 UART 接收任务。
- 无线接收数据优先写入独立的反向环形缓冲区，再由 UART TX 任务发送。

## 4. 目标数据流

### 4.1 UART → 无线

```text
外部串口设备
    ↓ UART RX
ESP-IDF UART 中断/FIFO
    ↓ UART DATA 事件
UART 接收任务
    ↓
UART→无线环形缓冲区
    ↓ peek
Wi-Fi/BLE 发送任务
    ↓ 仅在确认已发送后 discard
无线对端
```

发送实现必须尽量采用：

```text
peek → 发送 → discard(实际成功发送的长度)
```

不能在发送成功前直接使用 `read()` 删除数据。若网络或 BLE 仅发送了部分字节，只能从缓冲区移除已确认发送的部分。

### 4.2 无线 → UART

```text
无线对端
    ↓
Wi-Fi/BLE 接收任务
    ↓
无线→UART 环形缓冲区
    ↓ peek/read
UART TX 任务
    ↓
外部串口设备
```

正向与反向数据应使用两个独立环形缓冲区，避免两个方向互相竞争和产生优先级干扰。

## 5. 已实现模块

### 5.1 `drv_uart`

文件：

- `main/drv/drv_uart.c`
- `main/drv/drv_uart.h`

当前职责：

- 配置 UART 波特率、数据位、停止位、校验和引脚。
- 通过 `uart_driver_install()` 安装 UART 驱动及事件队列。
- 通过 `uart_get_event_queue()` 暴露事件队列给应用层。

公开接口：

```c
esp_err_t drv_uart_init(void);
QueueHandle_t uart_get_event_queue(void);
```

`drv_uart` 不应创建应用数据处理任务，也不应调用 Wi-Fi/BLE 或环形缓冲区。

### 5.2 `app_uart`

文件：

- `main/app/app_uart.c`
- `main/app/app_uart.h`

当前职责：

- 调用 `drv_uart_init()`。
- 创建 `uart_event_task`。
- 接收 `UART_DATA` 事件并调用 `uart_read_bytes()`。
- 将接收的数据写入 UART 接收环形缓冲区。
- 处理 UART FIFO/驱动缓冲区溢出事件。

公开接口：

```c
esp_err_t app_uart_init(void);
```

### 5.3 通用环形缓冲区 `app_ringbuffer`

文件：

- `main/app/app_ringbuffer.c`
- `main/app/app_ringbuffer.h`

模块特性：

- 动态存储或调用者提供的静态存储。
- FreeRTOS Mutex 保证多任务并发访问。
- 支持 `write`、`read`、`peek`、`discard`、`clear`。
- 支持固定高/低水位配置。
- 统计累计输入量、累计输出量、丢弃量。
- 统计历史最高水位和高/低水位事件次数。
- 统计当前使用率、剩余率和输入/输出速率。
- `read()` 会移除数据；`peek()` 不移除数据；`discard()` 仅移除已确认完成的数据。

核心公开接口：

```c
app_ringbuffer_init(...);
app_ringbuffer_init_static(...);
app_ringbuffer_deinit(...);
app_ringbuffer_write(...);
app_ringbuffer_read(...);
app_ringbuffer_peek(...);
app_ringbuffer_discard(...);
app_ringbuffer_clear(...);
app_ringbuffer_used(...);
app_ringbuffer_available(...);
app_ringbuffer_get_metrics(...);
```

水位以千分比表示：

- `800` = 80%。
- `200` = 20%。

默认高水位为 800，低水位为 200。

## 6. 当前已知待完成项

以下问题需要在继续加入 Wi-Fi/BLE 通道前解决：

1. `main/app/app_uart.c` 中的 `uart_rx_buffer` 当前只是指针，尚未在 `app_uart_init()` 中初始化或绑定到有效实例。
2. 需要提供明确的环形缓冲区所有权，例如：
   - `app_uart` 内部创建固定缓冲区；或
   - `app_uart_init(app_ringbuffer_t *rx_buffer)` 由上层注入。
3. 尚未实现 UART TX 任务和无线→UART 方向。
4. 尚未实现 Wi-Fi TCP/UDP/BLE 发送任务。
5. 尚未实现统一的无线发送状态和断开连接处理。
6. 当前 UART 未启用 RTS/CTS，缓冲区满时只能停止读取或按策略丢弃。
7. `UART_DATA` 事件读取应针对实际产生的批量数据优化，不应让网络操作进入 UART 接收任务。
8. 需要增加初始化、容量、队列句柄和任务句柄的错误检查。

## 7. 拥塞控制设计原则

### 7.1 基本原理

有界环形缓冲区只负责吸收短时间突发。如果长期满足：

```text
UART 输入速率 > 无线输出速率
```

缓冲区最终仍会满。真正保证不丢数据，需要发送端暂停、硬件流控或应用层 ACK。

### 7.2 建议方案

优先级如下：

1. UART RTS/CTS 硬件流控。
2. 应用层分块发送 + ACK。
3. 高/低水位触发暂停、恢复。
4. 无法暂停且允许部分损失时，明确采用整块/整帧丢弃策略。

默认高/低水位建议：

- 高水位：80%。达到后通知对端暂停或停止继续读取 UART。
- 低水位：30%。只有降到低水位后才恢复接收，形成迟滞，避免阈值附近反复切换。
- 危险水位：95%。记录错误并执行拥塞策略。

不要在二进制数据中间随机删除少量字节。若必须丢弃，应按完整数据块或完整协议帧处理。

### 7.3 断线策略

无线连接断开时，必须明确选择：

- 暂停 UART 输入并保留数据，连接恢复后继续发送；或
- 保存一个有限时间窗口的数据，超时后清理；或
- 当前连接无意义时丢弃旧数据并保留最新数据。

不能因为无线链路断开而让缓冲区无限增长，也不能默认静默丢数据。

## 8. 无线通道要求

### Wi-Fi

优先用于高吞吐场景。首选 TCP 可靠字节流，也可根据需求提供 UDP。

- `send()` 可能只发送部分数据，必须处理短写。
- 无线连接未建立时不得认为数据已送达。
- socket 发送阻塞只能阻塞无线发送任务。
- 发送任务与 UART 接收任务必须隔离。

### BLE

BLE 吞吐通常低于 UART，需要额外注意：

- 按协商后的 MTU 聚合数据。
- 每次 Notify 的返回和完成状态必须检查。
- 发送拥塞时保留缓冲区数据并暂停消费。
- BLE 不应直接从 UART 事件任务调用 Notify。
- BLE 适用于近距离、低吞吐或移动设备连接；高吞吐不丢包场景应优先 Wi-Fi/TCP。

### 多无线通道

如果未来同时启用 Wi-Fi 和 BLE，需要先定义数据是：

- 广播到所有已连接通道；
- 只发送到一个活动主通道；
- 还是由上层路由选择目标通道。

广播模式下每个通道应有独立读进度或独立缓冲区；不能由一个通道消费数据后导致其他通道缺失数据。

## 9. 推荐后续接口边界

建议增加一个与具体无线协议无关的传输接口，而不是让 `app_uart` 依赖 TCP/BLE：

```text
串口输入缓冲区 → 传输抽象/发送调度器 → Wi-Fi TCP / BLE
传输抽象/接收调度器 ← Wi-Fi TCP / BLE → 串口输出缓冲区
```

传输接口至少需要表达：

- 是否连接。
- 最大发送块大小。
- 请求发送的字节数。
- 实际成功发送的字节数。
- 暂时不可发送状态。
- 不可恢复错误/断开连接。
- 接收数据回调或接收任务写入能力。

## 10. 初始化顺序要求

推荐初始化顺序：

1. 初始化日志、内存监控等基础模块。
2. 创建并初始化 UART→无线环形缓冲区。
3. 创建并初始化无线→UART 环形缓冲区。
4. 初始化 UART 驱动。
5. 创建 UART 接收和发送任务。
6. 初始化 Wi-Fi/BLE。
7. 创建无线发送和接收任务。
8. 通过统一状态接口开始业务透传。

任务不得在其依赖的队列、环形缓冲区或网络对象创建之前启动。

## 11. 实现约束

- 传输以原始字节流为准，不做 UTF-8、字符串终止符或自动换行假设。
- 不得把 `UART_DATA` 事件边界当作业务帧边界。
- 所有缓冲区容量必须有界。
- 任何短写都必须处理实际发送长度。
- UART/Wi-Fi/BLE 的阻塞操作不得放在同一个高频任务中。
- 模块间优先传递句柄和明确的 API，不使用不受控的全局变量共享运行状态。
- 共享统计数据必须通过锁、原子操作或任务消息同步。
- 记录溢出、断线、发送失败、累计丢弃量，禁止静默丢失数据。
- 统计单位和命名要明确：`bps` 当前表示 bytes per second，不是 bits per second。

## 12. 近期开发顺序

1. 修复 `app_uart` 中环形缓冲区实例的创建和绑定。
2. 将 `app_uart_init()` 参数化，或明确其内部拥有缓冲区并提供访问句柄。
3. 增加 UART TX 发送任务及独立反向缓冲区。
4. 实现 Wi-Fi TCP Server/Client 透传任务。
5. 统一发送确认逻辑和短写处理。
6. 接入高低水位回调或发送状态检测。
7. 添加 RTS/CTS（需要硬件引脚支持）。
8. 增加 BLE 传输模块。
9. 增加重连、断线、溢出和指标测试。

## 13. 验收方向

至少验证以下场景：

- UART 小包和大包连续收发。
- 单次数据跨越环形缓冲区尾部回绕。
- 无线发送速度低于 UART 输入速度时不会静默丢数据。
- 网络发送短写时保留并续传剩余数据。
- 网络/BLE 断开和重连时行为明确。
- 缓冲区写满时指标和告警正确。
- 高水位后暂停、低水位后恢复，且不产生阈值抖动。
- 两个方向同时运行时互不阻塞。
- 长时间运行时堆内存保持稳定，没有无限增长。

## 14. 当前代码导航

- 入口初始化：`main/main.c`
- UART 应用层：`main/app/app_uart.c`
- 环形缓冲区：`main/app/app_ringbuffer.c`
- UART 驱动层：`main/drv/drv_uart.c`
- UART 引脚：`main/cfg/cfg_pin.h`
- Wi-Fi 初始化：`main/core/wifi/wifi.c`
- 现有 HTTP 服务：`main/core/wifi/wifi_webserver.c`

后续 AI 在继续开发时，应先确认目标模块属于驱动层、应用层还是无线核心层，并保持 UART 接收任务与无线发送任务解耦。
