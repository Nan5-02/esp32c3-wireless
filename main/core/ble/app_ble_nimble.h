#ifndef APP_BLE_NIMBLE_H
#define APP_BLE_NIMBLE_H

#include "esp_err.h"

/**
 * @brief 初始化 BLE 业务层并启动 NimBLE 驱动。
 *
 * 调用成功后设备开始广播，并可通过 Nordic UART Service 进行 BLE 写入。
 * 业务回调当前仅记录接收长度；后续应在该回调中写入无线->UART 缓冲区。
 *
 * @return ESP_OK 或 ESP-IDF 错误码。
 */
esp_err_t App_Ble_Nimble_Init(void);

#endif
