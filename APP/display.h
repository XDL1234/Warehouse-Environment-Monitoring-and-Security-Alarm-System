#ifndef DISPLAY_H
#define DISPLAY_H
#include "gateway.h"
#include "oled_i2c.h"
#include "tft_lcd.h"

typedef struct {
    uint32_t rx, bad, txfail;
    uint8_t rf, reader, oled, lcd;
} DisplayHardware;

const uint8_t *display_glyph(const char *s, unsigned size);
void lcd_update(const DisplayHardware *hw);
void lcd_pump(void);
int lcd_idle(void);
const char *display_action(void);
const char *display_command(void);
const char *display_alert(unsigned flags);
const char *display_cloud(void);
unsigned display_seconds(uint32_t since, unsigned seconds);
void oled_pixels(const Screen *s, uint8_t out[8][128]);
#endif
