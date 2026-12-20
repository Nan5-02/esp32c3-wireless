#ifndef DRV_UART_H
#define DRV_UART_H

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define UART_RX_BUFFER_SIZE 2048
#define UART_TX_BUFFER_SIZE 2048
#define UART_QUEUE_SIZE 20

esp_err_t drv_uart_init(void);
QueueHandle_t uart_get_event_queue(void);

#endif