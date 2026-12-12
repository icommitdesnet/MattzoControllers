#include <Arduino.h>
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESP8266WiFi.h>
#include <ESPAsyncWebServer.h>

#include <Servo.h>
#include <memory>

#include "ConfigurationPortal.h"
#include "MCFS.h"
#include "MLC.h"
#include "loadControllerConfiguration.h"
#include "loadNetworkConfiguration.h"

namespace {
constexpr char NETWORK_CONFIG_PATH[] = "/config/network_config.json";
constexpr char TEMP_CONFIG_PATH[] = "/config/network_config.tmp";
constexpr char NETWORK_CONFIG_UPLOAD_TEMP_PATH[] = "/config/network_config.upload.tmp";
constexpr char BACKUP_CONFIG_PATH[] = "/config/network_config.bak";
constexpr char CONTROLLER_CONFIG_PATH[] = "/config/controller_config.json";
constexpr char CONTROLLER_CONFIG_TEMP_PATH[] = "/config/controller_config.tmp";
constexpr char CONTROLLER_CONFIG_BACKUP_PATH[] = "/config/controller_config.bak";
constexpr char CONTROLLER_CONFIG_SCRIPT_PATH[] = "/web/controller_config.js";
constexpr char ABOUT_SCRIPT_PATH[] = "/web/about.js";
constexpr char FRAMEWORK_TEMPLATE_PATH[] = "/web/framework.html";
constexpr char NETWORK_CONFIG_TEMPLATE_PATH[] = "/web/network_config.html";
constexpr char CONTROLLER_CONFIG_TEMPLATE_PATH[] = "/web/controller_config.html";
constexpr char IMPORT_EXPORT_TEMPLATE_PATH[] = "/web/import_export.html";
constexpr char ABOUT_TEMPLATE_PATH[] = "/web/about.html";
constexpr char FRAMEWORK_STYLESHEET_PATH[] = "/web/framework.css";
constexpr char FRAMEWORK_SCRIPT_PATH[] = "/web/framework.js";
constexpr char BRAND_IMAGE_PATH[] = "/web/mattze_head.jpg";
constexpr char FAVICON_PATH[] = "/favicon.ico";
constexpr char FAVICON_ASSET_PATH[] = "/web/favicon.ico";
constexpr char SETUP_AP_PASSWORD[] = "MattzoSetup";
constexpr uint16_t DNS_PORT = 53;
constexpr size_t MAX_NETWORK_CONFIG_BYTES = 8192;
constexpr size_t MAX_CONTROLLER_CONFIG_BYTES = 20000;

constexpr char EMPTY_CONTROLLER_CONFIG[] PROGMEM =
	R"json({"settings":{"remoteSensorsEnabled":false,"triggerEmergencyBrakeOnDisconnect":true},"ports":{"servos":[],"motors":[],"leds":[],"sensors":[]},"switches":[],"signals":[],"levelCrossing":{"enabled":false,"rocRailPort":-1,"numTracks":0,"boomBarriers":[],"bbClosingPeriod_ms":2500,"bbClosingDelayPrimary_ms":0,"bbClosingDelaySecondary_ms":0,"bbOpeningPeriod_ms":2500,"lights":[],"sensorIndexBoomsClosed":-1,"sensorIndexBoomsOpened":-1,"sensorIndexFlipSwitch":-1,"autonomousModeEnabled":false,"trackReleaseTimeout_ms":30000,"sensors":[]},"bridge":{"enabled":false,"rocRailPort":-1,"signalRiverStop":-1,"signalRiverPrep":-1,"signalRiverGo":-1,"signalBlinkLight":-1,"sensorFullyDown":-1,"sensorFullyUp":-1,"leaves":[]},"speedometer":{"enabled":false,"speedUnit":0,"lengthUnit":0,"sensorIndex":[0,1],"distance_mm":792,"timeOut_ms":3000,"timeBetweenMeasurements_ms":3000,"timeToShowResults_ms":5000}})json";

DNSServer dnsServer;
AsyncWebServer webServer(80);
File networkConfigUploadFile;
AsyncClient *networkConfigUploadClient = nullptr;
size_t networkConfigUploadExpected = 0;
size_t networkConfigUploadWritten = 0;
uint32_t networkConfigUploadLastActivity_ms = 0;
bool networkConfigUploadFailed = false;
File controllerConfigUploadFile;
AsyncClient *controllerConfigUploadClient = nullptr;
size_t controllerConfigUploadExpected = 0;
size_t controllerConfigUploadWritten = 0;
uint32_t controllerConfigUploadLastActivity_ms = 0;
bool controllerConfigUploadFailed = false;
bool portalStarted = false;
volatile bool restartRequested = false;
volatile uint32_t restartAt_ms = 0;
const MCNetworkConfiguration *portalConfig = nullptr;
int portalControllerId = -1;

String htmlEscape(const std::string &value)
{
	String escaped;
	escaped.reserve(value.length() + 16);
	for (char character : value) {
		switch (character) {
		case '&':
			escaped += F("&amp;");
			break;
		case '<':
			escaped += F("&lt;");
			break;
		case '>':
			escaped += F("&gt;");
			break;
		case '"':
			escaped += F("&quot;");
			break;
		case '\'':
			escaped += F("&#39;");
			break;
		default:
			escaped += character;
			break;
		}
	}
	return escaped;
}

void sendPage(AsyncWebServerRequest *request, const String &title, const String &body, int statusCode = 200)
{
	File templateFile = CONFIGFS.open(FRAMEWORK_TEMPLATE_PATH, "r");
	if (!templateFile) {
		request->send(500, "text/plain", "Missing web/framework.html.");
		return;
	}
	String html = templateFile.readString();
	templateFile.close();
	if (html.indexOf("{{TITLE}}") < 0 || html.indexOf("{{BODY}}") < 0) {
		request->send(500, "text/plain", "Invalid web/framework.html template.");
		return;
	}
	html.replace("{{TITLE}}", title);
	html.replace("{{BODY}}", body);

	AsyncWebServerResponse *response = request->beginResponse(statusCode, "text/html; charset=utf-8", html);
	response->addHeader("Cache-Control", "no-store");
	request->send(response);
}

bool readWebTemplate(const char *path, String &content)
{
	File templateFile = CONFIGFS.open(path, "r");
	if (!templateFile) {
		return false;
	}
	content = templateFile.readString();
	templateFile.close();
	return true;
}

void sendWebTemplatePage(AsyncWebServerRequest *request, const String &title, const char *path)
{
	String body;
	if (!readWebTemplate(path, body)) {
		request->send(500, "text/plain", "Missing web page template. Upload the LittleFS filesystem.");
		return;
	}
	sendPage(request, title, body);
}

void replaceHtmlPlaceholder(String &html, const char *placeholder, const String &value)
{
	html.replace(placeholder, value);
}

void sendConfigurationForm(AsyncWebServerRequest *request)
{
	const MCNetworkConfiguration *config = portalConfig;

	const std::string empty;
	const MCWiFiConfiguration *wifi = config ? config->WiFi : nullptr;
	const MCMQTTConfiguration *mqtt = config ? config->MQTT : nullptr;
	const MCLoggingConfiguration *logging = config ? config->Logging : nullptr;
	const MCLoggingSyslogConfiguration *syslog = logging ? logging->SysLog : nullptr;

	String body;
	if (!readWebTemplate(NETWORK_CONFIG_TEMPLATE_PATH, body)) {
		request->send(500, "text/plain", "Missing web/network_config.html. Upload the LittleFS filesystem.");
		return;
	}

	replaceHtmlPlaceholder(body, "{{HOSTNAME}}", htmlEscape(config ? config->hostname : empty));
	replaceHtmlPlaceholder(body, "{{OTA_PASSWORD}}", htmlEscape(config ? config->otaPassword : empty));
	replaceHtmlPlaceholder(body, "{{WIFI_SSID}}", htmlEscape(wifi ? wifi->SSID : empty));
	replaceHtmlPlaceholder(body, "{{WIFI_PASSWORD}}", htmlEscape(wifi ? wifi->password : empty));
	replaceHtmlPlaceholder(body, "{{MQTT_BROKER}}", htmlEscape(mqtt ? mqtt->ServerAddress : empty));
	replaceHtmlPlaceholder(body, "{{MQTT_PORT}}", String(mqtt ? mqtt->ServerPort : 1883));
	replaceHtmlPlaceholder(body, "{{KEEPALIVE}}", String(mqtt ? mqtt->KeepAlive : 10));
	replaceHtmlPlaceholder(body, "{{PING}}", String(mqtt ? mqtt->Ping : 0));
	replaceHtmlPlaceholder(body, "{{SYSLOG_SERVER}}", htmlEscape(syslog ? syslog->ServerAddress : empty));
	replaceHtmlPlaceholder(body, "{{SYSLOG_PORT}}", String(syslog ? syslog->ServerPort : 514));
	replaceHtmlPlaceholder(body, "{{SYSLOG_APPNAME}}", htmlEscape(syslog ? syslog->AppName : empty));
	replaceHtmlPlaceholder(body, "{{LEVEL_DEBUG}}", logging && logging->MinLevel == "debug" ? "selected" : "");
	replaceHtmlPlaceholder(body, "{{LEVEL_INFO}}", !logging || logging->MinLevel == "info" ? "selected" : "");
	replaceHtmlPlaceholder(body, "{{LEVEL_WARNING}}", logging && logging->MinLevel == "warning" ? "selected" : "");
	replaceHtmlPlaceholder(body, "{{LEVEL_ERROR}}", logging && logging->MinLevel == "error" ? "selected" : "");
	replaceHtmlPlaceholder(body, "{{LEVEL_FATAL}}", logging && logging->MinLevel == "fatal" ? "selected" : "");
	replaceHtmlPlaceholder(body, "{{SERIAL_ENABLED}}", !logging || !logging->Serial || logging->Serial->Enabled ? "checked" : "");
	replaceHtmlPlaceholder(body, "{{SYSLOG_ENABLED}}", syslog && syslog->Enabled ? "checked" : "");
	sendPage(request, F("MLC network setup"), body);
}

bool requestCameFromAllowedNetwork(AsyncWebServerRequest *request)
{
	if (request->client() == nullptr) {
		return false;
	}

	const IPAddress localIP = request->client()->localIP();
	return localIP == WiFi.softAPIP() ||
		(WiFi.status() == WL_CONNECTED && localIP == WiFi.localIP());
}

void rejectRequest(AsyncWebServerRequest *request)
{
	AsyncWebServerResponse *response = request->beginResponse(403, "text/plain", "Connect to the MLC setup AP or controller WiFi network.");
	response->addHeader("Cache-Control", "no-store");
	request->send(response);
}

void handleConfigurationForm(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}
	sendConfigurationForm(request);
}

void handleControllerConfigurationEditor(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}
	sendWebTemplatePage(request, F("MLC controller configuration"), CONTROLLER_CONFIG_TEMPLATE_PATH);
}

void handleImportExport(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}
	sendWebTemplatePage(request, F("Import / export"), IMPORT_EXPORT_TEMPLATE_PATH);
}

void handleAboutPage(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}
	sendWebTemplatePage(request, F("About"), ABOUT_TEMPLATE_PATH);
}

void handleAboutData(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}

	JsonDocument document;
	document["controllerId"] = portalControllerId;
	document["firmwareBuild"] = firmwareBuildTimestamp;

	JsonObject hardware = document["hardware"].to<JsonObject>();
	JsonObject pca9685 = hardware["pca9685"].to<JsonObject>();
	pca9685["enabled"] = controllerHardwareConfiguration.usePCA9685;
	pca9685["boards"] = controllerHardwareConfiguration.numberOfPCA9685s;
	pca9685["oePinInstalled"] = controllerHardwareConfiguration.pca9685OePinInstalled;
	pca9685["oePin"] = controllerHardwareConfiguration.pca9685OePin;
	JsonObject mcp23017 = hardware["mcp23017"].to<JsonObject>();
	mcp23017["enabled"] = controllerHardwareConfiguration.useMCP23017;
	mcp23017["boards"] = controllerHardwareConfiguration.numberOfMCP23017s;
	hardware["u8g2Display"] = controllerHardwareConfiguration.useU8g2;
	JsonObject statusLed = hardware["statusLed"].to<JsonObject>();
	statusLed["installed"] = controllerHardwareConfiguration.statusLedInstalled;
	statusLed["pin"] = controllerHardwareConfiguration.statusLedPin;
	statusLed["reversed"] = controllerHardwareConfiguration.statusLedReverse;
	statusLed["power"] = controllerHardwareConfiguration.statusLedPower;

	JsonObject limits = document["limits"].to<JsonObject>();
	limits["servos"] = MAX_NUM_SERVOS;
	limits["motors"] = MAX_NUM_MOTORS;
	limits["leds"] = MAX_NUM_LEDS;
	limits["sensors"] = MAX_NUM_SENSORS;
	limits["switches"] = MAX_NUM_SWITCHES;
	limits["signals"] = MAX_NUM_SIGNALS;
	limits["signalAspects"] = MAX_NUM_SIGNAL_ASPECTS;
	limits["signalLeds"] = MAX_NUM_SIGNAL_LEDS;
	limits["signalServos"] = MAX_NUM_SIGNAL_SERVOS;
	limits["levelCrossingBoomBarriers"] = MAX_LC_NUM_BOOM_BARRIERS;
	limits["levelCrossingLeds"] = MAX_LC_NUM_LEDS;
	limits["levelCrossingSensors"] = MAX_LC_NUM_SENSORS;
	limits["levelCrossingTracks"] = MAX_LC_NUM_TRACKS;
	limits["bridgeLeaves"] = MAX_NUM_BASCULE_BRIDGE_LEAFS;

	String responseBody;
	serializeJson(document, responseBody);
	AsyncWebServerResponse *response = request->beginResponse(200, "application/json", responseBody);
	response->addHeader("Cache-Control", "no-store");
	request->send(response);
}

void serveWebAsset(AsyncWebServerRequest *request, const char *path, const char *contentType,
				   const char *cacheControl = nullptr)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}
	if (!CONFIGFS.exists(path)) {
		request->send(404, "text/plain", "Missing web asset. Upload the LittleFS filesystem.");
		return;
	}
	if (cacheControl != nullptr) {
		AsyncWebServerResponse *response = request->beginResponse(CONFIGFS, path, contentType);
		response->addHeader("Cache-Control", cacheControl);
		request->send(response);
		return;
	}
	request->send(CONFIGFS, path, contentType);
}

void serveControllerConfigScript(AsyncWebServerRequest *request)
{
	serveWebAsset(request, CONTROLLER_CONFIG_SCRIPT_PATH, "application/javascript");
}

void serveAboutScript(AsyncWebServerRequest *request)
{
	serveWebAsset(request, ABOUT_SCRIPT_PATH, "application/javascript", "no-store");
}

void serveFrameworkStylesheet(AsyncWebServerRequest *request)
{
	serveWebAsset(request, FRAMEWORK_STYLESHEET_PATH, "text/css", "private, max-age=3600");
}

void serveFrameworkScript(AsyncWebServerRequest *request)
{
	serveWebAsset(request, FRAMEWORK_SCRIPT_PATH, "application/javascript", "private, max-age=3600");
}

void serveBrandImage(AsyncWebServerRequest *request)
{
	serveWebAsset(request, BRAND_IMAGE_PATH, "image/jpeg", "private, max-age=2592000");
}

void serveFavicon(AsyncWebServerRequest *request)
{
	serveWebAsset(request, FAVICON_ASSET_PATH, "image/x-icon", "private, max-age=2592000");
}

void downloadConfiguration(AsyncWebServerRequest *request, const char *path, const char *filename)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}
	if (!CONFIGFS.exists(path)) {
		request->send(404, "text/plain", "Configuration file not found.");
		return;
	}
	AsyncWebServerResponse *response = request->beginResponse(CONFIGFS, path, "application/json");
	response->addHeader("Content-Disposition", String("attachment; filename=\"") + filename + '"');
	response->addHeader("Cache-Control", "no-store");
	request->send(response);
}

void downloadNetworkConfiguration(AsyncWebServerRequest *request)
{
	downloadConfiguration(request, NETWORK_CONFIG_PATH, "network_config.json");
}

void downloadControllerConfiguration(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}
	if (CONFIGFS.exists(CONTROLLER_CONFIG_PATH)) {
		downloadConfiguration(request, CONTROLLER_CONFIG_PATH, "controller_config.json");
		return;
	}
	AsyncWebServerResponse *response = request->beginResponse(
		200, "application/json", String(FPSTR(EMPTY_CONTROLLER_CONFIG)));
	response->addHeader("Content-Disposition", "attachment; filename=\"controller_config.json\"");
	response->addHeader("Cache-Control", "no-store");
	request->send(response);
}

void serveControllerConfiguration(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}
	if (CONFIGFS.exists(CONTROLLER_CONFIG_PATH)) {
		request->send(CONFIGFS, CONTROLLER_CONFIG_PATH, "application/json");
		return;
	}
	request->send(200, "application/json", EMPTY_CONTROLLER_CONFIG);
}

void resetControllerConfigUpload()
{
	if (controllerConfigUploadFile) {
		controllerConfigUploadFile.close();
	}
	controllerConfigUploadClient = nullptr;
	controllerConfigUploadExpected = 0;
	controllerConfigUploadWritten = 0;
	controllerConfigUploadLastActivity_ms = 0;
	controllerConfigUploadFailed = false;
}

void resetNetworkConfigUpload()
{
	if (networkConfigUploadFile) {
		networkConfigUploadFile.close();
	}
	networkConfigUploadClient = nullptr;
	networkConfigUploadExpected = 0;
	networkConfigUploadWritten = 0;
	networkConfigUploadLastActivity_ms = 0;
	networkConfigUploadFailed = false;
}

void receiveNetworkConfigurationBody(AsyncWebServerRequest *request, uint8_t *data, size_t length, size_t index, size_t total)
{
	if (!requestCameFromAllowedNetwork(request)) {
		return;
	}

	if (index == 0) {
		if (networkConfigUploadClient != nullptr) {
			networkConfigUploadFailed = true;
			return;
		}
		networkConfigUploadClient = request->client();
		networkConfigUploadExpected = total;
		networkConfigUploadWritten = 0;
		networkConfigUploadLastActivity_ms = millis();
		networkConfigUploadFailed = total == 0 || total > MAX_NETWORK_CONFIG_BYTES || !CONFIGFS.begin();
		if (!networkConfigUploadFailed) {
			CONFIGFS.remove(NETWORK_CONFIG_UPLOAD_TEMP_PATH);
			networkConfigUploadFile = CONFIGFS.open(NETWORK_CONFIG_UPLOAD_TEMP_PATH, "w");
			networkConfigUploadFailed = !networkConfigUploadFile;
		}
	}

	if (networkConfigUploadClient != request->client()) {
		return;
	}
	networkConfigUploadLastActivity_ms = millis();
	if (networkConfigUploadFailed || index != networkConfigUploadWritten ||
		index > total || length > total - index || total != networkConfigUploadExpected) {
		networkConfigUploadFailed = true;
		return;
	}

	if (networkConfigUploadFile.write(data, length) != length) {
		networkConfigUploadFailed = true;
		return;
	}
	networkConfigUploadWritten += length;
}

void receiveControllerConfigurationBody(AsyncWebServerRequest *request, uint8_t *data, size_t length, size_t index, size_t total)
{
	if (!requestCameFromAllowedNetwork(request)) {
		return;
	}

	if (index == 0) {
		if (controllerConfigUploadClient != nullptr) {
			controllerConfigUploadFailed = true;
			return;
		}
		controllerConfigUploadClient = request->client();
		controllerConfigUploadExpected = total;
		controllerConfigUploadWritten = 0;
		controllerConfigUploadLastActivity_ms = millis();
		controllerConfigUploadFailed = total == 0 || total > MAX_CONTROLLER_CONFIG_BYTES || !CONFIGFS.begin();
		if (!controllerConfigUploadFailed) {
			CONFIGFS.remove(CONTROLLER_CONFIG_TEMP_PATH);
			controllerConfigUploadFile = CONFIGFS.open(CONTROLLER_CONFIG_TEMP_PATH, "w");
			controllerConfigUploadFailed = !controllerConfigUploadFile;
		}
	}

	if (controllerConfigUploadClient != request->client()) {
		return;
	}
	controllerConfigUploadLastActivity_ms = millis();
	if (controllerConfigUploadFailed || index != controllerConfigUploadWritten ||
		total != controllerConfigUploadExpected || index + length > total) {
		controllerConfigUploadFailed = true;
		return;
	}

	if (controllerConfigUploadFile.write(data, length) != length) {
		controllerConfigUploadFailed = true;
		return;
	}
	controllerConfigUploadWritten += length;
}

void saveControllerConfiguration(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		resetControllerConfigUpload();
		return;
	}
	if (controllerConfigUploadClient != request->client() || controllerConfigUploadFailed ||
		controllerConfigUploadWritten != controllerConfigUploadExpected) {
		CONFIGFS.remove(CONTROLLER_CONFIG_TEMP_PATH);
		resetControllerConfigUpload();
		sendPage(request, F("Controller configuration save failed"),
				 F("<p>Upload incomplete, too large, or filesystem write failed.</p>"), 400);
		return;
	}
	controllerConfigUploadFile.flush();
	controllerConfigUploadFile.close();

	if (!loadControllerConfiguration(CONTROLLER_CONFIG_TEMP_PATH, false)) {
		CONFIGFS.remove(CONTROLLER_CONFIG_TEMP_PATH);
		resetControllerConfigUpload();
		sendPage(request, F("Invalid controller configuration"),
				 F("<p>Validation failed. Check the serial log and correct the JSON.</p>"), 400);
		return;
	}

	CONFIGFS.remove(CONTROLLER_CONFIG_BACKUP_PATH);
	const bool hadConfig = CONFIGFS.exists(CONTROLLER_CONFIG_PATH);
	if (hadConfig && !CONFIGFS.rename(CONTROLLER_CONFIG_PATH, CONTROLLER_CONFIG_BACKUP_PATH)) {
		CONFIGFS.remove(CONTROLLER_CONFIG_TEMP_PATH);
		resetControllerConfigUpload();
		sendPage(request, F("Controller configuration save failed"),
				 F("<p>Could not back up the existing controller configuration.</p>"), 500);
		return;
	}
	if (!CONFIGFS.rename(CONTROLLER_CONFIG_TEMP_PATH, CONTROLLER_CONFIG_PATH)) {
		if (hadConfig) {
			CONFIGFS.rename(CONTROLLER_CONFIG_BACKUP_PATH, CONTROLLER_CONFIG_PATH);
		}
		CONFIGFS.remove(CONTROLLER_CONFIG_TEMP_PATH);
		resetControllerConfigUpload();
		sendPage(request, F("Controller configuration save failed"),
				 F("<p>Could not replace the existing controller configuration.</p>"), 500);
		return;
	}
	CONFIGFS.remove(CONTROLLER_CONFIG_BACKUP_PATH);
	resetControllerConfigUpload();
	sendPage(request, F("Controller configuration saved"),
			 F("<p>Configuration validated and saved. The controller will restart shortly.</p>"));
	restartAt_ms = millis() + 1500;
	restartRequested = true;
}

String getParameter(AsyncWebServerRequest *request, const char *name)
{
	const AsyncWebParameter *parameter = request->getParam(name, true);
	return parameter ? parameter->value() : String();
}

bool parseNumber(const String &text, long minimum, long maximum, long &value)
{
	if (text.isEmpty()) {
		return false;
	}
	for (unsigned int index = 0; index < text.length(); ++index) {
		if (text[index] < '0' || text[index] > '9') {
			return false;
		}
	}
	value = text.toInt();
	return value >= minimum && value <= maximum;
}

bool buildConfiguration(AsyncWebServerRequest *request, JsonDocument &document, String &error)
{
	const String hostname = getParameter(request, "hostname");
	const String otaPassword = getParameter(request, "otaPassword");
	const String ssid = getParameter(request, "ssid");
	const String wifiPassword = getParameter(request, "wifiPassword");
	const String broker = getParameter(request, "broker");
	const String minLevel = getParameter(request, "minLevel");
	const String syslogServer = getParameter(request, "syslogServer");
	const String appName = getParameter(request, "appname");

	if (otaPassword.isEmpty() || ssid.isEmpty() || wifiPassword.isEmpty() || broker.isEmpty()) {
		error = F("OTA password, WiFi SSID/password, and MQTT broker are required.");
		return false;
	}

	long mqttPort, keepAlive, ping, syslogPort;
	if (!parseNumber(getParameter(request, "mqttPort"), 1, 65535, mqttPort) ||
		!parseNumber(getParameter(request, "keepalive"), 0, 65535, keepAlive) ||
		!parseNumber(getParameter(request, "ping"), 0, 65535, ping) ||
		!parseNumber(getParameter(request, "syslogPort"), 1, 65535, syslogPort)) {
		error = F("MQTT and syslog port/interval values must be valid numbers in range.");
		return false;
	}

	if (minLevel != "debug" && minLevel != "info" && minLevel != "warning" &&
		minLevel != "error" && minLevel != "fatal") {
		error = F("Select a supported minimum logging level.");
		return false;
	}

	JsonObject logging = document["logging"].to<JsonObject>();
	logging["min_level"] = minLevel;
	logging["serial"]["enabled"] = request->hasParam("serialEnabled", true);
	JsonObject syslog = logging["syslog"].to<JsonObject>();
	syslog["enabled"] = request->hasParam("syslogEnabled", true);
	syslog["server"] = syslogServer;
	syslog["port"] = syslogPort;
	syslog["appname"] = appName;

	JsonObject network = document["network"].to<JsonObject>();
	network["hostname"] = hostname;
	network["otaPassword"] = otaPassword;
	network["type"] = "wifi";

	JsonObject wifi = document["wifi"].to<JsonObject>();
	wifi["SSID"] = ssid;
	wifi["password"] = wifiPassword;
	wifi["wait"] = 500;

	JsonObject mqtt = document["mqtt"].to<JsonObject>();
	mqtt["broker"] = broker;
	mqtt["port"] = mqttPort;
	mqtt["keepalive"] = keepAlive;
	mqtt["ping"] = ping;
	return true;
}

void destroyConfiguration(MCNetworkConfiguration *config)
{
	delete config->Logging->Serial;
	delete config->Logging->SysLog;
	delete config->Logging;
	delete config->WiFi;
	delete config->MQTT;
	delete config;
}

void uploadNetworkConfiguration(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		CONFIGFS.remove(NETWORK_CONFIG_UPLOAD_TEMP_PATH);
		resetNetworkConfigUpload();
		return;
	}
	if (networkConfigUploadClient != request->client() || networkConfigUploadFailed ||
		networkConfigUploadWritten != networkConfigUploadExpected) {
		CONFIGFS.remove(NETWORK_CONFIG_UPLOAD_TEMP_PATH);
		resetNetworkConfigUpload();
		request->send(400, "text/plain", "Upload incomplete, too large, or filesystem write failed.");
		return;
	}
	networkConfigUploadFile.flush();
	networkConfigUploadFile.close();

	MCNetworkConfiguration *validatedConfig = loadNetworkConfiguration(NETWORK_CONFIG_UPLOAD_TEMP_PATH);
	if (validatedConfig == nullptr) {
		CONFIGFS.remove(NETWORK_CONFIG_UPLOAD_TEMP_PATH);
		resetNetworkConfigUpload();
		request->send(400, "text/plain", "Invalid network configuration. Check the serial log.");
		return;
	}
	destroyConfiguration(validatedConfig);

	CONFIGFS.remove(BACKUP_CONFIG_PATH);
	const bool hadConfig = CONFIGFS.exists(NETWORK_CONFIG_PATH);
	if (hadConfig && !CONFIGFS.rename(NETWORK_CONFIG_PATH, BACKUP_CONFIG_PATH)) {
		CONFIGFS.remove(NETWORK_CONFIG_UPLOAD_TEMP_PATH);
		resetNetworkConfigUpload();
		request->send(500, "text/plain", "Could not back up the existing network configuration.");
		return;
	}
	if (!CONFIGFS.rename(NETWORK_CONFIG_UPLOAD_TEMP_PATH, NETWORK_CONFIG_PATH)) {
		if (hadConfig) {
			CONFIGFS.rename(BACKUP_CONFIG_PATH, NETWORK_CONFIG_PATH);
		}
		CONFIGFS.remove(NETWORK_CONFIG_UPLOAD_TEMP_PATH);
		resetNetworkConfigUpload();
		request->send(500, "text/plain", "Could not replace the existing network configuration.");
		return;
	}
	CONFIGFS.remove(BACKUP_CONFIG_PATH);
	resetNetworkConfigUpload();
	request->send(200, "text/plain", "Network configuration validated and saved. The controller will restart.");
	restartAt_ms = millis() + 1500;
	restartRequested = true;
}

void saveConfiguration(AsyncWebServerRequest *request)
{
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}

	JsonDocument document;
	String error;
	if (!buildConfiguration(request, document, error)) {
		sendPage(request, F("Invalid configuration"), F("<p>") + error + F("</p><p><a href=\"/\">Go back</a></p>"), 400);
		return;
	}

	if (!CONFIGFS.begin()) {
		sendPage(request, F("Save failed"), F("<p>Could not mount the configuration filesystem.</p>"), 500);
		return;
	}

	File tempFile = CONFIGFS.open(TEMP_CONFIG_PATH, "w");
	if (!tempFile) {
		sendPage(request, F("Save failed"), F("<p>Could not create the temporary configuration file.</p>"), 500);
		return;
	}
	const size_t bytesWritten = serializeJson(document, tempFile);
	tempFile.flush();
	tempFile.close();
	if (bytesWritten == 0) {
		CONFIGFS.remove(TEMP_CONFIG_PATH);
		sendPage(request, F("Save failed"), F("<p>Could not write the configuration.</p>"), 500);
		return;
	}

	MCNetworkConfiguration *validatedConfig = loadNetworkConfiguration(TEMP_CONFIG_PATH);
	if (validatedConfig == nullptr) {
		CONFIGFS.remove(TEMP_CONFIG_PATH);
		sendPage(request, F("Invalid configuration"), F("<p>Configuration validation failed. Check the serial log.</p><p><a href=\"/\">Go back</a></p>"), 400);
		return;
	}
	destroyConfiguration(validatedConfig);

	CONFIGFS.remove(BACKUP_CONFIG_PATH);
	const bool hadConfig = CONFIGFS.exists(NETWORK_CONFIG_PATH);
	if (hadConfig && !CONFIGFS.rename(NETWORK_CONFIG_PATH, BACKUP_CONFIG_PATH)) {
		CONFIGFS.remove(TEMP_CONFIG_PATH);
		sendPage(request, F("Save failed"), F("<p>Could not back up the existing configuration.</p>"), 500);
		return;
	}
	if (!CONFIGFS.rename(TEMP_CONFIG_PATH, NETWORK_CONFIG_PATH)) {
		if (hadConfig) {
			CONFIGFS.rename(BACKUP_CONFIG_PATH, NETWORK_CONFIG_PATH);
		}
		CONFIGFS.remove(TEMP_CONFIG_PATH);
		sendPage(request, F("Save failed"), F("<p>Could not replace the existing configuration.</p>"), 500);
		return;
	}
	CONFIGFS.remove(BACKUP_CONFIG_PATH);

	sendPage(request, F("Configuration saved"), F("<p>Settings saved. The controller will restart and connect to the configured WiFi.</p>"));
	restartAt_ms = millis() + 1500;
	restartRequested = true;
}

void redirectToPortal(AsyncWebServerRequest *request)
{
	if (request->method() == HTTP_GET && request->url() == FAVICON_PATH) {
		serveFavicon(request);
		return;
	}
	if (!requestCameFromAllowedNetwork(request)) {
		rejectRequest(request);
		return;
	}
	request->redirect("http://" + request->client()->localIP().toString() + "/");
}
}

bool startConfigurationPortal(const MCNetworkConfiguration *config, int controllerId, bool keepStationConnection)
{
	portalConfig = config;

	if (!CONFIGFS.begin()) {
		Serial.println("Setup portal: failed to mount the configuration filesystem.");
		return false;
	}
	portalControllerId = controllerId;

	char ssid[33];
	snprintf(ssid, sizeof(ssid), "MLC-Setup-%d", controllerId);
	WiFi.mode(keepStationConnection ? WIFI_AP_STA : WIFI_AP);
	if (!WiFi.softAP(ssid, SETUP_AP_PASSWORD)) {
		Serial.println("Setup portal: failed to start access point.");
		return false;
	}

	if (!dnsServer.start(DNS_PORT, "*", WiFi.softAPIP())) {
		Serial.println("Setup portal: failed to start captive DNS.");
		WiFi.softAPdisconnect(false);
		WiFi.mode(keepStationConnection ? WIFI_STA : WIFI_OFF);
		return false;
	}

	webServer.on("/", HTTP_GET, handleConfigurationForm);
	webServer.on("/save", HTTP_POST, saveConfiguration);
	webServer.on("/upload-network-config", HTTP_POST, uploadNetworkConfiguration, nullptr, receiveNetworkConfigurationBody);
	webServer.on("/download/network-config", HTTP_GET, downloadNetworkConfiguration);
	webServer.on("/controller", HTTP_GET, handleControllerConfigurationEditor);
	webServer.on("/import-export", HTTP_GET, handleImportExport);
	webServer.on(AsyncURIMatcher::exact("/about"), HTTP_GET, handleAboutPage);
	webServer.on(AsyncURIMatcher::exact("/about/data"), HTTP_GET, handleAboutData);
	webServer.on("/download/controller-config", HTTP_GET, downloadControllerConfiguration);
	webServer.on(FRAMEWORK_STYLESHEET_PATH, HTTP_GET, serveFrameworkStylesheet);
	webServer.on(FRAMEWORK_SCRIPT_PATH, HTTP_GET, serveFrameworkScript);
	webServer.on(BRAND_IMAGE_PATH, HTTP_GET, serveBrandImage);
	webServer.on(FAVICON_PATH, HTTP_GET, serveFavicon);
	webServer.on(CONTROLLER_CONFIG_SCRIPT_PATH, HTTP_GET, serveControllerConfigScript);
	webServer.on(ABOUT_SCRIPT_PATH, HTTP_GET, serveAboutScript);
	webServer.on(CONTROLLER_CONFIG_PATH, HTTP_GET, serveControllerConfiguration);
	webServer.on("/save-controller-config", HTTP_POST, saveControllerConfiguration, nullptr, receiveControllerConfigurationBody);
	webServer.onNotFound(redirectToPortal);
	webServer.begin();
	portalStarted = true;

	Serial.printf("Setup portal: connect to WiFi \"%s\" with password \"%s\".\n", ssid, SETUP_AP_PASSWORD);
	Serial.printf("Setup portal: open http://%s/ to edit network configuration.\n", WiFi.softAPIP().toString().c_str());
	Serial.printf("Setup portal: free heap %u bytes.\n", ESP.getFreeHeap());
	return true;
}

void handleConfigurationPortal()
{
	if (portalStarted) {
		dnsServer.processNextRequest();
		if (networkConfigUploadClient != nullptr &&
			millis() - networkConfigUploadLastActivity_ms > 30000) {
			CONFIGFS.remove(TEMP_CONFIG_PATH);
			resetNetworkConfigUpload();
		}
		if (controllerConfigUploadClient != nullptr &&
			millis() - controllerConfigUploadLastActivity_ms > 30000) {
			CONFIGFS.remove(CONTROLLER_CONFIG_TEMP_PATH);
			resetControllerConfigUpload();
		}
		if (restartRequested && static_cast<int32_t>(millis() - restartAt_ms) >= 0) {
			ESP.restart();
		}
	}
}
