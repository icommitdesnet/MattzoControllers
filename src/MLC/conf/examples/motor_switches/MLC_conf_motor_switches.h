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
// The motor driver inputs (pin1, pin2) can be connected to the ESP-8266 (pinType 0), to an MCP23017 port
// expander (pinType 0x20 for the 1st, 0x21 for the 2nd etc.) or to a PCA9685 (pinType 0x40, 0x41 etc.).
// A PCA9685 output is switched fully on or fully off. If the PCA9685 has an OE pin, the chip stays powered
// while a motor on it is running, even if the run takes longer than PCA9685_POWER_OFF_AFTER_MS.
//
// This example uses all three kinds of pins:
// - Rocrail port 1: servo 0 on D0 plus motor 0 on ESP pins D5/D6 (mixed). Straight run 300 ms, turnout run 500 ms.
// - Rocrail port 2: motor 1 on pins 0/1 of the MCP23017. 200 ms in both directions.
// - Rocrail port 3: motor 2 on channels 0/1 of the PCA9685 (250 ms straight, 2500 ms turnout, a slow motor)
//                   and motor 3 on pins 2/3 of the MCP23017 (400 ms), both together.
// - Every switch reports its position with two virtual sensors (rocrail ports 1/2, 3/4 and 5/6).
//
// Note: D1 (SCL) and D2 (SDA) are the I2C pins of the PCA9685 and the MCP23017 and cannot be used for other purposes.

// *******************************
// CONTROLLER WIRING CONFIGURATION
// *******************************

#define USE_PCA9685 true
#define PCA9685_OE_PIN_INSTALLED true
const uint8_t PCA9685_OE_PIN = D7;
#define NUM_PCA9685s 1

#define USE_MCP23017 true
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
    // motor 0: driver inputs on the ESP-8266
    { .pin1 = D5, .pin2 = D6, .pinType = 0, .straightRun_ms = 300, .turnoutRun_ms = 500 },
    // motor 1: driver inputs on the 1st MCP23017
    { .pin1 = 0, .pin2 = 1, .pinType = 0x20, .straightRun_ms = 200, .turnoutRun_ms = 200 },
    // motor 2: driver inputs on the 1st PCA9685
    { .pin1 = 0, .pin2 = 1, .pinType = 0x40, .straightRun_ms = 250, .turnoutRun_ms = 2500 },
    // motor 3: driver inputs on the 1st MCP23017
    { .pin1 = 2, .pin2 = 3, .pinType = 0x20, .straightRun_ms = 400, .turnoutRun_ms = 400 }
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
