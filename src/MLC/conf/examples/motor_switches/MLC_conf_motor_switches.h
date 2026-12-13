#include "MLC_types.h"

// *********************
// COPYRIGHT AND LICENSE
// *********************

// Author: Dr. Matthias Runte
// Copyright 2020 by Dr. Matthias Runte

// License:
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
// The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

// *****************
// PURPOSE AND USAGE
// *****************

// Example configuration for switches that are driven by DC motor drivers (e.g. D9110), alone or together with a servo.
//
// Switch with a motor:
// - The motor driver has two inputs. pin1 HIGH / pin2 LOW runs the motor towards "straight",
//   pin1 LOW / pin2 HIGH towards "turnout". Both inputs are LOW when the motor is stopped.
// - The motor runs for straightRun_ms resp. turnoutRun_ms and is then stopped by the firmware.
// - The switch feedback (sensor events) is sent only after all motors of the switch have stopped.
//   A switch that also has a servo moves the servo immediately and waits for its motors.
// - A switch can have up to two servos (servoIndex, servo2Index) and up to two motors (motorIndex, motor2Index).
//   Unused actuators are set to -1.
//
// This example (NodeMCU pins):
// - Rocrail port 1: servo 0 on D0 plus motor 0 on D1/D2 (mixed). Straight run 300 ms, turnout run 500 ms.
// - Rocrail port 2: motor 1 on D3/D4 only. 200 ms in both directions.
// - Rocrail port 3: motors 2 (D5/D6, 250 ms) and 3 (D7/D8, 400 ms) together.
// - Every switch reports its position with two virtual sensors (rocrail ports 1/2, 3/4 and 5/6).
//
// Note: D3, D4 and D8 are boot-strapping pins of the ESP8266 (D3/D4 are high, D8 is low while booting).
// Check that your motor driver inputs tolerate that, or use other pins.

// *******************************
// CONTROLLER WIRING CONFIGURATION
// *******************************

#define USE_PCA9685 false
#define PCA9685_OE_PIN_INSTALLED false
const uint8_t PCA9685_OE_PIN = D0;
#define NUM_PCA9685s 1

#define USE_MCP23017 false
#define NUM_MCP23017s 1

// SERVO CONFIGURATION
#define NUM_SERVOS 1
TServoConfiguration servoConfiguration[NUM_SERVOS] =
{
    {
        .pin = D0,
        .pinType = 0,
        .detachAfterUsage = true
    }
};

// MOTOR CONFIGURATION
#define NUM_MOTORS 4
TMotorConfiguration motorConfiguration[NUM_MOTORS] =
{
    { .pin1 = D1, .pin2 = D2, .straightRun_ms = 300, .turnoutRun_ms = 500 },
    { .pin1 = D3, .pin2 = D4, .straightRun_ms = 200, .turnoutRun_ms = 200 },
    { .pin1 = D5, .pin2 = D6, .straightRun_ms = 250, .turnoutRun_ms = 250 },
    { .pin1 = D7, .pin2 = D8, .straightRun_ms = 400, .turnoutRun_ms = 400 }
};

// LED CONFIGURATION
#define NUM_LEDS 0
TLEDConfiguration ledConfiguration[NUM_LEDS] = {};

// SENSOR CONFIGURATION (virtual sensors that report the switch positions)
#define NUM_SENSORS 6
#define REMOTE_SENSORS_ENABLED false
TSensorConfiguration sensorConfiguration[NUM_SENSORS] =
{
    { .pin = -1, .pinType = VIRTUAL_SENSOR_PIN_TYPE, .remoteMattzoControllerId = -1 }, // index 0, rocrail port 1
    { .pin = -1, .pinType = VIRTUAL_SENSOR_PIN_TYPE, .remoteMattzoControllerId = -1 }, // index 1, rocrail port 2
    { .pin = -1, .pinType = VIRTUAL_SENSOR_PIN_TYPE, .remoteMattzoControllerId = -1 }, // index 2, rocrail port 3
    { .pin = -1, .pinType = VIRTUAL_SENSOR_PIN_TYPE, .remoteMattzoControllerId = -1 }, // index 3, rocrail port 4
    { .pin = -1, .pinType = VIRTUAL_SENSOR_PIN_TYPE, .remoteMattzoControllerId = -1 }, // index 4, rocrail port 5
    { .pin = -1, .pinType = VIRTUAL_SENSOR_PIN_TYPE, .remoteMattzoControllerId = -1 }  // index 5, rocrail port 6
};

const bool STATUS_LED_PIN_INSTALLED = false;
const uint8_t STATUS_LED_PIN = D8;
const bool STATUS_LED_REVERSE = false;
const int STATUS_LED_POWER = 300;

// ****************************
// LOGICAL OBJECT CONFIGURATION
// ****************************

#define NUM_SWITCHES 3
TSwitchConfiguration switchConfiguration[NUM_SWITCHES] =
{
    {
        .rocRailPort = 1,
        .servoIndex = 0,
        .servo2Index = -1,
        .servo2Reverse = false,
        .motorIndex = 0,
        .motor2Index = -1,
        .triggerSensors = true,
        .sensorIndex = { 0, 1 }
    },
    {
        .rocRailPort = 2,
        .servoIndex = -1,
        .servo2Index = -1,
        .servo2Reverse = false,
        .motorIndex = 1,
        .motor2Index = -1,
        .triggerSensors = true,
        .sensorIndex = { 2, 3 }
    },
    {
        .rocRailPort = 3,
        .servoIndex = -1,
        .servo2Index = -1,
        .servo2Reverse = false,
        .motorIndex = 2,
        .motor2Index = 3,
        .triggerSensors = true,
        .sensorIndex = { 4, 5 }
    }
};

#define NUM_SIGNALS 0
#define NUM_SIGNAL_ASPECTS 2
#define NUM_SIGNAL_LEDS 2
#define NUM_SIGNAL_SERVOS 0
TSignalConfiguration signalConfiguration[NUM_SIGNALS] = {};

#define LEVEL_CROSSING_CONNECTED false
#define LC_NUM_BOOM_BARRIERS 4
#define LC_NUM_LEDS 4
#define LC_NUM_SENSORS 4
#define LC_NUM_TRACKS 2
TLevelCrossingConfiguration levelCrossingConfiguration = {};

#define BASCULE_BRIDGE_CONNECTED false
#define NUM_BASCULE_BRIDGE_LEAFS 0
TBridgeConfiguration bridgeConfiguration = {};

#define SPEEDOMETER_CONNECTED false
TSpeedometerConfiguration speedometerConfiguration = {};

const bool TRIGGER_EBREAK_UPON_DISCONNECT = false;
const char *MC_HOSTNAME = "MLC-MOTOR";
const char *SYSLOG_APP_NAME = "MLC-MOTOR";
