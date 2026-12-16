#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include  "esp_netif.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "string.h"

#include "wifi.h"
#include "wifi_webserver.h"

const char *TAG = "App_Wifi";

static void wifi_event_handler(void *arg,esp_event_base_t event_base,int32_t event_id,void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START)
    {
        esp_wifi_connect();
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        ESP_LOGW(TAG, "Wi-Fi disconnected, retrying...");
        esp_wifi_connect();
    }
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP)
    {
        ip_event_got_ip_t *event = event_data;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));

        esp_err_t err = Wifi_Webserver_Start();
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "网页服务器启动失败");
        }
    }
}

esp_err_t wifi_init(void)
{
    ESP_LOGI(TAG, "初始化网络接口");
    esp_err_t ret = nvs_flash_init();

    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

        if (ret != ESP_OK) {
        return ret;
    }

    ESP_LOGI(TAG, "初始化默认网络接口");
    ESP_LOGI(TAG, "创建默认循环事件");
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ESP_LOGI(TAG, "创建默认Wi-Fi站点接口");
    esp_netif_create_default_wifi_sta();

    ESP_LOGI(TAG, "初始化Wi-Fi配置");
    wifi_init_config_t wifi_init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_config));

    ESP_LOGI(TAG, "注册Wi-Fi事件处理程序");
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        wifi_event_handler,
        NULL,
        NULL));

    ESP_LOGI(TAG, "注册IP事件处理程序");
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT,
        IP_EVENT_STA_GOT_IP,
        wifi_event_handler,
        NULL,
        NULL));

    ESP_LOGI(TAG, "设置Wi-Fi模式为STA");
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));

    ESP_LOGI(TAG, "配置Wi-Fi连接信息");
    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid,
            WIFI_SSID,
            sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password,
            WIFI_PASSWORD,
            sizeof(wifi_config.sta.password) - 1);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_LOGI(TAG, "WIFI名称: %s，密码: %s，认证模式: %s", WIFI_SSID, WIFI_PASSWORD, "WPA2_PSK");
    ESP_LOGI(TAG, "配置并启动Wi-Fi");
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Connecting to SSID: %s", WIFI_SSID);
    return ESP_OK;
}