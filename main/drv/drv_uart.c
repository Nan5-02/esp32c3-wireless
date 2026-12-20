#include "esp_log.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "drv/drv_uart.h"
#include "cfg/cfg_pin.h"

static const char *TAG = "DRV_UART";

static QueueHandle_t uart_queue_handle;

esp_err_t drv_uart_init(void)
{
    const uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE
    };
    esp_err_t ret = uart_param_config(UART_PORT, &uart_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "UART配置失败");
        return ret;
    }
    ESP_LOGI(TAG, "UART配置为，波特率：%d，数据位：%d，停止位：%d，流控：%d", uart_config.baud_rate, uart_config.data_bits, uart_config.stop_bits, uart_config.flow_ctrl);

    esp_err_t ret_install = uart_driver_install(UART_PORT, UART_RX_BUFFER_SIZE, UART_TX_BUFFER_SIZE, UART_QUEUE_SIZE, &uart_queue_handle, 0);
    if (ret_install != ESP_OK) {
        ESP_LOGE(TAG, "UART驱动安装失败");
        return ret_install;
    }
    ESP_LOGI(TAG, "安装UART驱动，RX缓冲区大小：%d，TX缓冲区大小：%d，队列大小：%d", UART_RX_BUFFER_SIZE, UART_TX_BUFFER_SIZE, UART_QUEUE_SIZE);
    
    uart_set_pin(UART_PORT, UART_TX_PIN, UART_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    ESP_LOGI(TAG, "配置UART引脚，TX：%d，RX：%d", UART_TX_PIN, UART_RX_PIN);

    return ESP_OK;
}

QueueHandle_t uart_get_event_queue(void)
{
    return uart_queue_handle;
}