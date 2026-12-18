#include "esp_log.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "drv/drv_uart.h"
#include "cfg/cfg_pin.h"

static const char *TAG = "DRV_UART";

uart_event_t event;
static QueueHandle_t uart_queue_handle;

static void uart_event_task(void *pvParameters)
{
    while (1) {
        if (xQueueReceive(uart_queue_handle, (void *)&event, (TickType_t)portMAX_DELAY)) {
            switch (event.type)
            {
            case UART_DATA:
            {
                uint8_t buffer[256];
                size_t length = 0;

                uart_get_buffered_data_len(UART_NUM_1, &length);

                if (length > sizeof(buffer))
                {
                    length = sizeof(buffer);
                }

                length = uart_read_bytes(UART_NUM_1,buffer,length,pdMS_TO_TICKS(20));
                if (length > 0)
                {
                    ESP_LOGI(TAG, "接收到UART数据，长度：%d", length);
                    ESP_LOG_BUFFER_HEX(TAG, buffer, length);
                }
                break;
            }
            case UART_FIFO_OVF:
            case UART_BUFFER_FULL:
                uart_flush_input(UART_NUM_1);
                break;

            default:
                break;
            }
        }
    }
}

void uart_init(void)
{
    const uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE
    };
    uart_param_config(UART_PORT, &uart_config);
    ESP_LOGI(TAG, "UART配置为，波特率：%d，数据位：%d，停止位：%d，流控：%d", uart_config.baud_rate, uart_config.data_bits, uart_config.stop_bits, uart_config.flow_ctrl);

    uart_driver_install(UART_PORT, UART_RX_BUFFER_SIZE, UART_TX_BUFFER_SIZE, UART_QUEUE_SIZE, &uart_queue_handle, 0);
    ESP_LOGI(TAG, "安装UART驱动，RX缓冲区大小：%d，TX缓冲区大小：%d，队列大小：%d", UART_RX_BUFFER_SIZE, UART_TX_BUFFER_SIZE, UART_QUEUE_SIZE);
    
    uart_set_pin(UART_PORT, UART_TX_PIN, UART_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    ESP_LOGI(TAG, "配置UART引脚，TX：%d，RX：%d", UART_TX_PIN, UART_RX_PIN);

    xTaskCreate(uart_event_task, "uart_event_task", 2048, NULL, 12, NULL);
    ESP_LOGI(TAG, "创建UART事件处理任务");

}