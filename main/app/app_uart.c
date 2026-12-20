#include "esp_log.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "cfg_pin.h"
#include "app_ringbuffer.h"
#include "drv/drv_uart.h"

static const char *TAG = "APP_UART";

app_ringbuffer_t *uart_rx_buffer;

static void uart_event_task(void *pvParameters)
{
    QueueHandle_t queue = uart_get_event_queue();
    uart_event_t event;

    while (1) {
        if (xQueueReceive(queue, (void *)&event, (TickType_t)portMAX_DELAY)) {
            switch (event.type)
            {
            case UART_DATA:
            {
                uint8_t buffer[256];
                size_t length = 0;

                uart_get_buffered_data_len(UART_PORT, &length);

                if (length > sizeof(buffer))
                {
                    length = sizeof(buffer);
                }

                length = uart_read_bytes(UART_PORT,buffer,length,pdMS_TO_TICKS(20));
                if (length > 0)
                {
                    size_t written = app_ringbuffer_write(uart_rx_buffer, buffer, (size_t)length);
                    if (written != (size_t)length)
                    {
                        ESP_LOGW(TAG, "环形缓冲区满，丢弃 %d 字节", length - (int)written);
                    }
                }
                break;
            }
            case UART_FIFO_OVF:
            case UART_BUFFER_FULL:
                ESP_LOGW(TAG, "UART 接收缓冲区溢出");
                uart_flush_input(UART_PORT);
                xQueueReset(queue);
                break;

            default:
                break;
            }
        }
    }
}

esp_err_t app_uart_init(void)
{
    esp_err_t ret = drv_uart_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "UART初始化失败");
        return ret;
    }
    esp_err_t ret_task = xTaskCreate(uart_event_task, "uart_event_task", 2048, NULL, 12, NULL);
    if (ret_task != pdPASS) {
        ESP_LOGE(TAG, "创建UART事件处理任务失败");
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "创建UART事件处理任务");
    return ESP_OK;
}