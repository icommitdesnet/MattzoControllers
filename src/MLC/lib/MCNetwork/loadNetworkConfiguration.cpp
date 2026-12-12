#include <Arduino.h>
#include <ArduinoJson.h>
#include <memory>
#include <Syslog.h>
#include <string.h>

#include "MCFS.h"
#include "loadNetworkConfiguration.h"

namespace {
bool readRequiredString(JsonObjectConst object, const char *key, std::string &value)
{
	const char *stringValue = object[key].as<const char *>();
	if (stringValue == nullptr || stringValue[0] == '\0') {
		Serial.printf("Network config: missing or empty \"%s\".\n", key);
		return false;
	}
	value = stringValue;
	return true;
}

bool readLogLevel(JsonObjectConst logging, MCLoggingConfiguration &config)
{
	const char *configuredLevel = logging["min_level"] | "info";
	config.MinLevel = configuredLevel;
	if (strcmp(configuredLevel, "debug") == 0) {
		config.Serial->min_level = LOG_DEBUG;
	} else if (strcmp(configuredLevel, "info") == 0) {
		config.Serial->min_level = LOG_INFO;
	} else if (strcmp(configuredLevel, "warning") == 0) {
		config.Serial->min_level = LOG_WARNING;
	} else if (strcmp(configuredLevel, "error") == 0) {
		config.Serial->min_level = LOG_ERR;
	} else if (strcmp(configuredLevel, "fatal") == 0) {
		config.Serial->min_level = LOG_CRIT;
	} else {
		Serial.printf("Network config: unknown logging.min_level \"%s\".\n", configuredLevel);
		return false;
	}
	config.mask = ((1 << (config.Serial->min_level + 1)) - 1);
	config.SysLog->mask = config.mask;
	return true;
}
}

MCNetworkConfiguration *loadNetworkConfiguration(const char *configFilePath)
{
	if (!CONFIGFS.begin()) {
		Serial.println("Network config: failed to mount filesystem.");
		return nullptr;
	}

	File configFile = CONFIGFS.open(configFilePath, "r");
	if (!configFile) {
		Serial.printf("Network config: failed to open %s.\n", configFilePath);
		return nullptr;
	}

	JsonDocument document;
	DeserializationError error = deserializeJson(document, configFile);
	configFile.close();
	if (error) {
		Serial.printf("Network config: failed to parse %s: %s.\n", configFilePath, error.c_str());
		return nullptr;
	}

	JsonObjectConst network = document["network"].as<JsonObjectConst>();
	JsonObjectConst wifi = document["wifi"].as<JsonObjectConst>();
	JsonObjectConst mqtt = document["mqtt"].as<JsonObjectConst>();
	JsonObjectConst logging = document["logging"].as<JsonObjectConst>();
	if (network.isNull() || wifi.isNull() || mqtt.isNull() || logging.isNull()) {
		Serial.println("Network config: required network, wifi, mqtt, or logging section is missing.");
		return nullptr;
	}

	std::unique_ptr<MCNetworkConfiguration> config(new MCNetworkConfiguration());
	std::unique_ptr<MCLoggingConfiguration> loggingConfig(new MCLoggingConfiguration());
	std::unique_ptr<MCLoggingSerialConfiguration> serialConfig(new MCLoggingSerialConfiguration());
	std::unique_ptr<MCLoggingSyslogConfiguration> syslogConfig(new MCLoggingSyslogConfiguration());
	std::unique_ptr<MCWiFiConfiguration> wifiConfig(new MCWiFiConfiguration());
	std::unique_ptr<MCMQTTConfiguration> mqttConfig(new MCMQTTConfiguration());
	config->Logging = loggingConfig.get();
	config->Logging->Serial = serialConfig.get();
	config->Logging->SysLog = syslogConfig.get();
	config->WiFi = wifiConfig.get();
	config->MQTT = mqttConfig.get();

	if (!readRequiredString(network, "otaPassword", config->otaPassword) ||
		!readRequiredString(wifi, "SSID", config->WiFi->SSID) ||
		!readRequiredString(wifi, "password", config->WiFi->password) ||
		!readRequiredString(mqtt, "broker", config->MQTT->ServerAddress) ||
		!readLogLevel(logging, *config->Logging)) {
		return nullptr;
	}

	config->networkType = network["type"] | "wifi";
	config->hostname = network["hostname"] | "";
	if (config->networkType == "wireless") {
		config->networkType = "wifi";
	}
	if (config->networkType != "wifi") {
		Serial.printf("Network config: unsupported network type \"%s\".\n", config->networkType.c_str());
		return nullptr;
	}

	const int mqttPort = mqtt["port"] | 1883;
	const int mqttKeepAlive = mqtt["keepalive"] | 10;
	const int mqttPing = mqtt["ping"] | 0;
	if (mqttPort < 1 || mqttPort > 65535 ||
		mqttKeepAlive < 0 || mqttKeepAlive > 65535 ||
		mqttPing < 0 || mqttPing > 65535) {
		Serial.println("Network config: MQTT port or keepalive is out of range.");
		return nullptr;
	}
	config->MQTT->ServerPort = mqttPort;
	config->MQTT->KeepAlive = mqttKeepAlive;
	config->MQTT->Ping = mqttPing;

	JsonObjectConst syslog = logging["syslog"].as<JsonObjectConst>();
	config->Logging->Serial->Enabled = logging["serial"]["enabled"] | true;
	config->Logging->SysLog->Enabled = syslog["enabled"] | false;
	const int syslogPort = syslog["port"] | 514;
	if (syslogPort < 1 || syslogPort > 65535) {
		Serial.println("Network config: syslog port is out of range.");
		return nullptr;
	}
	config->Logging->SysLog->ServerPort = syslogPort;
	config->Logging->SysLog->ServerAddress = syslog["server"] | "";
	if (config->Logging->SysLog->ServerAddress.empty()) {
		config->Logging->SysLog->ServerAddress = config->MQTT->ServerAddress;
	}
	config->Logging->SysLog->AppName = syslog["appname"] | "";

	config->WiFi->otaPassword = wifi["otaPassword"] | "";
	config->WiFi->hostname = wifi["hostname"] | "";
	config->MQTT->SubscriberName = nullptr;

	loggingConfig.release();
	serialConfig.release();
	syslogConfig.release();
	wifiConfig.release();
	mqttConfig.release();
	return config.release();
}
