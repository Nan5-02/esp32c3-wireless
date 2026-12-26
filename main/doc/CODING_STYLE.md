# C 编码风格约定

## 函数命名

1. 驱动层函数使用 `Drv_` 前缀。
2. 全局函数使用段式大驼峰命名，各单词首字母大写，单词间用下划线分隔，例如：
   - `Drv_Ble_Nimble_Init`
   - `Drv_Uart_Send_Bytes`
3. 文件内静态函数使用小写 snake_case，并使用小写 `drv_` 前缀，例如：
   - `drv_gap_event_cb`
   - `drv_gatt_access_cb`
   - `drv_ble_sync_callback`
4. 变量、结构体成员和宏参数按现有工程约定保持清晰命名；单次修改不做无关重命名。
5. 应用层公开函数使用 `App_` 前缀并采用段式大驼峰，例如 `App_Ble_Nimble_Init`。
6. 应用层静态函数使用小写 snake_case，并使用小写 `app_` 前缀，例如 `app_gatt_access_cb`。

## 适用范围

- 本约定适用于 `main/core/ble/drv_ble_nimble.c` 中的驱动层接口。
- 其他模块可在后续统一重构时逐步采用。
