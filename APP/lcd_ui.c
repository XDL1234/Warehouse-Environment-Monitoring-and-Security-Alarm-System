/* Portrait 480 x 800. Two small command lists and two scanlines in RAM.
   Unchanged bands are never transferred. The renderer never touches SPI2. */
#include "display.h"
#include "ui_zh.h"
#include <string.h>
#include <stdio.h>
#ifdef UI_VERIFY
#include <assert.h>
#define LIMIT(x) assert(x)
#else
#define LIMIT(x) ((void)0)
#endif
#define RGB(c) (uint16_t)((((c)>>8)&0xf800) | (((c)>>5)&0x7e0) | (((c)>>3)&31))
#define NAVY RGB(0x0E2935)
#define PANEL RGB(0x193C49)
#define PAPER RGB(0xEDF3F6)
#define WHITE RGB(0xFFFFFF)
#define INK RGB(0x102E38)
#define DIM RGB(0x536B76)
#define LINE RGB(0xDDE8ED)
#define CYAN RGB(0x8AF2DA)
#define MINT RGB(0xD7F7EF)
#define TEAL RGB(0x006E60)
#define AQUA RGB(0x15B499)
#define BLUE RGB(0x2263A7)
#define GOLD RGB(0xFFD584)
#define HONEY RGB(0xFFF0D2)
#define WARN RGB(0x824000)
#define DANGER RGB(0xB52534)
#define PINK RGB(0xFFE7EA)
#define SILVER RGB(0xBCD3DC)
#define MUTED RGB(0x7995A1)

typedef struct {
    uint16_t x,y,w,h,fg,index;
    uint8_t font,radius;
} Paint;
typedef struct {
    Paint item[112];
    char text[1000];
    unsigned n,used;
} Scene;
static Scene scenes[2];
static Scene *scene;
static uint16_t strip[2*LCD_WIDTH];
static uint8_t dirty[LCD_HEIGHT/2];
static unsigned row=LCD_HEIGHT;

static void box(unsigned x,unsigned y,unsigned w,unsigned h,unsigned r,uint16_t bg)
{
    Paint *p;
    LIMIT(scene->n<112 && x+w<=LCD_WIDTH && y+h<=LCD_HEIGHT && r<=10 && r*2<=w && r*2<=h);
    if (scene->n>=112 || !w || !h || x+w>LCD_WIDTH || y+h>LCD_HEIGHT) return;
    p=&scene->item[scene->n++];
    p->x=(uint16_t)x; p->y=(uint16_t)y; p->w=(uint16_t)w; p->h=(uint16_t)h;
    p->radius=(uint8_t)r; p->fg=bg; p->index=0; p->font=0;
}

static void label(int x,int y,unsigned h,uint16_t color,const char *s)
{
    unsigned len=(unsigned)strlen(s),w=len*(h/2);
    Paint *p;
    LIMIT(x>=0 && y>=0 && x+(int)w<=(int)LCD_WIDTH && y+(int)h<=(int)LCD_HEIGHT);
    LIMIT(scene->n<112 && scene->used+len+1<=sizeof scene->text);
    if (!len || scene->n>=112 || scene->used+len+1>sizeof scene->text ||
        x<0 || y<0 || x+(int)w>(int)LCD_WIDTH || y+(int)h>(int)LCD_HEIGHT) return;
    box((unsigned)x,(unsigned)y,w,h,0,color);
    p=&scene->item[scene->n-1];
    p->font=(uint8_t)h; p->index=(uint16_t)scene->used;
    memcpy(scene->text+scene->used,s,len+1);
    scene->used+=len+1;
}
static void center(int x,int y,unsigned h,uint16_t c,const char *s)
{
    label(x-(int)(strlen(s)*h/4),y,h,c,s);
}
static void right(int x,int y,unsigned h,uint16_t c,const char *s)
{
    label(x-(int)(strlen(s)*h/2),y,h,c,s);
}

static void damage(const Paint *p)
{
    unsigned i;
    for (i=p->y/2;i<((unsigned)p->y+p->h+1)/2;i++) dirty[i]=1;
}
static void commit(const Scene *old)
{
    unsigned i;
    if (!old) memset(dirty,1,sizeof dirty);
    else for (i=0;i<scene->n || i<old->n;i++) {
        const Paint *a=&scene->item[i],*b=&old->item[i];
        if (i<scene->n && i<old->n && a->x==b->x && a->y==b->y &&
            a->w==b->w && a->h==b->h && a->fg==b->fg &&
            a->radius==b->radius && a->font==b->font &&
            (!a->font || !strcmp(scene->text+a->index,old->text+b->index))) continue;
        if (i<scene->n) damage(a);
        if (i<old->n) damage(b);
    }
    row=0;
}
static uint16_t blend(uint16_t a,uint16_t b,unsigned k)
{
    unsigned m=3-k;
    return (uint16_t)((((a&0xf800u)*m+(b&0xf800u)*k)/3u & 0xf800u) |
                      (((a&0x07e0u)*m+(b&0x07e0u)*k)/3u & 0x07e0u) |
                      (((a&31u)*m+(b&31u)*k)/3u));
}
static void draw_line(uint16_t *dst,unsigned y)
{
    unsigned i,j;
    for (i=0;i<LCD_WIDTH;i++) dst[i]=PAPER;
    for (i=0;i<scene->n;i++) {
        const Paint *p=scene->item+i;
        unsigned v=y-p->y,x=p->x;
        if (v>=p->h) continue;
        if (!p->font) {
            unsigned r=p->radius,dx=0,dy=v<p->h-1u-v ? v : p->h-1u-v;
            if (dy<r) {
                dy=r-1-dy;
                while ((r-dx)*(r-dx)+dy*dy>r*r) dx++;
            }
            for (j=x+dx;j<x+p->w-dx;j++) dst[j]=p->fg;
        } else {
            const char *s=scene->text+p->index;
            while (*s) {
                const uint8_t *g=display_glyph(s,p->font);
                unsigned step=(unsigned char)*s>=128 ? 2u : 1u;
                unsigned w=p->font/2u*step,bit=v*w;
                for (j=0;j<w;j++,x++,bit++) {
                    unsigned k=(g[bit>>2]>>((bit&3)*2))&3;
                    if (k==3) dst[x]=p->fg;
                    else if (k) dst[x]=blend(dst[x],p->fg,k);
                }
                s+=step;
            }
        }
    }
}
int lcd_idle(void) { return row>=LCD_HEIGHT; }
void lcd_pump(void)
{
    while (row<LCD_HEIGHT && !dirty[row/2]) row+=2;
    if (row==LCD_HEIGHT) return;
    draw_line(strip,row);
    draw_line(strip+LCD_WIDTH,row+1);
    tft_lines(row,strip,2);
    dirty[row/2]=0;
    row+=2;
}

static void connection(int x,const char *s,uint16_t c)
{
    box(x,78,10,10,5,c);
    label(x+17,73,20,WHITE,s);
}
static void top(void)
{
    const char *tabs[]={Z_ENV,Z_PATROL,Z_DEV};
    unsigned i,a=gw.online ? gw_alarms() : gw.local;
    unsigned danger=a & (ALARM_BIT_FIRE|ALARM_BIT_GAS|ALARM_BIT_INTRUDE|LOCAL_CARD);
    uint16_t fg=danger ? WHITE : a ? WARN : !gw.online ? DIM : TEAL;
    char time[9],buf[64];
    unsigned previous=!gw.online && (gw.data.alarm_flags&15u) && !(gw.local&31u);
    box(0,0,480,112,0,NAVY);
    /* Line-drawn warehouse mark. */
    for (i=0;i<8;i++) {
        box(20+i*2,30-i,4,3,0,CYAN); box(50-i*2,30-i,4,3,0,CYAN);
    }
    box(22,32,3,18,0,CYAN); box(49,32,3,18,0,CYAN);
    for (i=0;i<3;i++) box(29,35+i*6,16,3,0,CYAN);
    label(68,23,24,WHITE,Z_TITLE);
    box(302,17,94,34,8,gw.sim ? GOLD : CYAN);
    center(349,24,20,NAVY,gw.sim ? Z_SIM_DATA : Z_LIVE);
    label(412,23,24,WHITE,Z_BOARD);
    connection(20,gw.online?Z_NODE_ON:gw.offline?Z_NODE_OFF:Z_WAIT_A,gw.online?CYAN:GOLD);
    snprintf(buf,sizeof buf,Z_CLOUD "%s",display_cloud());
    connection(160,buf,gw.cloud?CYAN:MUTED);
    connection(335,!gw.online ? Z_NO_SIGNAL : gw.data.device_state&STATE_BIT_ARMED ? Z_ARMED : Z_DISARMED,
               !gw.online ? MUTED : gw.data.device_state&STATE_BIT_ARMED ? CYAN : GOLD);

    box(0,112,480,62,0,danger?DANGER:a?HONEY:!gw.online?LINE:MINT);
    if (previous) {
        snprintf(buf,sizeof buf,Z_STALE " %s",display_alert(gw.data.alarm_flags&15u));
        label(20,132,20,WARN,buf);
    } else if (a && (a&(a-1))) {
        static const char *const events[]={Z_FIRE,Z_GAS_ALARM,Z_PIR_ALARM,Z_TEST,Z_CARD_ALARM,Z_OFFLINE};
        buf[0]=0;
        for(i=0;i<6;i++) if (a & (1u<<i)) {
            if (buf[0]) strcat(buf," ");
            strcat(buf,events[i]);
        }
        label(18,132,20,fg,buf);
    } else {
        label(20,131,24,fg,display_alert(a));
        if (gw.muted || (gw.online && (gw.data.alarm_flags&ALARM_BIT_MUTED)))
            label(170,133,20,fg,gw.muted ? Z_MUTED : Z_MUTE_A);
    }
    gw_time(time);
    if (a && (a&(a-1))) {
        if (gw.muted || (gw.online && (gw.data.alarm_flags&ALARM_BIT_MUTED)))
            right(460,132,20,fg,gw.muted?Z_SOUND_OFF:Z_MUTE_A);
        else right(460,131,24,fg,time);
    } else {
        if (previous && gw.muted) right(351,133,20,fg,Z_MUTED);
        else right(351,133,20,fg,gw.rtc_seen?Z_SYNC:Z_CLOCK);
        right(460,131,24,fg,time);
    }
    box(0,174,480,52,0,WHITE);
    for (i=0;i<3;i++) {
        int x=80+160*(int)i;
        center(x,190,20,i==gw.page?TEAL:DIM,tabs[i]);
        if (i==gw.page) box(x-45,222,90,4,2,TEAL);
    }
}

static void sensor(int x,const char *name,const char *value,const char *unit,
                   const char *detail,uint16_t color)
{
    box(x,240,218,124,10,WHITE);
    label(x+16,253,20,DIM,name);
    label(x+16,280,44,color,value);
    right(x+200,294,24,DIM,unit);
    label(x+16,332,20,DIM,detail);
}
static void device(int x,int y,const char *name,int on,int alert)
{
    label(x,y,20,DIM,name);
    right(x+184,y,20,!gw.online?DIM:!on?INK:alert?DANGER:TEAL,
        !gw.online ? "--" : alert ? on?Z_DETECTED:Z_ABSENT : on?Z_ACTIVE:Z_STOPPED);
}
static void environment(void)
{
    const NrfDataA2B_t *d=&gw.data;
    char n[12]="--",u[10]="--",s[32];
    if (gw.online) {
        gw_temp(n,d->temp_x10); gw_temp(u,d->temp_threshold_x10);
    }
    snprintf(s,sizeof s,Z_THRESHOLD " %s " Z_UNIT,u);
    sensor(16,Z_TEMP,n,Z_UNIT,s,gw.online && d->temp_x10>=d->temp_threshold_x10?DANGER:INK);
    if (gw.online) snprintf(n,sizeof n,"%u",d->humi);
    sensor(246,Z_HUM,n,"%","0 - 100 % RH",BLUE);

    box(16,376,448,94,10,WHITE);
    label(32,389,20,DIM,Z_GAS " / ADC");
    if (gw.online) {
        snprintf(n,sizeof n,"%u",d->gas_adc);
        snprintf(s,sizeof s,Z_THRESHOLD " %u",d->gas_threshold);
    } else strcpy(s,Z_THRESHOLD " --");
    label(32,415,44,gw.online && d->gas_adc>=d->gas_threshold?DANGER:INK,n);
    right(448,390,20,INK,s);
    box(202,433,244,10,5,LINE);
    if (gw.online) {
        unsigned len=(unsigned)d->gas_adc*244/4095;
        if (len) box(202,433,len,10,len>=10?5:0,d->gas_adc>=d->gas_threshold?DANGER:AQUA);
        box(202+(unsigned)d->gas_threshold*242/4095,427,2,22,0,WARN);
    }
    box(16,482,448,88,10,WHITE);
    box(239,496,1,60,0,LINE);
    device(32,495,Z_FLAME,d->flame,1);
    device(262,495,Z_PIR,d->pir,1);
    device(32,535,Z_FAN,d->device_state&STATE_BIT_FAN_ON,0);
    device(262,535,Z_LIGHT,d->device_state&STATE_BIT_LIGHT_ON,0);
}


static void patrol(void)
{
    unsigned i;
    char s[48];
    box(16,240,448,94,10,WHITE);
    box(239,255,1,64,0,LINE);
    label(32,254,20,DIM,Z_COUNT);
    label(258,254,20,DIM,Z_CARD_SUM);
    snprintf(s,sizeof s,"%u / %u " Z_PCS,gw.count,CARD_LIMIT);
    label(32,290,24,INK,s);
    snprintf(s,sizeof s,"%lu " Z_TIMES,(unsigned long)gw.visits);
    label(258,290,24,TEAL,s);
    box(16,346,448,154,10,WHITE);
    label(32,360,20,DIM,Z_TIME);
    label(172,360,20,DIM,Z_CARD_NO " / ID");
    right(448,360,20,DIM,Z_RESULT);
    for (i=0;i<2;i++) {
        const Visit *v=gw.recent+i;
        int y=400+i*50;
        box(32,y-10,416,1,0,LINE);
        label(32,y,24,INK,*v->uid?v->time:"--:--:--");
        label(172,y,24,INK,*v->uid?v->uid:"--------");
        right(448,y,24,!*v->uid?DIM:v->ok?TEAL:DANGER,!*v->uid?"--":v->ok?Z_PASS_MINI:Z_FAIL_MINI);
    }
    box(16,512,448,58,10,WHITE);
    label(32,530,20,DIM,Z_LATEST);
    right(448,529,24,INK,*gw.uid?gw.uid:Z_EMPTY);
}
static void field(int y,const char *key,const char *value,uint16_t c)
{
    label(32,y,20,DIM,key);
    right(448,y,20,c,value);
    if (y<526) box(32,y+30,416,1,0,LINE);
}
static void devices(const DisplayHardware *hw)
{
    char s[60];
    unsigned reader=hw->reader && hw->reader!=255;
    box(16,240,448,330,10,WHITE);
    snprintf(s,sizeof s,"nRF24L01  %s",hw->rf?Z_READY:Z_NOREPLY);
    field(252,Z_RADIO,s,hw->rf?TEAL:WARN);
    snprintf(s,sizeof s,"%lu/%lu/%lu",(unsigned long)(hw->rx%10000000u),
             (unsigned long)(hw->bad%100000u),(unsigned long)(hw->txfail%100000u));
    field(293,gw.sim?Z_SIM_RX "/" Z_MISS "/" Z_FAIL_TX:Z_COUNT_RX "/" Z_MISS "/" Z_FAIL_TX,s,INK);
    snprintf(s,sizeof s,"RC522  %02X   OLED  %02X",hw->reader,hw->oled);
    field(334,Z_READER " / " Z_SCREEN,s,reader && hw->oled?TEAL:WARN);
    field(375,Z_CLOUD,display_cloud(),gw.cloud?TEAL:DIM);
    snprintf(s,sizeof s,"%s   " Z_RAM " %u/%u",gw.sd?Z_SD:Z_STORAGE_HINT,gw.log_count,LOG_COUNT);
    field(416,Z_LOG_TO,s,gw.sd?TEAL:WARN);
    field(457,Z_SECURITY,!gw.online?"--":
          (gw.data.device_state&STATE_BIT_MANUAL_ARM ?
            gw.data.device_state&STATE_BIT_ARMED ? Z_MANUAL_ARM : Z_MANUAL_DISARM :
            gw.data.device_state&STATE_BIT_ARMED ? Z_AUTO_ARM : Z_AUTO_DISARM),INK);
    snprintf(s,sizeof s,"%u / %u / %u",gw.pending,gw.data.last_cmd_ack,gw.failures);
    field(498,Z_Q " / " Z_ACK " / " Z_CMD_FAIL,s,gw.failures?WARN:INK);
    snprintf(s,sizeof s,"NT35510   %04X   480 x 800",tft_id());
    field(539,"LCD",s,TEAL);
}

static void feedback(const DisplayHardware *hw)
{
    char s[64];
    const char *action=display_action();
    uint16_t bg=MINT,c=TEAL;
    if (gw.enrolling) {
        snprintf(s,sizeof s,Z_SCAN_TIP "  %u " Z_SECOND,display_seconds(gw.enroll_start,5));
        bg=HONEY; c=WARN;
    } else if (*action) {
        int done=!gw.toast[0] && !gw.pending && gw.cmd_ok;
        int error=!strcmp(action,Z_NO_ACK)||!strcmp(action,Z_FAIL)||!strcmp(action,Z_FULL)||
            !strcmp(action,Z_TIMEOUT)||!strcmp(action,Z_NODE_OFF)||!strcmp(action,Z_QUEUE_FULL);
        if (error) { bg=PINK; c=DANGER; }
        if (gw.toast[0] && *gw.uid && (strstr(gw.toast,"CARD") || strstr(gw.toast,"PATROL") ||
            strstr(gw.toast,"ENROLLED") || strstr(gw.toast,"WHITELIST")))
            snprintf(s,sizeof s,"%s   %s",action,gw.uid);
        else if (done)
            snprintf(s,sizeof s,"%s  " Z_CMD_OK " #%u",action,gw.data.last_cmd_ack);
        else snprintf(s,sizeof s,"%s",action);
    } else if (!gw.online) {
        bg=HONEY; c=WARN;
        snprintf(s,sizeof s,"%s",gw.sim ? Z_SIM_LOST : !hw->rf ? Z_CHECK_WIRE : Z_WAIT_LINK);
    } else if (gw.page==2 && gw.last_cmd) {
        snprintf(s,sizeof s,Z_LAST_OP "   %s   %s",display_command(),gw.cmd_ok?Z_CMD_OK:Z_CMD_TIMEOUT);
        if (!gw.cmd_ok) { bg=PINK; c=DANGER; }
    } else if (gw.bypass)
        snprintf(s,sizeof s,Z_BYPASS "   " Z_UNTIL " %u " Z_SECOND,display_seconds(gw.bypass_at,gw.bypass));
    else if (gw.page==1)
        snprintf(s,sizeof s,"%s",hw->reader && hw->reader!=255?Z_IDLE_SCAN:Z_NOREPLY);
    else if (gw.page==2)
        snprintf(s,sizeof s,"%s   %s",gw.sim?Z_SIM_LINK:Z_LINK,gw.online?Z_ONLINE:Z_OFFLINE);
    else if (*gw.recent[0].uid) {
        snprintf(s,sizeof s,"%s  %s  %s",gw.recent[0].time,gw.recent[0].uid,
                 gw.recent[0].ok?Z_PASS_MINI:Z_FAIL_MINI);
        if (!gw.recent[0].ok) { bg=PINK; c=DANGER; }
    }
    else snprintf(s,sizeof s,"%s   %s",gw.sd?Z_SD:Z_RING,gw.sd?"PATROL.CSV":Z_STORAGE_HINT);
    box(16,583,448,60,10,bg);
    label(30,603,20,c,Z_NOTICE);
    box(84,603,1,20,0,c);
    label(99,603,20,c,s);
}
static void footer(void)
{
    box(0,656,480,144,0,NAVY);
    center(80,673,20,CYAN,"KEY0");
    center(240,673,20,CYAN,"KEY1");
    center(400,673,20,CYAN,"KEY2");
    box(160,673,1,50,0,MUTED); box(320,673,1,50,0,MUTED);
    center(80,703,20,WHITE,Z_PAGES);
    center(240,703,20,WHITE,gw.enrolling ? Z_CANCEL_MUTE : Z_MUTE_CLEAR);
    center(400,703,20,gw.online ? WHITE : SILVER,!gw.online?Z_UNAVAILABLE:
           (gw.data.device_state&STATE_BIT_ARMED)?Z_DISARM:Z_ARM);
    box(20,740,440,1,0,MUTED);
    label(43,758,20,CYAN,"WK_UP");
    right(438,758,20,WHITE,Z_WKINFO);
}

void lcd_update(const DisplayHardware *hw)
{
    Scene *old=scene;
    if (!lcd_idle()) return;
    scene=scene==scenes?scenes+1:scenes;
    scene->n=scene->used=0;
    top();
    if (!gw.page) environment();
    else if (gw.page==1) patrol();
    else devices(hw);
    feedback(hw);
    footer();
    commit(old);
}

