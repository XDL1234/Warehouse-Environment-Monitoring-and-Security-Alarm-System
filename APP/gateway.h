#ifndef GATEWAY_H
#define GATEWAY_H
#include "nrf_protocol.h"

#define LOG_COUNT 16
#define CSV_BYTES 112
#define CARD_LIMIT 12
#define QUEUE_SIZE 8
#define LOCAL_FIRE  1u
#define LOCAL_PIR   4u
#define LOCAL_TEST  8u
#define LOCAL_CARD 16u
#define LOCAL_LOST 32u
#define LOG_HEADER "Time,Event,CardUID,Result,Temp,Humi,GasADC,AlarmFlags\r\n"
#define ELAPSED(now,from,span) ((uint32_t)((now)-(from)) >= (uint32_t)(span))

typedef struct {
    char uid[12], time[9];
    uint8_t ok;
} Visit;

typedef struct {
    uint8_t clock[6], rtc_seen;
    uint32_t clock_ms, now, last_radio, last_reply, enroll_start;
    uint8_t online, offline, cloud, sd, sim, seen, page, enrolling;
    uint8_t local, muted, ai, last_valid, beep_count, log_count, count, ai_seen;
    uint32_t visits, beep_start, ai_value, ai_last, toast_at, log_total, reports;
    uint32_t card_start, last_face, bypass_at;
    uint8_t bypass;
    NrfDataA2B_t data;
    char uid[12], toast[22];
    Visit recent[2];
    uint8_t allow[CARD_LIMIT][4];
    char logs[LOG_COUNT][CSV_BYTES];
    uint32_t result_at;
    uint8_t last_cmd, cmd_ok, last_exempt;
    uint8_t last_seq, reply_due, failures, pending, burst;
} WarehouseState_t;

extern WarehouseState_t gw;
void gw_init(uint32_t now);
void gw_tick(uint32_t now);
int gw_receive(const NrfFrame_t *f, uint32_t now);
int gw_reply(NrfFrame_t *f, uint32_t now);
int gw_command(uint8_t code, uint8_t arg, uint8_t ai, const uint8_t *uid);
int gw_threshold(int gas, int temp, unsigned mask);
void gw_card(const uint8_t uid[4]);
int gw_ai(const char *line);
void gw_key(unsigned key);
void gw_mode(int sim);
int gw_beep(void);
unsigned gw_alarms(void);
void gw_toast(const char *text);
void gw_log(const char *event, const char *uid, const char *result);
void gw_temp(char out[10], int16_t x10);
void gw_time(char out[9]);
void gw_set_time(const uint8_t *rtc);
void gw_clock_poll(void);
void gw_event(void);
void gw_debug(const char *s);
void gw_result(uint8_t token, int success);
void gw_token(uint8_t token);
void gw_ai_reset(void);
#endif
