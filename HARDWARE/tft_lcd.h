#ifndef TFT_LCD_H
#define TFT_LCD_H
#include <stdint.h>
#define LCD_WIDTH 480u
#define LCD_HEIGHT 800u
int tft_init(void);
uint16_t tft_id(void);
void tft_lines(unsigned y, const uint16_t *pixels, unsigned count);
#endif
