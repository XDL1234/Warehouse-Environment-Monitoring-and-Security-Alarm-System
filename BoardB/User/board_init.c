#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/delay/delay.h"
#include "./SYSTEM/usart/usart.h"
#include "./BSP/LED/led.h"
#include "./BSP/OLED/oled.h"
#include "./BSP/SDIO/sdio_sdcard.h"
#include "./BSP/SPI/spi.h"
#include "./BSP/NRF24L01/nrf24l01.h"
#include "./BSP/TIMER/btim.h"
#include "./NRF_PROTOCOL/nrf_protocol.h"
#include "scheduler.h"
#include "board_init.h"

/* 演示任务: LED0 每500ms翻转, 验证调度器 tick */
static void demo_led_toggle(void)
{
    LED0_TOGGLE();
}

static sched_task_t s_demo = { demo_led_toggle, 500, 0 };

void board_init(void)
{
    sys_stm32_clock_init(9);                /* 72MHz */
    delay_init(72);
    usart_init(72, 115200);

    led_init();
    oled_init();
    sd_init();                              /* TF 卡 */
    spi2_init();                            /* SPI2: NRF24L01 / RC522 */
    nrf24l01_init();

    btim_timx_int_init(1000 - 1, 72 - 1);   /* TIM6: 1MHz/1000 = 1ms */
    sched_init();
    sched_add(&s_demo);

    printf("BoardB ready, PROTO_VER=%d\r\n", PROTO_VER);
}
