#ifndef DRV_UART_H
#define DRV_UART_H

#define UART_RX_BUFFER_SIZE 2048
#define UART_TX_BUFFER_SIZE 2048
#define UART_QUEUE_SIZE 20

void uart_init(void);

#endif