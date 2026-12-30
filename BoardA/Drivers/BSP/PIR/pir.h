#ifndef BOARD_A_PIR_H
#define BOARD_A_PIR_H

#include <stdint.h>

void pir_init(void);
uint8_t pir_read(void);     /* 1 表示 HC-SR501 输出高电平 */

#endif
