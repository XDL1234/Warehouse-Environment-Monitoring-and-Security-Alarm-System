#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
#include "stm32f10x.h"
#include "sys.h"
#include "delay.h"
extern volatile uint32_t g_sys_ms;
void board_init(void);
void pin(GPIO_TypeDef *port, uint16_t mask, GPIOMode_TypeDef mode);
int key_poll(uint32_t now);
void lamps(int cloud, int rf, int buzz);
void gateway_pump(void);
#endif
