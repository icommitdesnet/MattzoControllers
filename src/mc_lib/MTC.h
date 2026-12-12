/*
 * General header file
 */

#include <MattzoController_Library.h>
/*
	Variables that must be declared in controller configuration or provided by the network configuration loader.
*/
extern const char *WIFI_SSID;
extern const char *WIFI_PASSWORD;
extern const char *MQTT_BROKER_IP;
#ifdef MLC_RUNTIME_NETWORK_CONFIG
extern int MQTT_BROKER_PORT;
extern int MQTT_KEEP_ALIVE_INTERVAL;
extern int LOGLEVEL_SERIAL;
extern int LOGLEVEL_SYSLOG;
extern bool SYSLOG_ENABLED;
#else
extern const int MQTT_BROKER_PORT;
extern const int MQTT_KEEP_ALIVE_INTERVAL;
extern const int LOGLEVEL_SERIAL;
extern const int LOGLEVEL_SYSLOG;
extern const bool SYSLOG_ENABLED;
#endif
extern const char *SYSLOG_SERVER;
#ifdef MLC_RUNTIME_NETWORK_CONFIG
extern int SYSLOG_PORT;
#else
extern const int SYSLOG_PORT;
#endif
extern const char *OTA_PASSWORD;

extern const uint8_t IR_LED_PIN;
extern const uint8_t STATUS_LED_PIN;
extern const bool STATUS_LED_PIN_INSTALLED;
extern const bool STATUS_LED_REVERSE;
extern const int STATUS_LED_POWER;
extern bool TRIGGER_EBREAK_UPON_DISCONNECT;
extern const char *MC_HOSTNAME;
extern const char *SYSLOG_APP_NAME;