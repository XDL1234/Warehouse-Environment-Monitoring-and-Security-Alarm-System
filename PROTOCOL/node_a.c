#include "node_a.h"
#include <string.h>

void node_report(NodeLink *link, NrfFrame_t *f, const NrfDataA2B_t *sample)
{
    NrfDataA2B_t copy = *sample;
    copy.last_cmd_ack = link->last_cmd_ack;
    nrf_pack(f, FRAME_TYPE_DATA_A2B, nrf_next_seq(&link->tx_seq), &copy);
}

int node_handle(NodeLink *link, const NrfFrame_t *reply, NodeAction apply, void *context)
{
    if (nrf_valid(reply, FRAME_TYPE_ACK_B2A)) return 1;
    if (!nrf_valid(reply, FRAME_TYPE_CTRL_B2A)) return 0;
    if (reply->seq == link->last_cmd_ack) return 1; /* lost ACK, no side effects */
    if (!apply || !apply(&reply->payload.b2a, context)) return 0;
    link->last_cmd_ack = reply->seq;
    return 1;
}

void demo_init(DemoNode *d)
{
    memset(d, 0, sizeof *d);
    d->data.temp_x10 = 256;
    d->data.humi = 58;
    d->data.gas_adc = 412;
    d->data.gas_threshold = 1200;
    d->data.temp_threshold_x10 = 450;
    d->data.device_state = STATE_BIT_ARMED;
}

static int demo_apply(const NrfCtrlB2A_t *c, void *context)
{
    DemoNode *d = (DemoNode *)context;
    NrfDataA2B_t *s = &d->data;
    switch (c->cmd) {
    case CMD_CLEAR_ALARM:
        d->triggered = 0;
        d->muted = 1; /* a real sensor alarm must not disappear */
        break;
    case CMD_TRIGGER_ALARM:
        d->triggered |= c->ai_event == 1 ? ALARM_BIT_FIRE :
                        c->ai_event == 2 ? ALARM_BIT_INTRUDE : ALARM_BIT_TAMPER;
        d->muted = 0;
        break;
    case CMD_FORCE_DISARM:
        d->exempt_seconds = c->param_u8;
        d->exempt_begin = d->now;
        if (c->param_u8) break; /* temporary PIR bypass, not permanent disarm */
        s->device_state = (s->device_state | STATE_BIT_MANUAL_ARM) & ~STATE_BIT_ARMED;
        break;
    case CMD_FORCE_ARM:
        d->exempt_seconds = 0;
        s->device_state |= STATE_BIT_ARMED | STATE_BIT_MANUAL_ARM;
        break;
    case CMD_AUTO_ARM_MODE:
        d->exempt_seconds = 0;
        s->device_state &= ~STATE_BIT_MANUAL_ARM;
        s->device_state |= STATE_BIT_ARMED; /* demo assumes night */
        break;
    case CMD_SET_THRESHOLD:
        if (c->gas_th > 4095 || c->temp_th_x10 < -400 || c->temp_th_x10 > 1250) return 0;
        s->gas_threshold = c->gas_th;
        s->temp_threshold_x10 = c->temp_th_x10;
        break;
    case CMD_CTRL_RELAY:
        s->device_state = (s->device_state & ~3u) | (c->param_u8 & 3u);
        break;
    default: return 0;
    }
    return 1;
}

void demo_report(DemoNode *d, uint32_t now, NrfFrame_t *f)
{
    uint8_t flags = d->sensor_alarms | d->triggered;
    NrfDataA2B_t *s = &d->data;
    if (s->gas_adc >= s->gas_threshold) flags |= ALARM_BIT_GAS;
    if (s->flame && s->temp_x10 >= s->temp_threshold_x10) flags |= ALARM_BIT_FIRE;
    if (now - d->exempt_begin >= d->exempt_seconds * 1000u) d->exempt_seconds = 0;
    if (!(s->device_state & STATE_BIT_ARMED) || d->exempt_seconds) flags &= ~ALARM_BIT_INTRUDE;
    if (!flags || (flags & ~d->prev_alarms)) d->muted = 0;
    d->prev_alarms = flags;
    s->alarm_flags = flags | (d->muted ? ALARM_BIT_MUTED : 0);
    node_report(&d->link, f, s);
}

void demo_handle(DemoNode *d, uint32_t now, const NrfFrame_t *f)
{
    d->now = now;
    node_handle(&d->link, f, demo_apply, d);
}
