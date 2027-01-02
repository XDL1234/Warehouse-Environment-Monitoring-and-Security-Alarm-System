#include "display.h"
#include "ui_zh.h"
#include <stdio.h>
#include <string.h>

#define ROW(i,...) ((void)snprintf(s->line[i],sizeof s->line[i],__VA_ARGS__))
static void visit_line(Screen *s, unsigned y, const Visit *v)
{
    if (!*v->uid) ROW(y,"--:--:--  --");
    else ROW(y,"%s %.8s %s",v->time,v->uid,v->ok ? "OK" : "X");
}
void ui_render(Screen *s)
{
    const NrfDataA2B_t *d=&gw.data;
    unsigned a=gw.online ? gw_alarms() : gw.local;
    const char *action=display_action();
    const char *arm=!gw.online ? "--" : d->device_state&STATE_BIT_ARMED ? Z_ARM : Z_DISARM;
    char t[9],v[10];
    gw_time(t);
    memset(s,0,sizeof *s);
    s->large=0x55;
    s->inverse=1;
    if (!gw.page) {
        ROW(0,"%s %s %s%c",gw.sim ? Z_SIM : Z_RF,arm,Z_CLOUD,gw.cloud ? '+' : '-');
        if (gw.online) {
            gw_temp(v,d->temp_x10);
            if (strlen(v)<=5) ROW(2,Z_WEN "%s" Z_UNIT " " Z_SHI "%u%%",v,d->humi);
            else ROW(2,Z_WEN "%s " Z_SHI "%u%%",v,d->humi);
            ROW(4,Z_GAS_ALARM " %u/%u",d->gas_adc,d->gas_threshold);
        } else {
            ROW(2,Z_WEN " --.- " Z_SHI " --%%");
            ROW(4,Z_GAS_ALARM " ----/----");
        }
        if (gw.bypass && !a) ROW(6,Z_SHORT_PASS " %u" Z_SECOND,display_seconds(gw.bypass_at,gw.bypass));
        else ROW(6,"%s",display_alert(a));
    } else if (gw.page==1) {
        ROW(0,Z_PATROL "    2/3");
        if (gw.visits<=9999)
            ROW(2,Z_ENROLL "%u " Z_CHECKINS "%lu",gw.count,(unsigned long)gw.visits);
        else ROW(2,Z_ENROLL "%u " Z_CHECKINS "9999+",gw.count);
        s->large&=~(1u<<4);
        visit_line(s,4,gw.recent);
        visit_line(s,5,gw.recent+1);
        ROW(6,"%s %u/16",gw.sd ? Z_SD : Z_RAM,gw.log_count);
    } else {
        ROW(0,Z_DEV "    3/3");
        ROW(2,"%s %s%c",gw.online ? Z_NODE_ON : Z_NODE_OFF,Z_CLOUD,gw.cloud ? '+' : '-');
        gw_temp(v,d->temp_threshold_x10);
        if (gw.online) ROW(4,Z_THRESHOLD "%s/%u",v,d->gas_threshold);
        else ROW(4,Z_THRESHOLD " --/----");
        ROW(6,"%s %s",gw.rtc_seen ? Z_SYNC : Z_CLOCK,t);
    }
    if (a) {
        s->inverse|=1u<<6;
        if (!gw.online && (d->alarm_flags & 15) && !(gw.local & 31))
            ROW(6,Z_STALE "%s",display_alert(d->alarm_flags & 15u));
        else ROW(6,"%s%s",display_alert(a),gw.muted ? " " Z_MUTE : "");
    }
    /* Keep the bottom alarm strip visible on all pages, including enrollment. */
    if (gw.enrolling || *action) {
        s->inverse|=1u<<2;
        if (gw.enrolling) ROW(2,Z_SCAN " %u" Z_SECOND,display_seconds(gw.enroll_start,5));
        else if (!gw.toast[0] && !gw.pending && gw.cmd_ok)
            ROW(2,"%s " Z_SUCCESS,action);
        else ROW(2,"%s",action);
        if (gw.enrolling || (gw.toast[0] && (strstr(gw.toast,"CARD") ||
              strstr(gw.toast,"PATROL") || strstr(gw.toast,"ENROLLED")))) {
            s->large|=1u<<4;
            s->line[5][0]=0;
            if (gw.enrolling) ROW(4,"K1 " Z_CANCEL);
            else ROW(4,"UID %s",gw.uid);
        }
    }
}

