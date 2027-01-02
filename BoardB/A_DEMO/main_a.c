/* Optional second board for testing the actual radio link.
   No sensor or relay wiring required. Not the team's final A firmware. */
#include "board.h"
#include "usart.h"
#include "nrf24l01.h"
#include "node_a.h"
#include <stdio.h>

int main(void)
{
    uint32_t tx_at, rx_at;
    DemoNode model;
    NrfFrame_t f;
    int key;
    board_init();
    uart_init(115200);
    delay_ms(110);
    printf("\r\n[A DEMO] nRF %s, K0 fire K1 gas K2 PIR WK clear\r\n",
           radio_init() ? "OK" : "FAIL");
    demo_init(&model);
    tx_at = g_sys_ms - NRF_REPORT_MS;
    rx_at = g_sys_ms - NRF_LOST_MS;
    for (;;) {
        uint32_t now = g_sys_ms;
        radio_service(now);
        key = key_poll(now);
        if (key >= 0 && key < 3) model.sensor_alarms ^= 1u << key;
        if (key == 3 || key == 4) model.sensor_alarms = model.triggered = 0;
        if (radio_read(&f) && (nrf_valid(&f, FRAME_TYPE_ACK_B2A) ||
                              nrf_valid(&f, FRAME_TYPE_CTRL_B2A))) {
            rx_at = now;
            demo_handle(&model,now,&f);
            if (f.type == FRAME_TYPE_CTRL_B2A)
                printf("[A] CMD=%u seq=%u ack=%u\r\n",f.payload.b2a.cmd,f.seq,model.link.last_cmd_ack);
        }
        if (now - tx_at >= NRF_REPORT_MS) {
            tx_at = now;
            model.data.flame = !!(model.sensor_alarms & ALARM_BIT_FIRE);
            model.data.pir = !!(model.sensor_alarms & ALARM_BIT_INTRUDE);
            demo_report(&model,now,&f);
            radio_write(&f,now);
            printf("[A] seq=%u alarm=%02X armed=%u ack=%u\r\n",f.seq,model.data.alarm_flags,
                !!(model.data.device_state & STATE_BIT_ARMED),model.link.last_cmd_ack);
        }
        lamps(!!(model.data.alarm_flags & 15),now-rx_at < NRF_LOST_MS,0);
    }
}
