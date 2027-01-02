#include "display.h"
#include "esp_aliyun.h"
#include "ui_zh.h"
#include "oledfont.h"
#include <string.h>
#include "ui_font.inc"

/* GBK codes and fixed-width ASCII share one width unit. Only the display
   layer handles these encoded strings. Serial, MQTT and CSV remain ASCII. */
static unsigned glyph_number(const char *s)
{
    unsigned lo=0, hi=sizeof zh_codes/sizeof *zh_codes;
    unsigned k=((unsigned char)s[0]<<8) | (unsigned char)s[1];
    while (lo<hi) {
        unsigned m=(lo+hi)/2;
        if (zh_codes[m]<k) lo=m+1;
        else hi=m;
    }
    return lo<sizeof zh_codes/sizeof *zh_codes && zh_codes[lo]==k ? lo : 0;
}

const uint8_t *display_glyph(const char *s, unsigned size)
{
    unsigned n=(unsigned char)s[0];
    if (n>=128) {
        n=glyph_number(s);
        return size==20 ? zh20[n] : size==24 ? zh24[n] : zh16[n];
    }
    if (size==44) return digits[n=='.' ? 11 : n>='0' && n<='9' ? n-'0' : 10];
    n=(n>=32 && n<=126 ? n : '?')-32;
    return size==20 ? en20[n] : size==24 ? en24[n] : en16[n];
}

void oled_pixels(const Screen *s, uint8_t out[8][128])
{
    unsigned y,x,i,step;
    memset(out,0,1024);
    for (y=0;y<8;y++) {
        int large=(s->large & (1u<<y)) && y<7;
        const char *p=s->line[y];
        for (x=0;*p;) {
            const uint8_t *src;
            unsigned c=(uint8_t)*p;
            step=c>=128 ? 2 : 1;
            if (step==2 && (!large || !p[1])) break;
            if (large) {
                unsigned w=8*step;
                if (x+w>128) break;
                src=display_glyph(p,16);
                memcpy(out[y]+x,src,w);
                memcpy(out[y+1]+x,src+w,w);
                x+=w;
            } else {
                if (x+6>128) break;
                memcpy(out[y]+x,asc2_0806[(c<32 || c>122 ? '?' : c)-32],6);
                x+=6;
            }
            p+=step;
        }
        if (s->inverse & (1u<<y))
            for (i=0;i<128;i++) {
                out[y][i]^=255;
                if (large) out[y+1][i]^=255;
            }
        if (large) ++y;
    }
}

unsigned display_seconds(uint32_t since, unsigned seconds)
{
    unsigned past=(gw.now-since)/1000u;
    return past>=seconds ? 0 : seconds-past;
}

const char *display_alert(unsigned a)
{
    if (a&ALARM_BIT_FIRE) return Z_FIRE_ALARM;
    if (a&ALARM_BIT_GAS) return Z_FUEL_ALARM;
    if (a&ALARM_BIT_INTRUDE) return Z_BREAK_IN;
    if (a&LOCAL_TEST) return Z_TEST_ALARM;
    if (a&LOCAL_CARD) return Z_BAD_CARD;
    if (a&LOCAL_LOST) return Z_NODE_OFF;
    if (!gw.online) return Z_WAIT_A;
    if (gw.bypass) return Z_BYPASS;
    return Z_OK;
}

const char *display_command(void)
{
    static const char *const names[]={"",Z_CLEAR_CMD,Z_TEST_CMD,Z_ARM_CMD,
        Z_DISARM_CMD,Z_RECOVER,Z_TH_CHANGE,Z_RELAY};
    if (gw.last_exempt) return Z_BYPASS;
    return gw.last_cmd<=7 ? names[gw.last_cmd] : Z_COMMAND;
}

const char *display_action(void)
{
    static const struct { const char *msg,*text; } dict[]={
        {"NO COMMAND ACK",Z_NO_ACK},{"SIMULATION ON",Z_ENABLE_SIM},
        {"RADIO MODE",Z_ENABLE_RF},{"NODE-A OFFLINE",Z_NODE_OFF},
        {"QUEUE FULL",Z_QUEUE_FULL},{"ENROLL TIMEOUT",Z_TIMEOUT},
        {"LOCAL MUTE",Z_MUTED_HERE},{"ENROLL CANCELED",Z_CANCELED},
        {"ARM MODE QUEUED",Z_ARM_REQ},{"SCAN CARD IN 5s",Z_SCAN},
        {"PATROL OK!",Z_PASS},{"INVALID CARD!",Z_FAIL},
        {"CARD ADDED",Z_CARD_ADDED},{"WHITELIST FULL",Z_FULL},
        {"ALREADY ENROLLED",Z_KNOWN}
    };
    unsigned i;
    if (gw.enrolling) return Z_SCAN;
    if (gw.toast[0]) for (i=0;i<sizeof dict/sizeof *dict;i++)
        if (!strcmp(gw.toast,dict[i].msg)) return dict[i].text;
    if (gw.pending) return Z_IN_QUEUE;
    if (gw.last_cmd && !ELAPSED(gw.now,gw.result_at,4500))
        return gw.cmd_ok ? display_command() : Z_NO_ACK;
    return "";
}

const char *display_cloud(void)
{
    const char *p=cloud_phase();
    if (gw.cloud) return Z_ONLINE;
    if (!strcmp(p,"OFF")) return Z_OFF;
    if (!strcmp(p,"RETRY")) return Z_RETRY;
    if (!strcmp(p,"AT") || !strcmp(p,"GMR") || !strcmp(p,"MQTT?")) return Z_TESTING;
    return Z_CONNECT;
}

