#ifndef BOARD_A_RGB_H
#define BOARD_A_RGB_H

#include <stdint.h>

void rgb_init(void);
void rgb_set(uint8_t red, uint8_t green, uint8_t blue);   /* 各通道非零时点亮 */

#endif
