// Fake MQTT client: publish() just records the message in fake::published.
#pragma once
#include "Arduino.h"

class WiFiClient {};

class PubSubClient {
public:
	PubSubClient() {}
	explicit PubSubClient(WiFiClient &) {}
	bool publish(const char *topic, const char *payload) {
		fake::published.emplace_back(topic, payload);
		return true;
	}
	bool connected() { return true; }
};
