/**
 ****************************************************************************************************
 * @file        rtc.c
 * @author      正点原子团队(ALIENTEK)
 * @version     V1.0
 * @date        2020-04-22
 * @brief       RTC 驱动代码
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
 * V1.0 20200422
 * 第一次发布
 *
 ****************************************************************************************************
 */

#include "./BSP/RTC/rtc.h"
#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/delay/delay.h"

#define RTC_LSE_CONFIGURED  0xA15EU
#define RTC_TIME_VALID      0xA17EU
#define RTC_SECONDS_PER_DAY 86400UL

static uint8_t s_ready;

static uint8_t days_in_month(uint16_t year, uint8_t month)
{
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    return days[month - 1] + (month == 2 && year % 4 == 0);
}

static uint8_t rtc_wait(uint32_t flag)
{
    uint16_t retry = 1000;

    while (!(RTC->CRL & flag) && retry != 0)
    {
        delay_us(1);
        retry--;
    }
    return (RTC->CRL & flag) != 0;
}

uint8_t rtc_init(void)
{
    uint16_t retry = 200;
    uint32_t source;

    s_ready = 0;
    RCC->APB1ENR |= RCC_APB1ENR_PWREN | RCC_APB1ENR_BKPEN;
    PWR->CR |= PWR_CR_DBP;

    source = RCC->BDCR & RCC_BDCR_RTCSEL;
    if (source != 0 && source != RCC_BDCR_RTCSEL_LSE)
    {
        return 0;   /* 已选择其他源时，保留现有后备域内容 */
    }

    RCC->BDCR |= RCC_BDCR_LSEON;
    while (!(RCC->BDCR & RCC_BDCR_LSERDY) && retry != 0)
    {
        delay_ms(10);
        retry--;
    }
    if (!(RCC->BDCR & RCC_BDCR_LSERDY))
    {
        return 0;
    }

    if (!(RCC->BDCR & RCC_BDCR_RTCEN))
    {
        BKP->DR2 = 0;
        BKP->DR3 = 0;
    }
    RCC->BDCR |= RCC_BDCR_RTCSEL_LSE | RCC_BDCR_RTCEN;
    RTC->CRL &= ~RTC_CRL_RSF;
    if (!rtc_wait(RTC_CRL_RSF) || !rtc_wait(RTC_CRL_RTOFF))
    {
        return 0;
    }
    RTC->CRH = 0;   /* 由主循环读取计数器 */

    if (BKP->DR2 != RTC_LSE_CONFIGURED)
    {
        BKP->DR3 = 0;
        RTC->CRL |= RTC_CRL_CNF;
        RTC->PRLH = 0;
        RTC->PRLL = 32767;
        RTC->CNTL = 0;
        RTC->CNTH = 0;
        RTC->CRL &= ~RTC_CRL_CNF;
        if (!rtc_wait(RTC_CRL_RTOFF))
        {
            return 0;
        }
        BKP->DR2 = RTC_LSE_CONFIGURED;
    }

    s_ready = 1;
    return 1;
}

uint8_t rtc_read_time(rtc_time_t *time)
{
    rtc_time_t value;
    uint32_t seconds, days, low, high;
    uint8_t span;

    if (!s_ready || !(RCC->BDCR & RCC_BDCR_LSERDY) || BKP->DR3 != RTC_TIME_VALID)
    {
        return 0;
    }
    high = RTC->CNTH;
    low = RTC->CNTL;
    if (high != RTC->CNTH)
    {
        high = RTC->CNTH;
        low = RTC->CNTL;
    }
    seconds = (high << 16) | low;
    days = seconds / RTC_SECONDS_PER_DAY;
    if (days >= 36525UL)
    {
        return 0;
    }

    value.year = 2000;
    while (days >= 365U + (value.year % 4 == 0))
    {
        days -= 365U + (value.year % 4 == 0);
        value.year++;
    }

    value.month = 1;
    span = days_in_month(value.year, value.month);
    while (days >= span)
    {
        days -= span;
        value.month++;
        span = days_in_month(value.year, value.month);
    }
    value.day = (uint8_t)(days + 1);
    seconds %= RTC_SECONDS_PER_DAY;
    value.hour = (uint8_t)(seconds / 3600);
    value.minute = (uint8_t)((seconds / 60) % 60);
    value.second = (uint8_t)(seconds % 60);
    *time = value;
    return 1;
}

uint8_t rtc_set_time(const rtc_time_t *time)
{
    uint32_t seconds, days = 0;
    uint16_t year;
    uint8_t month;

    if (!s_ready || !(RCC->BDCR & RCC_BDCR_LSERDY) ||
        time->year < 2000 || time->year > 2099 ||
        time->month < 1 || time->month > 12 ||
        time->day < 1 || time->day > days_in_month(time->year, time->month) ||
        time->hour > 23 || time->minute > 59 || time->second > 59 ||
        !rtc_wait(RTC_CRL_RTOFF))
    {
        return 0;
    }

    for (year = 2000; year < time->year; year++)
    {
        days += 365U + (year % 4 == 0);
    }
    for (month = 1; month < time->month; month++)
    {
        days += days_in_month(time->year, month);
    }
    days += time->day - 1U;
    seconds = days * RTC_SECONDS_PER_DAY + time->hour * 3600UL +
              time->minute * 60UL + time->second;

    BKP->DR3 = 0;
    RTC->CRL |= RTC_CRL_CNF;
    RTC->CNTH = seconds >> 16;
    RTC->CNTL = seconds & 0xFFFFU;
    RTC->CRL &= ~RTC_CRL_CNF;
    if (!rtc_wait(RTC_CRL_RTOFF))
    {
        return 0;
    }
    BKP->DR3 = RTC_TIME_VALID;
    return 1;
}
