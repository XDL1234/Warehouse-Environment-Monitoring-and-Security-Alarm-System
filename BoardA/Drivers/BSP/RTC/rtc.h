/**
 ****************************************************************************************************
 * @file        rtc.h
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

#ifndef __RTC_H
#define __RTC_H

#include <stdint.h>

typedef struct
{
    uint16_t year;
    uint8_t month, day, hour, minute, second;
} rtc_time_t;

/* 仅使用板载 32.768 kHz LSE 和后备电池。成功返回 1。 */
uint8_t rtc_init(void);
/* 未校时或读取失败返回 0，保留调用方的输出。 */
uint8_t rtc_read_time(rtc_time_t *time);
/* 接受 2000 至 2099 年的有效公历日期。 */
uint8_t rtc_set_time(const rtc_time_t *time);

#endif
