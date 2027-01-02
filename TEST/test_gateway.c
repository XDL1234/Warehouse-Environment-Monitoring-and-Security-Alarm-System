/* Native tests use the actual production scheduler, protocol, application,
   FatFs and MQTT code. Only MCU peripherals are replaced. */
#include <assert.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>
#define main firmware_main
#include "../USER/main.c"
#undef main
#include "ff.h"
#include "ui_zh.h"
#include "diskio.h"

static unsigned checks, groups;
#define CHECK(expr) do { ++checks; if (!(expr)) { \
    fprintf(stderr,"FAIL %s:%d: %s\n", __FILE__,__LINE__,#expr); exit(1); } } while(0)
#define PASS(msg) do { puts("PASS " msg); groups++; } while (0)
#include <stdlib.h>

uint32_t g_sys_ms, SystemCoreClock=72000000;
FakeTimer test_tim4;
static char outgoing[8192], trace[32768], inbox[4][2000];
static unsigned rp[4], attempts;
void gw_debug(const char *s)
{
    if (strlen(trace)+strlen(s)<sizeof trace) strcat(trace,s);
}
void board_init(void) {}
void delay_ms(unsigned ms) { g_sys_ms+=ms; }
int key_poll(uint32_t ms) { (void)ms; return -1; }
void lamps(int a,int b,int c) { (void)a; (void)b; (void)c; }
void uart_init(uint32_t baud) { (void)baud; }
int uart_get(unsigned port)
{
    if (inbox[port][rp[port]]) return (unsigned char)inbox[port][rp[port]++];
    return -1;
}
int uart_send(unsigned port,const char *s,unsigned len)
{
    if (port!=3) return 0;
    assert(strlen(outgoing)+len < sizeof outgoing);
    strncat(outgoing,s,len);
    return 1;
}
unsigned uart_errors(unsigned p) { (void)p; return 0; }
int radio_ready(void) { return 1; }
int radio_init(void) { return 1; }
int radio_service(uint32_t now) { (void)now; return 0; }
void radio_flush(void) {}
void radio_pause(void) {}
int radio_read(NrfFrame_t *f) { (void)f; return 0; }
int radio_write(const NrfFrame_t *f,uint32_t now)
{ (void)now; (void)f; attempts++; return 1; }
int reader_poll(uint32_t now,uint8_t uid[4]) { (void)now; (void)uid; return 0; }
uint8_t reader_init(void) { return 0x92; }
int oled_init(void) { return 0x3C; }
int oled_ready(void) { return 1; }
void oled_draw(const Screen *s) { (void)s; }
void oled_pump(void) {}
static uint16_t pixels[LCD_HEIGHT][LCD_WIDTH];
static unsigned writes;
int tft_init(void) { return 1; }
uint16_t tft_id(void) { return 0x5510; }
void tft_lines(unsigned y, const uint16_t *p, unsigned n) {
    assert(n && n<=4 && y+n<=LCD_HEIGHT);
    memcpy(pixels[y],p,LCD_WIDTH*n*sizeof *p);
    writes+=n;
}

/* A small FAT16 volume, entirely in RAM. No disk image or physical drive used. */
#define SECTORS 70000
static uint8_t volume[SECTORS][512];
static int inserted, io_fail;
static void format_ram(void)
{
    uint8_t bpb[] = {0xEB,0x3C,0x90,'M','S','D','O','S','5','.','0',0,2,1,1,0,1,
                     0,2,0,32,0xF8,32,0,63,0,255,0};
    memset(volume,0,sizeof volume);
    memcpy(volume[0],bpb,sizeof bpb);
    volume[0][510]=0x55; volume[0][511]=0xAA;
    memcpy(volume[0]+54,"FAT16   ",8);
    memcpy(volume[1],"\xF8\xFF\xFF\xFF",4);
}
static void format_ram32(void)
{
    /* 70,000 sectors, 32 reserved, one 548-sector FAT, root at cluster 2. */
    const uint8_t bpb[] = {
        0xEB,0x58,0x90,'M','S','W','I','N','4','.','1',0,2,1,32,0,1,
        0,0,0,0,0xF8,0,0,63,0,255,0,0,0,0,0,
        0x70,0x11,1,0, 0x24,2,0,0, 0,0,0,0, 2,0,0,0, 1,0,6,0
    };
    memset(volume,0,sizeof volume);
    memcpy(volume[0],bpb,sizeof bpb);
    volume[0][510]=0x55; volume[0][511]=0xAA;
    memcpy(volume[0]+82,"FAT32   ",8);
    memcpy(volume[32],"\xF8\xFF\xFF\x0F\xFF\xFF\xFF\x0F\xFF\xFF\xFF\x0F",12);
}
DSTATUS disk_initialize(BYTE d) { return d || !inserted ? STA_NOINIT : 0; }
DSTATUS disk_status(BYTE d) { return disk_initialize(d); }
DRESULT disk_read(BYTE d,BYTE *b,LBA_t l,UINT n)
{
    if (d || l+n>SECTORS || !inserted) return RES_ERROR;
    memcpy(b,volume[l],n*512);
    return RES_OK;
}
DRESULT disk_write(BYTE d,const BYTE *b,LBA_t l,UINT n)
{
    if (d || l+n>SECTORS || io_fail || !inserted) return RES_ERROR;
    memcpy(volume[l],b,n*512);
    return RES_OK;
}
DRESULT disk_ioctl(BYTE d,BYTE cmd,void *b)
{ (void)b; return !d && cmd == CTRL_SYNC ? RES_OK : RES_PARERR; }

static DemoNode a;
static NrfFrame_t frame, reply;
static void sample(uint32_t t)
{
    demo_report(&a,t,&frame);
    CHECK(gw_receive(&frame,t));
}
static void answer(uint32_t t)
{
    CHECK(gw_reply(&reply,t+3));
    demo_handle(&a,t+3,&reply);
}
static void reset(void)
{
    demo_init(&a);
    gw_init(0);
    trace[0]=outgoing[0]=0;
    cloud_init(NULL);
}
static void protocol_test(void)
{
    uint8_t sn=255;
    unsigned i;
    reset();
    CHECK(sizeof frame==32 && offsetof(NrfFrame_t,checksum)==31);
    CHECK(offsetof(NrfDataA2B_t,last_cmd_ack)==20 && sizeof(NrfCtrlB2A_t)==24);
    CHECK(nrf_next_seq(&sn)==1);
    sample(0);
    CHECK(frame.seq==1 && frame.payload.raw[0]==0 && frame.payload.raw[1]==1);
    printf("A frame:");
    for (i=0;i<32;i++) printf(" %02X", ((uint8_t*)&frame)[i]);
    puts("");
    CHECK(!gw_reply(&reply,2));
    answer(0);
    CHECK(nrf_valid(&reply,3));
    for (i=0;i<32;i++) {
        ((uint8_t*)&frame)[i]^=1;
        CHECK(!gw_receive(&frame,2999));
        ((uint8_t*)&frame)[i]^=1;
    }
    gw_tick(2999); CHECK(gw.online);
    gw_tick(3000); CHECK(gw.offline && !gw.online && (gw.local&LOCAL_LOST));
    CHECK(!gw_command(CMD_FORCE_DISARM,0,0,NULL));
    sample(3500); CHECK(!gw.offline && gw.online);
    answer(3500);
    CHECK(!gw_reply(&reply,3504));
    PASS("32-byte wire format, checksum, 3 ms window, offline and recovery");
}
static void retry_test(void)
{
    unsigned i;
    uint8_t sn;
    reset();
    a.link.last_cmd_ack=1;
    sample(0);
    CHECK(gw_command(CMD_FORCE_ARM,0,0,NULL));
    CHECK(gw_reply(&reply,3));
    sn=reply.seq;
    CHECK(sn!=1);
    for (i=1;i<=3;i++) {
        sample(i*500);
        CHECK(gw_reply(&reply,i*500+3) && reply.seq==sn && reply.type==2);
    }
    sample(2000);
    CHECK(gw.failures==1 && !gw.pending);
    answer(2000);
    CHECK(reply.type==3);
    CHECK(gw_command(CMD_FORCE_DISARM,30,0,NULL));
    sample(2500); answer(2500);
    demo_handle(&a,5000,&reply);
    CHECK(a.exempt_begin==2503);
    sample(3000); CHECK(!gw.pending && gw.bypass);
    CHECK(gw_command(CMD_FORCE_DISARM,0,0,NULL));
    gw_tick(6000); CHECK(gw.pending==0 && !gw.online);
    sample(7000); answer(7000); CHECK(reply.type==3);
    PASS("stale ACK guard, three retries, idempotent A and canceled stale disarm");
}
static void time_test(void)
{
    uint8_t leap[]={28,2,28,23,59,59}, bad[]={26,2,29,1,1,1};
    reset();
    gw_init(UINT32_MAX-500);
    gw_set_time(bad); CHECK(!gw.rtc_seen);
    gw_set_time(leap);
    gw_tick(499);
    CHECK(gw.clock[1]==2 && gw.clock[2]==29 && !gw.clock[5]);
    gw_set_time(leap); CHECK(gw.clock[2]==29);
    gw_tick(1499);
    CHECK(gw.clock[5]==1 && gw.online==0);
    gw_tick(2499); CHECK(gw.offline);
    PASS("RTC validity, leap day, frozen clock, 32-bit tick rollover");
}

static void patrol_test(void)
{
    uint8_t white[4]={0xA3,0xF2,0x91,4}, black[4]={0,1,2,3};
    unsigned total;
    reset(); sample(0);
    gw_key(4); CHECK(gw.enrolling);
    gw_card(white); CHECK(!gw.enrolling && gw.count==1 && !gw.visits);
    gw_tick(100); gw_card(white); CHECK(!gw.visits);
    sample(2500); gw_card(white); CHECK(gw.visits==1 && gw.pending==1);
    CHECK(!strcmp(gw.uid,"A3F29104") && gw_beep());
    answer(2500);
    CHECK(reply.payload.b2a.param_u8==30 && !memcmp(reply.payload.b2a.card_uid,white,4));
    a.sensor_alarms=7;
    sample(3000); CHECK((gw.data.alarm_flags&7)==3 && gw.bypass==30);
    gw_card(black); CHECK(gw.last_valid==2 && (gw.local&LOCAL_CARD));
    total=gw.log_total;
    gw_tick(3100); CHECK(!gw_beep());
    gw_tick(3200); CHECK(gw_beep());
    gw_card(black); gw_card(white); CHECK(total==gw.log_total);
    gw_tick(3400); CHECK(gw_beep());
    gw_key(4); gw_tick(8400); CHECK(!gw.enrolling && !(gw.local&LOCAL_CARD));
    sample(32502); CHECK((gw.data.alarm_flags&7)==3);
    sample(32503); CHECK((gw.data.alarm_flags&7)==7 && !gw.bypass);
    PASS("enrollment, cooldown, invalid card, 30 s intrusion-only exemption");
}
static void ai_test(void)
{
    reset(); sample(0);
    CHECK(!gw_ai("$AI,FIRE,101") && !gw_ai("$AI,FIRE,1X") && !gw_ai("$AI,NONE,1"));
    CHECK(gw_ai("$AI,FIRE,95") && gw.pending==1 && (gw.local&1));
    gw_ai("$AI,FIRE,90"); CHECK(gw.pending==1);
    answer(0); CHECK(reply.payload.b2a.ai_event==1);
    gw_ai("$AI,NONE,0"); CHECK(!gw.local);
    a.data.device_state=0;
    sample(500); gw_ai("$AI,INTRUDE,89"); CHECK(!gw.pending && !(gw.local&4));
    a.data.device_state=4;
    sample(1000); gw_ai("$AI,INTRUDE,89"); CHECK(gw.pending==1 && (gw.local&4));
    gw_ai("$AI,FACE,101"); gw_ai("$AI,FACE,101");
    CHECK(gw.visits==1 && !strcmp(gw.uid,"F101"));
    gw_tick(3500); gw_ai("$AI,FACE,102");
    CHECK(gw.last_valid==2 && gw.visits==1);
    PASS("strict AI lines, fire, armed intrusion, allowed/denied face ID");
}

static void control_test(void)
{
    static const char *bad[] = {
        "{\"ClearAlarm\":1,\"TriggerAlarm\":1}", "{\"GasThreshold\":4096}",
        "{\"ArmedMode\":-1}", "{\"TempThreshold\":123.45}", "{\"GasThreshold\":1e3}",
        "{\"params\":{\"ArmedMode\":1},\"ArmedMode\":0}", "{\"ArmedMode\":0,\"ArmedMode\":1}",
        "{\"GasThreshold\":400}x","{\"x\":\"TriggerAlarm\"}", "{\"TempThreshold\":-40.1}",
        "{\"GasThreshold\":12,\"ArmedMode\":3}", "{\"ArmedMode\":01}", "{\"TriggerAlarm\":"
    };
    unsigned i;
    char buf[512];
    reset(); sample(0);
    for (i=0; i<sizeof bad/sizeof *bad; ++i) CHECK(!cloud_command(bad[i],0));
    CHECK(!gw.pending);
    CHECK(cloud_command("{\"GasThreshold\":900}",0));
    CHECK(cloud_command("{\"TempThreshold\":\"-0.5\"}",0));
    answer(0);
    sample(500); answer(500);
    sample(1000); CHECK(gw.data.gas_threshold==900 && gw.data.temp_threshold_x10==-5);
    CHECK(cloud_command("{\"ArmedMode\":0,\"TriggerAlarm\":1}",0));
    answer(1000); sample(1500); answer(1500); sample(2000);
    CHECK(!(gw.data.device_state&4) && (gw.data.alarm_flags&8));
    CHECK(cloud_command("{\"ArmedMode\":2,\"ClearAlarm\":1}",0));
    answer(2000); sample(2500); answer(2500); sample(3000);
    CHECK((gw.data.device_state&12)==4 && !(gw.data.alarm_flags&15));
    CHECK(cloud_post(buf,sizeof buf,42)>0 && strstr(buf,"\"TempThreshold\":-0.5"));
    CHECK(!cloud_post(buf,20,5));
    for (i=0;i<7;i++) CHECK(gw_command(CMD_CLEAR_ALARM,0,0,NULL));
    CHECK(!cloud_command("{\"ArmedMode\":1,\"GasThreshold\":1}",0) && gw.pending==7);
    PASS("cloud parser bounds, atomic queue admission and partial thresholds");
}

static void inject(unsigned port, const char *s)
{
    CHECK(strlen(s) < sizeof inbox[port]);
    strcpy(inbox[port],s); rp[port]=0;
}
static void esp(const char *s, const char *expected)
{
    outgoing[0]=0;
    inject(3,s);
    do { cloud_poll(); } while(inbox[3][rp[3]]);
    if (!strstr(outgoing,expected)) fprintf(stderr,"Expected [%s], got [%s] phase=%s\n",expected,outgoing,cloud_phase());
    CHECK(strstr(outgoing,expected));
}
static const CloudConfig test_cfg = {"lab,ap","test","pk","b","a|s=1,t=2|",
    "b&pk","example","host.invalid",1883,1,CLOUD_ALIYUN};

static void cloud_test(void)
{
    char down[400];
    const char *payload="{\"id\":\"19\",\"version\":\"1.0\",\"params\":{\"ArmedMode\":0}}";
    reset(); cloud_probe(); CHECK(strstr(outgoing,"AT\r\n"));
    esp("OK\r\n","AT+GMR");
    esp("AT version:test\r\nOK\r\n","AT+MQTTCONN?");
    esp("+MQTTCONN:0,0\r\nOK\r\n","");
    CHECK(!strcmp(cloud_phase(),"OFF") && !gw.cloud);
    cloud_init(&test_cfg);
    sample(1800); esp("","ATE0");
    esp("OK\r\n","CWMODE"); esp("OK\r\n","MQTTCLEAN");
    esp("ERROR\r\n","CWJAP=\"lab\\,ap\"");
    esp("WIFI CONNECTED\r\nOK\r\n","s=1\\,t=2");
    esp("OK\r\n","MQTTCONN="); esp("+MQTTCONNECTED:0,1\r\nOK\r\n","property/set");
    esp("OK\r\n","/pk/b/user/get"); esp("OK\r\n","property/post_reply");
    esp("OK\r\n","AT+MQTTPUBRAW"); CHECK(gw.cloud);
    esp("OK\r\n>","\"Temperature\":25.6");
    CHECK(strlen(outgoing)<512 && !strstr(outgoing,"\r\n"));
    esp("+MQTTPUB:OK\r\n","");
    snprintf(down,sizeof down,"+MQTTSUBRECV:0,\"/sys/pk/b/thing/service/property/set\",%u,%s\r\n",
        (unsigned)strlen(payload),payload);
    esp(down,""); esp(down,""); CHECK(gw.pending==1);
    answer(1800);
    sample(2300);
    esp("","set_reply"); esp("OK\r\n>","\"code\":200");
    esp("+MQTTPUB:OK\r\n","property/post");
    esp("OK\r\n>","\"Armed\":0");
    esp("+MQTTPUB:OK\r\n","");
    esp("+MQTTSUBRECV:0,\"/pk/b/user/get\",1,{\"TriggerAlarm\":1}\r\n","");
    CHECK(!gw.pending);
    esp("+MQTTSUBRECV:0,\"/pk/b/user/get\",18,{\"TriggerAlarm\":1}\r\n",""); CHECK(gw.pending==1);
    esp("+MQTTSUBRECV:0,\"/pk/b/user/get\",20,{\r\n\"Trigger", "");
    CHECK(gw.pending==1);
    esp("Alarm\":1}\r\n", ""); CHECK(gw.pending==2);
    esp("WIFI DISCONNECT\r\n",""); CHECK(!gw.cloud && !strcmp(cloud_phase(),"RETRY"));
    gw_tick(7299); esp("",""); CHECK(!*outgoing);
    gw_tick(7300); esp("","ATE0");
    gw_tick(9800); esp("",""); CHECK(!strcmp(cloud_phase(),"RETRY"));
    CHECK(!strstr(trace,"a|s=1") && !strstr(trace,"example"));
    PASS("mock ESP probe, escaped AT, SUB, RAW publish, set_reply, QoS replay and reconnect");
}

static void storage_test(void)
{
    unsigned i;
    char buf[2400];
    FIL file;
    UINT read;
    reset(); format_ram(); log_storage_init();
    inserted=0; log_storage_poll(0); CHECK(!gw.sd);
    for (i=0;i<20;i++) {
        char uid[12];
        snprintf(uid,sizeof uid,"A%07u",i);
        gw_log("CARD",uid,"OK");
    }
    CHECK(gw.log_count==16 && gw.log_total==20);
    inserted=1; log_storage_poll(10000); CHECK(gw.sd);
    for(i=0;i<16;i++) log_storage_poll(10001+i);
    CHECK(gw.sd);
    CHECK(f_open(&file,"0:/PATROL.CSV",FA_READ)==FR_OK);
    CHECK(f_read(&file,buf,sizeof buf-1,&read)==FR_OK);
    buf[read]=0;
    CHECK(f_close(&file)==FR_OK);
    CHECK(!strncmp(buf,LOG_HEADER,strlen(LOG_HEADER)) && !strstr(buf+1,LOG_HEADER));
    CHECK(!strstr(buf,"A0000003") && strstr(buf,"A0000004") && strstr(buf,"A0000019"));
    io_fail=1; gw_log("CARD","12345678","OK"); log_storage_poll(20000);
    CHECK(!gw.sd && gw.log_count==16);
    io_fail=0; log_storage_poll(30000); log_storage_poll(30001); CHECK(gw.sd);
    CHECK(f_open(&file,"0:/PATROL.CSV",FA_READ)==FR_OK);
    CHECK(f_read(&file,buf,sizeof buf-1,&read)==FR_OK);
    buf[read]=0;
    CHECK(strstr(buf,"12345678") && f_close(&file)==FR_OK);
    PASS("real FatFs on RAM FAT16 volume: no card, 16-event replay, sync, write failure, remount");
    reset();
    format_ram32();
    log_storage_init();
    log_storage_poll(0); CHECK(gw.sd);
    for(i=0;i<32;i++) {
        gw_log("CARD","A0000001","OK");
        log_storage_poll(i+1);
    }
    CHECK(f_open(&file,"0:/PATROL.CSV",FA_READ)==FR_OK);
    CHECK(f_read(&file,buf,sizeof buf-1,&read)==FR_OK);
    buf[read]=0;
    CHECK(strstr(buf,"A0000001") && f_close(&file)==FR_OK);
    CHECK(read==strlen(LOG_HEADER)+32*strlen(gw.logs[0]));
    CHECK(!strstr(buf+1,LOG_HEADER));
    PASS("real FatFs on RAM FAT32 volume: 32 appends across clusters, single CSV header");
}

static void debug_line(const char *cmd, uint32_t ms)
{
    inject(1,cmd); g_sys_ms=ms;
    do { gateway_pump(); } while(inbox[1][rp[1]]);
}
static void bemfa_down(const char *topic, const char *data, const char *expected)
{
    char s[600];
    snprintf(s,sizeof s,"+MQTTSUBRECV:0,\"%s\",%u,%s\r\n",topic,(unsigned)strlen(data),data);
    esp(s,expected);
}
#define FAKE_UID "f00d0000f00d0000f00d0000f00d0000"
static void begin_join(void)
{
    static const CloudConfig cfg = {"lab","private_pass","","",FAKE_UID,"","",
        BEMFA_HOST,BEMFA_PORT,0,CLOUD_BEMFA};
    reset();
    cloud_init(&cfg);
    sample(1800); esp("","ATE0");
    esp("OK\r\n","AT+SYSSTORE=0");
    esp("OK\r\n","AT+CWMODE=1");
    esp("OK\r\n","AT+MQTTCLEAN");
    esp("ERROR\r\n","AT+CWJAP=");
}
static void join_test(void)
{
    unsigned n;
    char result[64], expected[32];
    begin_join();
    gw_tick(13800); esp("","");
    CHECK(!*outgoing && !strcmp(cloud_phase(),"CWJAP"));
    esp("AT+CWJAP=\"lab\",\"private_pass\"\r\nWIFI CONNECTED\r\nWIFI GOT IP\r\nOK\r\n","AT+MQTTUSERCFG");
    CHECK(strstr(trace,"[ESP] WIFI CONNECTED") && strstr(trace,"[ESP] WIFI GOT IP"));
    CHECK(!strstr(trace,"private_pass") && !strstr(trace,FAKE_UID));
    for (n=1; n<=4; n++) {
        begin_join();
        snprintf(result,sizeof result,"+CWJAP:%u\r\nERROR\r\n",n);
        snprintf(expected,sizeof expected,"[ESP] +CWJAP:%u\r\n",n);
        esp(result,"");
        CHECK(strstr(trace,expected) && strstr(trace,"Failed at CWJAP"));
        CHECK(!*outgoing && !gw.cloud && !strcmp(cloud_phase(),"RETRY"));
    }
    begin_join();
    esp("+CWJAP:2,private_pass\r\n","");
    CHECK(!strstr(trace,"private_pass") && !strcmp(cloud_phase(),"CWJAP"));
    gw_tick(21799); esp("",""); CHECK(!*outgoing && !strcmp(cloud_phase(),"CWJAP"));
    gw_tick(21800); esp("",""); CHECK(strstr(trace,"CWJAP no reply (20s)"));
    gw_tick(26799); esp("",""); CHECK(!*outgoing && !strcmp(cloud_phase(),"RETRY"));
    gw_tick(26800); esp("","ATE0");
    esp("busy p...\r\n","");
    CHECK(!*outgoing && strstr(trace,"Module busy") && !strcmp(cloud_phase(),"RETRY"));
    PASS("ESP Wi-Fi delayed success, error 1-4, redaction, timeout, backoff and busy");
}
static void bemfa_test(void)
{
    const char *request = "{\"id\":\"101\",\"params\":{\"GasThreshold\":900}}";
    const char *setup = "BMF 6c61622c6170 70617373776f7264 " FAKE_UID "\r\n";
    CloudConfig wrong = {"lab","test","","",FAKE_UID,"","","host.invalid",9501,0,CLOUD_BEMFA};
    unsigned n;
    reset();
    cloud_init(&wrong);
    CHECK(!strcmp(cloud_phase(),"OFF"));
    CHECK(!bemfa_valid_uid("abc") && !bemfa_valid_uid(FAKE_UID ","));
    debug_line("BMF?\r\n",10);
    CHECK(strstr(trace,"[BMF] READY"));
    debug_line("BMF 00  " FAKE_UID "\r\n",11);
    debug_line("BMF 6a1  " FAKE_UID "\r\n",12);
    debug_line("BMF 41  invalid\r\n",13);
    CHECK(strstr(trace,"[BMF] INVALID") && !strcmp(cloud_phase(),"OFF"));
    inject(2,setup); g_sys_ms=50; gateway_pump(); gateway_pump();
    CHECK(!strcmp(cloud_phase(),"OFF"));
    debug_line(setup,100);
    CHECK(!strcmp(cloud_phase(),"BOOT") && !inputs[0].buf[0]);
    debug_line("BMF?\r\n",101);
    CHECK(strstr(trace,"[BMF] BUSY"));
    sample(1900); esp("","ATE0");
    esp("OK\r\n","AT+SYSSTORE=0");
    esp("OK\r\n","AT+CWMODE=1");
    esp("OK\r\n","AT+MQTTCLEAN");
    esp("ERROR\r\n","AT+CWJAP=\"lab\\,ap\",\"password\"");
    esp("WIFI GOT IP\r\nOK\r\n","AT+MQTTUSERCFG=0,1,\"" FAKE_UID "\",\"\",\"\",0,0,\"\"");
    esp("OK\r\n","AT+MQTTCONN=0,\"mqtt.bemfa.com\",9501,0");
    esp("OK\r\n","AT+MQTTSUB=0,\"whcmd\",1");
    esp("OK\r\n","AT+MQTTSUB=0,\"whstate\",0");
    esp("OK\r\n","AT+MQTTPUBRAW=0,\"whstate\",");
    CHECK(gw.cloud && !strstr(outgoing,"SUB") && !strstr(outgoing,"/sys/"));
    CHECK(sscanf(outgoing,"AT+MQTTPUBRAW=0,\"whstate\",%u",&n)==1 && strstr(outgoing,",0,0\r\n"));
    esp("OK\r\n>","\"E\":[25.6,58,412,45.0]");
    CHECK(strlen(outgoing)==n && n<=205 && strstr(outgoing,"\"NodeAOnline\":1"));
    esp("+MQTTPUB:OK\r\n","");
    CHECK(strstr(trace,"[BMF] whstate sent"));
    bemfa_down("whstate",request,""); bemfa_down("whack",request,"");
    bemfa_down("/sys/pk/b/thing/service/property/set",request,"");
    bemfa_down("whcmd","{\"GasThreshold\":900}","");
    CHECK(!gw.pending && !*outgoing);
    bemfa_down("whcmd",request,""); bemfa_down("whcmd",request,"");
    CHECK(gw.pending==1 && !*outgoing);
    answer(1900); sample(2400);
    CHECK(gw.data.gas_threshold==900 && !gw.pending);
    esp("","AT+MQTTPUBRAW=0,\"whack\",");
    esp("OK\r\n>","\"id\":\"101\",\"code\":200");
    esp("+MQTTPUB:OK\r\n","\"whstate\"");
    esp("OK\r\n>","\"GasThreshold\":900");
    esp("+MQTTPUB:OK\r\n","");
    CHECK(strstr(trace,"[BMF] whack sent"));
    bemfa_down("whcmd","{\"id\":\"102\",\"params\":{\"ArmedMode\":9}}","\"whack\"");
    esp("OK\r\n>","\"code\":400"); esp("+MQTTPUB:OK\r\n","");
    gw_tick(5400);
    bemfa_down("whcmd","{\"id\":\"103\",\"params\":{\"ArmedMode\":1}}","\"whack\"");
    esp("OK\r\n>","\"code\":503"); esp("+MQTTPUB:OK\r\n","\"whstate\"");
    esp("OK\r\n>","\"NodeAOnline\":0"); CHECK(!strstr(outgoing,"\"E\":"));
    esp("+MQTTPUB:OK\r\n","");
    esp("WIFI DISCONNECT\r\n","");
    CHECK(cloud_can_configure() && !gw.cloud);
    gw_tick(10400); esp("","ATE0"); esp("OK\r\n","SYSSTORE=0");
    esp("ERROR\r\n",""); CHECK(!*outgoing && !strcmp(cloud_phase(),"RETRY"));
    CHECK(!strstr(trace,FAKE_UID) && !strstr(trace,"password") && !strstr(trace,"70617373"));
    PASS("Bemfa USB setup, no-store, whstate, whcmd, ACK after A, errors, redaction and retry");
}

extern int receipt_next(char *out, unsigned cap);
extern void receipt_sent(unsigned n);
static void short_test(void)
{
    static const char *bad[] = {"", " ", "armedmode 0", "Arm 1", "ArmedMode", "ArmedMode=3",
        "ArmedMode 0,TriggerAlarm 1", "ArmedMode 0\nTriggerAlarm 1", "TriggerAlarm 0",
        "ClearAlarm 0", "ClearAlarm -1", "TriggerAlarm 1.0", "TriggerAlarm \"1\"",
        "GasThreshold 4096", "GasThreshold -1", "TempThreshold 125.1", "TempThreshold -40.1",
        "TempThreshold 12.34", "GasThreshold 01", "GasThreshold 1e3", "ArmedMode==1",
        "ArmedMode 1x", "CLOUD ArmedMode 1", "ALARM 1", "SIM OFF", "LastCardUID 1",
        "ClearAlarm123456789012345678901234567890", "ArmThing1", "ArmedMode -0"};
    unsigned i;
    int token;
    char buf[180], prev[32];
    reset(); sample(0);
    for (i=0; i<sizeof bad/sizeof *bad; ++i) CHECK(!bemfa_command(bad[i],0));
    CHECK(!gw.pending && !cloud_command("ArmedMode 1",0));
    CHECK(bemfa_command(" \tArmedMode0\r\n",0)); answer(0); sample(500);
    CHECK((gw.data.device_state&12)==8);
    CHECK(bemfa_command("ArmedMode = 1",0)); answer(500); sample(1000);
    CHECK((gw.data.device_state&12)==12);
    CHECK(bemfa_command("ArmedMode 2",0)); answer(1000); sample(1500);
    CHECK((gw.data.device_state&12)==4);
    CHECK(bemfa_command("TriggerAlarm 1",0)); answer(1500); sample(2000);
    CHECK(gw.data.alarm_flags&8);
    CHECK(bemfa_command("ClearAlarm1",0)); answer(2000); sample(2500);
    CHECK(!(gw.data.alarm_flags&8));
    CHECK(bemfa_command("TempThreshold:-40",0)); answer(2500); sample(3000);
    CHECK(gw.data.temp_threshold_x10==-400 && gw.data.gas_threshold==1200);
    CHECK(bemfa_command("TempThreshold 125",0)); answer(3000); sample(3500);
    CHECK(gw.data.temp_threshold_x10==1250);
    CHECK(bemfa_command("GasThreshold0",0)); answer(3500); sample(4000);
    CHECK(gw.data.gas_threshold==0);
    CHECK(bemfa_command("GasThreshold 4095",0)); answer(4000); sample(4500);
    CHECK(gw.data.gas_threshold==4095 && gw.data.temp_threshold_x10==1250);
    CHECK(!receipt_next(buf,sizeof buf));
    for (i=0;i<2;++i) {
        CHECK(bemfa_command("TempThreshold -0.5",1));
        CHECK(!receipt_next(buf,sizeof buf));
        answer(4500+500*i); sample(5000+500*i);
        token=receipt_next(buf,sizeof buf);
        CHECK(token && strstr(buf,"\"code\":200,\"data\":{\"TempThreshold\":-0.5}"));
        CHECK(!strncmp(buf,"{\"id\":\"S",8));
        if (i) CHECK(strncmp(prev,buf,16));
        else memcpy(prev,buf,16);
        receipt_sent((unsigned)token);
    }
    CHECK(bemfa_command("ArmedMode 0",1)); gw_mode(1);
    CHECK(receipt_next(buf,sizeof buf) && strstr(buf,"\"code\":504"));
    begin_join();
    esp("OK\r\n","AT+MQTTUSERCFG"); esp("OK\r\n","AT+MQTTCONN");
    esp("OK\r\n","\"whcmd\",1"); esp("OK\r\n","\"whstate\",0");
    esp("OK\r\n","\"whstate\","); esp(">","\"CardResult\":0"); esp("+MQTTPUB:OK\r\n","");
    bemfa_down("whstate","TriggerAlarm 1",""); bemfa_down("whack","ArmedMode 0","");
    CHECK(!gw.pending && !*outgoing);
    bemfa_down("whcmd","GasThreshold 900","");
    CHECK(gw.pending==1 && !*outgoing);
    answer(1800); sample(2300);
    CHECK(gw.data.gas_threshold==900 && !gw.pending);
    esp("","\"whack\""); esp(">","\"id\":\"S");
    CHECK(strstr(outgoing,"\"code\":200,\"data\":{\"GasThreshold\":900}"));
    esp("+MQTTPUB:OK\r\n","\"whstate\""); esp(">","\"GasThreshold\":900");
    esp("+MQTTPUB:OK\r\n","");
    bemfa_down("whcmd","ArmedMode 1x","\"whack\"");
    esp(">","\"code\":400,\"data\":{}"); esp("+MQTTPUB:OK\r\n","");
    CHECK(!gw.pending);
    gw_tick(5300);
    bemfa_down("whcmd","ClearAlarm 1","\"whack\"");
    esp(">","\"code\":503,\"data\":{\"ClearAlarm\":1}");
    CHECK(!gw.pending);
    reset(); debug_line("CLOUD TriggerAlarm 1\r\n",1); CHECK(!gw.pending && strstr(trace,"disabled"));
    debug_line("SIM ON\r\n",5); debug_line("STATUS\r\n",6);
    debug_line("CLOUD ArmedMode 0\r\n",10);
    CHECK(gw.pending==1 && strstr(trace,"CMD=1") && strstr(trace,"[SIM] accepted"));
    debug_line("SIM OFF\r\n",11);
    PASS("Bemfa short commands, bounds, topic isolation, serial SIM, independent ids, ACK and 400/503/504");
}

static void state_test(void)
{
    uint8_t card[4] = {0xA1,0xB2,0xC3,0xD4};
    char payload[512],first[512],check[64];
    unsigned long id = 0;
    int n;
    begin_join();
    gw_mode(1); sample(1800);
    esp("OK\r\n","AT+MQTTUSERCFG"); esp("OK\r\n","AT+MQTTCONN");
    esp("OK\r\n","\"whcmd\",1"); esp("OK\r\n","\"whstate\",0");
    esp("OK\r\n","\"whstate\","); esp("OK\r\n>","\"CardResult\":0");
    strcpy(first,outgoing);
    esp("+MQTTPUB:OK\r\n","");
    gw_key(4); gw_card(card);
    esp("","\"whstate\","); esp(">","\"LastCardUID\":\"A1B2C3D4\",\"CardResult\":0");
    esp("+MQTTPUB:OK\r\n","");
    sample(4400); gw_card(card);
    esp("","\"whstate\","); esp(">","\"LastCardUID\":\"A1B2C3D4\",\"CardResult\":1");
    CHECK(strstr(outgoing,"\"Simulation\":1") && strstr(outgoing,"\"NodeAOnline\":1"));
    CHECK(sscanf(outgoing,"{\"id\":\"%lu\"",&id)==1 && id);
    strcpy(payload,outgoing);
    /* Echoes can arrive before the ESP has finished the AT publish. */
    trace[0]=0;
    bemfa_down("whstate",first,"");
    bemfa_down("whstate","{\"id\":\"401\",\"params\":{\"TriggerAlarm\":1}}","");
    CHECK(!strstr(trace,"whstate matched") && gw.pending==1 && !gw_alarms());
    bemfa_down("whstate",payload,"");
    esp("+MQTTPUB:OK\r\n","");
    bemfa_status();
    snprintf(check,sizeof check,"RXid=%lu\r\n",id);
    CHECK(strstr(trace,"whstate matched") && strstr(trace,check));
    CHECK(strstr(trace,"CardResult=1 format=COMPACT SUB=1") && !strstr(trace,"A1B2C3D4"));
    printf("whstate id=%lu: compact %u bytes, ",id,(unsigned)strlen(payload));
    console("POST MINI");
    esp("","\"whstate\","); esp(">","\"CardResult\":1");
    CHECK(!strstr(outgoing,"\"E\":") && strlen(outgoing)<144);
    printf("mini %u bytes, ",(unsigned)strlen(outgoing));
    esp("+MQTTPUB:OK\r\n","");
    console("POST FULL");
    esp("","\"whstate\","); esp(">","\"Temperature\":25.6");
    CHECK(strstr(outgoing,"\"CardResult\":1"));
    printf("full %u bytes\n",(unsigned)strlen(outgoing));
    strcpy(payload,outgoing);
    esp("+MQTTPUB:OK\r\n","");
    bemfa_down("whstate",payload,"");
    CHECK(!*outgoing);
    console("POST COMPACT");
    esp("","\"whstate\","); esp(">","\"E\":[25.6,58,412,45.0]");
    esp("+MQTTPUB:OK\r\n","");
    gw_tick(6899); esp("",""); CHECK(!*outgoing);
    gw_tick(6900); esp("","\"whstate\","); esp(">","\"NodeAOnline\":1");
    esp("+MQTTPUB:OK\r\n","");
    gw_tick(7400); esp("","\"whstate\",");
    esp(">","\"NodeAOnline\":0");
    CHECK(!strstr(outgoing,"\"E\":") && strstr(outgoing,"\"CardResult\":1"));
    esp("+MQTTPUB:OK\r\n","");
    sample(7900); card[3]=0xD5; gw_card(card);
    esp("","\"whstate\","); esp(">","\"LastCardUID\":\"A1B2C3D5\",\"CardResult\":2");
    CHECK(strstr(outgoing,"\"AlarmFlags\":16") && strstr(outgoing,"\"NodeAOnline\":1"));
    esp("+MQTTPUB:OK\r\n","");
    gw.ai=3; gw.sd=1; gw.data.flame=gw.data.pir=1;
    gw.data.device_state=15; gw.data.humi=100; gw.data.gas_adc=gw.data.gas_threshold=4095;
    gw.data.temp_x10=gw.data.temp_threshold_x10=-32768;
    gw.data.alarm_flags=0x8F; gw.local=0x30;
    strcpy(gw.uid,"F4294967295");
    n=bemfa_post(payload,sizeof payload,UINT32_MAX,0);
    CHECK(n>0 && n<=205 && (int)strlen(payload)==n && strstr(payload,"\"IO\":127"));
    CHECK(strstr(payload,"\"E\":[-3276.8,100,4095,-3276.8]") && !bemfa_post(payload,n,1u<<31,0));
    CHECK(bemfa_post(payload,sizeof payload,UINT32_MAX,1)<144);
    begin_join(); esp("OK\r\n","MQTTUSERCFG"); esp("OK\r\n","MQTTCONN");
    esp("OK\r\n","\"whcmd\",1"); esp("OK\r\n","\"whstate\",0");
    esp("ERROR\r\n","AT+MQTTPUBRAW"); esp(">","\"NodeAOnline\":1");
    esp("+MQTTPUB:OK\r\n",""); bemfa_status();
    CHECK(gw.cloud && strstr(trace,"SUB=0 RXid=0"));
    console("SIM ON");
    esp("",""); CHECK(!*outgoing && !gw.online && !gw.offline && gw.burst);
    sample(1801);
    esp("","\"whstate\","); esp(">","\"NodeAOnline\":1");
    CHECK(strstr(outgoing,"\"Simulation\":1") && strstr(outgoing,"\"E\":[25.6"));
    esp("+MQTTPUB:OK\r\n","");
    console("SIM ON"); gw_tick(4801);
    esp("","\"whstate\","); esp(">","\"NodeAOnline\":0");
    CHECK(strstr(outgoing,"\"AlarmFlags\":32"));
    esp("+MQTTPUB:OK\r\n","");
    PASS("Bemfa compact/mini/full, card enrollment/accept/deny, echo isolation and RF recovery");
}
static void pending_snapshot(char *payload)
{
    begin_join();
    esp("OK\r\n","MQTTUSERCFG"); esp("OK\r\n","MQTTCONN");
    esp("OK\r\n","\"whcmd\",1"); esp("OK\r\n","\"whstate\",0");
    esp("OK\r\n","AT+MQTTPUBRAW=0,\"whstate\",");
    CHECK(strstr(outgoing,",0,0\r\n"));
    esp("OK\r\n>","\"NodeAOnline\":1");
    CHECK(strlen(outgoing)<512);
    strcpy(payload,outgoing);
    CHECK(gw.cloud && !strcmp(cloud_phase(),"PUB_DATA"));
}
static void publish_test(void)
{
    char payload[512];
    const char *active = "+MQTTCONN:0,6,1,\"mqtt.bemfa.com\",9501,\"\",0\r\nOK\r\n";
    const char *cmd = "{\"id\":\"990\",\"params\":{\"ArmedMode\":0}}";
    pending_snapshot(payload);
    bemfa_down("whstate",payload,"");
    sample(6800); esp("","");
    CHECK(!*outgoing && gw.cloud && !strcmp(cloud_phase(),"PUB_DATA"));
    sample(11800); esp("","");
    CHECK(!*outgoing && !strstr(trace,"Failed at"));
    esp("+MQTTPUB:FAIL\r\n","AT+MQTTCONN?");
    CHECK(gw.cloud && !strcmp(cloud_phase(),"PUB_CHECK"));
    esp(active,"");
    CHECK(!*outgoing && !strcmp(cloud_phase(),"ONLINE") && gw.cloud);
    CHECK(strstr(trace,"verified by echo") && !strstr(trace,"Failed at"));
    /* A control must still work. Its reply cannot be confirmed by whstate. */
    bemfa_down("whcmd",cmd,"");
    answer(11800);sample(12300);
    esp("","\"whack\","); esp("OK\r\n>","\"id\":\"990\",\"code\":200");
    bemfa_down("whstate",payload,"");
    esp("+MQTTPUB:FAIL\r\n","");
    CHECK(!gw.cloud && !strcmp(cloud_phase(),"RETRY") && !strstr(trace,"whack sent"));
    sample(17300);esp("","ATE0");
    esp("+MQTTPUB:FAIL\r\n+MQTTPUB:OK\r\n","");
    CHECK(!*outgoing && !strcmp(cloud_phase(),"ATE0"));
    esp("OK\r\n","AT+SYSSTORE=0");
    /* Late OK, missing OK, and an explicit disconnect are different. */
    pending_snapshot(payload);
    bemfa_down("whstate",payload,"");
    sample(11200);esp("+MQTTPUB:OK\r\n","");
    CHECK(!*outgoing && gw.cloud && !strcmp(cloud_phase(),"ONLINE"));
    pending_snapshot(payload);
    bemfa_down("whstate",payload,"");
    sample(13799);esp("",""); CHECK(!*outgoing && gw.cloud);
    sample(13800);esp("","AT+MQTTCONN?");
    esp(active,""); CHECK(gw.cloud && !strcmp(cloud_phase(),"ONLINE"));
    sample(16300);esp("","\"whstate\",");esp(">","\"CardResult\":0");
    bemfa_down("whstate",payload,""); /* previous, not current */
    sample(28300);esp("","");
    CHECK(!gw.cloud && !*outgoing && !strcmp(cloud_phase(),"RETRY"));
    pending_snapshot(payload);
    bemfa_down("whstate",payload,"");
    esp("+MQTTDISCONNECTED:0\r\n","");
    CHECK(!gw.cloud && !strcmp(cloud_phase(),"RETRY"));
    pending_snapshot(payload);
    bemfa_down("whstate",payload,"");
    esp("+MQTTPUB:FAIL\r\n","AT+MQTTCONN?");
    esp("+MQTTCONN:0,3,1,\"\",0,\"\",0\r\nOK\r\n","");
    CHECK(!gw.cloud && !strcmp(cloud_phase(),"RETRY"));
    pending_snapshot(payload);
    esp("+MQTTPUB:FAIL\r\n","");
    CHECK(!*outgoing && !gw.cloud && !strcmp(cloud_phase(),"RETRY"));
    PASS("QoS 0 status, delayed publish, echo + subscription, strict whack and stale AT result");
}
static void ui_test(void)
{
    Screen screen;
    unsigned page,i;
    reset(); g_sys_ms=0;
    debug_line("SIM ON\r\n",1); debug_line("STATUS\r\n",2);
    CHECK(gw.sim && gw.online && strstr(trace,"T=25.6"));
    debug_line("ENROLL\r\nCARD A3F29104\r\n",25);
    debug_line("CARD A3F29104\r\n",2525);
    CHECK(gw.visits==1);
    debug_line("CLOUD {\"GasThreshold\":888}\r\n",2528);
    for(g_sys_ms=2529;g_sys_ms<4700;g_sys_ms++) gateway_pump();
    CHECK(gw.data.gas_threshold==888 && gw.pending==0 && !attempts);
    for(page=0;page<3;page++) {
        gw.page=(uint8_t)page;
        ui_render(&screen);
        printf("OLED %u\n",page+1);
        for(i=0;i<8;i++) {
            CHECK(strlen(screen.line[i])<=((screen.large & (1<<i)) ? 16u:21u));
            printf("row %u width=%u\n",i,(unsigned)strlen(screen.line[i]));
        }
    }
    debug_line("ALARM 3\r\n",4700);
    debug_line("STATUS\r\n",5100);
    CHECK(gw.page==0 && (gw.data.alarm_flags&3)==3);
    ui_render(&screen); CHECK(strstr(screen.line[6],Z_FIRE_ALARM));
    debug_line("LINK 0\r\n",5104); debug_line("STATUS\r\n",8100);
    CHECK(!gw.online && gw.offline);
    debug_line("LINK 1\r\n",8200); debug_line("STATUS\r\n",8201);
    CHECK(gw.online && !gw.offline);
    debug_line("SIM OFF\r\n",8205);
    CHECK(!gw.online && !gw.sim && !gw.pending);
    CHECK(!gw.count && !gw.visits && !gw.uid[0]);
    PASS("production console, three screens, SIM link outage and RF isolation");
}
#include "screens.inc"
int main(void)
{
    protocol_test(); retry_test(); time_test(); patrol_test(); ai_test();
    control_test(); cloud_test(); join_test(); bemfa_test(); short_test(); state_test(); publish_test();
    storage_test(); ui_test(); display_test();
    printf("ALL PASSED: %u groups, %u checks\n",groups,checks);
    return 0;
}
