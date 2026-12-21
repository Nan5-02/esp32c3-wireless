// main/core/ble/ble_nimble.c
#include "ble_nimble.h"

#include "esp_log.h"
#include "nvs_flash.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_uuid.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "BLE_NIMBLE";

static uint16_t rx_attr_handle;
static uint16_t tx_attr_handle;
static uint16_t conn_handle = BLE_HS_CONN_HANDLE_NONE;

static esp_err_t init_nvs(void)
{
    esp_err_t err = nvs_flash_init();

    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err = nvs_flash_erase();
        if (err != ESP_OK) {
            return err;
        }

        err = nvs_flash_init();
    }

    return err;
}

static void ble_sync_callback(void)
{
    ESP_LOGI(TAG, "NimBLE host 已同步");
}

static void ble_reset_callback(int reason)
{
    ESP_LOGW(TAG, "NimBLE host 重置: %d", reason);
}

static void ble_host_task(void *param)
{
    ESP_LOGI(TAG, "NimBLE host 任务已启动");

    nimble_port_run();

    nimble_port_freertos_deinit();
}

static int gatt_access_cb(uint16_t conn_handle,uint16_t attr_handle,struct ble_gatt_access_ctxt *ctxt,void *arg)
{
    (void)conn_handle;
    (void)arg;

    if (attr_handle == rx_attr_handle && ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint16_t len;
        uint8_t data[512];

        int rc = ble_hs_mbuf_to_flat(ctxt->om, data, sizeof(data), &len);

        if (rc == 0) {
            ESP_LOGI(TAG, "RX characteristic 收到 %u 字节", len);
        }

        return 0;
    }

    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def gatt_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0xFFF0),
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(0xFFF1),
                .access_cb = gatt_access_cb,
                .flags = BLE_GATT_CHR_F_WRITE |
                         BLE_GATT_CHR_F_WRITE_NO_RSP,
                .val_handle = &rx_attr_handle,
            },
            {
                .uuid = BLE_UUID16_DECLARE(0xFFF2),
                .access_cb = gatt_access_cb,
                .flags = BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &tx_attr_handle,
            },
            {0},
        },
    },
    {0},
};

esp_err_t ble_nimble_init(void)
{
    esp_err_t err = init_nvs();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS初始化失败: %s", esp_err_to_name(err));
        return err;
    }

    err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NimBLE初始化失败: %s", esp_err_to_name(err));
        return err;
    }

    ble_hs_cfg.sync_cb = ble_sync_callback;
    ble_hs_cfg.reset_cb = ble_reset_callback;

    nimble_port_freertos_init(ble_host_task);

    int rc = ble_svc_gap_device_name_set("ESP32-WIRELESS");
    if (rc != 0)
    {
        return ESP_FAIL;
    }

    rc = ble_gatts_count_cfg(gatt_services);
    if (rc != 0)
    {
        return ESP_FAIL;
    }

    rc = ble_gatts_add_svcs(gatt_services);
    if (rc != 0)
    {
        return ESP_FAIL;
    }

    ble_svc_gatt_init();
    ble_svc_gap_init();

    ESP_LOGI(TAG, "NimBLE底层初始化成功");
    return ESP_OK;
}