#ifndef ESP_CONFIG_H
#define ESP_CONFIG_H
/* Empty SSID and client ID keep boot offline. Use panel tab 03 to set
   temporary credentials via USB or generate a private boot configuration.
   Bemfa UID goes in MQTT_CLIENT_ID. Never distribute a configured binary. */
#define MQTT_PROVIDER   CLOUD_BEMFA
#define WIFI_SSID       ""
#define WIFI_PASS       ""
#define PRODUCT_KEY     ""
#define DEVICE_NAME     ""
#define MQTT_CLIENT_ID  ""
#define MQTT_USERNAME   ""
#define MQTT_PASSWD     ""
#define MQTT_HOST_URL   BEMFA_HOST
#define MQTT_PORT       BEMFA_PORT
#define MQTT_USER_GET   0
#endif
