#include "board.h"
#include "nrf24l01.h"
#include <string.h>

#define CE PGout(8)
#define CSN PGout(7)
#define IRQ_N PGin(6)
#define CONFIG 0x00
#define STATUS 0x07
#define RX_ADDR_P0 0x0A
#define TX_ADDR 0x10
#define FIFO_STATUS 0x17
#define FLUSH_RX 0xE2
#define FLUSH_TX 0xE1
#define RX_MODE 0x0F  /* PWR_UP, EN_CRC, CRCO, PRIM_RX */
#define TX_MODE 0x0E
static uint8_t present, busy, spi_failed;
static uint32_t started, last_poll;

static uint8_t exchange(uint8_t data)
{
    unsigned limit = 2000;
    while (!(SPI2->SR & SPI_SR_TXE)) if (!--limit) { spi_failed = 1; return 0xFF; }
    SPI2->DR = data;
    limit = 2000;
    while (!(SPI2->SR & SPI_SR_RXNE)) if (!--limit) { spi_failed = 1; return 0xFF; }
    return (uint8_t)SPI2->DR;
}

static void transfer(uint8_t op, const uint8_t *out, uint8_t *in, unsigned count)
{
    uint8_t v;
    CSN = 0;
    exchange(op);
    while (count-- && !spi_failed) {
        v = exchange(out ? *out++ : 0xFF);
        if (in) *in++ = v;
    }
    CSN = 1;
}
static void wr(uint8_t reg, uint8_t v) { transfer(0x20 | reg, &v, NULL, 1); }
static uint8_t rd(uint8_t reg)
{
    uint8_t v = 255;
    transfer(reg, NULL, &v, 1);
    return v;
}
static void command(uint8_t op) { transfer(op, NULL, NULL, 0); }

void radio_flush(void)
{
    if (!present) return;
    CE = 0;
    command(FLUSH_RX);
    command(FLUSH_TX);
    wr(STATUS, 0x70);
    wr(CONFIG, RX_MODE);
    busy = 0;
    CE = 1;
}

int radio_init(void)
{
    static const uint8_t address[] = NRF_ADDRESS;
    uint8_t check[5] = {0};
    SPI_InitTypeDef s;
    spi_failed = present = busy = 0;
    PBout(12) = 1;
    CSN = 1;
    CE = 0;
    pin(GPIOG, GPIO_Pin_7 | GPIO_Pin_8, GPIO_Mode_Out_PP);
    pin(GPIOG, GPIO_Pin_6, GPIO_Mode_IPU);
    pin(GPIOB, GPIO_Pin_13 | GPIO_Pin_15, GPIO_Mode_AF_PP);
    pin(GPIOB, GPIO_Pin_14, GPIO_Mode_IPU);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_SPI2, ENABLE);
    SPI_StructInit(&s);
    s.SPI_Mode = SPI_Mode_Master;
    s.SPI_NSS = SPI_NSS_Soft;
    s.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_8;
    SPI_Init(SPI2, &s); /* 36 MHz / 8, mode 0, MSB first */
    SPI_Cmd(SPI2, ENABLE);
    wr(CONFIG, 0x0C);
    wr(0x03, 3); /* 5 bytes */
    transfer(0x20 | TX_ADDR, address, NULL, 5);
    transfer(TX_ADDR, NULL, check, 5);
    if (spi_failed || memcmp(check, address, 5)) return 0;
    transfer(0x20 | RX_ADDR_P0, address, NULL, 5);
    wr(0x01, 1);       /* Enhanced ShockBurst pipe 0 */
    wr(0x02, 1);
    wr(0x04, 0x13);    /* 500 us, 3 hardware retransmits */
    wr(0x05, NRF_CHANNEL);
    wr(0x06, 0x07);    /* 1 Mbps, 0 dBm, legacy LNA */
    wr(0x11, 32);
    present = rd(0x05) == NRF_CHANNEL && !spi_failed;
    radio_flush();
    delay_ms(2); /* power-down to standby, init only */
    return present;
}
int radio_ready(void) { return present && !spi_failed; }
void radio_pause(void) { CE = 0; busy = 0; }

int radio_read(NrfFrame_t *f)
{
    if (!radio_ready() || busy) return 0;
    /* Also poll FIFO once per ms if IRQ is shared with onboard Ethernet. */
    if (IRQ_N && last_poll == g_sys_ms) return 0;
    last_poll = g_sys_ms;
    if (rd(FIFO_STATUS) & 1) {
        if (!IRQ_N) wr(STATUS, 0x40);
        return 0;
    }
    transfer(0x61, NULL, (uint8_t *)f, sizeof *f);
    wr(STATUS, 0x40);
    return !spi_failed;
}

int radio_write(const NrfFrame_t *f, uint32_t now)
{
    if (!radio_ready() || busy) return 0;
    CE = 0;
    wr(STATUS, 0x30);
    wr(CONFIG, TX_MODE);
    transfer(0xA0, (const uint8_t *)f, NULL, sizeof *f);
    CE = 1;
    delay_us(16);
    CE = 0;
    started = now;
    busy = 1;
    return !spi_failed;
}

/* No waiting for TX_DS or MAX_RT. Resume listening on either outcome. */
int radio_service(uint32_t now)
{
    uint8_t st;
    if (!busy) return 0;
    st = rd(STATUS);
    if (!(st & 0x30) && now - started < 12) return 0;
    wr(STATUS, 0x30);
    if (!(st & 0x20)) command(FLUSH_TX);
    wr(CONFIG, RX_MODE);
    CE = 1;
    busy = 0;
    return (st & 0x20) ? 1 : -1;
}
