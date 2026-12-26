// main/core/ble/ble_nimble.c
#include "drv_ble_nimble.h"
#include <string.h>
#include "esp_log.h"
#include "nvs_flash.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "BLE_NIMBLE";

/*
 * Nordic UART Service (NUS) UUID。
 * Service：BLE 自定义串口服务。
 * RX：客户端写入 ESP32，最终对应无线->UART 方向。
 * TX：ESP32 通过 Notify 发送数据，最终对应 UART->无线方向。
 * BLE_UUID128_INIT 的字节顺序遵循 NimBLE 的 UUID 存储顺序。
 */
static const ble_uuid128_t bleuart_service_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e);

static const ble_uuid128_t bleuart_rx_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x40, 0x6e);

static const ble_uuid128_t bleuart_tx_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x40, 0x6e);

/* 同步回调中根据控制器身份地址确定广播使用的地址类型。 */
static uint8_t own_addr_type;

/* NimBLE 注册时写入的 ATT value handle，发送通知时使用 tx_attr_handle。 */
static uint16_t rx_attr_handle;
static uint16_t tx_attr_handle;

/* 当前单连接句柄；断线或连接失败时恢复为 NONE。 */
static uint16_t conn_handle = BLE_HS_CONN_HANDLE_NONE;

/* 只有客户端启用 TX Characteristic 的 CCCD Notify 后才允许发送通知。 */
static bool notify_enabled;

static int drv_gap_event_cb(struct ble_gap_event *event, void *arg);
static void drv_gatts_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg);
static void drv_start_advertising(void);

/**
 * @brief NUS 的 Characteristic 数据库。
 *
 * RX 同时允许 Write 和 Write Without Response：前者提供 ATT 响应，后者
 * 更适合提高吞吐。TX 提供 Notify；NimBLE 会为 Notify 自动创建 CCCD。
 * NimBLE v6 要求每个 Characteristic 都有有效 access_cb，即使其仅用于 Notify。
 * 因此两个 access_cb 在 Drv_Ble_Nimble_Init 中由应用层统一注入。
 */
static struct ble_gatt_chr_def gatt_characteristics[] = {
    {
        .uuid = &bleuart_rx_uuid.u,
        .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
        .val_handle = &rx_attr_handle,
    },
    {
        .uuid = &bleuart_tx_uuid.u,
        .flags = BLE_GATT_CHR_F_NOTIFY,
        .val_handle = &tx_attr_handle,
    },
    {0},
};

/** NUS 是 Primary Service；数组末尾的 {0} 是 NimBLE 的结束标志。 */
static struct ble_gatt_svc_def gatt_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &bleuart_service_uuid.u,
        .characteristics = gatt_characteristics,
    },
    {0},
};

/**
 * @brief 配置并启动可连接、可扫描的传统 BLE 广播。
 *
 * 广播内容只携带设备名和 GAP flags，服务详情在连接后的 GATT Discovery
 * 中获取。BLE_HS_ADV_F_DISC_GEN 允许常规发现；BLE_HS_ADV_F_BREDR_UNSUP
 * 声明设备不支持经典蓝牙。广播间隔单位为 0.625 ms，因此 0x20 约 20 ms、
 * 0x40 约 40 ms。BLE_HS_FOREVER 表示不设置自动停止时间。
 */
static void drv_start_advertising(void)
{
    struct ble_hs_adv_fields fields = {0};
    struct ble_gap_adv_params adv_params = {0};
    const char *device_name = ble_svc_gap_device_name();
    int rc;

    /* 常规可发现、BLE 单模设备。 */
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t *)device_name;
    fields.name_len = strlen(device_name);
    fields.name_is_complete = 1;

    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "设置广播数据失败: %d", rc);
        return;
    }

    /* 无限期的无定向可连接广播，允许任意 Central 发起连接。 */
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    adv_params.itvl_min = 0x0020;
    adv_params.itvl_max = 0x0040;

    rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER,
                           &adv_params, drv_gap_event_cb, NULL);
    if (rc == 0) {
        ESP_LOGI(TAG, "开始广播：%s", device_name);
    } else {
        ESP_LOGE(TAG, "开始广播失败: %d", rc);
    }
}

/**
 * @brief 初始化 NimBLE 所依赖的 NVS。
 *
 * BLE PHY 校准、配对/绑定信息等底层数据可能使用 NVS。若分区没有空闲页或
 * 数据版本不匹配，则擦除并重新初始化；该策略会清除 NVS 中的所有数据。
 */
static esp_err_t drv_init_nvs(void)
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

/**
 * @brief 处理连接、断开、订阅和 MTU 等 GAP 生命周期事件。
 *
 * GAP 负责 BLE 链路状态；连接成功后保存 conn_handle，断开后清空连接和
 * Notify 状态并重新广播。客户端写 TX CCCD 时，通过 SUBSCRIBE 事件更新
 * notify_enabled。实际 Notify 时必须同时检查连接句柄和该状态。
 */
static int drv_gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            conn_handle = event->connect.conn_handle;
            notify_enabled = false;
            ESP_LOGI(TAG, "BLE已连接，conn_handle=%u", conn_handle);
        } else {
            conn_handle = BLE_HS_CONN_HANDLE_NONE;
            notify_enabled = false;
            drv_start_advertising();
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "BLE已断开，reason=%d", event->disconnect.reason);
        conn_handle = BLE_HS_CONN_HANDLE_NONE;
        notify_enabled = false;
        drv_start_advertising();
        break;

    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == tx_attr_handle) {
            notify_enabled = event->subscribe.cur_notify != 0;
            ESP_LOGI(TAG, "TX Notify状态：%s",
                     notify_enabled ? "已启用" : "已关闭");
        }
        break;

    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "MTU更新：conn_handle=%u mtu=%u",
                 event->mtu.conn_handle, event->mtu.value);
        break;

    default:
        break;
    }

    return 0;
}

/**
 * @brief 记录 NimBLE 分配给 Service、Characteristic 和 Descriptor 的句柄。
 *
 * 该回调用于验证 GATT 数据库确实完成注册。tx_attr_handle、
 * rx_attr_handle 则由 val_handle 指针在注册过程自动写入。
 */
static void drv_gatts_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg)
{
    char uuid_str[BLE_UUID_STR_LEN];

    (void)arg;

    switch (ctxt->op) {
    case BLE_GATT_REGISTER_OP_SVC:
        ESP_LOGI(TAG, "registered service %s handle=%u",
                 ble_uuid_to_str(ctxt->svc.svc_def->uuid, uuid_str),
                 ctxt->svc.handle);
        break;

    case BLE_GATT_REGISTER_OP_CHR:
        ESP_LOGI(TAG,
                 "registered characteristic %s def_handle=%u val_handle=%u",
                 ble_uuid_to_str(ctxt->chr.chr_def->uuid, uuid_str),
                 ctxt->chr.def_handle,
                 ctxt->chr.val_handle);
        break;

    case BLE_GATT_REGISTER_OP_DSC:
        ESP_LOGI(TAG, "registered descriptor %s handle=%u",
                 ble_uuid_to_str(ctxt->dsc.dsc_def->uuid, uuid_str),
                 ctxt->dsc.handle);
        break;

    default:
        ESP_LOGW(TAG, "unknown GATT registration operation: %d", ctxt->op);
        break;
    }
}

/**
 * @brief Host 与 Controller 同步后的应用初始化入口。
 *
 * 只有收到 sync 回调后才能安全启动 GAP 广播。ensure_addr(0) 优先确保
 * 公有/静态地址可用，infer_auto 再推导 ble_gap_adv_start 使用的地址类型。
 */
static void drv_ble_sync_callback(void)
{
    int rc;

    ESP_LOGI(TAG, "NimBLE host 已同步");

    rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "确保BLE地址失败: %d", rc);
        return;
    }

    rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "推导BLE地址类型失败: %d", rc);
        return;
    }

    drv_start_advertising();
}

/**
 * @brief 记录 Host 重置事件。
 *
 * 当前仅记录原因；生产实现可在此清理连接状态并等待下一次同步回调。
 */
static void drv_ble_reset_callback(int reason)
{
    ESP_LOGW(TAG, "NimBLE host 重置: %d", reason);
}

/**
 * @brief NimBLE Host FreeRTOS 任务。
 *
 * nimble_port_run() 为持续运行的事件循环，正常情况下不会返回。GATT、
 * GAP 回调都会在该 Host 环境中执行，因此业务回调不得长时间阻塞。
 */
static void drv_ble_host_task(void *param)
{
    (void)param;

    ESP_LOGI(TAG, "NimBLE host 任务已启动");
    nimble_port_run();
}

/**
 * @brief 初始化 NimBLE Port、GATT 数据库并启动 Host 任务。
 *
 * 初始化顺序为：
 * 1. 初始化 NVS；
 * 2. 初始化 NimBLE Controller/Host Port；
 * 3. 安装 Host 同步、重置和 GATT 注册回调；
 * 4. 初始化标准 GAP/GATT Service；
 * 5. 设置设备名并注入应用层 Characteristic 访问回调；
 * 6. 计算并注册 GATT 资源；
 * 7. 启动 Host FreeRTOS 任务；同步完成后自动开始广播。
 *
 * @param access_cb 应用层 GATT 业务回调，不能为空。
 * @return ESP_OK 表示初始化成功；失败返回对应 ESP-IDF 错误。
 */
esp_err_t Drv_Ble_Nimble_Init(drv_ble_gatt_access_cb_t access_cb)
{
    if (access_cb == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = drv_init_nvs();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS初始化失败: %s", esp_err_to_name(err));
        return err;
    }

    err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NimBLE初始化失败: %s", esp_err_to_name(err));
        return err;
    }

    ble_hs_cfg.sync_cb = drv_ble_sync_callback;
    ble_hs_cfg.reset_cb = drv_ble_reset_callback;
    ble_hs_cfg.gatts_register_cb = drv_gatts_register_cb;

    ble_svc_gatt_init();
    ble_svc_gap_init();

    int rc = ble_svc_gap_device_name_set("ESP32-WIRELESS");
    if (rc != 0) {
        ESP_LOGE(TAG, "设置设备名失败: %d", rc);
        return ESP_FAIL;
    }

    /* 在注册前绑定回调；NimBLE v6 会拒绝 access_cb 为空的 Characteristic。 */
    gatt_characteristics[0].access_cb = access_cb;
    gatt_characteristics[1].access_cb = access_cb;

    /* 统计静态 GATT 数据库需要的 Service、Attribute、CCCD 等资源。 */
    rc = ble_gatts_count_cfg(gatt_services);
    if (rc != 0) {
        ESP_LOGE(TAG, "计算GATT配置失败: %d", rc);
        return ESP_FAIL;
    }

    /* 将静态 Service 添加到 Host GATT 数据库。 */
    rc = ble_gatts_add_svcs(gatt_services);
    if (rc != 0) {
        ESP_LOGE(TAG, "注册GATT Service失败: %d", rc);
        return ESP_FAIL;
    }

    /* 启动 Host 任务；同步完成后由 drv_ble_sync_callback 启动广播。 */
    nimble_port_freertos_init(drv_ble_host_task);

    ESP_LOGI(TAG, "NimBLE底层初始化成功");
    return ESP_OK;
}