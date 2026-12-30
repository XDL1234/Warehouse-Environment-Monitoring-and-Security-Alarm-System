/**
 ****************************************************************************************************
 * @file        dht11.c
 * @author      正点原子团队(ALIENTEK)
 * @version     V1.0
 * @date        2020-04-26
 * @brief       DHT11数字温湿度传感器 驱动代码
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

#include "./BSP/DHT11/dht11.h"
#include "./SYSTEM/delay/delay.h"


/**
 * @brief       复位DHT11
 * @param       data: 要写入的数据
 * @retval      无
 */
static void dht11_reset(void)
{
    DHT11_DQ_OUT(0);    /* 拉低DQ */
    delay_ms(20);       /* 拉低至少18ms */
    DHT11_DQ_OUT(1);    /* DQ=1 */
    delay_us(30);       /* 主机拉高10~35us */
}

/* 按 1us 轮询 DQ，等待失败时由读数接口返回错误。 */
static uint8_t dht11_wait_level(uint8_t level)
{
    uint8_t remaining = 100;

    while (remaining > 0 && DHT11_DQ_IN != level)
    {
        delay_us(1);
        remaining--;
    }

    return DHT11_DQ_IN != level;
}

uint8_t dht11_check(void)
{
    return dht11_wait_level(0) || dht11_wait_level(1);
}

static uint8_t dht11_read_byte(uint8_t *value)
{
    uint8_t bit;
    uint8_t data = 0;

    for (bit = 0; bit < 8; bit++)
    {
        if (dht11_wait_level(0) || dht11_wait_level(1))
        {
            return 1;
        }

        delay_us(40);
        data = (uint8_t)((data << 1) | DHT11_DQ_IN);
    }

    *value = data;
    return 0;
}

/* 完整帧校验通过后才更新输出。 */
uint8_t dht11_read_data(uint8_t *temp, uint8_t *humi)
{
    uint8_t buf[5];
    uint8_t i;

    if (temp == 0 || humi == 0)
    {
        return 1;
    }

    dht11_reset();
    if (dht11_check())
    {
        return 1;
    }

    for (i = 0; i < sizeof(buf); i++)
    {
        if (dht11_read_byte(&buf[i]))
        {
            return 1;
        }
    }

    if ((uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]) != buf[4])
    {
        return 1;
    }

    *humi = buf[0];
    *temp = buf[2];
    return 0;
}

/**
 * @brief       初始化DHT11的IO口 DQ 同时检测DHT11的存在
 * @param       无
 * @retval      0, 正常
 *              1, 不存在/不正常
 */
uint8_t dht11_init(void)
{
    DHT11_DQ_GPIO_CLK_ENABLE();     /* 开启DQ引脚时钟 */
    DHT11_DQ_OUT(1);

    /* DHT11_DQ引脚模式设置,开漏输出,上拉, 这样就不用再设置IO方向了, 开漏输出的时候(=1), 也可以读取外部信号的高低电平 */
    sys_gpio_set(DHT11_DQ_GPIO_PORT, DHT11_DQ_GPIO_PIN,
                 SYS_GPIO_MODE_OUT, SYS_GPIO_OTYPE_OD, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_PU);

    dht11_reset();
    return dht11_check();
}
























