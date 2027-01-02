#include "board.h"
#include "board_config.h"
#include "oled_i2c.h"
#include "display.h"
#include <string.h>
#define SCL PCout(0)
#define SDA PCout(1)
#define SDA_IN PCin(1)
static uint8_t screen[8][128], page = 8, column, present, addr;

/* Software I2C, SDA is released before reading every ACK. */
static void pause_bus(void) { delay_us(1); }
static int put_byte(uint8_t v)
{
    unsigned i, ok;
    for (i = 0; i < 8; i++) {
        SDA = v >> 7;
        pause_bus(); SCL = 1; pause_bus(); SCL = 0;
        v <<= 1;
    }
    SDA = 1;
    pause_bus(); SCL = 1; pause_bus();
    ok = !SDA_IN;
    SCL = 0;
    return (int)ok;
}

static int write_bus(uint8_t mode, const uint8_t *p, unsigned length)
{
    int ok;
    SDA = 1; SCL = 1; pause_bus();
    SDA = 0; pause_bus(); SCL = 0;
    ok = put_byte(addr << 1) && put_byte(mode);
    while (length-- && ok) ok = put_byte(*p++);
    SDA = 0; pause_bus(); SCL = 1; pause_bus(); SDA = 1; pause_bus();
    return ok;
}

int oled_init(void)
{
    static const uint8_t init[] = {
        0xAE,0xD5,0x80,0xA8,0x3F,0xD3,0x00,0x40,0x8D,0x14,
        0x20,0x02,0xA1,0xC8,0xDA,0x12,0x81,0x99,0xD9,0xF1,
        0xDB,0x40,0xA4,0xA6,0xAF
    };
    SDA = 1; SCL = 1;
    pin(GPIOC, GPIO_Pin_0 | GPIO_Pin_1, GPIO_Mode_Out_OD);
    addr = OLED_ADDR;
    present = write_bus(0, init, sizeof init);
    if (!present) { addr ^= 1; present = write_bus(0, init, sizeof init); }
    page = 8;
    return present ? addr : 0;
}

int oled_ready(void) { return page == 8; }

void oled_draw(const Screen *s)
{
    if (!present || !oled_ready()) return;
    oled_pixels(s, screen);
    column = page = 0;
}

/* One 16-byte burst per scheduler pass, never a blocking full-screen refresh. */
void oled_pump(void)
{
    uint8_t cmd[3];
    if (page == 8) return;
    cmd[0] = (uint8_t)(0xB0 + page);
    cmd[1] = (uint8_t)((column + OLED_X_OFFSET) & 15);
    cmd[2] = (uint8_t)(0x10 | ((column + OLED_X_OFFSET) >> 4));
    if (!write_bus(0, cmd, sizeof cmd) || !write_bus(0x40, screen[page]+column, 16)) {
        page = 8;
        return;
    }
    column += 16;
    if (column == 128) { column = 0; page++; }
}
