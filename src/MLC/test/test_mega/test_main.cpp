// Native unit tests for the MLC firmware, built with the MLC_conf_mega example configuration:
//   1 PCA9685 (16 servo channels, OE pin D7), 2 MCP23017 (#0: 16 sensors, #1: 16 LEDs),
//   24 switches (ports 1-16 single servo, 1001-1008 two servos), 8 signals with 2 LEDs each.
// The firmware (src/main.cpp) runs unchanged; hardware is replaced by fakes (test/fakes).
#include <unity.h>

#include "fake_library.h"
#include "../_native/mega/src/main.inc" // verbatim copy of src/main.cpp, see test/pio_prepare.py

static void receive(const char *xml) {
	mqttCallback((char *)"rocrail/service/server", (byte *)xml, (unsigned int)strlen(xml));
}

static bool logContains(const char *text) {
	for (const auto &l : fake::logs)
		if (l.find(text) != std::string::npos) return true;
	return false;
}

// "<fb ... addr=N state=S/>" as the firmware builds it for sensor port N
static std::string fb(int port, bool state) {
	return "<fb id=\"MLC-MEGA-4711-" + std::to_string(port) + "\" bus=\"4711\" addr=\"" + std::to_string(port) +
		   "\" state=\"" + (state ? "true" : "false") + "\"/>";
}

static const int PCA_DETACH_WAIT_MS = PCA9685_POWER_OFF_AFTER_MS + 100;

void setUp() {
	fake::reset();
	for (int i = 0; i < NUM_SERVOS; i++) mattzoServo[i] = MattzoServo();
	for (int i = 0; i < NUM_SENSORS; i++) lastSensorContact_ms[i] = 0;
	setup();
	fake::published.clear();
}

void tearDown() {}

// ------------------------------------------------------------------ startup

void test_startup_initialises_pca9685() {
	TEST_ASSERT_EQUAL_INT(0x40, pca9685[0].address());
	TEST_ASSERT_EQUAL_INT(1, pca9685[0].resetCount());
	TEST_ASSERT_EQUAL_INT(2, pca9685[0].beginCount()); // begin / reset / begin, as in the firmware
	TEST_ASSERT_EQUAL_UINT32(27000000, pca9685[0].oscillator());
	TEST_ASSERT_EQUAL_FLOAT(50.0f, pca9685[0].pwmFreq());
}

void test_startup_puts_pca9685_to_sleep() {
	TEST_ASSERT_EQUAL_INT(OUTPUT, fake::pins[D7].mode);
	TEST_ASSERT_EQUAL_INT(HIGH, fake::pins[D7].out); // OE pin high = outputs disabled
}

void test_startup_configures_mcp23017() {
	TEST_ASSERT_TRUE(mcp23017[0].begun());
	TEST_ASSERT_TRUE(mcp23017[1].begun());
	TEST_ASSERT_EQUAL_INT(0, mcp23017[0].address());
	TEST_ASSERT_EQUAL_INT(1, mcp23017[1].address());
	for (int pin = 0; pin < 16; pin++) {
		TEST_ASSERT_EQUAL_INT(INPUT, mcp23017[0].mode(pin));  // sensors
		TEST_ASSERT_EQUAL_INT(1, mcp23017[0].pullup(pin));
		TEST_ASSERT_EQUAL_INT(OUTPUT, mcp23017[1].mode(pin)); // LEDs
	}
}

// ------------------------------------------------------------------ switches on the PCA9685

void test_switch_straight_drives_pca_channel_and_reports_feedback() {
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"straight\" param1=\"70\" value1=\"100\"/>");
	TEST_ASSERT_EQUAL_INT(0, pca9685[0].on(0));
	TEST_ASSERT_EQUAL_INT(233, pca9685[0].off(0)); // 70 degrees -> pulse length 233 of 600
	TEST_ASSERT_EQUAL_INT(LOW, fake::pins[D7].out); // outputs enabled while a servo moves
	TEST_ASSERT_EQUAL_INT(0, pca9685[0].writes(1)); // other channels untouched
	// a switch command first releases the sensor of the other position, then triggers the new one
	TEST_ASSERT_EQUAL_INT(2, (int)fake::published.size());
	TEST_ASSERT_EQUAL_STRING(fb(18, false).c_str(), fake::published[0].second.c_str()); // turnout sensor (index 17)
	TEST_ASSERT_EQUAL_STRING(fb(17, true).c_str(), fake::published[1].second.c_str());	// straight sensor (index 16)
}

void test_switch_turnout_uses_value1_and_second_feedback_sensor() {
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"turnout\" param1=\"70\" value1=\"100\"/>");
	TEST_ASSERT_EQUAL_INT(333, pca9685[0].off(0)); // 100 degrees -> 333
	TEST_ASSERT_EQUAL_INT(2, (int)fake::published.size());
	TEST_ASSERT_EQUAL_STRING(fb(17, false).c_str(), fake::published[0].second.c_str()); // straight sensor (index 16)
	TEST_ASSERT_EQUAL_STRING(fb(18, true).c_str(), fake::published[1].second.c_str());	// turnout sensor (index 17)
}

void test_last_switch_uses_channel_15() {
	receive("<sw id=\"w16\" addr1=\"4711\" port1=\"16\" cmd=\"straight\" param1=\"90\" value1=\"100\"/>");
	TEST_ASSERT_EQUAL_INT(300, pca9685[0].off(15));
	TEST_ASSERT_EQUAL_INT(2, (int)fake::published.size());
	TEST_ASSERT_EQUAL_STRING(fb(48, false).c_str(), fake::published[0].second.c_str());
	TEST_ASSERT_EQUAL_STRING(fb(47, true).c_str(), fake::published[1].second.c_str());
}

void test_double_switch_moves_both_servos() {
	receive("<sw id=\"w1001\" addr1=\"4711\" port1=\"1001\" cmd=\"straight\" param1=\"70\" value1=\"100\"/>");
	TEST_ASSERT_EQUAL_INT(233, pca9685[0].off(0));
	TEST_ASSERT_EQUAL_INT(233, pca9685[0].off(1)); // servo2Reverse is false: same angle
	receive("<sw id=\"w1001\" addr1=\"4711\" port1=\"1001\" cmd=\"turnout\" param1=\"70\" value1=\"100\"/>");
	TEST_ASSERT_EQUAL_INT(333, pca9685[0].off(0));
	TEST_ASSERT_EQUAL_INT(333, pca9685[0].off(1));
}

void test_switch_for_other_controller_or_unknown_port_is_ignored() {
	receive("<sw id=\"w1\" addr1=\"9999\" port1=\"1\" cmd=\"straight\"/>");
	receive("<sw id=\"w17\" addr1=\"4711\" port1=\"17\" cmd=\"straight\"/>"); // ports are 1-16 and 1001-1008
	for (int ch = 0; ch < 16; ch++) TEST_ASSERT_EQUAL_INT(0, pca9685[0].writes(ch));
	TEST_ASSERT_EQUAL_INT(HIGH, fake::pins[D7].out); // still asleep
	TEST_ASSERT_EQUAL_INT(0, (int)fake::published.size());
	TEST_ASSERT_TRUE(logContains("No switch for rocrail port 17"));
}

void test_pca_servo_is_released_and_chip_sleeps_after_delay() {
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"straight\" param1=\"70\" value1=\"100\"/>");
	fake::advance(SERVO_DETACH_DELAY + 100);
	loop();
	TEST_ASSERT_EQUAL_INT(4096, pca9685[0].off(0)); // PWM off: servo no longer holds power
	TEST_ASSERT_EQUAL_INT(LOW, fake::pins[D7].out); // chip still awake for a while
	fake::advance(PCA_DETACH_WAIT_MS);
	loop();
	TEST_ASSERT_EQUAL_INT(HIGH, fake::pins[D7].out); // now asleep again
}

// ------------------------------------------------------------------ sensors on the MCP23017

void test_mcp_sensor_contact_reports_port() {
	mcp23017[0].setInput(3, LOW); // sensor index 3 = port 4
	loop();
	TEST_ASSERT_EQUAL_INT(1, (int)fake::published.size());
	TEST_ASSERT_EQUAL_STRING(fb(4, true).c_str(), fake::published[0].second.c_str());
	loop();
	TEST_ASSERT_EQUAL_INT(1, (int)fake::published.size()); // no repeat while the contact stays
}

void test_all_16_mcp_sensors_map_to_their_port() {
	for (int pin = 0; pin < 16; pin++) mcp23017[0].setInput(pin, LOW);
	loop();
	TEST_ASSERT_EQUAL_INT(16, (int)fake::published.size());
	for (int pin = 0; pin < 16; pin++)
		TEST_ASSERT_EQUAL_STRING(fb(pin + 1, true).c_str(), fake::published[pin].second.c_str());
}

void test_mcp_sensor_release_is_delayed() {
	mcp23017[0].setInput(0, LOW);
	loop();
	fake::published.clear();
	mcp23017[0].setInput(0, HIGH);
	fake::advance(SENSOR_RELEASE_TICKS_MS / 2);
	loop();
	TEST_ASSERT_EQUAL_INT(0, (int)fake::published.size());
	fake::advance(SENSOR_RELEASE_TICKS_MS);
	loop();
	TEST_ASSERT_EQUAL_INT(1, (int)fake::published.size());
	TEST_ASSERT_EQUAL_STRING(fb(1, false).c_str(), fake::published[0].second.c_str());
}

void test_reconnect_reports_only_physical_sensors() {
	mcp23017[0].setInput(5, LOW);
	loop();
	fake::published.clear();
	mqttConnected();
	TEST_ASSERT_EQUAL_INT(16, (int)fake::published.size()); // the 32 virtual switch sensors are not reported
	TEST_ASSERT_EQUAL_STRING(fb(6, true).c_str(), fake::published[5].second.c_str());
}

// ------------------------------------------------------------------ signals on the MCP23017 LEDs
// Signal 0 uses LED 0 (MCP #1 pin 0) and LED 1 (MCP #1 pin 8). LEDs are active low: ON = LOW.

void test_signals_start_with_aspect_0() {
	loop();
	TEST_ASSERT_EQUAL_INT(LOW, mcp23017[1].out(0));	 // LED 0 on
	TEST_ASSERT_EQUAL_INT(HIGH, mcp23017[1].out(8)); // LED 1 off
}

void test_co_command_switches_signal_aspect() {
	receive("<co id=\"s1\" addr=\"4711\" port=\"2\" cmd=\"on\"/>"); // port 2 = aspect 1 of signal 0
	loop();
	TEST_ASSERT_EQUAL_INT(HIGH, mcp23017[1].out(0));
	TEST_ASSERT_EQUAL_INT(LOW, mcp23017[1].out(8));
}

void test_co_command_only_affects_the_addressed_signal() {
	receive("<co id=\"s2\" addr=\"4711\" port=\"12\" cmd=\"on\"/>"); // signal 1 (LEDs 2 and 3 = MCP pins 1 and 9), aspect 1
	loop();
	TEST_ASSERT_EQUAL_INT(HIGH, mcp23017[1].out(1));
	TEST_ASSERT_EQUAL_INT(LOW, mcp23017[1].out(9));
	TEST_ASSERT_EQUAL_INT(LOW, mcp23017[1].out(0)); // signal 0 unchanged: aspect 0
	TEST_ASSERT_EQUAL_INT(HIGH, mcp23017[1].out(8));
}

void test_co_off_and_foreign_address_are_ignored() {
	receive("<co id=\"s1\" addr=\"4711\" port=\"2\" cmd=\"off\"/>");
	receive("<co id=\"s1\" addr=\"9999\" port=\"2\" cmd=\"on\"/>");
	loop();
	TEST_ASSERT_EQUAL_INT(LOW, mcp23017[1].out(0)); // still aspect 0
	TEST_ASSERT_EQUAL_INT(HIGH, mcp23017[1].out(8));
}

void test_flashing_aspect_follows_the_clock() {
	receive("<co id=\"s1\" addr=\"4711\" port=\"3\" cmd=\"on\"/>"); // aspect 2: LED 0 off, LED 1 flashes
	loop();
	TEST_ASSERT_EQUAL_INT(LOW, mcp23017[1].out(8)); // flash phase: on
	fake::advance(300);
	loop();
	TEST_ASSERT_EQUAL_INT(HIGH, mcp23017[1].out(8)); // pause (PERIOD_FLASH_MS = 500, on for the first half)
	fake::advance(250);
	loop();
	TEST_ASSERT_EQUAL_INT(LOW, mcp23017[1].out(8)); // next flash
	TEST_ASSERT_EQUAL_INT(HIGH, mcp23017[1].out(0)); // the other LED stays off
}

int main(int, char **) {
	UNITY_BEGIN();
	RUN_TEST(test_startup_initialises_pca9685);
	RUN_TEST(test_startup_puts_pca9685_to_sleep);
	RUN_TEST(test_startup_configures_mcp23017);
	RUN_TEST(test_switch_straight_drives_pca_channel_and_reports_feedback);
	RUN_TEST(test_switch_turnout_uses_value1_and_second_feedback_sensor);
	RUN_TEST(test_last_switch_uses_channel_15);
	RUN_TEST(test_double_switch_moves_both_servos);
	RUN_TEST(test_switch_for_other_controller_or_unknown_port_is_ignored);
	RUN_TEST(test_pca_servo_is_released_and_chip_sleeps_after_delay);
	RUN_TEST(test_mcp_sensor_contact_reports_port);
	RUN_TEST(test_all_16_mcp_sensors_map_to_their_port);
	RUN_TEST(test_mcp_sensor_release_is_delayed);
	RUN_TEST(test_reconnect_reports_only_physical_sensors);
	RUN_TEST(test_signals_start_with_aspect_0);
	RUN_TEST(test_co_command_switches_signal_aspect);
	RUN_TEST(test_co_command_only_affects_the_addressed_signal);
	RUN_TEST(test_co_off_and_foreign_address_are_ignored);
	RUN_TEST(test_flashing_aspect_follows_the_clock);
	return UNITY_END();
}
