#include "gateway.h"
#include "board_config.h"
#include <string.h>
#include <stdio.h>

/* The gateway owns a mirror. Only an A report updates the authoritative
   sensor values, arm state or thresholds, never a button or MQTT request. */

typedef struct {
    NrfCtrlB2A_t c;
    uint8_t seq, sends, threshold_mask, token;
} Pending;

static Pending queue[QUEUE_SIZE];
static uint8_t head, seq, token;
static const uint8_t initial_cards[CARD_LIMIT][4] = INITIAL_CARDS;
static const uint8_t boot_clock[6] = DEFAULT_TIME;
static uint8_t prev_uid[4][4], cooldowns, cool_idx, face_seen;
static uint32_t prev_at[4];
/* Debug enrollments and session counters must not leak into a live shift. */
static struct {
    uint8_t cards[CARD_LIMIT][4], count, valid;
    char uid[12];
    Visit recent[2];
    uint32_t visits;
} live;
typedef char card_slots_check[INITIAL_COUNT <= CARD_LIMIT ? 1 : -1];

void gw_init(uint32_t now)
{
    memset(&gw, 0, sizeof gw);
    head = seq = token = cooldowns = cool_idx = face_seen = 0;
    gw.clock_ms = gw.now = gw.last_radio = now;
    memcpy(gw.clock, boot_clock, 6);
    memcpy(gw.allow, initial_cards, sizeof gw.allow);
    gw.count = INITIAL_COUNT;
    gw_ai_reset();
}

unsigned gw_alarms(void)
{
    return (gw.data.alarm_flags & 0x0fu) | gw.local;
}

static void alarm_changed(unsigned before)
{
    unsigned after = gw_alarms();
    if (before == after) return;
    if (after & ~before) {
        gw.muted = 0;
        gw.page = 0;
        gw.toast[0] = 0;
    }
    if (!after) gw.muted = 0;
    gw_log("ALARM", "", after ? "CHANGE" : "CLEAR");
    gw_event();
}

static void finish(int ok)
{
    Pending *p = &queue[head];
    char detail[18];
    gw.last_cmd = p->c.cmd;
    gw.last_exempt = (p->c.cmd==CMD_FORCE_DISARM && p->c.param_u8!=0);
    gw.cmd_ok = (uint8_t)ok;
    gw.result_at = gw.now;
    if (ok && !strcmp(gw.toast,"ARM MODE QUEUED")) gw.toast[0] = 0;
    if (ok && p->c.cmd == CMD_CLEAR_ALARM) {
        unsigned before = gw_alarms();
        gw.local &= ~(LOCAL_TEST | LOCAL_CARD);
        alarm_changed(before);
    }
    if (ok && p->c.cmd == CMD_FORCE_DISARM && p->c.param_u8) {
        gw.bypass = p->c.param_u8;
        gw.bypass_at = gw.now;
    }
    if (ok && (p->c.cmd == CMD_FORCE_ARM || p->c.cmd == CMD_AUTO_ARM_MODE ||
               (p->c.cmd == CMD_FORCE_DISARM && !p->c.param_u8))) gw.bypass = 0;
    if (!ok) {
        gw.failures++;
        gw_toast("NO COMMAND ACK");
    }
    snprintf(detail, sizeof detail, "%02X-%u-%s", p->c.cmd, p->seq, ok ? "ACK" : "FAIL");
    gw_log("COMMAND", "", detail);
    if (p->token) gw_result(p->token, ok);
    head = (head + 1) % QUEUE_SIZE;
    gw.pending--;
    gw_event();
}

static void cancel_all(void)
{
    while (gw.pending) finish(0);
    gw.reply_due = 0;
}

void gw_mode(int sim)
{
    cancel_all();
    if (sim && !gw.sim) {
        memcpy(live.cards, gw.allow, sizeof live.cards);
        live.count = gw.count;
        live.visits = gw.visits;
        live.valid = gw.last_valid;
        memcpy(live.uid, gw.uid, sizeof live.uid);
        memcpy(live.recent, gw.recent, sizeof live.recent);
        gw.visits = gw.last_valid = 0;
        gw.uid[0] = 0;
        memset(gw.recent, 0, sizeof gw.recent);
    } else if (!sim && gw.sim) {
        memcpy(gw.allow, live.cards, sizeof live.cards);
        gw.count = live.count;
        gw.visits = live.visits;
        gw.last_valid = live.valid;
        memcpy(gw.uid, live.uid, sizeof gw.uid);
        memcpy(gw.recent, live.recent, sizeof gw.recent);
    }
    cooldowns = cool_idx = 0;
    gw.last_cmd = gw.cmd_ok = gw.last_exempt = 0;
    gw.sim = sim != 0;
    gw.online = gw.offline = gw.seen = gw.local = gw.muted = gw.bypass = 0;
    gw.last_radio = gw.now;
    gw.ai = gw.ai_seen = gw.enrolling = gw.beep_count = 0;
    gw.ai_value = 0;
    gw.page = 0;
    gw_ai_reset();
    memset(&gw.data, 0, sizeof gw.data);
    gw_toast(sim ? "SIMULATION ON" : "RADIO MODE");
    gw_log("MODE", "", sim ? "SIM" : "RF");
    gw_event();
}

void gw_token(uint8_t value) { token = value; }

static Pending *reserve(uint8_t code)
{
    Pending *p;
    if (!gw.online || gw.pending == QUEUE_SIZE) {
        gw_toast(gw.online ? "QUEUE FULL" : "NODE-A OFFLINE");
        return NULL;
    }
    p = &queue[(head + gw.pending++) % QUEUE_SIZE];
    memset(p, 0, sizeof *p);
    p->c.cmd = code;
    p->token = token;
    return p;
}

int gw_command(uint8_t code, uint8_t arg, uint8_t ai, const uint8_t *uid)
{
    Pending *p;
    if (code < CMD_CLEAR_ALARM || code > CMD_CTRL_RELAY || code == CMD_SET_THRESHOLD) return 0;
    p = reserve(code);
    if (!p) return 0;
    p->c.param_u8 = arg;
    p->c.ai_event = ai;
    if (uid) memcpy(p->c.card_uid, uid, 4);
    return 1;
}

int gw_threshold(int gas, int temp, unsigned mask)
{
    Pending *p;
    if (!mask || mask > 3 || ((mask & 1) && (gas < 0 || gas > 4095)) ||
        ((mask & 2) && (temp < -400 || temp > 1250))) return 0;
    p = reserve(CMD_SET_THRESHOLD);
    if (!p) return 0;
    p->threshold_mask = (uint8_t)mask;
    p->c.gas_th = (uint16_t)gas;
    p->c.temp_th_x10 = (int16_t)temp;
    return 1;
}

int gw_receive(const NrfFrame_t *f, uint32_t now)
{
    const NrfDataA2B_t *d;
    unsigned before = gw_alarms();
    uint8_t old_flags = gw.data.alarm_flags;
    if (!nrf_valid(f, FRAME_TYPE_DATA_A2B)) return 0;
    d = &f->payload.a2b;
    if (d->humi > 100 || d->flame > 1 || d->pir > 1 ||
        d->gas_adc > 4095 || d->gas_threshold > 4095) return 0;
    gw.now = now;
    gw_clock_poll();
    gw_set_time(d->rtc_time);
    if (!gw.online || gw.data.device_state != d->device_state ||
        old_flags != d->alarm_flags) gw_event();
    gw.data = *d;
    gw.last_radio = now;
    gw.online = gw.seen = 1;
    if (gw.offline) gw_log("LINK", "", "RESTORED");
    gw.offline = 0;
    gw.local &= ~LOCAL_LOST;
    alarm_changed(before);
    if ((old_flags ^ d->alarm_flags) & ALARM_BIT_MUTED)
        gw_log("MUTE", "", (d->alarm_flags & ALARM_BIT_MUTED) ? "ON" : "OFF");
    if (gw.pending && queue[head].sends) {
        if (d->last_cmd_ack == queue[head].seq) finish(1);
        else if (queue[head].sends >= 1 + NRF_MAX_RETRY) finish(0);
    }
    gw.last_seq = f->seq;
    gw.reply_due = 1;
    return 1;
}

int gw_reply(NrfFrame_t *f, uint32_t now)
{
    Pending *p;
    if (!gw.reply_due || !ELAPSED(now, gw.last_radio, NRF_REPLY_MS)) return 0;
    gw.reply_due = 0;
    if (ELAPSED(now, gw.last_radio, 35)) return 0; /* skip missed RX window */
    if (!gw.pending) {
        nrf_pack(f, FRAME_TYPE_ACK_B2A, nrf_next_seq(&seq), NULL);
    } else {
        p = &queue[head];
        if (!p->sends) {
            /* Do not accept an old ACK, including after a B reset or wrap. */
            do { p->seq = nrf_next_seq(&seq); } while (p->seq == gw.data.last_cmd_ack);
            if (p->c.cmd == CMD_SET_THRESHOLD) {
                if (!(p->threshold_mask & 1)) p->c.gas_th = gw.data.gas_threshold;
                if (!(p->threshold_mask & 2)) p->c.temp_th_x10 = gw.data.temp_threshold_x10;
            }
        }
        nrf_pack(f, FRAME_TYPE_CTRL_B2A, p->seq, &p->c);
        p->sends++;
    }
    gw.last_reply = now;
    return 1;
}

void gw_tick(uint32_t now)
{
    unsigned before = gw_alarms();
    gw.now = now;
    gw_clock_poll();
    if (!gw.offline && ELAPSED(now, gw.last_radio, NRF_LOST_MS)) {
        gw.online = 0;
        gw.offline = 1;
        gw.local |= LOCAL_LOST;
        gw.bypass = 0;
        cancel_all(); /* never replay stale disarm commands on reconnect */
        gw_log("LINK", "", "LOST");
    }
    if (gw.enrolling && ELAPSED(now, gw.enroll_start, 5000)) {
        gw.enrolling = 0;
        gw_toast("ENROLL TIMEOUT");
    }
    if (gw.toast[0] && ELAPSED(now, gw.toast_at, 2000)) gw.toast[0] = 0;
    if (gw.bypass && ELAPSED(now, gw.bypass_at, gw.bypass * 1000u)) gw.bypass = 0;
    if ((gw.local & LOCAL_CARD) && ELAPSED(now, gw.card_start, 5000)) gw.local &= ~LOCAL_CARD;
    if (gw.beep_count && ELAPSED(now, gw.beep_start, gw.beep_count * 200u)) gw.beep_count = 0;
    alarm_changed(before);
}

int gw_beep(void)
{
    unsigned a;
    uint32_t dt = gw.now - gw.beep_start;
    if (gw.beep_count) return dt < gw.beep_count * 200u && dt % 200u < 100u;
    if (gw.muted) return 0;
    a = gw.local | ((gw.data.alarm_flags & ALARM_BIT_MUTED) ? 0 : gw.data.alarm_flags & 15);
    if (a & ALARM_BIT_FIRE) return gw.now % 400u < 200u;
    if (a & ALARM_BIT_GAS) return gw.now % 750u < 180u;
    if (a & (LOCAL_TEST | LOCAL_PIR)) return gw.now % 1200u < 130u;
    return (a & LOCAL_LOST) && gw.now % 5000u < 90u;
}

void gw_key(unsigned key)
{
    unsigned before = gw_alarms();
    switch (key) {
    case 0:
        gw.toast[0] = 0;
        gw.page = (gw.page + 1) % 3;
        break;
    case 1:
        gw.muted = !!before;
        gw.beep_count = 0;
        gw_toast(gw.enrolling ? "ENROLL CANCELED" : "LOCAL MUTE");
        gw.enrolling = 0;
        gw.local &= LOCAL_LOST;
        gw.ai = 0;
        if (gw.online) gw_command(CMD_CLEAR_ALARM, 0, 0, NULL);
        gw_log("KEY", "", "MUTE");
        gw_event();
        break;
    case 2:
        if (gw_command((gw.data.device_state & STATE_BIT_ARMED) ?
                       CMD_FORCE_DISARM : CMD_FORCE_ARM, 0, 0, NULL)) gw_toast("ARM MODE QUEUED");
        break;
    case 3:
        gw.local |= LOCAL_TEST;
        gw.muted = 0;
        if (gw.online) gw_command(CMD_TRIGGER_ALARM, 0, 0, NULL);
        break;
    case 4:
        gw.enrolling = 1;
        gw.enroll_start = gw.now;
        gw_toast("SCAN CARD IN 5s");
        break;
    default: return;
    }
    alarm_changed(before);
}

/* A visit and an enrollment are separate audit events. */
static void visit(const char *id, int ok, const uint8_t *card)
{
    unsigned before = gw_alarms();
    Visit *r = gw.recent;
    snprintf(gw.uid, sizeof gw.uid, "%s", id);
    gw.last_valid = ok ? 1 : 2;
    r[1] = r[0];
    memcpy(r[0].uid, gw.uid, sizeof gw.uid);
    gw_time(r[0].time);
    r[0].ok = (uint8_t)ok;
    gw.beep_start = gw.now;
    gw.beep_count = ok ? 1 : 3;
    if (ok) {
        gw.visits++;
        if (gw.online && (gw.data.device_state & STATE_BIT_ARMED))
            gw_command(CMD_FORCE_DISARM, EXEMPT_SECONDS, 0, card);
    } else {
        gw.local |= LOCAL_CARD;
        gw.card_start = gw.now;
    }
    alarm_changed(before);
    gw_toast(ok ? "PATROL OK!" : "INVALID CARD!");
    gw_log(card ? "CARD" : "FACE", id, ok ? "OK" : "DENIED");
    gw_event();
}

void gw_card(const uint8_t uid[4])
{
    unsigned i;
    char text[9];
    if (!gw.enrolling) {
        for (i = 0; i < cooldowns; ++i)
            if (!memcmp(uid, prev_uid[i], 4) && !ELAPSED(gw.now, prev_at[i], 2500)) return;
    }
    memcpy(prev_uid[cool_idx], uid, 4);
    prev_at[cool_idx] = gw.now;
    cool_idx = (cool_idx + 1) % 4;
    if (cooldowns < 4) cooldowns++;
    snprintf(text, sizeof text, "%02X%02X%02X%02X", uid[0], uid[1], uid[2], uid[3]);
    for (i = 0; i < gw.count; ++i) if (!memcmp(uid, gw.allow[i], 4)) break;
    if (gw.enrolling) {
        gw.enrolling = 0;
        if (i == gw.count && i < CARD_LIMIT) {
            memcpy(gw.allow[gw.count++], uid, 4);
            gw_log("ENROLL", text, "ADDED");
            gw_toast("CARD ADDED");
        } else {
            gw_toast(i < gw.count ? "ALREADY ENROLLED" : "WHITELIST FULL");
            gw_log("ENROLL", text, i < gw.count ? "KNOWN" : "FULL");
        }
        gw.beep_start = gw.now;
        gw.beep_count = i < gw.count ? 1 : 3;
        snprintf(gw.uid, sizeof gw.uid, "%s", text);
        gw.last_valid = 0;
        gw_event();
        return;
    }
    visit(text, i < gw.count, uid);
}

void gw_ai_reset(void) { face_seen = 0; }

/* Called only after strict, complete ASCII line validation. */
void gw_ai_event(uint8_t type, unsigned value)
{
    unsigned before = gw_alarms();
    unsigned changed = !gw.ai_seen || gw.ai != type;
    char id[12];
    gw.ai_seen = 1;
    gw.ai = type;
    gw.ai_value = value;
    gw.ai_last = gw.now;
    if (!type) {
        gw.local &= ~(LOCAL_FIRE | LOCAL_PIR);
    } else if (type == 3) {
        if (face_seen && !ELAPSED(gw.now, gw.last_face, 2500)) return;
        gw.last_face = gw.now;
        face_seen = 1;
        snprintf(id, sizeof id, "F%u", value);
        visit(id, value == FACE_ID, NULL);
    } else if (type == 1 || (gw.online && (gw.data.device_state & STATE_BIT_ARMED) && !gw.bypass)) {
        unsigned bit = type == 1 ? LOCAL_FIRE : LOCAL_PIR;
        if (!(gw.local & bit)) {
            gw.local |= bit;
            gw_log(type == 1 ? "AI_FIRE" : "AI_PIR", "", "ON");
            if (gw.online) gw_command(CMD_TRIGGER_ALARM, (uint8_t)bit, type, NULL);
        }
    }
    alarm_changed(before);
    if (changed) gw_event();
}
