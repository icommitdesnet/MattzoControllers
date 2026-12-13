// Replaces src/mc_lib/MattzoController_Library/MattzoController_Library.cpp for native tests:
// no WiFi, no MQTT connection, no EEPROM. Defines what the firmware expects from that library.
#pragma once
#include <Arduino.h>
#include <MattzoController_Library.h> // the real header with the declarations

bool statusLEDState = false;
int mattzoControllerId = 4711; // the id that tests address their messages to
WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

void mcLog(String msg) { fake::logs.push_back(msg.c_str()); }
void mcLog2(String msg, int) { fake::logs.push_back(msg.c_str()); }
void setupMattzoController(bool) {}
void loopMattzoController() {}
void reconnectWiFi() {}
void checkWifi() {}
