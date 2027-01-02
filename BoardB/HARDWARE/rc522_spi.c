#include "rc522_spi.h"
#include "board.h"
#include <string.h>

/* MFRC522, ISO14443-A cascade level 1, four-byte UID cards only. */
#define NSS PCout(2)
#define SCK PCout(3)
#define MOSI PCout(4)
#define MISO PCin(5)
#define RST PCout(6)
enum { IDLE, WUPA, ANTICOLL, SELECTING, HALTING };
static uint8_t stage, version, saved[5], held, last[4], misses;
static uint32_t poll_at, sent;

static uint8_t shift(uint8_t b)
{
    uint8_t in = 0;
    unsigned i;
    for (i = 0; i < 8; i++) {
        MOSI = (b >> 7) & 1;
        b <<= 1;
        SCK = 1;
        __NOP(); __NOP();
        in = (uint8_t)((in << 1) | MISO);
        SCK = 0;
    }
    return in;
}

static void wr(uint8_t reg, uint8_t value)
{
    NSS = 0; shift((uint8_t)(reg << 1)); shift(value); NSS = 1;
}
static uint8_t rd(uint8_t reg)
{
    uint8_t b;
    NSS = 0; shift((uint8_t)(0x80 | (reg << 1))); b = shift(0); NSS = 1;
    return b;
}

uint8_t reader_init(void)
{
    NSS = 1; SCK = 0; RST = 0;
    pin(GPIOC, GPIO_Pin_2 | GPIO_Pin_3 | GPIO_Pin_4 | GPIO_Pin_6, GPIO_Mode_Out_PP);
    pin(GPIOC, GPIO_Pin_5, GPIO_Mode_IPU);
    delay_ms(2);
    RST = 1;
    delay_ms(40);
    version = rd(0x37);
    if (!version || version == 0xFF) return version;
    wr(0x01, 0);
    wr(0x2A, 0x80);
    wr(0x2B, 0xA9); /* timer 40 kHz */
    wr(0x2C, 1);
    wr(0x2D, 0x90); /* 400 ticks = 10 ms */
    wr(0x12, 0);
    wr(0x13, 0);
    wr(0x15, 0x40);
    wr(0x11, 0x3D);
    wr(0x26, 0x70);
    wr(0x14, (uint8_t)(rd(0x14) | 3));
    stage = IDLE;
    return version;
}

static void start(uint8_t op, uint32_t now, const uint8_t *data, unsigned n, uint8_t bits)
{
    unsigned i;
    wr(0x01, 0);    /* Idle */
    wr(0x04, 0x7F); /* ComIrqReg */
    wr(0x0A, 0x80); /* flush FIFO */
    wr(0x0D, bits);
    for (i = 0; i < n; i++) wr(0x09, data[i]);
    wr(0x01, 0x0C); /* Transceive */
    wr(0x0D, 0x80 | bits);
    sent = now;
    stage = op;
}

/* ISO/IEC 14443-A CRC, low byte sent first. */
static void crc_a(uint8_t *data, unsigned n)
{
    uint16_t crc = 0x6363;
    unsigned i;
    for (i = 0; i < n; i++) {
        uint8_t c = (uint8_t)(crc ^ data[i]);
        c ^= (uint8_t)(c << 4);
        crc = (uint16_t)((crc >> 8) ^ ((uint16_t)c << 8) ^ ((uint16_t)c << 3) ^ (c >> 4));
    }
    data[n] = (uint8_t)crc;
    data[n+1] = (uint8_t)(crc >> 8);
}

static int missing(void)
{
    stage = IDLE;
    if (misses < 3) misses++;
    if (misses >= 3) held = 0;
    return 0;
}

int reader_poll(uint32_t now, uint8_t uid[4])
{
    uint8_t b[9], irq, count, lo, hi;
    unsigned i;
    if (version == 0xFF || !version) return 0;
    if (stage == IDLE) {
        if (now - poll_at < 100) return 0;
        poll_at = now;
        b[0] = 0x52;
        start(WUPA, now, b, 1, 7);
        return 0;
    }
    irq = rd(0x04);
    if (!(irq & 0x33) && now - sent < 18) return 0;
    wr(0x01, 0);
    if (stage == HALTING) { stage = IDLE; return 0; }
    if (!(irq & 0x20) || (rd(0x06) & 0xDF) || (rd(0x0C) & 7)) return missing();
    count = rd(0x0A) & 0x7F;
    if (!count || count > sizeof b) return missing();
    for (i = 0; i < count; i++) b[i] = rd(0x09);
    if (stage == WUPA) {
        if (count != 2) return missing();
        b[0] = 0x93; b[1] = 0x20;
        wr(0x0E, 0);
        start(ANTICOLL, now, b, 2, 0);
    } else if (stage == ANTICOLL) {
        if (count != 5 || b[0] == 0x88 || (b[0]^b[1]^b[2]^b[3]) != b[4]) return missing();
        memcpy(saved, b, 5);
        b[0] = 0x93; b[1] = 0x70;
        memcpy(b+2, saved, 5);
        crc_a(b, 7);
        start(SELECTING, now, b, 9, 0);
    } else {
        if (count != 3 || (b[0] & 4)) return missing();
        lo = b[1]; hi = b[2];
        crc_a(b, 1);
        if (lo != b[1] || hi != b[2]) return missing();
        b[0] = 0x50; b[1] = 0;
        crc_a(b, 2);
        start(HALTING, now, b, 4, 0);
        misses = 0;
        if (held && !memcmp(last, saved, 4)) return 0;
        held = 1;
        memcpy(last, saved, 4);
        memcpy(uid, saved, 4);
        return 1;
    }
    return 0;
}
