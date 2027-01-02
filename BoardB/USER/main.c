#include "board.h"
#include "board_config.h"
#include "esp_config.h"
#include "usart.h"
#include "gateway.h"
#include "nrf24l01.h"
#include "node_a.h"
#include "rc522_spi.h"
#include "oled_i2c.h"
#include "display.h"
#include "esp_aliyun.h"
#include "patrol_log.h"
#include <string.h>
#include <stdio.h>

#ifndef MQTT_PROVIDER
#define MQTT_PROVIDER CLOUD_ALIYUN  /* Earlier esp_config.h files */
#endif
static const CloudConfig cfg = {
    WIFI_SSID, WIFI_PASS, PRODUCT_KEY, DEVICE_NAME, MQTT_CLIENT_ID,
    MQTT_USERNAME, MQTT_PASSWD, MQTT_HOST_URL, MQTT_PORT, MQTT_USER_GET, MQTT_PROVIDER
};
static DemoNode demo;
static uint32_t sim_at;
static int sim_link;
static uint8_t rc_version, display_addr, lcd_ready;
static uint32_t tx_fails, rx_ok, invalid;

static void status(void)
{
    char s[256], temp[10], th[10], time[9];
    gw_temp(temp, gw.data.temp_x10);
    gw_temp(th, gw.data.temp_threshold_x10);
    gw_time(time);
    snprintf(s,sizeof s,
        "[%s] %s A=%u RFchip=%d RX=%lu Bad=%lu TXfail=%lu ESP=%s SD=%u RAM=%u RC=%02X OLED=%02X\r\n"
        "T=%s H=%u Gas=%u TH=%s/%u Alarm=%02X Armed=%u Q=%u ACK=%u Fail=%u Cards=%u UID=%s AI=%u\r\n",
        gw.sim ? "SIM" : "RF",time,gw.online,radio_ready(),(unsigned long)rx_ok,
        (unsigned long)invalid,(unsigned long)tx_fails,cloud_phase(),gw.sd,
        gw.log_count,rc_version,display_addr,temp,gw.data.humi,gw.data.gas_adc,
        th,gw.data.gas_threshold,gw_alarms(),!!(gw.data.device_state & STATE_BIT_ARMED),
        gw.pending,gw.data.last_cmd_ack,gw.failures,gw.count,gw.uid,gw.ai);
    gw_debug(s);
    snprintf(s,sizeof s,
        "[UI] LCD=%04X Screen=%u Page=%u Enroll=%u Mute=%u AMute=%u Cloud=%u "
        "Bypass=%u Result=%u Visits=%lu Fan=%u Light=%u Flame=%u PIR=%u Manual=%u "
        "Local=%u LastCmd=%u CmdOK=%u Exempt=%u RTC=%u CMD=1\r\n",
        tft_id(),lcd_ready,gw.page+1,gw.enrolling?display_seconds(gw.enroll_start,5):0,
        gw.muted,!!(gw.data.alarm_flags&ALARM_BIT_MUTED),gw.cloud,
        display_seconds(gw.bypass_at,gw.bypass),gw.last_valid,(unsigned long)gw.visits,
        !!(gw.data.device_state&STATE_BIT_FAN_ON),!!(gw.data.device_state&STATE_BIT_LIGHT_ON),
        gw.data.flame,gw.data.pir,!!(gw.data.device_state&STATE_BIT_MANUAL_ARM),
        gw.local,gw.last_cmd,gw.cmd_ok,gw.last_exempt,gw.rtc_seen);
    gw_debug(s);
}
static int hex(char c)
{
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'A' && c <= 'F') return c-'A'+10;
    if (c >= 'a' && c <= 'f') return c-'a'+10;
    return -1;
}

/* Only the local USART1 panel may configure this boot. Hex is framing for
   UTF-8 and spaces, not encryption. Do not echo the request or log it. */
static int wifi_field(const char **p, char *out, unsigned cap)
{
    const char *s = *p;
    unsigned n = 0;
    while (*s && *s != ' ') {
        int a = hex(*s++), b = hex(*s++);
        if (a < 2 || b < 0 || n + 1 >= cap) return 0;
        out[n++] = (char)(a * 16 + b);
    }
    if (*s != ' ') return 0;
    out[n] = 0;
    *p = s + 1;
    return 1;
}

static void bemfa_start(const char *s)
{
    static char ap[33], pwd[65], uid[49];
    static const CloudConfig session = {
        ap, pwd, "", "", uid, "", "", BEMFA_HOST, BEMFA_PORT, 0, CLOUD_BEMFA
    };
    char name[33], key[65];
    if (!cloud_can_configure()) { gw_debug("[BMF] BUSY\r\n"); return; }
    if (!wifi_field(&s,name,sizeof name) || !*name || !wifi_field(&s,key,sizeof key) ||
        !bemfa_valid_uid(s)) {
        gw_debug("[BMF] INVALID\r\n");
        return;
    }
    strcpy(ap,name);
    strcpy(pwd,key);
    strcpy(uid,s);
    cloud_init(&session);
}

static void console(const char *s)
{
    unsigned i;
    uint8_t uid[4];
    if (!strcmp(s,"STATUS")) { status(); bemfa_status(); return; }
    if (!strcmp(s,"POST MINI")) { bemfa_format(BMF_MINI); return; }
    if (!strcmp(s,"POST COMPACT")) { bemfa_format(BMF_COMPACT); return; }
    if (!strcmp(s,"POST FULL")) { bemfa_format(BMF_FULL); return; }
    if (!strcmp(s,"BMF?")) {
        gw_debug(cloud_can_configure() ? "[BMF] READY\r\n" : "[BMF] BUSY\r\n");
        return;
    }
    if (!strncmp(s,"BMF ",4)) { bemfa_start(s+4); return; }
    if (!strcmp(s,"HELP")) {
        gw_debug("STATUS | LOG | ESP TEST | SD RETRY | PAGE | ENROLL | SIM ON | SIM OFF\r\n"
                 "Bemfa whstate: POST COMPACT | POST MINI | POST FULL\r\n"
                 "SIM only: LINK 0/1 | ALARM 0..7 | CARD 1234ABCD | $AI,FIRE,95\r\n"
                 "SIM only: CLOUD {json} or CLOUD ArmedMode 1\r\n"
                 "Bemfa whcmd: ArmedMode 0/1/2 | TriggerAlarm 1 | ClearAlarm 1 | TempThreshold 42.5 | GasThreshold 900\r\n");
        return;
    }
    if (!strcmp(s,"LOG")) {
        gw_debug(LOG_HEADER);
        for (i = gw.log_count; i; i--) gw_debug(gw.logs[(gw.log_total-i)%LOG_COUNT]);
        return;
    }
    if (!strcmp(s,"ESP TEST")) { cloud_probe(); return; }
    if (!strcmp(s,"SD RETRY")) { log_storage_retry(); return; }
    if (!strcmp(s,"PAGE")) { gw_key(0); return; }
    if (!strcmp(s,"ENROLL")) { gw_key(4); return; }
    if (!strcmp(s,"SIM ON") || !strcmp(s,"SIM OFF")) {
        int simulation = !strcmp(s,"SIM ON");
        /* The receiver counter on screen must never include simulated packets in RF mode. */
        if (simulation != gw.sim) rx_ok = invalid = tx_fails = 0;
        gw_mode(simulation);
        demo_init(&demo);
        sim_link = 1;
        sim_at = gw.now - NRF_REPORT_MS;
        if (gw.sim) radio_pause(); else radio_flush();
        gw_debug(gw.sim ? "[SIM] ON, RF isolated\r\n" : "[SIM] OFF, live RF\r\n");
        return;
    }
    if (gw.sim) {
        if (!strcmp(s,"LINK 0") || !strcmp(s,"LINK 1")) { sim_link = s[5]-'0'; return; }
        if (!strncmp(s,"ALARM ",6) && strlen(s)==7 && s[6]>='0' && s[6]<='7') {
            demo.sensor_alarms = s[6]-'0';
            demo.data.flame = !!(demo.sensor_alarms & ALARM_BIT_FIRE);
            demo.data.pir = !!(demo.sensor_alarms & ALARM_BIT_INTRUDE);
            return;
        }
        if (!strncmp(s,"CARD ",5) && strlen(s)==13) {
            for (i=0; i<4; i++) {
                int a = hex(s[5+2*i]), b = hex(s[6+2*i]);
                if (a<0 || b<0) { gw_debug("Bad UID\r\n"); return; }
                uid[i] = (uint8_t)(16*a+b);
            }
            gw_card(uid); return;
        }
        if (!strncmp(s,"CLOUD ",6)) {
            gw_debug(bemfa_command(s+6,0) ? "[SIM] accepted\r\n" : "[SIM] rejected\r\n");
            return;
        }
        if (gw_ai(s)) return;
    }
    gw_debug("Unknown/disabled. Send HELP\r\n");
}

typedef struct {
    char buf[256];
    unsigned pos, errors;
    uint32_t at;
    int discard;
} Input;
static Input inputs[2];

static void lines(unsigned port)
{
    int ch;
    unsigned n = 0;
    Input *in = &inputs[port-1];
    if (in->errors != uart_errors(port)) {
        in->errors = uart_errors(port);
        in->discard = 1;
    }
    if ((in->pos || in->discard) && ELAPSED(gw.now,in->at,1000)) {
        in->pos = 0;
        in->discard = 0;
    }
    while (n++ < 48 && (ch = uart_get(port)) >= 0) {
        in->at = gw.now;
        if (ch == '\r' || ch == '\n') {
            if (in->pos && !in->discard) {
                in->buf[in->pos] = 0;
                if (port == DEBUG_PORT) {
                    console(in->buf);
                    if (!strncmp(in->buf,"BMF ",4)) memset(in->buf,0,sizeof in->buf);
                }
                else if (ALLOW_AI_UART) gw_ai(in->buf);
            }
            in->pos = 0;
            in->discard = 0;
        } else if (ch < 32 || ch > 126 || in->pos+1 >= sizeof in->buf) in->discard = 1;
        else in->buf[in->pos++] = (char)ch;
    }
}

static void link_pump(uint32_t now)
{
    static uint32_t rx_ms;
    static uint16_t rx_fraction;
    NrfFrame_t f;
    int received = 0;
    if (gw.sim) {
        if (sim_link && ELAPSED(now,sim_at,NRF_REPORT_MS)) {
            sim_at = now;
            demo_report(&demo,now,&f);
            received = 1;
        }
    } else {
        if (radio_service(now) < 0) tx_fails++;
        received = radio_read(&f);
    }
    if (received) {
        /* TIM4 counts microseconds inside a millisecond. Start the guard
           after the FIFO read, not at the previous scheduler tick. */
        if (!gw.sim) {
            do {
                rx_ms = g_sys_ms;
                rx_fraction = (uint16_t)TIM4->CNT;
            } while (rx_ms != g_sys_ms);
        }
        if (gw_receive(&f,now)) rx_ok++;
        else invalid++;
    }
    if (!gw.sim && gw.reply_due &&
        (g_sys_ms - rx_ms < NRF_REPLY_MS ||
         (g_sys_ms - rx_ms == NRF_REPLY_MS && TIM4->CNT < rx_fraction))) return;
    if (gw_reply(&f,now)) {
        if (gw.sim) { if (sim_link) demo_handle(&demo,now,&f); }
        else if (!radio_write(&f,now)) tx_fails++;
    }
}

/* Called by main and by the SD driver during long hardware waits.
   Storage is deliberately excluded, so FatFs cannot call itself recursively. */
void gateway_pump(void)
{
    static uint32_t ui_at, lcd_at;
    static DisplayHardware display;
    static Screen screen;
    uint32_t now = g_sys_ms;
    int key;
    uint8_t uid[4];
    link_pump(now);
    gw_tick(now);
    key = key_poll(now);
    if (key >= 0) gw_key((unsigned)key);
    lines(DEBUG_PORT);
    lines(AI_PORT);
    if (reader_poll(now,uid)) gw_card(uid);
    cloud_poll();
    lamps(gw.cloud,gw.online,gw_beep());
    if (gw.reply_due) return;
    if (display_addr && oled_ready() && ELAPSED(now,ui_at,180)) {
        ui_at = now;
        ui_render(&screen);
        oled_draw(&screen);
    }
    /* Let the 3 ms reply timer take priority over a new I2C burst. */
    oled_pump();
    if (lcd_ready) {
        if (lcd_idle() && ELAPSED(now,lcd_at,150)) {
            lcd_at = now;
            display.rx = rx_ok; display.bad = invalid; display.txfail = tx_fails;
            display.rf = (uint8_t)radio_ready(); display.reader = rc_version;
            display.oled = display_addr; display.lcd = lcd_ready;
            lcd_update(&display);
        }
        lcd_pump();
    }
}

int main(void)
{
    board_init();
    uart_init(115200);
    printf("\r\n[BOOT] Board B / Warehouse Gateway / %lu Hz\r\n", (unsigned long)SystemCoreClock);
    gw_debug("[BOOT] PB12 W25Q128 Disabled\r\n");
    delay_ms(110);
    printf("[NRF24L01] Check %s\r\n", radio_init() ? "OK" : "FAIL");
    rc_version = reader_init();
    printf("[RC522] Version Reg = 0x%02X %s\r\n",rc_version,
        rc_version == 0x91 || rc_version == 0x92 ? "OK" :
        rc_version && rc_version != 255 ? "UNKNOWN, probing" : "FAIL");
    display_addr = (uint8_t)oled_init();
    printf("[OLED] I2C 0x%02X %s\r\n",display_addr,display_addr ? "OK" : "FAIL");
    lcd_ready = (uint8_t)tft_init();
    printf("[LCD] ID=0x%04X %s\r\n", tft_id(),lcd_ready ? "NT35510 OK" : "SKIP");
    gw_init(g_sys_ms);
    log_storage_init();
    cloud_init(&cfg);
    gw_debug("[BOOT] 115200 8N1. Bemfa USB ready. MQTT v3. LCD CN. CMD=1. Send HELP or SIM ON + CRLF\r\n");
    for (;;) {
        gateway_pump();
        if (!gw.reply_due) log_storage_poll(g_sys_ms);
    }
}
