/**
 ****************************************************************************************************
 * @file        adc.c
 * @author      正点原子团队(ALIENTEK)
 * @version     V1.0
 * @date        2020-04-23
 * @brief       ADC 驱动代码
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
 * V1.0 20200423
 * 第一次发布
 *
 ****************************************************************************************************
 */

#include "./BSP/ADC/adc.h"
#include "./SYSTEM/delay/delay.h"


#define ADC_CALIBRATION_TIMEOUT_US  1000U
#define ADC_CONVERSION_TIMEOUT_US    100U

static uint8_t s_adc_ready;

static uint8_t adc_wait_calibration(uint32_t mask)
{
    uint16_t remaining = ADC_CALIBRATION_TIMEOUT_US;

    while ((ADC_ADCX->CR2 & mask) && remaining > 0)
    {
        delay_us(1);
        remaining--;
    }

    return (ADC_ADCX->CR2 & mask) == 0;
}

/**
 * @brief       ADC初始化函数
 *   @note      本函数支持ADC1/ADC2任意通道, 但是不支持ADC3
 *              我们使用12位精度, ADC采样时钟=12M, 转换时间为: 采样周期 + 12.5个ADC周期
 *              设置最大采样周期: 239.5, 则转换时间 = 252 个ADC周期 = 21us
 * @param       无
 * @retval      无
 */
void adc_init(void)
{
    s_adc_ready = 0;
    ADC_ADCX_CHY_GPIO_CLK_ENABLE(); /* IO口时钟使能 */
    ADC_ADCX_CHY_CLK_ENABLE();      /* ADC时钟使能 */

    sys_gpio_set(ADC_ADCX_CHY_GPIO_PORT, ADC_ADCX_CHY_GPIO_PIN,
                 SYS_GPIO_MODE_AIN, SYS_GPIO_OTYPE_PP, SYS_GPIO_SPEED_MID, SYS_GPIO_PUPD_PU);   /* AD采集引脚模式设置,模拟输入 */

    RCC->APB2RSTR |= 3 << 9;        /* ADC1 & ADC2 复位 */
    RCC->APB2RSTR &= ~(3 << 9);     /* 复位结束 */

    /* ADC时钟来自 APB2, 即PCLK2, 频率为72Mhz, ADC最大时钟一般不要超过14M
     * 在72M主频条件下, 我们使用6分频, 得到PCLK2 / 6 = 12Mhz 的ADC时钟
     */
    RCC->CFGR &= ~(3 << 14);        /* ADCPRE[1:0] ADC时钟预分频清零 */
    RCC->CFGR |= 2 << 14;           /* 设置ADC时钟预分频系数为 6, 即 PCLK2 / 6 = 12Mhz */

    ADC_ADCX->CR1 &= ~(0XF << 16);  /* 工作模式清零 */
    ADC_ADCX->CR1 |= 0 << 16;       /* 独立工作模式 */
    ADC_ADCX->CR1 &= ~(1 << 8);     /* 非扫描模式 */

    ADC_ADCX->CR2 &= ~(1 << 1);     /* 单次转换模式 */
    ADC_ADCX->CR2 &= ~(7 << 17);
    ADC_ADCX->CR2 |= 7 << 17;       /* 软件控制转换 */
    ADC_ADCX->CR2 |= 1 << 20;       /* 使用用外部触发(SWSTART)!!! 必须使用一个事件来触发 */
    ADC_ADCX->CR2 &= ~(1 << 11);    /* 右对齐 */
    
    ADC_ADCX->SQR1 &= ~(0XF << 20); /* L[3:0]清零 */
    ADC_ADCX->SQR1 |= 0 << 20;      /* 1个转换在规则序列中 也就是只转换规则序列1 */

    ADC_ADCX->CR2 |= ADC_CR2_ADON;
    delay_us(2);                            /* 等待 ADC 上电稳定 */
    ADC_ADCX->CR2 |= ADC_CR2_RSTCAL;
    if (adc_wait_calibration(ADC_CR2_RSTCAL))
    {
        ADC_ADCX->CR2 |= ADC_CR2_CAL;
        if (adc_wait_calibration(ADC_CR2_CAL))
        {
            s_adc_ready = 1;
            return;
        }
    }
    ADC_ADCX->CR2 &= ~ADC_CR2_ADON;         /* 校准失败，禁止使用本次初始化 */
}

/**
 * @brief       设置ADC通道采样时间
 * @param       adcx : adc结构体指针, ADC1 / ADC2
 * @param       ch   : 通道号, 0~17
 * @param       stime: 采样时间  0~7, 对应关系为:
 *   @arg       000, 1.5个ADC时钟周期        001, 7.5个ADC时钟周期
 *   @arg       010, 13.5个ADC时钟周期       011, 28.5个ADC时钟周期
 *   @arg       100, 41.5个ADC时钟周期       101, 55.5个ADC时钟周期
 *   @arg       110, 71.5个ADC时钟周期       111, 239.5个ADC时钟周期
 * @retval      无
 */
void adc_channel_set(ADC_TypeDef *adcx, uint8_t ch, uint8_t stime)
{
    if (ch > 17 || stime > 7)
    {
        return;
    }

    if (ch < 10)    /* 通道0~9,使用SMPR2配置 */
    {
        adcx->SMPR2 &= ~(7 << (3 * ch));        /* 通道ch 采样时间清空 */
        adcx->SMPR2 |= (uint32_t)stime << (3 * ch);           /* 通道ch 采样周期设置,周期越高精度越高 */
    }
    else    /* 通道10~17,使用SMPR1配置 */
    {
        adcx->SMPR1 &= ~(7 << (3 * (ch - 10))); /* 通道ch 采样时间清空 */
        adcx->SMPR1 |= (uint32_t)stime << (3 * (ch - 10));    /* 通道ch 采样周期设置,周期越高精度越高 */
    }
}

/* 返回 12 位采样值，初始化异常、通道非法或转换超时返回 ADC_RESULT_INVALID。 */
uint32_t adc_get_result(uint8_t ch)
{
    uint16_t remaining = ADC_CONVERSION_TIMEOUT_US;

    if (!s_adc_ready || ch > 17)
    {
        return ADC_RESULT_INVALID;
    }

    adc_channel_set(ADC_ADCX, ch, 7);
    ADC_ADCX->SQR3 = (ADC_ADCX->SQR3 & ~0x1FU) | ch;
    (void)ADC_ADCX->DR;                    /* 清除上一次转换的 EOC */
    ADC_ADCX->CR2 |= ADC_CR2_SWSTART;
    while (!(ADC_ADCX->SR & ADC_SR_EOC) && remaining > 0)
    {
        delay_us(1);
        remaining--;
    }

    if (!(ADC_ADCX->SR & ADC_SR_EOC))
    {
        ADC_ADCX->CR2 &= ~ADC_CR2_ADON;    /* 停止异常转换，下次使用前重新初始化 */
        s_adc_ready = 0;
        return ADC_RESULT_INVALID;
    }

    return ADC_ADCX->DR;
}

uint32_t adc_get_result_average(uint8_t ch, uint8_t times)
{
    uint32_t total = 0;
    uint32_t sample;
    uint8_t t;

    if (times == 0)
    {
        return ADC_RESULT_INVALID;
    }

    for (t = 0; t < times; t++)
    {
        sample = adc_get_result(ch);
        if (sample == ADC_RESULT_INVALID)
        {
            return ADC_RESULT_INVALID;
        }
        total += sample;
        if (t + 1 < times)
        {
            delay_ms(5);
        }
    }

    return total / times;
}









