#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "system/memory.h"
#include "core/wifi/wifi.h"
#include "drv/drv_uart.h"

void app_main(void)
{
    ESP_LOGI("app_main", "Hello, world!");
    memory_init();
    wifi_init();
    uart_init();
    while(1)
    {
        ESP_LOGI("app_main", "Looping...");
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
}
