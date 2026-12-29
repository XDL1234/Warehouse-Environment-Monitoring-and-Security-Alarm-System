#ifndef __PIN_CONFIG_H
#define __PIN_CONFIG_H

#include "./SYSTEM/sys/sys.h"

/* ============================================================================
 * 战舰V4  BoardB（监控网关）引脚总览
 * ----------------------------------------------------------------------------
 *  模块        引脚                                说明
 *  LED0        PB5                                 板载红色 LED（云在线）
 *  LED1        PE5                                 板载绿色 LED（NRF 链路）
 *  NRF24L01    CE=PG8  CSN=PG7  IRQ=PG6            WIRELESS 座
 *  RC522       CS=PB0  RST=PB1                     SPI2 与 NRF 共用
 * --------------- 固定接口（板上座/硬件复用，不可改）---------------
 *  SPI2        PB13 SCK / PB14 MISO / PB15 MOSI    NRF24L01 与 RC522 共用
 *  OLED(P6座)  PC0~PC7 (D0~D7) / PD3 RS / PD6 CS /
 *              PG15 RST / PG14 WR / PG13 RD
 *  ESP8266     USART1: PA9 TX / PA10 RX            P4 跳线须拔（断开 CH340）
 *  TF 卡 SDIO  PC8~PC11 (D0~D3) / PC12 SCK / PD2 CMD
 *  SWD         PA13 SWDIO / PA14 SWCLK
 * ========================================================================== */

/* -------------------- LED0=PB5 / LED1=PE5 -------------------- */
#define LED0_GPIO_PORT                 GPIOB
#define LED0_GPIO_PIN                  SYS_GPIO_PIN5
#define LED0_GPIO_CLK_ENABLE()         do{ RCC->APB2ENR |= 1 << 3; }while(0)   /* PB */
#define LED1_GPIO_PORT                 GPIOE
#define LED1_GPIO_PIN                  SYS_GPIO_PIN5
#define LED1_GPIO_CLK_ENABLE()         do{ RCC->APB2ENR |= 1 << 6; }while(0)   /* PE */

/* -------------- NRF24L01: CE=PG8, CSN=PG7, IRQ=PG6 ------------ */
#define NRF24L01_CE_GPIO_PORT          GPIOG
#define NRF24L01_CE_GPIO_PIN           SYS_GPIO_PIN8
#define NRF24L01_CE_GPIO_CLK_ENABLE()  do{ RCC->APB2ENR |= 1 << 8; }while(0)
#define NRF24L01_CSN_GPIO_PORT         GPIOG
#define NRF24L01_CSN_GPIO_PIN          SYS_GPIO_PIN7
#define NRF24L01_CSN_GPIO_CLK_ENABLE() do{ RCC->APB2ENR |= 1 << 8; }while(0)
#define NRF24L01_IRQ_GPIO_PORT         GPIOG
#define NRF24L01_IRQ_GPIO_PIN          SYS_GPIO_PIN6
#define NRF24L01_IRQ_GPIO_CLK_ENABLE() do{ RCC->APB2ENR |= 1 << 8; }while(0)

/* ---------------- RC522: CS=PB0, RST=PB1 ---------------------- */
#define RC522_CS_GPIO_PORT             GPIOB
#define RC522_CS_GPIO_PIN              SYS_GPIO_PIN0
#define RC522_RST_GPIO_PORT            GPIOB
#define RC522_RST_GPIO_PIN             SYS_GPIO_PIN1
#define RC522_GPIO_CLK_ENABLE()        do{ RCC->APB2ENR |= 1 << 3; }while(0)

#endif
