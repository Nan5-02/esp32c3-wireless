#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "system/memory.h"
#include "core/wifi/wifi.h"
#include "core/ble/app_ble_nimble.h"
#include "app/app_uart.h"

void app_main(void)
{
    ESP_LOGI("app_main", "Hello, world!");
    esp_err_t ret_mem = memory_init();
    if (ret_mem != ESP_OK) {
        ESP_LOGE("app_main", "内存初始化失败");
        return;
    }
    esp_err_t ret_wifi = wifi_init();
    if (ret_wifi != ESP_OK) {
        ESP_LOGE("app_main", "WiFi初始化失败");
        return;
    }
    esp_err_t ret_ble = App_Ble_Nimble_Init();
    if (ret_ble != ESP_OK) {
        ESP_LOGE("app_main", "BLE初始化失败");
        return;
    }
    esp_err_t ret_uart = app_uart_init();
    if (ret_uart != ESP_OK) {
        ESP_LOGE("app_main", "UART初始化失败");
        return;
    }
    while(1)
    {
        // ESP_LOGI("app_main", "Looping...");
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
}
