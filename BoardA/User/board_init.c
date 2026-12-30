#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/delay/delay.h"
#include "./SYSTEM/usart/usart.h"
#include "./BSP/LED/led.h"
#include "./BSP/BEEP/beep.h"
#include "./BSP/DHT11/dht11.h"
#include "./BSP/LCD/lcd.h"
#include "./BSP/ADC/adc.h"
#include "./BSP/FLAME/flame.h"
#include "./BSP/KEY/key.h"
#include "./BSP/PIR/pir.h"
#include "./BSP/RGB/rgb.h"
#include "./BSP/TIMER/btim.h"
#include "./NRF_PROTOCOL/nrf_protocol.h"
#include "scheduler.h"
#include "board_init.h"
#include "board_app.h"

void board_init(void)
{
    sys_stm32_clock_init(9);                /* 72MHz */
    delay_init(72);
    usart_init(72, 115200);

    led_init();
    beep_init();
    rgb_init();
    rgb_set(0, 0, 1);                      /* 上电默认亮蓝灯 */
    key_init();
    flame_init();
    pir_init();
    dht11_init();
    lcd_init();
    adc_init();                             /* PC0/ADC1_IN10, 供 MQ-2 采样 */
    sched_init();
    board_app_init();
    btim_timx_int_init(1000 - 1, 72 - 1);   /* TIM6: 1MHz/1000 = 1ms */

    printf("BoardA ready, PROTO_VER=%d\r\n", PROTO_VER);
}
