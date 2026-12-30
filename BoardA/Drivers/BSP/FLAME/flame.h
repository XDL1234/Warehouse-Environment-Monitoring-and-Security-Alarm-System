#ifndef BOARD_A_FLAME_H
#define BOARD_A_FLAME_H

#include <stdint.h>

void flame_init(void);
uint8_t flame_read(void);   /* 1 表示 DO 处于触发电平 */

#endif
