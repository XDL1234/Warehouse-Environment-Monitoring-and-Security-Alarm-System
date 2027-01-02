#include "esp_aliyun.h"
#include "gateway.h"
#include "usart.h"
#include <stdio.h>
#include <string.h>

extern void receipts_init(void);
extern int receipt_next(char *out, unsigned cap);
extern void receipt_sent(unsigned n);
enum Phase { DISABLED, BOOT, ECHO, NO_STORE, STATION, CLEAN, JOIN, USER, CLIENT, CONNECT,
             SUB_SET, SUB_GET, SUB_REPLY, ONLINE, PROMPT, PUBLISH, CHECK_PUBLISH, BACKOFF,
             PROBE_AT, PROBE_VER, PROBE_MQTT };
static const char *const names[] = {"OFF","BOOT","ATE0","SYSSTORE","CWMODE","CLEAN","CWJAP",
    "USERCFG","CLIENTID","MQTTCONN","SUB_SET","SUB_GET","SUB_REPLY","ONLINE",
    "PUB_PROMPT","PUB_DATA","PUB_CHECK","RETRY","AT","GMR","MQTT?"};
/* ESP-AT MQTT commands can take 10 s. Do not start another AT command at 5 s. */
#define BEMFA_PUB_WAIT_MS 12000u
static enum Phase phase;
static const CloudConfig *config;
static uint32_t since, wait_ms, last_post, message_id, last_char;
static unsigned errors, length, sending, raw_len, payload_left;
static int configured, discard, split, in_flight, first_report, subscribed;
static char line[800], raw[512];
static char topic_set[129], topic_get[129], topic_post[129], topic_reply[129], topic_ack[129];
static char ssid[68], pass[132], client[250], username[132], signature[132];
static char tx[560];
static char state_copy[sizeof raw];
static unsigned post_format, echo_enabled;
static uint32_t echo_id;
static struct {
    uint32_t id;
    unsigned bytes, online, card, format;
} posted, posting;
static const char *const formats[] = {"COMPACT", "MINI", "FULL"};

/* TX is the last completed publish. RXid tracks exact whstate loopback.
   Never echo the payload, credentials or the card number on the debug line. */
void bemfa_status(void)
{
    char s[140];
    if (!configured || config->provider != CLOUD_BEMFA) return;
    snprintf(s,sizeof s,"[BMF] TX id=%lu bytes=%u A=%u CardResult=%u format=%s SUB=%u RXid=%lu\r\n",
        (unsigned long)posted.id,posted.bytes,posted.online,posted.card,
        formats[posted.format],echo_enabled,(unsigned long)echo_id);
    gw_debug(s);
}

void bemfa_format(unsigned format)
{
    if (!configured || config->provider != CLOUD_BEMFA || format > BMF_FULL) {
        gw_debug("[BMF] Configure Bemfa first\r\n");
        return;
    }
    post_format = format;
    gw.burst = 1;
    gw_debug("[BMF] Next whstate ");
    gw_debug(formats[format]);
    gw_debug("\r\n");
}

const char *cloud_phase(void) { return names[phase]; }
int cloud_can_configure(void)
{
    return (phase == DISABLED || phase == BACKOFF) && !gw.pending;
}
int bemfa_valid_uid(const char *value)
{
    unsigned n = strlen(value);
    return n >= 16 && n <= 48 && strspn(value,
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == n;
}

static int escape(char *out, unsigned size, const char *in)
{
    unsigned n = 0;
    for (; *in; ++in) {
        if ((unsigned char)*in < 32 || n+2 >= size) return 0;
        if (*in == ',' || *in == '"' || *in == '\\') out[n++] = '\\';
        out[n++] = *in;
    }
    out[n] = 0;
    return 1;
}

static int prepare(void)
{
    const CloudConfig *c = config;
    unsigned n;
    if (!c || !*c->ssid || !*c->client || !*c->host || !c->port || c->port > 65535 ||
        strlen(c->ssid) > 32 || strlen(c->password) > 64) return 0;
    if (c->provider == CLOUD_BEMFA) {
        /* UID is the client ID. Never forward it to a serial-supplied host. */
        if (strcmp(c->host,BEMFA_HOST) || c->port != BEMFA_PORT ||
            !bemfa_valid_uid(c->client) || *c->username || *c->signature || c->custom) return 0;
    } else if (c->provider != CLOUD_ALIYUN || !*c->pk || !*c->device ||
               !*c->username || !*c->signature) return 0;
    if (strpbrk(c->pk, "/ ,\"\r\n\\") || strpbrk(c->device, "/ ,\"\r\n\\") ||
        strpbrk(c->host, "/ :,\"\r\n\\") || strlen(c->host) > 128 ||
        strlen(c->pk) + strlen(c->device) > 76) return 0;
    if (!escape(ssid,sizeof ssid,c->ssid) || !escape(pass,sizeof pass,c->password) ||
        !escape(username,sizeof username,c->username) || !escape(signature,sizeof signature,c->signature) ||
        !escape(client,sizeof client,c->client)) return 0;
    n = strlen(username) + strlen(signature);
    split = n + strlen(client) > 208;
    if (n > 208 || strlen(client) > 222) return 0;
    if (c->provider == CLOUD_BEMFA) {
        strcpy(topic_set,"whcmd");
        strcpy(topic_post,"whstate");
        strcpy(topic_ack,"whack");
        strcpy(topic_get,topic_post); /* listen for our own state, never a control source */
        topic_reply[0] = 0;
        return 1;
    }
    snprintf(topic_set,129,"/sys/%s/%s/thing/service/property/set",c->pk,c->device);
    snprintf(topic_ack,129,"/sys/%s/%s/thing/service/property/set_reply",c->pk,c->device);
    snprintf(topic_get,129,"/%s/%s/user/get",c->pk,c->device);
    snprintf(topic_post,129,"/sys/%s/%s/thing/event/property/post",c->pk,c->device);
    snprintf(topic_reply,129,"/sys/%s/%s/thing/event/property/post_reply",c->pk,c->device);
    return 1;
}

static void change(enum Phase p, unsigned ms)
{
    phase = p;
    since = gw.now;
    wait_ms = ms;
}
static void failed(void)
{
    echo_enabled = 0;
    echo_id = 0;
    state_copy[0] = 0;
    gw_debug("[ESP] Failed at ");
    gw_debug(names[phase]);
    gw_debug(", retry in 5s\r\n");
    gw.cloud = 0;
    gw.burst = 1;
    in_flight = 0;
    change(BACKOFF, 5000);
}

static void start(enum Phase next)
{
    int n;
    unsigned ms = 2500;
    const char *cmd = tx;
    switch (next) {
    case ECHO: cmd = "ATE0\r\n"; break;
    case NO_STORE: cmd = "AT+SYSSTORE=0\r\n"; break;
    case STATION: cmd = "AT+CWMODE=1\r\n"; break;
    case CLEAN: cmd = "AT+MQTTCLEAN=0\r\n"; break;
    case JOIN:
        /* ESP-AT waits up to 15 seconds by default. Allow the final result to arrive. */
        snprintf(tx,sizeof tx,"AT+CWJAP=\"%s\",\"%s\"\r\n",ssid,pass);
        ms = 20000;
        break;
    case USER: snprintf(tx,sizeof tx,"AT+MQTTUSERCFG=0,1,\"%s\",\"%s\",\"%s\",0,0,\"\"\r\n",
                        split ? "B" : client,username,signature); break;
    case CLIENT: snprintf(tx,sizeof tx,"AT+MQTTCLIENTID=0,\"%s\"\r\n",client); break;
    case CONNECT: snprintf(tx,sizeof tx,"AT+MQTTCONN=0,\"%s\",%u,0\r\n",config->host,config->port);
                  ms = 8000; break;
    case SUB_SET: case SUB_GET: case SUB_REPLY:
        snprintf(tx,sizeof tx,"AT+MQTTSUB=0,\"%s\",%u\r\n",
                 next == SUB_SET ? topic_set : next == SUB_GET ? topic_get : topic_reply,
                 next == SUB_GET && config->provider == CLOUD_BEMFA ? 0u : 1u);
        ms = 4000; break;
    case ONLINE:
        gw.cloud = 1;
        first_report = 1;
        gw.burst = 1;
        gw_debug("[ESP] MQTT ONLINE\r\n");
        change(ONLINE, 0);
        return;
    case PROMPT:
        /* Periodic snapshots and replies use QoS 0. whcmd remains QoS 1. */
        snprintf(tx,sizeof tx,"AT+MQTTPUBRAW=0,\"%s\",%u,0,0\r\n",
                 sending ? topic_ack : topic_post,raw_len); break;
    case CHECK_PUBLISH:
        subscribed = 0;
        cmd = "AT+MQTTCONN?\r\n";
        ms = 4000;
        break;
    case PROBE_AT: cmd = "AT\r\n"; break;
    case PROBE_VER: cmd = "AT+GMR\r\n"; break;
    case PROBE_MQTT: cmd = "AT+MQTTCONN?\r\n"; break;
    default: return;
    }
    n = (int)strlen(cmd);
    change(next, ms);
    if (next != PROMPT) {
        gw_debug("[ESP] ");
        gw_debug(names[next]);
        gw_debug("\r\n");
    }
    if (n >= 256 || !uart_send(ESP_PORT,cmd,(unsigned)n)) failed();
}

void cloud_init(const CloudConfig *cfg)
{
    post_format = BMF_COMPACT;
    echo_id = echo_enabled = 0;
    state_copy[0] = 0;
    memset(&posted,0,sizeof posted);
    memset(&posting,0,sizeof posting);
    config = cfg;
    configured = prepare();
    length = discard = in_flight = sending = payload_left = 0;
    errors = uart_errors(ESP_PORT);
    gw.cloud = 0;
    receipts_init();
    change(configured ? BOOT : DISABLED, 1800);
    if (configured)
        gw_debug(cfg->provider == CLOUD_BEMFA ? "[ESP] BEMFA whstate / whcmd / whack\r\n" :
                 "[ESP8266] FSM Start\r\n");
    else gw_debug("[ESP8266] Offline config. Try ESP TEST or configure esp_config.h\r\n");
}

void cloud_probe(void)
{
    if (phase != DISABLED && phase != BACKOFF && phase != BOOT) {
        gw_debug("[ESP] Probe skipped, state machine busy\r\n");
        return;
    }
    length = discard = payload_left = 0;
    start(PROBE_AT);
}

static void probe_done(int success)
{
    if (success) gw_debug("[ESP] MQTT AT query supported\r\n");
    else if (phase == PROBE_AT) gw_debug("[ESP] No AT reply. Check 3V3, EN, GND, P8 and baud.\r\n");
    else gw_debug("[ESP] MQTT query failed. Check GMR / firmware 1471.\r\n");
    change(configured ? BOOT : DISABLED, 1800);
}

static void subscription(char *s)
{
    /* +MQTTSUBRECV:0,"topic",byte_count,payload */
    char *topic, *end;
    unsigned count = 0;
    if (strncmp(s, "0,\"", 3)) return;
    topic = s+3;
    end = strchr(topic,'"');
    if (!end || end[1] != ',') return;
    *end = 0;
    s = end+2;
    while (*s >= '0' && *s <= '9') {
        count = count * 10 + (*s++ - '0');
        if (count >= sizeof line) return;
    }
    if (*s++ != ',' || !count || strlen(s) != count) return;
    if (config->provider == CLOUD_BEMFA && !strcmp(topic,topic_post)) {
        /* A retained, foreign or stale message must never run as a command. */
        if (echo_enabled && *state_copy && !strcmp(s,state_copy)) {
            int first = !echo_id;
            echo_id = posting.id;
            if (first) gw_debug("[BMF] whstate matched\r\n");
        }
        return;
    }
    if (*topic_reply && !strcmp(topic,topic_reply)) {
        gw_debug("[POST_REPLY] ");
        gw_debug(s);
        gw_debug("\r\n");
    } else if (!strcmp(topic,topic_set) || (config->custom && !strcmp(topic,topic_get))) {
        int ok = config->provider == CLOUD_BEMFA ? bemfa_command(s, 1) :
                 cloud_command(s, !strcmp(topic,topic_set));
        gw_debug(ok ? "[CLOUD] Accepted\r\n" : "[CLOUD] Rejected\r\n");
    }
}

static void publish_done(void)
{
    if (sending) {
        receipt_sent(sending);
        if (config->provider == CLOUD_BEMFA) gw_debug("[BMF] whack sent\r\n");
    } else {
        last_post = gw.now;
        if (config->provider == CLOUD_BEMFA) {
            int changed = first_report || posted.card != posting.card ||
                          posted.online != posting.online || posted.format != posting.format;
            posted = posting;
            if (first_report) gw_debug("[BMF] whstate sent\r\n");
            if (changed) bemfa_status();
        }
        first_report = 0;
    }
    in_flight = 0;
    change(ONLINE, 0);
}

static void publish_uncertain(const char *reason)
{
    gw_debug("[ESP] PUB_DATA ");
    gw_debug(reason);
    gw_debug("\r\n");
    /* The exact snapshot may already have returned from the broker. Check
       that the modem is responsive and still subscribed before resuming.
       Never apply a snapshot echo to whack, Aliyun, or a different id. */
    if (config->provider == CLOUD_BEMFA && !sending && echo_enabled &&
        echo_id && posting.id == echo_id && *state_copy) {
        start(CHECK_PUBLISH);
    } else failed();
}

static void on_line(char *s)
{
    int ok, bad;
    if (!*s || phase == DISABLED || phase == BACKOFF || phase == BOOT) return;
    ok = !strcmp(s, "OK");
    if (!strncmp(s, "busy ", 5)) {
        gw_debug("[ESP] Module busy\r\n");
        if (phase >= PROBE_AT) change(configured ? BOOT : DISABLED, 1800);
        else failed();
        return;
    }
    /* A late publish result does not belong to ATE0 or another AT command. */
    if (!strcmp(s, "+MQTTPUB:OK") || !strcmp(s, "+MQTTPUB:FAIL")) {
        if (phase == PUBLISH) {
            if (!strcmp(s, "+MQTTPUB:OK")) publish_done();
            else publish_uncertain("+MQTTPUB:FAIL");
        }
        return;
    }
    bad = !strcmp(s, "ERROR") || !strcmp(s, "FAIL");
    if (phase >= PROBE_AT) {
        if (phase == PROBE_VER || ok || bad || !strncmp(s, "+MQTTCONN:", 10)) {
            gw_debug(s); gw_debug("\r\n");
        }
        if (ok) {
            if (phase == PROBE_AT) start(PROBE_VER);
            else if (phase == PROBE_VER) start(PROBE_MQTT);
            else probe_done(1);
        } else if (bad) probe_done(0);
        return;
    }
    if (phase == JOIN) {
        /* Log only fixed status lines and a single error digit, never the AT echo. */
        if (!strncmp(s, "+CWJAP:", 7) && s[7] >= '1' && s[7] <= '4' && !s[8]) {
            gw_debug("[ESP] "); gw_debug(s); gw_debug("\r\n");
            failed();
            return;
        }
        if (!strcmp(s, "WIFI CONNECTED")) gw_debug("[ESP] WIFI CONNECTED\r\n");
        if (!strcmp(s, "WIFI GOT IP")) gw_debug("[ESP] WIFI GOT IP\r\n");
    }
    if (!strncmp(s, "+MQTTSUBRECV:", 13)) {
        if (phase >= SUB_SET) subscription(s+13);
        return;
    }
    if (phase >= CONNECT && (!strcmp(s, "WIFI DISCONNECT") ||
        !strncmp(s, "+MQTTDISCONNECTED:", 18) || !strcmp(s, "ready"))) {
        gw_debug(*s == 'W' ? "[ESP] WiFi disconnected\r\n" :
                 *s == '+' ? "[ESP] MQTT disconnected\r\n" : "[ESP] Module restarted\r\n");
        failed(); return;
    }
    if (phase == CHECK_PUBLISH) {
        if (!strncmp(s, "+MQTTCONN:0,", sizeof("+MQTTCONN:0,")-1))
            subscribed = !strncmp(s, "+MQTTCONN:0,6,", sizeof("+MQTTCONN:0,6,")-1);
        if (ok && subscribed) {
            gw_debug("[BMF] whstate verified by echo and subscription\r\n");
            publish_done();
        } else if (ok || bad) {
            gw_debug("[ESP] PUB_CHECK subscription unconfirmed\r\n");
            failed();
        }
        return;
    }
    if (phase == PUBLISH && bad) {
        publish_uncertain(s);
        return;
    }
    if (bad && phase != CLEAN && phase != SUB_GET && phase != SUB_REPLY) {
        gw_debug("[ESP] AT command rejected\r\n");
        failed(); return;
    }
    if (!ok && !bad) return;
    switch (phase) {
    case ECHO: start(config->provider == CLOUD_BEMFA ? NO_STORE : STATION); break;
    case NO_STORE: start(STATION); break;
    case STATION: start(CLEAN); break;
    case CLEAN: start(JOIN); break;
    case JOIN: start(USER); break;
    case USER: start(split ? CLIENT : CONNECT); break;
    case CLIENT: start(CONNECT); break;
    case CONNECT: start(SUB_SET); break;
    case SUB_SET:
        if (config->provider == CLOUD_BEMFA) start(SUB_GET);
        else start(config->custom ? SUB_GET : SUB_REPLY);
        break;
    case SUB_GET:
        if (config->provider == CLOUD_BEMFA) {
            echo_enabled = ok;
            if (!ok) gw_debug("[BMF] whstate subscription unavailable\r\n");
            start(ONLINE);
            break;
        }
        if (bad) gw_debug("[ESP] user/get unavailable\r\n");
        start(SUB_REPLY); break;
    case SUB_REPLY:
        if (bad) gw_debug("[ESP] post_reply unavailable\r\n");
        start(ONLINE); break;
    default: break;
    }
}

/* The AT payload may contain line breaks. Once the byte count is known,
   consume exactly that many bytes before looking for another modem line. */
static unsigned payload_length(void)
{
    const char *p = line+16;
    unsigned n = 0;
    if (length < 21 || strncmp(line, "+MQTTSUBRECV:0,\"", 16)) return 0;
    p = strchr(p,'"');
    if (!p || p[1] != ',') return 0;
    p += 2;
    while (*p >= '0' && *p <= '9') {
        n = n*10 + (*p++ - '0');
        if (n > 65535) return 65536;
    }
    return *p == ',' && !p[1] ? n : 0;
}

static void feed(int ch)
{
    last_char = gw.now;
    if (payload_left) {
        if (!ch || length+1 >= sizeof line) discard = 1;
        else if (!discard) line[length++] = (char)ch;
        if (!--payload_left) {
            line[length] = 0;
            if (!discard) on_line(line);
            length = discard = 0;
        }
        return;
    }
    if (discard) {
        if (ch == '\n') { length = 0; discard = 0; }
        return;
    }
    if (ch == '>' && !length && phase == PROMPT) {
        if (uart_send(ESP_PORT,raw,raw_len)) {
            if (!sending && config->provider == CLOUD_BEMFA)
                memcpy(state_copy,raw,raw_len+1);
            change(PUBLISH,config->provider == CLOUD_BEMFA ? BEMFA_PUB_WAIT_MS : 5000u);
        } else failed();
        return;
    }
    if (ch == '\n') {
        line[length] = 0;
        on_line(line);
        length = 0;
    } else if (ch == '\r' || (!length && ch == ' ')) return;
    else if (length+1 >= sizeof line || !ch) discard = 1;
    else {
        line[length++] = (char)ch;
        if (ch == ',' && length > 16 && line[0] == '+') {
            line[length] = 0;
            payload_left = payload_length();
        }
    }
}

void cloud_poll(void)
{
    int ch;
    unsigned n = 0;
    if (errors != uart_errors(ESP_PORT)) {
        errors = uart_errors(ESP_PORT);
        discard = 1;
        length = payload_left = 0;
    }
    if ((length || discard) && ELAPSED(gw.now, last_char, 350)) length = discard = payload_left = 0;
    while (n++ < 128 && (ch = uart_get(ESP_PORT)) >= 0) feed(ch);
    if (phase == DISABLED) return;
    if (phase == ONLINE && !in_flight) {
        sending = (unsigned)receipt_next(raw,sizeof raw);
        if (sending) raw_len = strlen(raw);
        else if (gw.burst || ELAPSED(gw.now,last_post,2500)) {
            /* SIM ON runs after link_pump. Its first sample arrives on the next
               pass. Never publish a transient A=0, Alarm=0 in that gap. */
            if (config->provider == CLOUD_BEMFA && gw.sim && !gw.online && !gw.offline)
                return;
            ++message_id;
            if (config->provider == CLOUD_BEMFA && post_format != BMF_FULL)
                raw_len = (unsigned)bemfa_post(raw,sizeof raw,message_id,post_format == BMF_MINI);
            else raw_len = (unsigned)cloud_post(raw,sizeof raw,message_id);
            if (!raw_len) { failed(); return; }
            if (config->provider == CLOUD_BEMFA) {
                posting.id = message_id;
                posting.bytes = raw_len;
                posting.online = gw.online;
                posting.card = gw.last_valid;
                posting.format = post_format;
                state_copy[0] = 0;
            }
            gw.burst = 0;
        } else return;
        in_flight = 1;
        start(PROMPT);
    } else if (ELAPSED(gw.now,since,wait_ms)) {
        if (phase == BOOT || phase == BACKOFF) start(ECHO);
        else if (phase >= PROBE_AT) probe_done(0);
        else if (phase == PUBLISH) publish_uncertain("timeout");
        else {
            if (phase == JOIN) gw_debug("[ESP] CWJAP no reply (20s)\r\n");
            else if (phase == CHECK_PUBLISH) gw_debug("[ESP] PUB_CHECK timeout\r\n");
            else if (phase == ECHO) gw_debug("[ESP] ATE0 timeout\r\n");
            failed();
        }
    }
}
