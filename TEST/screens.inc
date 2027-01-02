/* Capture the actual RGB565 LCD and SSD1306 page buffers from production code. */
static void dump_display(const char *name)
{
    char path[128];
    unsigned x,y,passes=0;
    Screen screen;
    uint8_t small[8][128];
    DisplayHardware hw={264,0,0,1,0x18,0x3C,1};
    ui_render(&screen);
    for (y=0;y<8;y++) {
        CHECK(strlen(screen.line[y])<=((screen.large&(1u<<y))?16u:21u));
        if (screen.large&(1u<<y)) CHECK(y<7 && !screen.line[y+1][0]);
    }
    oled_pixels(&screen,small);
    writes=0;
    lcd_update(&hw);
    while (!lcd_idle() && passes++<410) lcd_pump();
    CHECK(lcd_idle() && writes<=800);
    if (name) {
        FILE *file;
        snprintf(path,sizeof path,"OBJ/ui/%s.rgb",name);
        file=fopen(path,"wb"); CHECK(file!=NULL);
        for(y=0;y<LCD_HEIGHT;y++) for(x=0;x<LCD_WIDTH;x++) {
            uint16_t v=pixels[y][x];
            fputc((v>>11)*255/31,file); fputc(((v>>5)&63)*255/63,file); fputc((v&31)*255/31,file);
        }
        fclose(file);
        snprintf(path,sizeof path,"OBJ/ui/%s.mono",name);
        file=fopen(path,"wb"); CHECK(file!=NULL);
        for(y=0;y<64;y++) for(x=0;x<128;x++) fputc(small[y/8][x]&(1u<<(y%8)) ? 255 : 0,file);
        fclose(file);
    }
}
static void display_test(void)
{
    unsigned i;
    static const uint8_t card[]={0xA3,0xF2,0x91,0x04},other[]={0x81,0x20,0xB4,0xEF};
    reset();
    dump_display("boot"); CHECK(writes==800);
    dump_display(NULL); CHECK(writes==0);
    gw_tick(3100); dump_display("offline");
    gw_key(1); dump_display("silent");
    debug_line("SIM ON\r\n",3300);
    for (g_sys_ms=3301;g_sys_ms<6300;g_sys_ms++) gateway_pump();
    gw.cloud=1; dump_display("home");
    gw_tick(6400); dump_display(NULL); CHECK(writes==0);
    gw_tick(7500); dump_display(NULL); CHECK(writes>0 && writes<100);
    gw_key(4); dump_display("enroll");
    gw_card(card); dump_display("added");
    gw.last_radio=10100; gw_tick(10100); gw_card(card);
    dump_display("pass");
    /* Exercise the actual simulated command queue: a patrol bypass keeps armed=1. */
    for (g_sys_ms=10101;g_sys_ms<12500;g_sys_ms++) gateway_pump();
    CHECK(gw.last_exempt && gw.cmd_ok && gw.bypass && !gw.pending);
    CHECK(!strcmp(display_action(),Z_BYPASS) && (gw.data.device_state&STATE_BIT_ARMED));
    dump_display("exempt");
    gw_card(other); dump_display("denied");
    gw_key(0); dump_display("patrol-alert");
    gw_key(0); dump_display("devices-alert");
    for (g_sys_ms=12500;g_sys_ms<18100;g_sys_ms++) gateway_pump();
    gw.page=1; dump_display("patrol");
    gw.page=2; dump_display("devices");
    gw_key(2);
    for (g_sys_ms=18100;g_sys_ms<19700;g_sys_ms++) gateway_pump();
    CHECK(!gw.last_exempt && !gw.bypass && gw.cmd_ok && !strcmp(display_action(),Z_DISARM_CMD));
    gw_key(2);
    for (g_sys_ms=19700;g_sys_ms<24700;g_sys_ms++) gateway_pump();
    CHECK(gw.data.device_state&STATE_BIT_ARMED);
    gw.page=0; gw.local=0; gw.data.alarm_flags=7; gw.data.flame=gw.data.pir=1;
    gw.data.temp_x10=519; gw.data.gas_adc=2140; gw.data.device_state|=STATE_BIT_FAN_ON;
    gw.online=1; gw.offline=0; gw.pending=0;
    dump_display("alarm");
    gw_key(4); dump_display("alarm-enroll");
    gw.data.temp_x10=-32768; gw.data.temp_threshold_x10=-32768;
    gw.data.humi=100; gw.data.gas_adc=4095; gw.data.gas_threshold=4095;
    gw.enrolling=0; gw.toast[0]=0; gw.last_cmd=0;
    gw.visits=4294967295u; gw.muted=1; gw.count=12;
    for (i=0;i<3;i++) { gw.page=(uint8_t)i; dump_display(NULL); }
    for (i=0;i<32;i++) { gw.local=(uint8_t)i; dump_display(NULL); }
    gw.page=0; gw.online=0; gw.offline=1; gw.local=LOCAL_LOST; gw.data.alarm_flags=ALARM_BIT_FIRE;
    dump_display("last-alarm");
    gw.local=0; gw.online=1; gw.offline=0; gw.page=0; gw.data.alarm_flags=0;
    gw_key(4); gw.last_radio=gw.now+5100; gw_tick(gw.now+5100); dump_display(NULL);
    CHECK(!gw.enrolling && !strcmp(display_action(),Z_TIMEOUT));
    status(); CHECK(strstr(trace,"[UI] LCD=5510") && strstr(trace,"Page=1"));
    CHECK(rx_ok>0); console("SIM OFF"); CHECK(rx_ok==0 && gw.sim==0);
    PASS("LCD partial bands, Chinese OLED widths, keys, all alarms, enrollment and status telemetry");
}
