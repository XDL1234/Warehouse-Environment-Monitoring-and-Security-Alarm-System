#ifndef OLED_I2C_H
#define OLED_I2C_H
#include <stdint.h>
typedef struct {
    char line[8][22];
    uint8_t inverse, large;
} Screen;
int oled_init(void);
void oled_draw(const Screen *s);
void oled_pump(void);
int oled_ready(void);
void ui_render(Screen *s);
#endif
