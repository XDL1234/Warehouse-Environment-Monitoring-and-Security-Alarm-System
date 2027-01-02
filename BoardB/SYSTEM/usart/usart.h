#ifndef WAREHOUSE_USART_H
#define WAREHOUSE_USART_H
#include <stdint.h>
#define DEBUG_PORT 1
#define AI_PORT 2
#define ESP_PORT 3
void uart_init(uint32_t baud);
int uart_get(unsigned port);
int uart_send(unsigned port, const char *s, unsigned length);
unsigned uart_errors(unsigned port);
void gw_debug(const char *s);
#endif
