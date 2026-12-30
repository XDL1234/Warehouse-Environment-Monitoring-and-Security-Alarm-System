#ifndef __PIN_CONFIG_H
#define __PIN_CONFIG_H

#include "./SYSTEM/sys/sys.h"

/* ============================================================================
 * 战舰V4  BoardA（现场节点）引脚总览
 * ----------------------------------------------------------------------------
 *  模块        引脚                                说明
 *  LED0        PB5                                 板载红色 LED，模拟排风
 *  LED1        PE5                                 板载绿色 LED，模拟照明
 *  BEEP        PB8                                 板载有源蜂鸣器
 *  DHT11       PG11                                U6 单总线座
 *  MQ-2 AO     PC0   (ADC1_IN10)                   进 ADC 前分压 ≤3.3V
 *  FLAME DO    PC1                                 火焰传感器
 *  PIR DO      PC2                                 HC-SR501
 *  RGB         PC3 / PC4 / PC5                     R / G / B
 *  NRF24L01    CE=PG8  CSN=PG7  IRQ=PG6            WIRELESS 座
 * --------------- 固定接口（板上座/硬件复用，不可改）---------------
 *  SPI2        PB13 SCK / PB14 MISO / PB15 MOSI    NRF24L01 与 25Q128 共用
 *  USART1      PA9 TX / PA10 RX                    printf，P4 跳线接 CH340
 *  TFTLCD      FSMC（LCD 座）                       PB0, PD0/1/4/5/8~15, PE7~15, PG12…
 *  SWD         PA13 SWDIO / PA14 SWCLK
 * ========================================================================== */

/* -------------------- LED0=PB5 / LED1=PE5 -------------------- */
#define LED0_GPIO_PORT                 GPIOB
#define LED0_GPIO_PIN                  SYS_GPIO_PIN5
#define LED0_GPIO_CLK_ENABLE()         do{ RCC->APB2ENR |= 1 << 3; }while(0)   /* PB */
#define LED1_GPIO_PORT                 GPIOE
#define LED1_GPIO_PIN                  SYS_GPIO_PIN5
#define LED1_GPIO_CLK_ENABLE()         do{ RCC->APB2ENR |= 1 << 6; }while(0)   /* PE */

/* ------------------------- BEEP=PB8 -------------------------- */
#define BEEP_GPIO_PORT                 GPIOB
#define BEEP_GPIO_PIN                  SYS_GPIO_PIN8
#define BEEP_GPIO_CLK_ENABLE()         do{ RCC->APB2ENR |= 1 << 3; }while(0)   /* PB */

/* ---------------------- DHT11=PG11（U6 座） ------------------- */
#define DHT11_DQ_GPIO_PORT             GPIOG
#define DHT11_DQ_GPIO_PIN              SYS_GPIO_PIN11
#define DHT11_DQ_GPIO_CLK_ENABLE()     do{ RCC->APB2ENR |= 1 << 8; }while(0)   /* PG */

/* -------------------- MQ-2 AO=PC0（ADC1_IN10） ---------------- */
#define MQ2_GPIO_PORT                  GPIOC
#define MQ2_GPIO_PIN                   SYS_GPIO_PIN0
#define MQ2_GPIO_CLK_ENABLE()          do{ RCC->APB2ENR |= 1 << 4; }while(0)   /* PC */
#define MQ2_ADC_CH                     10

/* ------------------------- FLAME=PC1 ------------------------ */
#define FLAME_GPIO_PORT                GPIOC
#define FLAME_GPIO_PIN                 SYS_GPIO_PIN1
#define FLAME_GPIO_CLK_ENABLE()        do{ RCC->APB2ENR |= 1 << 4; }while(0)   /* PC */
#define FLAME_ACTIVE_LEVEL             0             /* DO 低电平触发 */

/* -------------------------- PIR=PC2 -------------------------- */
#define PIR_GPIO_PORT                  GPIOC
#define PIR_GPIO_PIN                   SYS_GPIO_PIN2
#define PIR_GPIO_CLK_ENABLE()          do{ RCC->APB2ENR |= 1 << 4; }while(0)   /* PC */

/* --------------------- RGB = PC3 / PC4 / PC5 ------------------ */
#define RGB_R_GPIO_PORT                GPIOC
#define RGB_R_GPIO_PIN                 SYS_GPIO_PIN3
#define RGB_G_GPIO_PORT                GPIOC
#define RGB_G_GPIO_PIN                 SYS_GPIO_PIN4
#define RGB_B_GPIO_PORT                GPIOC
#define RGB_B_GPIO_PIN                 SYS_GPIO_PIN5
#define RGB_GPIO_CLK_ENABLE()          do{ RCC->APB2ENR |= 1 << 4; }while(0)
#define RGB_ACTIVE_LEVEL               1             /* 共阴模块高电平点亮 */

/* 旧版继电器驱动引脚，当前执行器由板载 LED 模拟。 */
#define RELAY1_GPIO_PORT               GPIOC
#define RELAY1_GPIO_PIN                SYS_GPIO_PIN6
#define RELAY_GPIO_CLK_ENABLE()        do{ RCC->APB2ENR |= 1 << 4; }while(0)

/* 确认模块触发极性后，在 Keil Define 里设置 RELAY1_ACTIVE_LEVEL=0 或 1。 */
#if defined(RELAY1_ACTIVE_LEVEL) && (RELAY1_ACTIVE_LEVEL != 0) && (RELAY1_ACTIVE_LEVEL != 1)
#error RELAY1_ACTIVE_LEVEL must be 0 or 1
#endif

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

#endif
