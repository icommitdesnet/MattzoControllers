#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>

#include "MCFS.h"
#include "MLC_types.h"
#include "loadControllerConfiguration.h"

namespace {
bool readInt(JsonVariantConst value, int minimum, int maximum, int &result)
{
	if (!value.is<int>()) {
		return false;
	}
	result = value.as<int>();
	return result >= minimum && result <= maximum;
}

bool readUnsigned(JsonVariantConst value, unsigned int maximum, unsigned int &result)
{
	if (!value.is<unsigned int>()) {
		return false;
	}
	result = value.as<unsigned int>();
	return result <= maximum;
}

bool readBool(JsonVariantConst value, bool &result)
{
	if (!value.is<bool>()) {
		return false;
	}
	result = value.as<bool>();
	return true;
}

bool readIntMember(JsonObjectConst object, const char *key, int minimum, int maximum, int &result)
{
	return readInt(object[key], minimum, maximum, result);
}

bool readBoolMember(JsonObjectConst object, const char *key, bool &result)
{
	return readBool(object[key], result);
}

bool readIntArray(JsonVariantConst value, int *destination, size_t capacity, int minimum, int maximum)
{
	if (!value.is<JsonArrayConst>()) {
		return false;
	}
	JsonArrayConst array = value.as<JsonArrayConst>();
	if (array.size() > capacity) {
		return false;
	}
	size_t index = 0;
	for (JsonVariantConst item : array) {
		if (!readInt(item, minimum, maximum, destination[index])) {
			return false;
		}
		++index;
	}
	return true;
}

bool readIntMatrix(JsonVariantConst value, int8_t destination[MAX_NUM_SIGNAL_ASPECTS][MAX_NUM_SIGNAL_LEDS])
{
	if (!value.is<JsonArrayConst>()) {
		return false;
	}
	JsonArrayConst rows = value.as<JsonArrayConst>();
	if (rows.size() > MAX_NUM_SIGNAL_ASPECTS) {
		return false;
	}
	size_t rowIndex = 0;
	for (JsonVariantConst rowValue : rows) {
		if (!rowValue.is<JsonArrayConst>()) {
			return false;
		}
		JsonArrayConst row = rowValue.as<JsonArrayConst>();
		if (row.size() > MAX_NUM_SIGNAL_LEDS) {
			return false;
		}
		size_t columnIndex = 0;
		for (JsonVariantConst item : row) {
			int value;
			if (!readInt(item, LED_NOP, LED_FLASH_ALT, value)) {
				return false;
			}
			destination[rowIndex][columnIndex++] = static_cast<int8_t>(value);
		}
		++rowIndex;
	}
	return true;
}

bool validServoPin(uint8_t pin, uint8_t pinType)
{
	if (pinType == 0) {
		return pin <= 16;
	}
	if (pinType < 0x40 || !controllerHardwareConfiguration.usePCA9685) {
		return false;
	}
	const uint8_t board = pinType - 0x40;
	return board < controllerHardwareConfiguration.numberOfPCA9685s && pin < 16;
}

bool validMotorPin(uint8_t pin, uint8_t pinType)
{
	if (pinType == 0) {
		return pin <= 16;
	}
	if (pinType >= MCP23017_SENSOR_PIN_TYPE && pinType < 0x40) {
		const uint8_t board = pinType - MCP23017_SENSOR_PIN_TYPE;
		return controllerHardwareConfiguration.useMCP23017 &&
			board < controllerHardwareConfiguration.numberOfMCP23017s && pin < 16;
	}
	if (pinType >= 0x40) {
		const uint8_t board = pinType - 0x40;
		return controllerHardwareConfiguration.usePCA9685 &&
			board < controllerHardwareConfiguration.numberOfPCA9685s && pin < 16;
	}
	return false;
}

bool validLedPin(uint8_t pin, uint8_t pinType)
{
	if (pinType == 0) {
		return pin <= 16;
	}
	if (pinType >= 0x40) {
		const uint8_t board = pinType - 0x40;
		return controllerHardwareConfiguration.usePCA9685 &&
			board < controllerHardwareConfiguration.numberOfPCA9685s && pin < 16;
	}
	if (pinType >= 0x20) {
		const uint8_t board = pinType - 0x20;
		return controllerHardwareConfiguration.useMCP23017 &&
			board < controllerHardwareConfiguration.numberOfMCP23017s && pin < 16;
	}
	return false;
}

bool validSensorPin(const TSensorConfiguration &sensor)
{
	if (sensor.pinType == LOCAL_SENSOR_PIN_TYPE) {
		return sensor.pin >= 0 && sensor.pin <= 16;
	}
	if (sensor.pinType == REMOTE_SENSOR_PIN_TYPE) {
		return sensor.pin >= 0;
	}
	if (sensor.pinType == VIRTUAL_SENSOR_PIN_TYPE) {
		return sensor.pin == -1;
	}
	if (sensor.pinType >= MCP23017_SENSOR_PIN_TYPE && sensor.pinType < 0x40) {
		const uint8_t board = sensor.pinType - MCP23017_SENSOR_PIN_TYPE;
		return controllerHardwareConfiguration.useMCP23017 &&
			board < controllerHardwareConfiguration.numberOfMCP23017s &&
			sensor.pin >= 0 && sensor.pin < 16;
	}
	return false;
}

bool parseControllerDocument(JsonDocument &document, bool apply)
{
	JsonObjectConst settings = document["settings"].as<JsonObjectConst>();
	JsonObjectConst ports = document["ports"].as<JsonObjectConst>();
	JsonArrayConst servos = ports["servos"].as<JsonArrayConst>();
	JsonArrayConst motors = ports["motors"].as<JsonArrayConst>();
	JsonArrayConst leds = ports["leds"].as<JsonArrayConst>();
	JsonArrayConst sensors = ports["sensors"].as<JsonArrayConst>();
	JsonArrayConst switches = document["switches"].as<JsonArrayConst>();
	JsonArrayConst signals = document["signals"].as<JsonArrayConst>();
	JsonObjectConst crossing = document["levelCrossing"].as<JsonObjectConst>();
	JsonObjectConst bridge = document["bridge"].as<JsonObjectConst>();
	JsonObjectConst speedometer = document["speedometer"].as<JsonObjectConst>();

	if (settings.isNull() || ports.isNull() || !servos || !motors || !leds || !sensors ||
		!switches || !signals || crossing.isNull() || bridge.isNull() || speedometer.isNull()) {
		Serial.println("Controller config: required object or array is missing.");
		return false;
	}
	if (servos.size() > MAX_NUM_SERVOS || motors.size() > MAX_NUM_MOTORS || leds.size() > MAX_NUM_LEDS ||
		sensors.size() > MAX_NUM_SENSORS || switches.size() > MAX_NUM_SWITCHES ||
		signals.size() > MAX_NUM_SIGNALS) {
		Serial.println("Controller config: configured object count exceeds firmware limits.");
		return false;
	}
	bool remoteSensorsEnabled, triggerEbreak;
	if (!readBoolMember(settings, "remoteSensorsEnabled", remoteSensorsEnabled) ||
		!readBoolMember(settings, "triggerEmergencyBrakeOnDisconnect", triggerEbreak)) {
		Serial.println("Controller config: settings values are missing or invalid.");
		return false;
	}

	if (apply) {
		memset(&controllerConfiguration, 0, sizeof(controllerConfiguration));
		controllerConfiguration.numServos = servos.size();
		controllerConfiguration.numMotors = motors.size();
		controllerConfiguration.numLeds = leds.size();
		controllerConfiguration.numSensors = sensors.size();
		controllerConfiguration.numSwitches = switches.size();
		controllerConfiguration.numSignals = signals.size();
		controllerConfiguration.remoteSensorsEnabled = remoteSensorsEnabled;
		controllerConfiguration.triggerEmergencyBrakeOnDisconnect = triggerEbreak;
	}

	for (size_t i = 0; i < servos.size(); ++i) {
		JsonObjectConst item = servos[i].as<JsonObjectConst>();
		int pin, pinType;
		bool detachAfterUsage;
		if (item.isNull() ||
			!readIntMember(item, "pin", 0, 255, pin) ||
			!readIntMember(item, "pinType", 0, 255, pinType) ||
			!readBoolMember(item, "detachAfterUsage", detachAfterUsage) ||
			!validServoPin(pin, pinType)) {
			Serial.printf("Controller config: invalid ports.servos[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			controllerConfiguration.servos[i] = {static_cast<uint8_t>(pin), static_cast<uint8_t>(pinType), detachAfterUsage};
		}
	}

	for (size_t i = 0; i < motors.size(); ++i) {
		JsonObjectConst item = motors[i].as<JsonObjectConst>();
		int pin1, pin2, pinType = 0;
		unsigned int straightRun, turnoutRun;
		JsonVariantConst pinTypeValue = item["pinType"];
		if (item.isNull() ||
			!readIntMember(item, "pin1", 0, 16, pin1) ||
			!readIntMember(item, "pin2", 0, 16, pin2) ||
			(!pinTypeValue.isNull() && !readInt(pinTypeValue, 0, 255, pinType)) ||
			pin1 == pin2 ||
			!validMotorPin(pin1, pinType) ||
			!validMotorPin(pin2, pinType) ||
			!readUnsigned(item["straightRun_ms"], 60000, straightRun) ||
			!readUnsigned(item["turnoutRun_ms"], 60000, turnoutRun)) {
			Serial.printf("Controller config: invalid ports.motors[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			controllerConfiguration.motors[i] = {
				static_cast<uint8_t>(pin1), static_cast<uint8_t>(pin2),
				static_cast<uint8_t>(pinType), straightRun, turnoutRun
			};
		}
	}

	for (size_t i = 0; i < leds.size(); ++i) {
		JsonObjectConst item = leds[i].as<JsonObjectConst>();
		int pin, pinType;
		if (item.isNull() ||
			!readIntMember(item, "pin", 0, 255, pin) ||
			!readIntMember(item, "pinType", 0, 255, pinType) ||
			!validLedPin(pin, pinType)) {
			Serial.printf("Controller config: invalid ports.leds[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			controllerConfiguration.leds[i] = {static_cast<uint8_t>(pin), static_cast<uint8_t>(pinType)};
		}
	}

	for (size_t i = 0; i < sensors.size(); ++i) {
		JsonObjectConst item = sensors[i].as<JsonObjectConst>();
		int pin, pinType, remoteId;
		if (item.isNull() ||
			!readIntMember(item, "pin", -1, 127, pin) ||
			!readIntMember(item, "pinType", 0, 255, pinType) ||
			!readIntMember(item, "remoteMattzoControllerId", -1, 65535, remoteId)) {
			Serial.printf("Controller config: invalid ports.sensors[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		TSensorConfiguration sensor = {static_cast<int8_t>(pin), static_cast<uint8_t>(pinType), remoteId};
		if (!validSensorPin(sensor)) {
			Serial.printf("Controller config: unsupported sensor pin mapping at index %u.\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			controllerConfiguration.sensors[i] = sensor;
		}
	}

	for (size_t i = 0; i < switches.size(); ++i) {
		JsonObjectConst item = switches[i].as<JsonObjectConst>();
		int port, servo1, servo2, motor1, motor2, pins[2];
		bool servo2Reverse, triggerSensors;
		if (item.isNull() ||
			!readIntMember(item, "rocRailPort", 0, 65535, port) ||
			!readIntMember(item, "servoIndex", -1, MAX_NUM_SERVOS - 1, servo1) ||
			!readIntMember(item, "servo2Index", -1, MAX_NUM_SERVOS - 1, servo2) ||
			!readIntMember(item, "motorIndex", -1, MAX_NUM_MOTORS - 1, motor1) ||
			!readIntMember(item, "motor2Index", -1, MAX_NUM_MOTORS - 1, motor2) ||
			!readBoolMember(item, "servo2Reverse", servo2Reverse) ||
			!readBoolMember(item, "triggerSensors", triggerSensors) ||
			!readIntArray(item["sensorIndex"], pins, 2, -1, MAX_NUM_SENSORS - 1) ||
			item["sensorIndex"].size() != 2) {
			Serial.printf("Controller config: invalid switches[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		if ((servo1 >= 0 || servo2 >= 0) && (motor1 >= 0 || motor2 >= 0)) {
			Serial.printf("Controller config: switch %u cannot mix servo and motor actuators.\n",
				static_cast<unsigned>(i));
			return false;
		}
		if ((servo1 >= 0 && static_cast<size_t>(servo1) >= servos.size()) ||
			(servo2 >= 0 && static_cast<size_t>(servo2) >= servos.size()) ||
			(motor1 >= 0 && static_cast<size_t>(motor1) >= motors.size()) ||
			(motor2 >= 0 && static_cast<size_t>(motor2) >= motors.size()) ||
			(servo1 < 0 && servo2 < 0 && motor1 < 0 && motor2 < 0) ||
			(servo1 >= 0 && servo1 == servo2) ||
			(motor1 >= 0 && motor1 == motor2) ||
			(triggerSensors && (pins[0] < 0 || pins[1] < 0 ||
				static_cast<size_t>(pins[0]) >= sensors.size() || static_cast<size_t>(pins[1]) >= sensors.size()))) {
			Serial.printf("Controller config: switch reference out of range at index %u.\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			TSwitchConfiguration &output = controllerConfiguration.switches[i];
			output.rocRailPort = port;
			output.servoIndex = servo1;
			output.servo2Index = servo2;
			output.motorIndex = motor1;
			output.motor2Index = motor2;
			output.servo2Reverse = servo2Reverse;
			output.triggerSensors = triggerSensors;
			output.sensorIndex[0] = pins[0];
			output.sensorIndex[1] = pins[1];
		}
	}

	for (size_t i = 0; i < signals.size(); ++i) {
		JsonObjectConst item = signals[i].as<JsonObjectConst>();
		int port, fadeDuration, overshootSensor;
		int aspectPorts[MAX_NUM_SIGNAL_ASPECTS] = {};
		int ledPorts[MAX_NUM_SIGNAL_LEDS] = {};
		int servoIndices[MAX_NUM_SIGNAL_SERVOS] = {};
		int servoAngles[MAX_NUM_SIGNAL_SERVOS][MAX_NUM_SIGNAL_ASPECTS] = {};
		int8_t mapping[MAX_NUM_SIGNAL_ASPECTS][MAX_NUM_SIGNAL_LEDS] = {};
		if (item.isNull() ||
			!readIntMember(item, "signalRocrailPort", -1, 65535, port) ||
			!readIntMember(item, "fadeLEDduration", 0, 65535, fadeDuration) ||
			!readIntMember(item, "overshootSensorIndex", -1, MAX_NUM_SENSORS - 1, overshootSensor) ||
			!readIntArray(item["aspectRocrailPort"], aspectPorts, MAX_NUM_SIGNAL_ASPECTS, 0, 65535) ||
			!readIntArray(item["aspectLEDPort"], ledPorts, MAX_NUM_SIGNAL_LEDS, -1, MAX_NUM_LEDS - 1) ||
			!readIntArray(item["servoIndex"], servoIndices, MAX_NUM_SIGNAL_SERVOS, -1, MAX_NUM_SERVOS - 1) ||
			!readIntMatrix(item["aspectLEDMapping"], mapping)) {
			Serial.printf("Controller config: invalid signals[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		if (item["aspectServoAngle"].is<JsonArrayConst>()) {
			JsonArrayConst rows = item["aspectServoAngle"].as<JsonArrayConst>();
			if (rows.size() > MAX_NUM_SIGNAL_SERVOS) {
				return false;
			}
			size_t rowIndex = 0;
			for (JsonVariantConst rowValue : rows) {
				if (!rowValue.is<JsonArrayConst>() ||
					!readIntArray(rowValue, servoAngles[rowIndex], MAX_NUM_SIGNAL_ASPECTS, -180, 180)) {
					return false;
				}
				++rowIndex;
			}
		} else {
			Serial.printf("Controller config: missing aspectServoAngle in signals[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		for (size_t portIndex = 0; portIndex < item["aspectLEDPort"].size(); ++portIndex) {
			const int ledPort = ledPorts[portIndex];
			if (ledPort >= 0 && static_cast<size_t>(ledPort) >= leds.size()) {
				Serial.printf("Controller config: signal LED reference out of range at index %u.\n", static_cast<unsigned>(i));
				return false;
			}
		}
		for (size_t servoIndexPosition = 0; servoIndexPosition < item["servoIndex"].size(); ++servoIndexPosition) {
			const int servoIndex = servoIndices[servoIndexPosition];
			if (servoIndex >= 0 && static_cast<size_t>(servoIndex) >= servos.size()) {
				Serial.printf("Controller config: signal servo reference out of range at index %u.\n", static_cast<unsigned>(i));
				return false;
			}
		}
		if (overshootSensor >= 0 && static_cast<size_t>(overshootSensor) >= sensors.size()) {
			Serial.printf("Controller config: signal sensor reference out of range at index %u.\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			TSignalConfiguration &output = controllerConfiguration.signals[i];
			output.signalRocrailPort = port;
			memcpy(output.aspectRocrailPort, aspectPorts, sizeof(aspectPorts));
			memcpy(output.aspectLEDPort, ledPorts, sizeof(ledPorts));
			memcpy(output.aspectLEDMapping, mapping, sizeof(mapping));
			output.fadeLEDduration = fadeDuration;
			memcpy(output.servoIndex, servoIndices, sizeof(servoIndices));
			memcpy(output.aspectServoAngle, servoAngles, sizeof(servoAngles));
			output.overshootSensorIndex = overshootSensor;
			output.numberOfAspects = item["aspectRocrailPort"].size();
			output.numberOfLEDs = item["aspectLEDPort"].size();
			output.numberOfServos = item["servoIndex"].size();
		}
		if (item["aspectRocrailPort"].size() == 0) {
			Serial.printf("Controller config: signals[%u] has no aspects.\n", static_cast<unsigned>(i));
			return false;
		}
	}

	JsonArrayConst booms = crossing["boomBarriers"].as<JsonArrayConst>();
	JsonArrayConst crossingLeds = crossing["lights"].as<JsonArrayConst>();
	JsonArrayConst crossingSensors = crossing["sensors"].as<JsonArrayConst>();
	bool crossingEnabled, autonomous;
	int crossingPort, closedSensor, openedSensor, flipSensor;
	unsigned int closingPeriod, primaryDelay, secondaryDelay, openingPeriod, releaseTimeout;
	if (!readBoolMember(crossing, "enabled", crossingEnabled) ||
		!readIntMember(crossing, "rocRailPort", -1, 65535, crossingPort) ||
		!readUnsigned(crossing["bbClosingPeriod_ms"], 3600000, closingPeriod) ||
		!readUnsigned(crossing["bbClosingDelayPrimary_ms"], 3600000, primaryDelay) ||
		!readUnsigned(crossing["bbClosingDelaySecondary_ms"], 3600000, secondaryDelay) ||
		!readUnsigned(crossing["bbOpeningPeriod_ms"], 3600000, openingPeriod) ||
		!readIntMember(crossing, "sensorIndexBoomsClosed", -1, MAX_NUM_SENSORS - 1, closedSensor) ||
		!readIntMember(crossing, "sensorIndexBoomsOpened", -1, MAX_NUM_SENSORS - 1, openedSensor) ||
		!readIntMember(crossing, "sensorIndexFlipSwitch", -1, MAX_NUM_SENSORS - 1, flipSensor) ||
		!readBoolMember(crossing, "autonomousModeEnabled", autonomous) ||
		!readUnsigned(crossing["trackReleaseTimeout_ms"], 3600000, releaseTimeout) ||
		!booms || booms.size() > MAX_LC_NUM_BOOM_BARRIERS ||
		!crossingLeds || crossingLeds.size() > MAX_LC_NUM_LEDS ||
		!crossingSensors || crossingSensors.size() > MAX_LC_NUM_SENSORS) {
		Serial.println("Controller config: invalid levelCrossing section.");
		return false;
	}
	int tracks;
	if (!readIntMember(crossing, "numTracks", 0, MAX_LC_NUM_TRACKS, tracks)) {
		Serial.println("Controller config: invalid levelCrossing.numTracks.");
		return false;
	}
	if (apply) {
		controllerConfiguration.levelCrossingEnabled = crossingEnabled;
		controllerConfiguration.numCrossingBoomBarriers = booms.size();
		controllerConfiguration.numCrossingLeds = crossingLeds.size();
		controllerConfiguration.numCrossingSensors = crossingSensors.size();
		controllerConfiguration.numCrossingTracks = tracks;
		TLevelCrossingConfiguration &output = controllerConfiguration.levelCrossing;
		output.rocRailPort = crossingPort;
		output.bbClosingPeriod_ms = closingPeriod;
		output.bbClosingDelayPrimary_ms = primaryDelay;
		output.bbClosingDelaySecondary_ms = secondaryDelay;
		output.bbOpeningPeriod_ms = openingPeriod;
		output.sensorIndexBoomsClosed = closedSensor;
		output.sensorIndexBoomsOpened = openedSensor;
		output.sensorIndexFlipSwitch = flipSensor;
		output.autonomousModeEnabled = autonomous;
		output.trackReleaseTimeout_ms = releaseTimeout;
	}
	if (crossingEnabled &&
		((closedSensor >= 0 && static_cast<size_t>(closedSensor) >= sensors.size()) ||
		 (openedSensor >= 0 && static_cast<size_t>(openedSensor) >= sensors.size()) ||
		 (flipSensor >= 0 && static_cast<size_t>(flipSensor) >= sensors.size()))) {
		Serial.println("Controller config: level-crossing sensor reference out of range.");
		return false;
	}
	for (size_t i = 0; i < booms.size(); ++i) {
		JsonObjectConst item = booms[i].as<JsonObjectConst>();
		int servoIndex, angleUp, angleDown;
		bool primary;
		if (item.isNull() ||
			!readIntMember(item, "servoIndex", 0, MAX_NUM_SERVOS - 1, servoIndex) ||
			!readBoolMember(item, "isPrimaryBoom", primary) ||
			!readIntMember(item, "angleUp", 0, 180, angleUp) ||
			!readIntMember(item, "angleDown", 0, 180, angleDown) ||
			static_cast<size_t>(servoIndex) >= servos.size()) {
			Serial.printf("Controller config: invalid levelCrossing.boomBarriers[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			controllerConfiguration.levelCrossing.boomBarrierConfiguration[i] = {servoIndex, primary, angleUp, angleDown};
		}
	}
	for (size_t i = 0; i < crossingLeds.size(); ++i) {
		JsonObjectConst item = crossingLeds[i].as<JsonObjectConst>();
		int ledIndex, purpose;
		unsigned int period, phase;
		bool fading;
		if (item.isNull() ||
			!readIntMember(item, "ledIndex", 0, MAX_NUM_LEDS - 1, ledIndex) ||
			!readIntMember(item, "purpose", LC_LED_PURPOSE_STOP_LIGHT, LC_LED_PURPOSE_CONTROL_SIGNAL, purpose) ||
			!readUnsigned(item["flashingPeriod_ms"], 3600000, period) ||
			!readUnsigned(item["phaseShift_ms"], 3600000, phase) ||
			!readBoolMember(item, "fading", fading) || static_cast<size_t>(ledIndex) >= leds.size()) {
			Serial.printf("Controller config: invalid levelCrossing.lights[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			controllerConfiguration.levelCrossing.lightConfiguration[i] = {ledIndex, purpose, period, phase, fading};
		}
	}
	for (size_t i = 0; i < crossingSensors.size(); ++i) {
		JsonObjectConst item = crossingSensors[i].as<JsonObjectConst>();
		int sensorIndex, track, purpose, orientation;
		if (item.isNull() ||
			!readIntMember(item, "sensorIndex", 0, MAX_NUM_SENSORS - 1, sensorIndex) ||
			!readIntMember(item, "track", 0, MAX_LC_NUM_TRACKS - 1, track) ||
			!readIntMember(item, "purpose", 0, 2, purpose) ||
			!readIntMember(item, "orientation", 0, 1, orientation) ||
			static_cast<size_t>(sensorIndex) >= sensors.size() || track >= tracks) {
			Serial.printf("Controller config: invalid levelCrossing.sensors[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			controllerConfiguration.levelCrossing.sensorConfiguration[i] = {sensorIndex, track, purpose, orientation};
		}
	}

	bool bridgeEnabled;
	int bridgePort, riverStop, riverPrep, riverGo, blinkLight, fullyDown, fullyUp;
	JsonArrayConst leaves = bridge["leaves"].as<JsonArrayConst>();
	if (!readBoolMember(bridge, "enabled", bridgeEnabled) ||
		!readIntMember(bridge, "rocRailPort", -1, 65535, bridgePort) ||
		!readIntMember(bridge, "signalRiverStop", -1, MAX_NUM_LEDS - 1, riverStop) ||
		!readIntMember(bridge, "signalRiverPrep", -1, MAX_NUM_LEDS - 1, riverPrep) ||
		!readIntMember(bridge, "signalRiverGo", -1, MAX_NUM_LEDS - 1, riverGo) ||
		!readIntMember(bridge, "signalBlinkLight", -1, MAX_NUM_LEDS - 1, blinkLight) ||
		!readIntMember(bridge, "sensorFullyDown", -1, MAX_NUM_SENSORS - 1, fullyDown) ||
		!readIntMember(bridge, "sensorFullyUp", -1, MAX_NUM_SENSORS - 1, fullyUp) ||
		!leaves || leaves.size() > MAX_NUM_BASCULE_BRIDGE_LEAFS) {
		Serial.println("Controller config: invalid bridge section.");
		return false;
	}
	if (apply) {
		controllerConfiguration.bridgeEnabled = bridgeEnabled;
		controllerConfiguration.numBridgeLeaves = leaves.size();
		TBridgeConfiguration &output = controllerConfiguration.bridge;
		output.rocRailPort = bridgePort;
		output.signalRiverStop = riverStop;
		output.signalRiverPrep = riverPrep;
		output.signalRiverGo = riverGo;
		output.signalBlinkLight = blinkLight;
		output.sensorFullyDown = fullyDown;
		output.sensorFullyUp = fullyUp;
	}
	for (int ledIndex : {riverStop, riverPrep, riverGo, blinkLight}) {
		if (ledIndex >= 0 && static_cast<size_t>(ledIndex) >= leds.size()) {
			Serial.println("Controller config: bridge LED reference out of range.");
			return false;
		}
	}
	for (int sensorIndex : {fullyDown, fullyUp}) {
		if (sensorIndex >= 0 && static_cast<size_t>(sensorIndex) >= sensors.size()) {
			Serial.println("Controller config: bridge sensor reference out of range.");
			return false;
		}
	}
	for (size_t i = 0; i < leaves.size(); ++i) {
		JsonObjectConst item = leaves[i].as<JsonObjectConst>();
		int servoIndex, powerUp, powerUp2, powerDown, powerDown2, sensorDown, sensorUp;
		unsigned int delayOpen, delayClose, maxOpening, maxClosing, extraOpened, extraClosed;
		if (item.isNull() ||
			!readIntMember(item, "servoIndex", 0, MAX_NUM_SERVOS - 1, servoIndex) ||
			!readIntMember(item, "powerUp", -100, 100, powerUp) ||
			!readIntMember(item, "powerUp2", -100, 100, powerUp2) ||
			!readIntMember(item, "powerDown", -100, 100, powerDown) ||
			!readIntMember(item, "powerDown2", -100, 100, powerDown2) ||
			!readIntMember(item, "sensorDown", 0, MAX_NUM_SENSORS - 1, sensorDown) ||
			!readIntMember(item, "sensorUp", 0, MAX_NUM_SENSORS - 1, sensorUp) ||
			!readUnsigned(item["delayOpen_ms"], 3600000, delayOpen) ||
			!readUnsigned(item["delayClose_ms"], 3600000, delayClose) ||
			!readUnsigned(item["maxOpeningTime_ms"], 3600000, maxOpening) ||
			!readUnsigned(item["maxClosingTime_ms"], 3600000, maxClosing) ||
			!readUnsigned(item["extraTimeAfterOpened_ms"], 3600000, extraOpened) ||
			!readUnsigned(item["extraTimeAfterClosed_ms"], 3600000, extraClosed) ||
			static_cast<size_t>(servoIndex) >= servos.size() ||
			static_cast<size_t>(sensorDown) >= sensors.size() ||
			static_cast<size_t>(sensorUp) >= sensors.size()) {
			Serial.printf("Controller config: invalid bridge.leaves[%u].\n", static_cast<unsigned>(i));
			return false;
		}
		if (apply) {
			controllerConfiguration.bridge.leafConfiguration[i] = {
				servoIndex, powerUp, powerUp2, powerDown, powerDown2, sensorDown, sensorUp,
				delayOpen, delayClose, maxOpening, maxClosing, extraOpened, extraClosed
			};
		}
	}

	bool speedometerEnabled;
	int speedUnit, lengthUnit, speedSensors[2];
	int distanceMilli;
	unsigned int timeout, minMeasurement, showResults;
	if (!readBoolMember(speedometer, "enabled", speedometerEnabled) ||
		!readIntMember(speedometer, "speedUnit", 0, 3, speedUnit) ||
		!readIntMember(speedometer, "lengthUnit", 0, 4, lengthUnit) ||
		!readIntArray(speedometer["sensorIndex"], speedSensors, 2, 0, MAX_NUM_SENSORS - 1) ||
		speedometer["sensorIndex"].size() != 2 ||
		!readIntMember(speedometer, "distance_mm", 1, 1000000, distanceMilli) ||
		!readUnsigned(speedometer["timeOut_ms"], 3600000, timeout) ||
		!readUnsigned(speedometer["timeBetweenMeasurements_ms"], 3600000, minMeasurement) ||
		!readUnsigned(speedometer["timeToShowResults_ms"], 3600000, showResults)) {
		Serial.println("Controller config: invalid speedometer section.");
		return false;
	}
	if (speedometerEnabled) {
		for (int sensorIndex : speedSensors) {
			if (sensorIndex >= static_cast<int>(sensors.size()) ||
				sensors[sensorIndex]["pinType"].as<int>() != LOCAL_SENSOR_PIN_TYPE) {
				Serial.println("Controller config: speedometer sensors must reference local sensors.");
				return false;
			}
		}
	}
	if (apply) {
		controllerConfiguration.speedometerEnabled = speedometerEnabled;
		controllerConfiguration.speedometer = {
			static_cast<SpeedometerSpeedUnit>(speedUnit),
			static_cast<SpeedometerLengthUnit>(lengthUnit),
			{speedSensors[0], speedSensors[1]},
			distanceMilli / 1.0f,
			timeout,
			minMeasurement,
			showResults
		};
	}

	return true;
}
}

bool loadControllerConfiguration(const char *configFilePath, bool applyConfiguration)
{
	if (!CONFIGFS.begin()) {
		Serial.println("Controller config: failed to mount filesystem.");
		return false;
	}

	File configFile = CONFIGFS.open(configFilePath, "r");
	if (!configFile) {
		Serial.printf("Controller config: failed to open %s.\n", configFilePath);
		return false;
	}

	JsonDocument document;
	DeserializationError error = deserializeJson(document, configFile);
	configFile.close();
	if (error) {
		Serial.printf("Controller config: failed to parse %s: %s.\n", configFilePath, error.c_str());
		return false;
	}
	if (!parseControllerDocument(document, false)) {
		return false;
	}
	if (applyConfiguration && !parseControllerDocument(document, true)) {
		return false;
	}
	return true;
}
