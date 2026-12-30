/**
 ****************************************************************************************************
 * @file        spi.c
 * @author      正点原子团队(ALIENTEK)
 * @version     V1.0
 * @date        2020-04-24
 * @brief       SPI 驱动代码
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
 * V1.0 20200424
 * 第一次发布
 *
 ****************************************************************************************************
 */

#include "./BSP/SPI/spi.h"


/**
 * @brief       SPI初始化代码
 *   @note      主机模式,8位数据,禁止硬件片选
 * @param       无
 * @retval      无
 */
void spi2_init(void)
{
    uint32_t tempreg = 0;
    
    SPI2_SPI_CLK_ENABLE();          /* SPI2时钟使能 */
    SPI2_SCK_GPIO_CLK_ENABLE();     /* SPI2_SCK脚时钟使能 */
    SPI2_MISO_GPIO_CLK_ENABLE();    /* SPI2_MISO脚时钟使能 */
    SPI2_MOSI_GPIO_CLK_ENABLE();    /* SPI2_MOSI脚时钟使能 */

    sys_gpio_set(SPI2_SCK_GPIO_PORT, SPI2_SCK_GPIO_PIN,
                 SYS_GPIO_MODE_AF, SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_HIGH, SYS_GPIO_PUPD_PU);   /* SCK引脚模式设置(复用输出) */

    sys_gpio_set(SPI2_MISO_GPIO_PORT, SPI2_MISO_GPIO_PIN,
                 SYS_GPIO_MODE_IN, SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_HIGH, SYS_GPIO_PUPD_PU);   /* MISO输入 */

    sys_gpio_set(SPI2_MOSI_GPIO_PORT, SPI2_MOSI_GPIO_PIN,
                 SYS_GPIO_MODE_AF, SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_HIGH, SYS_GPIO_PUPD_PU);   /* MOSI引脚模式设置(复用输出) */

    tempreg |= 0 << 11;             /* DFF = 0      , 使用8位数据格式 */
    tempreg |= 0 << 10;             /* RXONLY = 0   , 全双工模式 */
    tempreg |= 1 << 9;              /* SSM = 1      , 软件片选(NSS)控制 */
    tempreg |= 1 << 8;              /* SSI = 1      , 禁止软件从设备, 即做主机 */
    tempreg |= 0 << 7;              /* LSBFRST = 0  , MSB先传输 */
    tempreg |= 7 << 3;              /* BR[2:0] = 7  , 默认使用256分频, 速度最低 */
    tempreg |= 1 << 2;              /* MSTR = 1     , 主机模式 */
    tempreg |= 1 << 1;              /* CPOL = 0     , 空闲状态下, SCK保持高电平 */
    tempreg |= 1 << 0;              /* CPHA = 1     , 数据采集从第二个时钟边沿开始 */

    SPI2_SPI->CR1 = tempreg;        /* 设置CR1寄存器 */
    SPI2_SPI->CR1 |= 1 << 6;        /* SPE = 1      , 使能SPI */

}

/**
 * @brief       SPI2速度设置函数
 *   @note      SPI2时钟选择来自APB1, 即PCLK1, 为36Mhz
 *              SPI速度 = PCLK1 / 2^(speed + 1)
 * @param       speed   : SPI2时钟分频系数
 * @retval      无
 */
void spi2_set_speed(uint8_t speed)
{
    speed &= 0X07;                  /* 限制范围 */
    SPI2_SPI->CR1 &= ~(1 << 6);     /* SPE = 0          , SPI设备失能 */
    SPI2_SPI->CR1 &= ~(7 << 3);     /* BR[2:0] = 0      , 先清零 */
    SPI2_SPI->CR1 |= speed << 3;    /* BR[2:0] = speed  , 设置分频系数 */
    SPI2_SPI->CR1 |= 1 << 6;        /* SPE = 1          , SPI使能 */
}

/* 返回 0 表示 SPI 外设未能完成发送或接收。 */
uint8_t spi2_transfer_byte(uint8_t data, uint8_t *received)
{
    uint16_t remaining = 2000;

    while (!(SPI2_SPI->SR & SPI_SR_TXE))
    {
        if (--remaining == 0)
        {
            return 0;
        }
    }

    SPI2_SPI->DR = data;
    remaining = 2000;
    while (!(SPI2_SPI->SR & SPI_SR_RXNE))
    {
        if (--remaining == 0)
        {
            return 0;
        }
    }

    *received = (uint8_t)SPI2_SPI->DR;
    return 1;
}

uint8_t spi2_read_write_byte(uint8_t txdata)
{
    uint8_t received = 0xFF;
    spi2_transfer_byte(txdata, &received);
    return received;
}
