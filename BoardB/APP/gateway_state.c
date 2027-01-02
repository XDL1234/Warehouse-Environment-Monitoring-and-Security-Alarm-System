#include "gateway.h"
#include "board_config.h"
#include <string.h>
#include <stdio.h>

WarehouseState_t gw;

static unsigned days(const uint8_t *p)
{
    static const uint8_t n[] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
    return n[p[1]] + (p[1] == 2 && p[0] % 4 == 0);
}

static int valid_time(const uint8_t *p)
{
    return p[0] <= 99 && p[1] && p[1] <= 12 && p[2] && p[2] <= days(p) &&
           p[3] < 24 && p[4] < 60 && p[5] < 60;
}

void gw_set_time(const uint8_t *rtc)
{
    if (!valid_time(rtc)) return;
    /* First reliable timestamp sets the epoch. Repeated/frozen samples cannot
       stop the clock, and subsequent backward corrections cannot reorder logs. */
    if (!gw.rtc_seen || memcmp(rtc, gw.clock, 6) > 0) {
        memcpy(gw.clock, rtc, 6);
        gw.clock_ms = gw.now;
    }
    gw.rtc_seen = 1;
}

void gw_clock_poll(void)
{
    uint8_t *c = gw.clock;
    while (ELAPSED(gw.now, gw.clock_ms, 1000)) {
        gw.clock_ms += 1000;
        if (++c[5] < 60) continue;
        c[5] = 0;
        if (++c[4] < 60) continue;
        c[4] = 0;
        if (++c[3] < 24) continue;
        c[3] = 0;
        if (++c[2] <= days(c)) continue;
        c[2] = 1;
        if (++c[1] <= 12) continue;
        c[1] = 1;
        c[0] = (c[0] + 1) % 100;
    }
}

void gw_time(char out[9])
{
    unsigned i;
    for (i = 0; i < 3; i++) {
        out[i * 3] = (char)('0' + gw.clock[i+3] / 10);
        out[i * 3+1] = (char)('0' + gw.clock[i+3] % 10);
        out[i * 3+2] = i == 2 ? '\0' : ':';
    }
}

void gw_temp(char out[10], int16_t x10)
{
    unsigned v = x10 < 0 ? (unsigned)(-x10) : (unsigned)x10;
    snprintf(out, 10, "%s%u.%u", x10 < 0 ? "-" : "", v / 10, v % 10);
}

void gw_log(const char *event, const char *uid, const char *result)
{
    char t[9], temp[10], sensors[26] = ",,";
    char *line = gw.logs[gw.log_total % LOG_COUNT];
    gw_time(t);
    gw_temp(temp, gw.data.temp_x10);
    if (gw.online)
        snprintf(sensors, sizeof sensors, "%s,%u,%u", temp, gw.data.humi, gw.data.gas_adc);
    snprintf(line, CSV_BYTES, "20%02u-%02u-%02u %s,%s%s,%s,%s,%s,%u\r\n",
             gw.clock[0], gw.clock[1], gw.clock[2], t, gw.sim ? "SIM_" : "",
             event, uid, result, sensors, gw_alarms() | (gw.data.alarm_flags & ALARM_BIT_MUTED));
    gw.log_total++;
    if (gw.log_count < LOG_COUNT) gw.log_count++;
    gw_debug(line);
}

void gw_toast(const char *text)
{
    snprintf(gw.toast, sizeof gw.toast, "%s", text);
    gw.toast_at = gw.now;
}

void gw_event(void)
{
    gw.reports++;
    gw.burst = 1;
}
