#include "app_ble_nimble.h"

#include "drv_ble_nimble.h"
#include "esp_log.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"

static const char *TAG = "APP_BLE";

/**
 * @brief 处理客户端对 Nordic UART Service RX Characteristic 的写入。
 *
 * 数据方向为“BLE 客户端 -> ESP32”。NimBLE 使用 os_mbuf 保存 ATT PDU；
 * 当前实现将 mbuf 展平到栈上固定大小缓冲区，仅打印实际接收长度。
 * 后续接入透传时，应把 data 写入无线->UART 独立环形缓冲区，再由
 * UART TX 任务发送，不能在此 GATT 回调中执行阻塞 UART 写操作。
 *
 * @param conn_handle 当前 BLE 连接句柄，当前仅为单数据包诊断保留。
 * @param attr_handle 被访问的 Characteristic 属性句柄。
 * @param ctxt GATT 访问上下文；ctxt->om 承载客户端写入的数据。
 * @param arg 注册 Characteristic 时传入的用户参数，当前未使用。
 * @return 0 表示 ATT 写入成功；其他值为 BLE ATT 错误码。
 */
static int app_gatt_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;

    /* RX Characteristic 当前只开放 Write/Write Without Response。 */
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    /*
     * 单次 ATT 写入最大为 MTU - 3；512 字节仅为示例缓冲区。
     * 如果接收长度超过缓冲区，ble_hs_mbuf_to_flat() 会返回错误，
     * 生产实现应改为逐段读取 mbuf 或直接写入有界环形缓冲区。
     */
    uint16_t len = 0;
    uint8_t data[512];
    int rc = ble_hs_mbuf_to_flat(ctxt->om, data, sizeof(data), &len);
    if (rc != 0) {
        ESP_LOGE(TAG, "读取BLE接收数据失败: %d", rc);
        return BLE_ATT_ERR_UNLIKELY;
    }

    ESP_LOGI(TAG, "RX characteristic 收到 %u 字节", len);

    /* TODO: 将 data 的 len 字节写入无线->UART 环形缓冲区。 */
    return 0;
}

/**
 * @brief 初始化 BLE 应用层。
 *
 * 应用层拥有“收到 BLE 字节后如何处理”的策略，驱动层只负责 NimBLE、
 * 广播、连接、GATT Service 注册和底层事件。通过回调注入，避免驱动层
 * 依赖 UART、环形缓冲区或其他业务模块。
 *
 * @return ESP_OK 表示应用层和驱动层初始化成功；失败时返回 ESP-IDF 错误码。
 */
esp_err_t App_Ble_Nimble_Init(void)
{
    return Drv_Ble_Nimble_Init(app_gatt_access_cb);
}
