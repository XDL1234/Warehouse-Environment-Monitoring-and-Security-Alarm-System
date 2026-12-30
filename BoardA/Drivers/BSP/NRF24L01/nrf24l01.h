/**
 ****************************************************************************************************
 * @file        nrf24l01.h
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

#ifndef __NRF24L01_H
#define __NRF24L01_H

#include <stdint.h>

#define NRF24L01_ADDRESS_SIZE 5
#define NRF24L01_PAYLOAD_SIZE 32

/* 初始化成功返回 1，失败返回 0。 */
uint8_t nrf24l01_init(uint8_t channel, const uint8_t address[NRF24L01_ADDRESS_SIZE]);
uint8_t nrf24l01_ready(void);
uint8_t nrf24l01_send(const uint8_t payload[NRF24L01_PAYLOAD_SIZE], uint32_t now);
/* 1 为发送成功，-1 为失败，0 为没有完成事件。完成后立即恢复接收。 */
int nrf24l01_service(uint32_t now);
uint8_t nrf24l01_receive(uint8_t payload[NRF24L01_PAYLOAD_SIZE]);

#endif
