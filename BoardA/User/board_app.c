#include "board_app.h"
#include "board_alarm.h"
#include "pin_config.h"
#include "scheduler.h"
#include "./BSP/ADC/adc.h"
#include "./BSP/BEEP/beep.h"
#include "./BSP/DHT11/dht11.h"
#include "./BSP/FLAME/flame.h"
#include "./BSP/KEY/key.h"
#include "./BSP/LED/led.h"
#include "./BSP/NRF24L01/nrf24l01.h"
#include "./BSP/PIR/pir.h"
#include "./BSP/RGB/rgb.h"
#include "./BSP/RTC/rtc.h"
#include "./NRF_PROTOCOL/node_a.h"
#include "./SYSTEM/usart/usart.h"
#include <string.h>

#define RX_WINDOW_MS       60U
#define QUIET_END_MS       400U
#define INPUT_PERIOD_MS    20U
#define CLOCK_PERIOD_MS    200U
#define DHT_PERIOD_MS      2000U

static board_alarm_t s_alarm;
static NrfDataA2B_t s_sample;
static NodeLink s_link;
static rtc_time_t s_time;
static uint32_t s_loop_at, s_report_at, s_input_at, s_clock_at, s_dht_at, s_adc_retry_at;
static uint32_t s_reply_at, s_tx_ok, s_tx_fail, s_rx_ok, s_rx_bad, s_rx_rejected;
static uint8_t s_online, s_dht_ok, s_adc_ok, s_rtc_ready, s_time_valid;
static uint8_t s_edit_temp, s_last_cmd, s_last_cmd_seq;

static int apply_control(const NrfCtrlB2A_t *command, void *context)
{
    return board_alarm_apply(&s_alarm, command, *(const uint32_t *)context);
}

static void poll_radio(uint32_t now)
{
    NrfFrame_t frame;
    int sent = nrf24l01_service(now);

    if (sent > 0)
    {
        s_tx_ok++;
    }
    else if (sent < 0)
    {
        s_tx_fail++;
    }

    if (nrf24l01_receive((uint8_t *)&frame))
    {
        if (nrf_valid(&frame, FRAME_TYPE_CTRL_B2A) || nrf_valid(&frame, FRAME_TYPE_ACK_B2A))
        {
            s_rx_ok++;
            s_reply_at = now;
            s_online = 1;
            if (frame.type == FRAME_TYPE_CTRL_B2A)
            {
                s_last_cmd = frame.payload.b2a.cmd;
                s_last_cmd_seq = frame.seq;
                if (!node_handle(&s_link, &frame, apply_control, &now))
                {
                    s_rx_rejected++;
                }
            }
        }
        else
        {
            s_rx_bad++;
        }
    }
    if (s_online && now - s_reply_at >= NRF_LOST_MS)
    {
        s_online = 0;
    }
}

static void read_inputs(void)
{
    uint32_t gas = adc_get_result(MQ2_ADC_CH);

    s_adc_ok = gas <= 4095;
    if (s_adc_ok)
    {
        s_sample.gas_adc = (uint16_t)gas;
    }
    s_sample.flame = flame_read();
    s_sample.pir = pir_read();
}

static void read_temperature(void)
{
    uint8_t temp, humi;

    s_dht_ok = dht11_read_data(&temp, &humi) == 0 && temp <= 125 && humi <= 100;
    if (s_dht_ok)
    {
        s_sample.temp_x10 = (int16_t)(temp * 10);
        s_sample.humi = humi;
    }
}

static void read_clock(void)
{
    s_time_valid = rtc_read_time(&s_time);
    if (s_time_valid)
    {
        s_sample.rtc_time[0] = (uint8_t)(s_time.year - 2000);
        s_sample.rtc_time[1] = s_time.month;
        s_sample.rtc_time[2] = s_time.day;
        s_sample.rtc_time[3] = s_time.hour;
        s_sample.rtc_time[4] = s_time.minute;
        s_sample.rtc_time[5] = s_time.second;
    }
    else
    {
        memset(s_sample.rtc_time, 0, sizeof(s_sample.rtc_time));
    }
}

static void update_outputs(uint32_t now)
{
    uint32_t phase = now % 1000U;
    uint8_t beep = 0;
    uint8_t flags = s_alarm.alarm_flags;

    if (flags & ALARM_BIT_FIRE)
    {
        rgb_set(1, 0, 0);
        beep = 1;
    }
    else if (flags & ALARM_BIT_GAS)
    {
        rgb_set(1, 1, 0);
        beep = phase < 500U;
    }
    else if (flags & (ALARM_BIT_INTRUDE | ALARM_BIT_TAMPER))
    {
        rgb_set(1, 0, 1);
        beep = phase < 100U || (phase >= 200U && phase < 300U);
    }
    else
    {
        rgb_set(0, 0, 1);
    }
    BEEP(beep && !(flags & ALARM_BIT_MUTED));
}

static void send_report(uint32_t now)
{
    NrfFrame_t frame;

    s_sample.gas_threshold = s_alarm.gas_threshold;
    s_sample.temp_threshold_x10 = s_alarm.temp_threshold_x10;
    if (!nrf24l01_ready())
    {
        return;
    }
    node_report(&s_link, &frame, &s_sample);
    if (!nrf24l01_send((const uint8_t *)&frame, now))
    {
        s_tx_fail++;
    }
}

static void print_status(void)
{
    if (s_dht_ok)
    {
        printf("DHT11=%u C,%u %%RH ", (unsigned)(s_sample.temp_x10 / 10), (unsigned)s_sample.humi);
    }
    else
    {
        printf("DHT11=ERR ");
    }
    if (s_adc_ok)
    {
        printf("MQ2=%u ", (unsigned)s_sample.gas_adc);
    }
    else
    {
        printf("MQ2=ERR ");
    }
    printf("FLAME=%u PIR=%u ", (unsigned)s_sample.flame, (unsigned)s_sample.pir);
    if (s_time_valid)
    {
        printf("RTC=%04u-%02u-%02u %02u:%02u:%02u\r\n", (unsigned)s_time.year,
               (unsigned)s_time.month, (unsigned)s_time.day, (unsigned)s_time.hour,
               (unsigned)s_time.minute, (unsigned)s_time.second);
    }
    else
    {
        printf("RTC=%s\r\n", s_rtc_ready ? "UNSET" : "LSE_ERR");
    }
    printf("RFchip=%u B=%u TX=%lu FAIL=%lu RX=%lu BAD=%lu REJECT=%lu CMD=%u SEQ=%u ACK=%u\r\n",
           (unsigned)nrf24l01_ready(), (unsigned)s_online, (unsigned long)s_tx_ok,
           (unsigned long)s_tx_fail, (unsigned long)s_rx_ok, (unsigned long)s_rx_bad,
           (unsigned long)s_rx_rejected, (unsigned)s_last_cmd, (unsigned)s_last_cmd_seq,
           (unsigned)s_link.last_cmd_ack);
    printf("ALARM=%02X STATE=%02X GAS_TH=%u TEMP_TH_X10=%d FAN_LED=%u LIGHT_LED=%u\r\n",
           (unsigned)s_sample.alarm_flags, (unsigned)s_sample.device_state,
           (unsigned)s_alarm.gas_threshold, (int)s_alarm.temp_threshold_x10,
           !!(s_sample.device_state & STATE_BIT_FAN_ON),
           !!(s_sample.device_state & STATE_BIT_LIGHT_ON));
}

static uint8_t set_clock(const char *value)
{
    static const char format[] = "dddd-dd-dd dd:dd:dd";
    rtc_time_t time;
    unsigned i;

    for (i = 0; i < sizeof(format) - 1; i++)
    {
        if (format[i] == 'd' ? value[i] < '0' || value[i] > '9' : value[i] != format[i])
        {
            return 0;
        }
    }
    if (value[0] != '2' || value[1] != '0')
    {
        return 0;
    }
    time.year = (uint16_t)(2000 + (value[2] - '0') * 10 + value[3] - '0');
    time.month = (uint8_t)((value[5] - '0') * 10 + value[6] - '0');
    time.day = (uint8_t)((value[8] - '0') * 10 + value[9] - '0');
    time.hour = (uint8_t)((value[11] - '0') * 10 + value[12] - '0');
    time.minute = (uint8_t)((value[14] - '0') * 10 + value[15] - '0');
    time.second = (uint8_t)((value[17] - '0') * 10 + value[18] - '0');
    if (!rtc_set_time(&time))
    {
        return 0;
    }
    read_clock();
    return 1;
}

static uint8_t handle_console(void)
{
    char command[25];
    uint16_t status = g_usart_rx_sta;
    unsigned length = status & 0x3FFFU;
    unsigned i;

    if (!(status & 0x8000U))
    {
        return 0;
    }
    if (length >= sizeof(command))
    {
        g_usart_rx_sta = 0;
        printf("ERR: command too long\r\n");
        return 1;
    }
    for (i = 0; i < length; i++)
    {
        command[i] = (char)g_usart_rx_buf[i];
    }
    command[length] = '\0';
    g_usart_rx_sta = 0;

    if (strcmp(command, "STATUS") == 0)
    {
        print_status();
    }
    else if (length == 24 && strncmp(command, "TIME ", 5) == 0)
    {
        printf("TIME %s\r\n", set_clock(command + 5) ? "OK" : "ERR");
    }
    else
    {
        printf("Commands: STATUS, TIME YYYY-MM-DD HH:MM:SS\r\n");
    }
    return 1;
}

static void handle_key(uint32_t now)
{
    uint8_t key = key_scan(0);
    int value;
    const NrfCtrlB2A_t clear = {CMD_CLEAR_ALARM};

    if (!key)
    {
        return;
    }
    if (key == WKUP_PRES)
    {
        board_alarm_apply(&s_alarm, &clear, now);
    }
    else if (key == KEY0_PRES)
    {
        s_edit_temp = !s_edit_temp;
    }
    else if (s_edit_temp)
    {
        value = s_alarm.temp_threshold_x10 + (key == KEY1_PRES ? 10 : -10);
        s_alarm.temp_threshold_x10 = value < -400 ? -400 : value > 1250 ? 1250 : (int16_t)value;
    }
    else
    {
        value = s_alarm.gas_threshold + (key == KEY1_PRES ? 50 : -50);
        s_alarm.gas_threshold = value < 0 ? 0 : value > 4095 ? 4095 : (uint16_t)value;
    }
    printf("SELECT=%s GAS_TH=%u TEMP_TH_X10=%d\r\n", s_edit_temp ? "TEMP" : "GAS",
           (unsigned)s_alarm.gas_threshold, (int)s_alarm.temp_threshold_x10);
}

static void service_quiet_window(uint32_t now)
{
    if (now - s_dht_at >= DHT_PERIOD_MS)
    {
        s_dht_at = now;
        read_temperature();
    }
    else if (now - s_clock_at >= CLOCK_PERIOD_MS)
    {
        s_clock_at = now;
        read_clock();
    }
    else if (!s_adc_ok && now - s_adc_retry_at >= 1000U)
    {
        s_adc_retry_at = now;
        adc_init();
    }
    else if (!handle_console())
    {
        handle_key(now);
    }
}

void board_app_init(void)
{
    uint8_t radio_ok;

    board_alarm_init(&s_alarm);
    s_rtc_ready = rtc_init();
    read_clock();
    radio_ok = nrf24l01_init(NRF_CHANNEL, (const uint8_t *)NRF_ADDRESS);
    printf("BoardA: NRF24L01=%s, RTC LSE=%s\r\n", radio_ok ? "OK" : "ERR",
           s_rtc_ready ? "OK" : "ERR");
}

void board_app_poll(void)
{
    uint32_t now = sched_now_ms();
    uint32_t elapsed;
    uint8_t local_fire, outputs;

    if (s_loop_at == now)
    {
        return;
    }
    s_loop_at = now;
    poll_radio(now);

    if (now - s_input_at >= INPUT_PERIOD_MS)
    {
        s_input_at = now;
        read_inputs();
    }
    local_fire = s_sample.flame && s_dht_ok && s_sample.temp_x10 >= s_alarm.temp_threshold_x10;
    board_alarm_update(&s_alarm, now, s_adc_ok, s_sample.gas_adc, local_fire, s_sample.pir,
                       s_time_valid, s_time.hour);
    outputs = board_alarm_outputs(&s_alarm);
    update_outputs(now);
    /* 板载 LED 低电平点亮，状态帧使用 1 表示模拟继电器开启。 */
    LED0(!(outputs & STATE_BIT_FAN_ON));
    LED1(!(outputs & STATE_BIT_LIGHT_ON));
    s_sample.device_state = board_alarm_state(&s_alarm) | outputs;
    s_sample.alarm_flags = s_alarm.alarm_flags;

    elapsed = now - s_report_at;
    if (elapsed >= NRF_REPORT_MS)
    {
        s_report_at = now;
        send_report(now);
    }
    else if (elapsed >= RX_WINDOW_MS && elapsed <= QUIET_END_MS)
    {
        service_quiet_window(now);
    }
}
