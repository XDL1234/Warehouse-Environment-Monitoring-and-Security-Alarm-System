#ifndef ESP_ALIYUN_H
#define ESP_ALIYUN_H
#include <stdint.h>
enum { CLOUD_ALIYUN = 0, CLOUD_BEMFA = 1 };
#define BEMFA_HOST "mqtt.bemfa.com"
#define BEMFA_PORT 9501u
typedef struct {
    const char *ssid, *password, *pk, *device, *client, *username, *signature, *host;
    unsigned port;
    int custom;
    unsigned provider;
} CloudConfig;
void cloud_init(const CloudConfig *cfg);
int cloud_can_configure(void);
int bemfa_valid_uid(const char *value);
void cloud_poll(void);
void cloud_probe(void);
const char *cloud_phase(void);
int bemfa_command(const char *line, int via_mqtt);
int cloud_command(const char *json, int system_topic);
int cloud_post(char *buf, unsigned size, uint32_t id);
enum { BMF_COMPACT, BMF_MINI, BMF_FULL };
int bemfa_post(char *buf, unsigned size, uint32_t id, int brief);
void bemfa_status(void);
void bemfa_format(unsigned format);
#endif
