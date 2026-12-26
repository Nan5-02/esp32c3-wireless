// main/core/ble/drv_ble_nimble.h
#ifndef DRV_BLE_NIMBLE_H
#define DRV_BLE_NIMBLE_H

#include "esp_err.h"
#include "host/ble_gatt.h"

/**
 * @brief BLE GATT Characteristic 访问回调。
 *
 * 该回调由 NimBLE Host 任务调用，因此实现必须短小且非阻塞，不得在其中
 * 执行网络发送、长时间 UART 写入或等待环形缓冲区锁。回调参数与
 * NimBLE 原生 ble_gatt_chr_fn 签名一致。
 */
typedef int (*drv_ble_gatt_access_cb_t)(uint16_t conn_handle,
                                       uint16_t attr_handle,
                                       struct ble_gatt_access_ctxt *ctxt,
                                       void *arg);

/**
 * @brief 初始化 NimBLE Controller/Host、GATT Service 和广播。
 *
 * @param access_cb 应用层 GATT 业务回调。不能为空，并由调用者保证其静态
 *                  生命周期覆盖整个 BLE 运行周期。
 * @return ESP_OK 表示初始化并注册服务成功；ESP_ERR_INVALID_ARG 表示回调
 *         为空；其他失败返回 ESP-IDF 错误或 ESP_FAIL。
 */
esp_err_t Drv_Ble_Nimble_Init(drv_ble_gatt_access_cb_t access_cb);

#endif