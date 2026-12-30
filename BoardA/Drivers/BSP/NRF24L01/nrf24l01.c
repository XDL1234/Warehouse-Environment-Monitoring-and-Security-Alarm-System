/**
 ****************************************************************************************************
 * @file        nrf24l01.c
 * @author      正点原子团队(ALIENTEK)
 * @version     V1.0
 * @date        2020-04-26
 * @brief       NRF24L01 驱动代码
 * @license     Copyright (c) 2020-2032, 广州市星翼电子科技有限公司
 ****************************************************************************************************
 * @attention
 *
 * 实验平台:正点原子 STM32F103开发板
 * 在线视频:www.yuanzige.com
 * 技术论坛:www.openedv.com
 * 公司网址:www.alientek.com
 * 购买地址:openedv.taobao.com
 *
 * 修改说明
 * V1.0 20200426
 * 第一次发布
 *
 ****************************************************************************************************
 */

#include "./BSP/NRF24L01/nrf24l01.h"
#include "./BSP/SPI/spi.h"
#include "./SYSTEM/delay/delay.h"
#include "pin_config.h"
#include <string.h>

#define REG_CONFIG       0x00
#define REG_EN_AA        0x01
#define REG_EN_RXADDR    0x02
#define REG_SETUP_AW     0x03
#define REG_SETUP_RETR   0x04
#define REG_RF_CH        0x05
#define REG_RF_SETUP     0x06
#define REG_STATUS       0x07
#define REG_RX_ADDR_P0   0x0A
#define REG_TX_ADDR      0x10
#define REG_RX_PW_P0     0x11
#define REG_FIFO_STATUS  0x17
#define NRF_WRITE_REG        0x20
#define READ_PAYLOAD     0x61
#define WRITE_PAYLOAD    0xA0
#define FLUSH_TX         0xE1
#define FLUSH_RX         0xE2
#define STATUS_RX_DR     0x40
#define STATUS_TX_DS     0x20
#define STATUS_MAX_RT    0x10
#define STATUS_TX_FLAGS  (STATUS_TX_DS | STATUS_MAX_RT)
#define FIFO_RX_EMPTY    0x01
#define CONFIG_RX        0x0F
#define CONFIG_TX        0x0E
#define TX_TIMEOUT_MS    12U

static uint8_t s_ready;
static uint8_t s_transmitting;
static uint32_t s_tx_started;

static void ce(uint8_t level)
{
    sys_gpio_pin_set(NRF24L01_CE_GPIO_PORT, NRF24L01_CE_GPIO_PIN, level);
}

static void csn(uint8_t level)
{
    sys_gpio_pin_set(NRF24L01_CSN_GPIO_PORT, NRF24L01_CSN_GPIO_PIN, level);
}

static uint8_t transfer(uint8_t command, const uint8_t *out, uint8_t *in, uint8_t length)
{
    uint8_t value;
    uint8_t success;
    uint8_t i;

    csn(0);
    success = spi2_transfer_byte(command, &value);
    for (i = 0; i < length && success; i++)
    {
        success = spi2_transfer_byte(out ? out[i] : 0xFF, &value);
        if (success && in)
        {
            in[i] = value;
        }
    }
    csn(1);

    if (!success)
    {
        ce(0);
        s_ready = 0;
        s_transmitting = 0;
    }
    return success;
}

static uint8_t write_register(uint8_t reg, uint8_t value)
{
    return transfer(NRF_WRITE_REG | reg, &value, 0, 1);
}

uint8_t nrf24l01_init(uint8_t channel, const uint8_t address[NRF24L01_ADDRESS_SIZE])
{
    uint8_t check[NRF24L01_ADDRESS_SIZE];
    uint8_t rf_channel;

    s_ready = 0;
    s_transmitting = 0;

    /* 在 SPI2 开始工作前释放板载 Flash，以及无线模块的片选。 */
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    sys_gpio_pin_set(GPIOB, SYS_GPIO_PIN12, 1);
    sys_gpio_set(GPIOB, SYS_GPIO_PIN12, SYS_GPIO_MODE_OUT,
                 SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_NONE);
    NRF24L01_CE_GPIO_CLK_ENABLE();
    NRF24L01_CSN_GPIO_CLK_ENABLE();
    NRF24L01_IRQ_GPIO_CLK_ENABLE();
    ce(0);
    csn(1);
    sys_gpio_set(NRF24L01_CE_GPIO_PORT, NRF24L01_CE_GPIO_PIN, SYS_GPIO_MODE_OUT,
                 SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_NONE);
    sys_gpio_set(NRF24L01_CSN_GPIO_PORT, NRF24L01_CSN_GPIO_PIN, SYS_GPIO_MODE_OUT,
                 SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_NONE);
    sys_gpio_set(NRF24L01_IRQ_GPIO_PORT, NRF24L01_IRQ_GPIO_PIN, SYS_GPIO_MODE_IN,
                 SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_PU);

    spi2_init();
    SPI2->CR1 &= ~SPI_CR1_SPE;
    SPI2->CR1 &= ~(SPI_CR1_CPOL | SPI_CR1_CPHA);
    spi2_set_speed(SPI_SPEED_8);
    delay_ms(100);      /* 等待无线模块上电复位完成 */

    if (!write_register(REG_CONFIG, 0x0C) ||
        !write_register(REG_SETUP_AW, 3) ||
        !transfer(NRF_WRITE_REG | REG_TX_ADDR, address, 0, NRF24L01_ADDRESS_SIZE) ||
        !transfer(REG_TX_ADDR, 0, check, sizeof(check)) ||
        memcmp(address, check, sizeof(check)) != 0 ||
        !transfer(NRF_WRITE_REG | REG_RX_ADDR_P0, address, 0, NRF24L01_ADDRESS_SIZE) ||
        !write_register(REG_EN_AA, 1) ||
        !write_register(REG_EN_RXADDR, 1) ||
        !write_register(REG_SETUP_RETR, 0x13) ||
        !write_register(REG_RF_CH, channel) ||
        !write_register(REG_RF_SETUP, 0x07) ||
        !write_register(REG_RX_PW_P0, NRF24L01_PAYLOAD_SIZE) ||
        !transfer(REG_RF_CH, 0, &rf_channel, 1) ||
        rf_channel != channel ||
        !transfer(FLUSH_RX, 0, 0, 0) ||
        !transfer(FLUSH_TX, 0, 0, 0) ||
        !write_register(REG_STATUS, STATUS_RX_DR | STATUS_TX_FLAGS) ||
        !write_register(REG_CONFIG, CONFIG_RX))
    {
        return 0;
    }

    delay_ms(2);       /* 从掉电进入待机 */
    ce(1);
    s_ready = 1;
    return 1;
}

uint8_t nrf24l01_ready(void)
{
    return s_ready;
}

uint8_t nrf24l01_send(const uint8_t payload[NRF24L01_PAYLOAD_SIZE], uint32_t now)
{
    if (!s_ready || s_transmitting)
    {
        return 0;
    }

    ce(0);
    if (!write_register(REG_STATUS, STATUS_TX_FLAGS) ||
        !write_register(REG_CONFIG, CONFIG_TX) ||
        !transfer(WRITE_PAYLOAD, payload, 0, NRF24L01_PAYLOAD_SIZE))
    {
        return 0;
    }

    ce(1);
    delay_us(16);
    ce(0);
    s_tx_started = now;
    s_transmitting = 1;
    return 1;
}

int nrf24l01_service(uint32_t now)
{
    uint8_t status;
    uint8_t sent;

    if (!s_transmitting)
    {
        return 0;
    }
    if (!transfer(REG_STATUS, 0, &status, 1))
    {
        return -1;
    }
    if (!(status & STATUS_TX_FLAGS) && now - s_tx_started < TX_TIMEOUT_MS)
    {
        return 0;
    }

    sent = (status & STATUS_TX_DS) != 0;
    if (!write_register(REG_STATUS, STATUS_TX_FLAGS) ||
        (!sent && !transfer(FLUSH_TX, 0, 0, 0)) ||
        !write_register(REG_CONFIG, CONFIG_RX))
    {
        return -1;
    }

    ce(1);
    s_transmitting = 0;
    return sent ? 1 : -1;
}

uint8_t nrf24l01_receive(uint8_t payload[NRF24L01_PAYLOAD_SIZE])
{
    uint8_t fifo;

    /* PG6 与板载以太网共用，接收判定以无线 FIFO 为准。 */
    return s_ready && !s_transmitting &&
           transfer(REG_FIFO_STATUS, 0, &fifo, 1) && !(fifo & FIFO_RX_EMPTY) &&
           transfer(READ_PAYLOAD, 0, payload, NRF24L01_PAYLOAD_SIZE) &&
           write_register(REG_STATUS, STATUS_RX_DR);
}
