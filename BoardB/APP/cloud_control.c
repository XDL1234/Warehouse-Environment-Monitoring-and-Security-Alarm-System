#include "esp_aliyun.h"
#include "gateway.h"
#include <stdio.h>
#include <string.h>

/* Strict subset of Alink JSON: a flat numeric params object or a flat user/get
   message. No substring matches inside strings, trailing bytes or duplicate keys. */
typedef struct {
    char id[24];
    int gas, temp, mode, clear, trigger;
    unsigned keys, envelope;
} Request;
enum { GAS = 1, TEMP = 2, MODE = 4, CLEAR = 8, TRIGGER = 16 };
static const char *space(const char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    return s;
}
static int take(const char **p, char ch)
{
    const char *s = space(*p);
    if (*s != ch) return 0;
    *p = s + 1;
    return 1;
}
static int string_value(const char **p, char *s, unsigned cap)
{
    const char *b;
    unsigned n = 0;
    if (!take(p, '"')) return 0;
    b = *p;
    while (*b != '"') {
        if ((unsigned char)*b < 32 || *b == '\\' || n+1 >= cap) return 0;
        s[n++] = *b++;
    }
    s[n] = 0;
    *p = b+1;
    return 1;
}
static int value(const char **p, int temp, int *out)
{
    const char *s = space(*p);
    int v = 0, quoted = *s == '"', neg;
    if (quoted) s++;
    neg = *s == '-';
    if (neg) ++s;
    if (*s < '0' || *s > '9') return 0;
    if (*s == '0' && s[1] >= '0' && s[1] <= '9') return 0;
    while (*s >= '0' && *s <= '9') {
        if (v > 10000) return 0;
        v = v*10 + (*s++ - '0');
    }
    if (temp) {
        v *= 10;
        if (*s == '.') {
            ++s;
            if (*s < '0' || *s > '9') return 0;
            v += *s++ - '0';
            while (*s == '0') s++;
        }
    }
    if (quoted && *s++ != '"') return 0;
    *out = neg ? -v : v;
    *p = s;
    return 1;
}
static int id_value(const char **p, char *id)
{
    const char *s = space(*p);
    unsigned n = 0;
    int quoted = *s == '"';
    if (quoted) s++;
    while (*s >= '0' && *s <= '9' && n < 23) id[n++] = *s++;
    if (!n || (quoted && *s++ != '"')) return 0;
    id[n] = 0;
    *p = s;
    return 1;
}

/* Both wire formats use exactly the same identifiers and fixed-point conversion. */
static int setting(const char **p, const char *key, Request *r)
{
    unsigned k;
    int *v;
    if (!strcmp(key, "GasThreshold")) { k = GAS; v = &r->gas; }
    else if (!strcmp(key, "TempThreshold")) { k = TEMP; v = &r->temp; }
    else if (!strcmp(key, "ArmedMode")) { k = MODE; v = &r->mode; }
    else if (!strcmp(key, "ClearAlarm")) { k = CLEAR; v = &r->clear; }
    else if (!strcmp(key, "TriggerAlarm")) { k = TRIGGER; v = &r->trigger; }
    else return 0;
    if ((r->keys & k) || !value(p, k == TEMP, v)) return 0;
    r->keys |= k;
    return 1;
}

static int object(const char **p, Request *r, int nested)
{
    char key[32], meta[40];
    if (!take(p, '{')) return 0;
    do {
        if (!string_value(p, key, sizeof key) || !take(p, ':')) return 0;
        if (!nested && !strcmp(key, "params")) {
            if (r->keys || (r->envelope & 1)) return 0;
            r->envelope |= 1;
            if (!object(p, r, 1)) return 0;
        } else if (!nested && !strcmp(key, "id")) {
            if (r->id[0] || !id_value(p, r->id)) return 0;
        } else if (!nested && (!strcmp(key, "version") || !strcmp(key, "method"))) {
            if (!string_value(p, meta, sizeof meta)) return 0;
            if (!strcmp(key, "method") && strcmp(meta, "thing.service.property.set")) return 0;
        } else {
            if (!nested && (r->envelope & 1)) return 0;
            if (!setting(p, key, r)) return 0;
        }
    } while (take(p, ','));
    return take(p, '}');
}

#define TRANSACTIONS 6
typedef struct {
    char id[24];
    char detail[32]; /* Validated short command for whack, empty for JSON. */
    unsigned remaining, code;
    int send;
    uint32_t at;
} Receipt;
static Receipt receipts[TRANSACTIONS];

void receipts_init(void) { memset(receipts, 0, sizeof receipts); }

void gw_result(uint8_t token, int success)
{
    Receipt *r;
    if (!token || token > TRANSACTIONS) return;
    r = &receipts[token-1];
    if (!r->remaining) return;
    if (!success) r->code = 504;
    if (!--r->remaining) { r->send = 1; r->at = gw.now; }
}

int receipt_next(char *out, unsigned cap)
{
    unsigned i;
    for (i = 0; i < TRANSACTIONS; ++i) if (receipts[i].send) {
        snprintf(out, cap, "{\"id\":\"%s\",\"code\":%u,\"data\":{%s},\"message\":\"%s\"}",
                 receipts[i].id, receipts[i].code, receipts[i].detail,
                 receipts[i].code == 200 ? "success" : "failed");
        return (int)i+1;
    }
    return 0;
}

void receipt_sent(unsigned n)
{
    if (n && n <= TRANSACTIONS) receipts[n-1].send = 0;
}

static int make_receipt(const char *id, unsigned count, unsigned code)
{
    unsigned i, pos = TRANSACTIONS;
    uint32_t oldest = 0;
    for (i = 0; i < TRANSACTIONS; i++) {
        Receipt *r = &receipts[i];
        if (r->id[0] && !strcmp(r->id, id) &&
            (r->remaining || r->send || !ELAPSED(gw.now, r->at, 30000))) {
            if (!r->remaining) r->send = 1;
            return -1; /* retransmitted QoS 1 request */
        }
        if (!r->remaining && !r->send && (pos == TRANSACTIONS || !r->id[0] ||
            (receipts[pos].id[0] && gw.now-r->at > oldest))) {
            oldest = gw.now-r->at;
            pos = i;
        }
    }
    if (pos == TRANSACTIONS) return 0;
    strcpy(receipts[pos].id, id);
    receipts[pos].detail[0] = 0;
    receipts[pos].remaining = count;
    receipts[pos].code = code;
    receipts[pos].send = !count;
    receipts[pos].at = gw.now;
    return (int)pos+1;
}

static int dispatch(const Request *r, int system_topic, int valid, const char *key)
{
    static const uint8_t modes[] = {CMD_FORCE_DISARM, CMD_FORCE_ARM, CMD_AUTO_ARM_MODE};
    unsigned n, code = 200;
    int token = 0;
    if (!valid || !r->keys ||
        r->gas < 0 || r->gas > 4095 || r->temp < -400 || r->temp > 1250 ||
        r->mode < 0 || r->mode > 2 || r->clear < 0 || r->clear > 1 ||
        r->trigger < 0 || r->trigger > 1 || (r->clear && r->trigger)) code = 400;
    n = !!(r->keys & 3) + !!(r->keys & MODE) + !!r->clear + !!r->trigger;
    if (code == 200 && (!gw.online || n + gw.pending > QUEUE_SIZE)) code = 503;
    if (system_topic && r->id[0]) {
        token = make_receipt(r->id, code == 200 ? n : 0, code);
        if (token < 0) return 1;
        if (!token) return 0;
        if (key && code != 400) {
            char number[10];
            Receipt *ack = &receipts[token-1];
            if (r->keys == TEMP) gw_temp(number, (int16_t)r->temp);
            else snprintf(number, sizeof number, "%d", r->keys == GAS ? r->gas :
                          r->keys == MODE ? r->mode : 1);
            snprintf(ack->detail, sizeof ack->detail, "\"%s\":%s", key, number);
        }
    }
    if (code != 200) return 0;
    gw_token((uint8_t)token);
    if (r->clear || r->trigger) gw_command(r->clear ? CMD_CLEAR_ALARM : CMD_TRIGGER_ALARM, 0, 0, NULL);
    if (r->keys & MODE) gw_command(modes[r->mode], 0, 0, NULL);
    if (r->keys & 3) gw_threshold(r->gas, r->temp, r->keys & 3);
    gw_token(0);
    gw_log("CLOUD", "", "QUEUED");
    return 1;
}

int cloud_command(const char *json, int system_topic)
{
    Request r;
    int valid;
    memset(&r, 0, sizeof r);
    valid = object(&json, &r, 0) && !*space(json) &&
            (!system_topic || (r.id[0] && r.envelope));
    return dispatch(&r, system_topic, valid, NULL);
}

/* whcmd accepts one bare setting, e.g. ArmedMode 1, ArmedMode=1 or ArmedMode1.
   Numeric JSON ids remain a separate namespace. A short message has no client
   id, so each delivery is an independent request, including after reconnect. */
int bemfa_command(const char *s, int via_mqtt)
{
    static uint32_t serial;
    Request r;
    char key[16];
    unsigned n = 0;
    int valid;
    s = space(s);
    if (*s == '{') return cloud_command(s, via_mqtt);
    memset(&r, 0, sizeof r);
    if (via_mqtt) snprintf(r.id, sizeof r.id, "S%lu", (unsigned long)++serial);
    while (n+1 < sizeof key && ((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z')))
        key[n++] = *s++;
    key[n] = 0;
    s = space(s);
    if (*s == '=' || *s == ':') s = space(s+1);
    valid = *s != '"' && (*s != '-' || !strcmp(key,"TempThreshold")) &&
            setting(&s, key, &r) && !*space(s) &&
            (!(r.keys & (CLEAR | TRIGGER)) || r.clear == 1 || r.trigger == 1);
    return dispatch(&r, via_mqtt, valid, key);
}

/* Short whstate for the Bemfa console. Keep the card and alarm fields first.
   E = temperature, humidity, gas ADC, temperature limit. IO bits 0..3
   = flame/PIR/fan/lamp, bit 4 = SD, bits 5..6 = AI event. */
int bemfa_post(char *buf, unsigned size, uint32_t id, int brief)
{
    const NrfDataA2B_t *d = &gw.data;
    unsigned io = (!!gw.sd << 4) | ((gw.ai & 3u) << 5);
    unsigned flags = gw_alarms() | (gw.online ? d->alarm_flags & ALARM_BIT_MUTED : 0);
    char temp[10], limit[10], sensors[128];
    int n;
    sensors[0] = 0;
    if (gw.online) io |= d->flame | (d->pir << 1) | ((d->device_state & 3u) << 2);
    if (gw.online && !brief) {
        unsigned armed = !!(d->device_state & STATE_BIT_ARMED);
        gw_temp(temp, d->temp_x10);
        gw_temp(limit, d->temp_threshold_x10);
        n = snprintf(sensors, sizeof sensors,
            ",\"Armed\":%u,\"ArmedMode\":%u,\"GasThreshold\":%u,\"E\":[%s,%u,%u,%s]",
            armed, (d->device_state & STATE_BIT_MANUAL_ARM) ? armed : 2u,
            d->gas_threshold, temp, d->humi, d->gas_adc, limit);
        if (n < 0 || (unsigned)n >= sizeof sensors) return 0;
    }
    n = snprintf(buf, size,
        "{\"id\":\"%lu\",\"params\":{\"LastCardUID\":\"%s\",\"CardResult\":%u,"
        "\"AlarmFlags\":%u,\"NodeAOnline\":%u,\"Simulation\":%u,\"IO\":%u%s}}",
        (unsigned long)id, gw.uid[0] ? gw.uid : "-", gw.last_valid,
        flags, gw.online, gw.sim, io, sensors);
    return n > 0 && (unsigned)n < size ? n : 0;
}

int cloud_post(char *buf, unsigned size, uint32_t id)
{
    const NrfDataA2B_t *d = &gw.data;
    char temp[10], limit[10], sensors[240];
    int n;
    sensors[0] = 0;
    if (gw.online) {
        gw_temp(temp, d->temp_x10);
        gw_temp(limit, d->temp_threshold_x10);
        n = snprintf(sensors, sizeof sensors,
            "\"Temperature\":%s,\"Humidity\":%u,\"GasADC\":%u,\"Flame\":%u,\"PIR\":%u,"
            "\"FanRelay\":%u,\"LightRelay\":%u,\"Armed\":%u,\"ArmedMode\":%u,"
            "\"GasThreshold\":%u,\"TempThreshold\":%s,",
            temp, d->humi, d->gas_adc, d->flame, d->pir, d->device_state & 1,
            (d->device_state >> 1) & 1, (d->device_state >> 2) & 1,
            d->device_state & STATE_BIT_MANUAL_ARM ? (d->device_state >> 2) & 1 : 2,
            d->gas_threshold, limit);
        if (n < 0 || (unsigned)n >= sizeof sensors) return 0;
    }
    n = snprintf(buf, size,
        "{\"id\":\"%lu\",\"version\":\"1.0\",\"method\":\"thing.event.property.post\","
        "\"params\":{%s\"AlarmFlags\":%u,\"NodeAOnline\":%u,\"LastCardUID\":\"%s\","
        "\"CardResult\":%u,\"AIVisionEvent\":%u,\"SDOnline\":%u,\"Simulation\":%u}}",
        (unsigned long)id, sensors, gw_alarms() | (d->alarm_flags & ALARM_BIT_MUTED),
        gw.online, gw.uid[0] ? gw.uid : "-", gw.last_valid, gw.ai, gw.sd, gw.sim);
    return n > 0 && (unsigned)n < size ? n : 0;
}
